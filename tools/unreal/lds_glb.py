"""Shared helpers for editor scripts that make meshes: write a single-mesh glb (UE metres in, glTF out) and import it as a StaticMesh."""
import json
import struct

import unreal

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def write_glb(path, verts, norms, uvs, tris):
    """verts/norms in UE metres, tris index triples. Triangle order is fixed so the face looks along its normal."""
    gv = [(v[0], v[2], v[1]) for v in verts]
    gn = [(n[0], n[2], n[1]) for n in norms]
    idx = []
    for a, b, c in tris:
        pa, pb, pc = gv[a], gv[b], gv[c]
        e1 = [pb[i] - pa[i] for i in range(3)]
        e2 = [pc[i] - pa[i] for i in range(3)]
        cr = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
        nn = [sum(gn[k][i] for k in (a, b, c)) for i in range(3)]
        idx += (a, b, c) if sum(cr[i] * nn[i] for i in range(3)) >= 0 else (a, c, b)
    n = len(gv)
    pos = struct.pack(f"<{3 * n}f", *[c for v in gv for c in v])
    nor = struct.pack(f"<{3 * n}f", *[c for v in gn for c in v])
    tex = struct.pack(f"<{2 * n}f", *[c for v in uvs for c in v])
    ind = struct.pack(f"<{len(idx)}I", *idx)
    blob = pos + nor + tex + ind
    lo = [min(v[i] for v in gv) for i in range(3)]
    hi = [max(v[i] for v in gv) for i in range(3)]
    doc = {
        "asset": {"version": "2.0"},
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": [
            {"buffer": 0, "byteOffset": 0, "byteLength": len(pos)},
            {"buffer": 0, "byteOffset": len(pos), "byteLength": len(nor)},
            {"buffer": 0, "byteOffset": len(pos) + len(nor), "byteLength": len(tex)},
            {"buffer": 0, "byteOffset": len(pos) + len(nor) + len(tex), "byteLength": len(ind)},
        ],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": n, "type": "VEC3", "min": lo, "max": hi},
            {"bufferView": 1, "componentType": 5126, "count": n, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": n, "type": "VEC2"},
            {"bufferView": 3, "componentType": 5125, "count": len(idx), "type": "SCALAR"},
        ],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3}]}],
        "nodes": [{"mesh": 0}], "scenes": [{"nodes": [0]}], "scene": 0,
    }
    js = json.dumps(doc).encode()
    js += b" " * (-len(js) % 4)
    blob += b"\0" * (-len(blob) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(blob), 0x004E4942) + blob)


def import_glb(path, dest_dir, name):
    """Import one single-mesh glb as <dest_dir>/<name>, replacing it, and return the StaticMesh."""
    target = f"{dest_dir}/{name}"
    if assets.does_asset_exist(target):
        assets.delete_asset(target)
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = f"{dest_dir}/_import_{name}"
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    mesh = next((unreal.load_asset(p) for p in task.imported_object_paths if isinstance(unreal.load_asset(p), unreal.StaticMesh)), None)
    if mesh is None:
        raise RuntimeError(f"import of {path} produced no static mesh")
    # move the mesh out of the importer's folder structure, then drop the leftovers (its default material)
    assets.rename_asset(mesh.get_path_name().split(".")[0], target)
    assets.delete_directory(f"{dest_dir}/_import_{name}")
    return unreal.load_asset(target)
