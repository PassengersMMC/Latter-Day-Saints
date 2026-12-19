"""Create /Game/Maps/Valley/L_Valley_Cover: the valley's ground cover and its river water, as a sub-level for L_Valley.

    python tools/data/scatter_ground_cover.py            # once, writes Data/ground_cover.json
    UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/build_cover_level.py" -nosplash -unattended

It needs the full editor (materials can't compile in a commandlet) and quits when done. Re-runnable: it re-imports the meshes,
rebuilds both materials and replaces the map.

  * Grass, weeds, ferns, bushes and rocks: one actor per type, each owning a saved HISM component made by
    LDSWorldLibrary.add_instanced_mesh from the world transforms in Data/ground_cover.json (ground Z already baked in).
    Grass and ferns cast no shadow and have short cull distances. Only the rocks have collision (BlockAll, camera ignored).
  * Rocks: three lumpy, faceted rocks generated here (a displaced icosphere, one .glb each) with /Game/Materials/Cover/M_CoverRock
    (the rock_field texture set).
  * River: one ribbon mesh (/Game/Meshes/Cover/SM_RiverRibbon) laid along river_polyline_m at the per-station water level the
    scatter computed from the channel's bed, with /Game/Materials/Water/M_River: dark, glossy and opaque, with two panning
    ripple normals. It is wider than the water (30 m each side); the terrain hides the rest of it. No collision.
"""
import json
import math
import os
import random
import struct

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "Data", "ground_cover.json")
BUILD = os.path.join(ROOT, "Saved", "CoverBuild")
MAP_DIR, MAP_NAME = "/Game/Maps/Valley", "L_Valley_Cover"
VEG = "/Game/Imported/BrowserGame/Vegetation"
TEX = "/Game/Imported/BrowserGame/Textures/Materials"
MESH_DIR = "/Game/Meshes/Cover"

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

# name -> (mesh asset paths, cull start cm, cull end cm, cast shadow)
# Cull distances are the main performance lever (the visible instance count grows with the square of the distance): grass and weeds are
# 36 and 68 triangle cards that read as a texture beyond ~30 m, so they end at 30 and 35 m; the scalability preset multiplies none of
# these (r.ViewDistanceScale only scales whole primitives), so they are fixed here.
TYPES = {
    "grass_clump": ([f"{VEG}/grass_clump/grass_clump/StaticMeshes/grass_clump"], 1800, 3000, False),
    "weeds": ([f"{VEG}/weeds/weeds/StaticMeshes/weeds"], 2200, 3500, False),
    "fern": ([f"{VEG}/fern/fern/StaticMeshes/fern"], 3000, 4500, False),
    "bush": ([f"{VEG}/bush/bush/StaticMeshes/bush_leaves", f"{VEG}/bush/bush/StaticMeshes/bush_stems"], 7000, 11000, True),
    "rock": ([f"{MESH_DIR}/SM_CoverRock_A", f"{MESH_DIR}/SM_CoverRock_B", f"{MESH_DIR}/SM_CoverRock_C"], 10000, 20000, True),
}


# ---------------------------------------------------------------- glb writer (UE axes in, glTF out: gltf = (X, Z, Y) / 100)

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


# ---------------------------------------------------------------- generated meshes

def make_rock(seed):
    """A faceted rock about 1 m across: a displaced icosphere, flattened underneath, planar UVs per face."""
    rnd = random.Random(seed)
    t = (1 + 5 ** 0.5) / 2
    v = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
         (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
         (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    unit = lambda p: tuple(c / math.sqrt(sum(k * k for k in p)) for c in p)
    v = [unit(p) for p in v]
    for _ in range(2):
        cache, nf = {}, []

        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in cache:
                v.append(unit(tuple((v[a][i] + v[b][i]) / 2 for i in range(3))))
                cache[k] = len(v) - 1
            return cache[k]
        for a, b, c in f:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        f = nf
    waves = [(rnd.uniform(1.5, 4.0), [rnd.gauss(0, 1) for _ in range(3)], rnd.uniform(0, 6.28)) for _ in range(6)]

    def shape(p):
        r = 1.0
        for k, (fr, d, ph) in enumerate(waves):
            r += 0.30 / (1 + k * 0.6) * math.sin(fr * (p[0] * d[0] + p[1] * d[1] + p[2] * d[2]) * 2 + ph)
        q = (p[0] * r * 0.5, p[1] * r * 0.42, p[2] * r * 0.32)          # about 1 x 0.85 x 0.65 m
        return (q[0], q[1], max(q[2], -0.17))                            # flat underside
    verts, norms, uvs, tris = [], [], [], []
    pts = [shape(p) for p in v]
    for a, b, c in f:
        pa, pb, pc = pts[a], pts[b], pts[c]
        e1 = [pb[i] - pa[i] for i in range(3)]
        e2 = [pc[i] - pa[i] for i in range(3)]
        n = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
        ln = math.sqrt(sum(k * k for k in n)) or 1.0
        n = tuple(k / ln for k in n)
        cen = tuple((pa[i] + pb[i] + pc[i]) / 3 for i in range(3))
        if sum(n[i] * cen[i] for i in range(3)) < 0:
            n = tuple(-k for k in n)
        ax = max(range(3), key=lambda i: abs(n[i]))
        u, w = [i for i in range(3) if i != ax]
        base = len(verts)
        for p in (pa, pb, pc):
            verts.append((p[0], p[1], p[2] + 0.17))
            norms.append(n)
            uvs.append((p[u] * 1.2, p[w] * 1.2))
        tris.append((base, base + 1, base + 2))
    return verts, norms, uvs, tris


def make_river_ribbon(river):
    """A strip along the river's centre line at each station's water level; three columns across."""
    st = river["stations"]
    half = river["half_width_cm"] / 100.0
    verts, norms, uvs, tris = [], [], [], []
    along = 0.0
    for i, (x, y, z) in enumerate(st):
        a, b = st[max(i - 1, 0)], st[min(i + 1, len(st) - 1)]
        tx, ty = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(tx, ty) or 1.0
        tx, ty = tx / ln, ty / ln
        if i:
            along += math.hypot(x - st[i - 1][0], y - st[i - 1][1]) / 100.0
        for k, off in enumerate((-half, 0.0, half)):
            verts.append((x / 100.0 - ty * off, y / 100.0 + tx * off, z / 100.0))
            norms.append((0, 0, 1))
            uvs.append((k * 0.5, along / 6.0))
    for i in range(len(st) - 1):
        for k in range(2):
            a = i * 3 + k
            tris += [(a, a + 3, a + 1), (a + 1, a + 3, a + 4)]
    return verts, norms, uvs, tris


# ---------------------------------------------------------------- materials

def build_material(name, folder, builder):
    path = f"{folder}/{name}"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    mat = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    y = [0]

    def node(cls, x=-1000):
        y[0] += 140
        return mel.create_material_expression(mat, cls, x, y[0])

    def const(v):
        n = node(unreal.MaterialExpressionConstant, -1600)
        n.set_editor_property("r", v)
        return n

    def vec3(r, g, b):
        n = node(unreal.MaterialExpressionConstant3Vector, -1600)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
        return n

    def op(cls, a, b):
        n = node(cls, -900)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def mask(src, chans):
        # All four flags explicitly: a new ComponentMask defaults to R, G and B on.
        n = node(unreal.MaterialExpressionComponentMask, -700)
        for k in "rgba":
            n.set_editor_property(k, k in chans)
        mel.connect_material_expressions(src, "", n, "")
        return n

    def texture(sub, kind, uv):
        n = node(unreal.MaterialExpressionTextureSample, -1000)
        n.set_editor_property("texture", unreal.load_asset(f"{TEX}/{sub}/{kind}"))
        n.set_editor_property("sampler_type", {"albedo": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
                                               "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
                                               "orm": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind])
        n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        if uv is not None:
            mel.connect_material_expressions(uv, "", n, "UVs")
        return n

    h = type("H", (), {"node": staticmethod(node), "const": staticmethod(const), "vec3": staticmethod(vec3),
                       "op": staticmethod(op), "mask": staticmethod(mask), "texture": staticmethod(texture)})
    base, normal, rough, spec = builder(mat, h)

    P = unreal.MaterialProperty
    for src, prop in ((base, P.MP_BASE_COLOR), (normal, P.MP_NORMAL), (rough, P.MP_ROUGHNESS)):
        mel.connect_material_property(src, "", prop)
    mel.connect_material_property(const(0.0), "", P.MP_METALLIC)
    front = getattr(P, "MP_FRONT_MATERIAL", None)
    if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
        sm = node(unreal.MaterialExpressionSubstrateShadingModels, -300)
        for src, names in ((base, ("BaseColor", "Base Color")), (normal, ("Normal",)), (rough, ("Roughness",)),
                           (const(0.0), ("Metallic",)), (spec, ("Specular",))):
            if not any(mel.connect_material_expressions(src, "", sm, nm) for nm in names):
                unreal.log_warning(f"[cover] {name}: no pin {names} on the shading models node")
        if not mel.connect_material_property(sm, "", front):
            unreal.log_warning(f"[cover] {name}: could not connect the front material")
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log(f"[cover] material {path}: {mel.get_num_material_expressions(mat)} nodes")
    return mat


def river_builder(mat, h):
    mat.set_editor_property("two_sided", True)
    wp = h.node(unreal.MaterialExpressionWorldPosition, -2400)
    xy = h.mask(wp, "rg")
    t = h.node(unreal.MaterialExpressionTime, -2400)

    def ripple(scale, vx, vy):
        uv = h.op(unreal.MaterialExpressionMultiply, xy, h.const(scale))
        pan = h.node(unreal.MaterialExpressionPanner, -1400)
        pan.set_editor_property("speed_x", vx)
        pan.set_editor_property("speed_y", vy)
        mel.connect_material_expressions(uv, "", pan, "Coordinate")
        mel.connect_material_expressions(t, "", pan, "Time")
        return h.texture("ground_mud", "normal", pan)
    a, b = ripple(0.0011, 0.020, 0.008), ripple(0.0027, -0.012, 0.027)
    s = h.op(unreal.MaterialExpressionAdd, a, b)
    # Exaggerate the slope of the summed normals a little (x, y by 1.6) and renormalise.
    s = h.op(unreal.MaterialExpressionMultiply, s, h.vec3(1.6, 1.6, 1.0))
    nrm = h.node(unreal.MaterialExpressionNormalize, -500)
    mel.connect_material_expressions(s, "", nrm, "")
    return h.vec3(0.020, 0.028, 0.022), nrm, h.const(0.06), h.const(0.6)


def rock_builder(mat, h):
    uv = h.node(unreal.MaterialExpressionTextureCoordinate, -1800)
    uv.set_editor_property("u_tiling", 1.6)
    uv.set_editor_property("v_tiling", 1.6)
    alb = h.op(unreal.MaterialExpressionMultiply, h.texture("rock_field", "albedo", uv), h.const(0.5))
    nrm = h.texture("rock_field", "normal", uv)
    orm = h.texture("rock_field", "orm", uv)
    return alb, nrm, h.mask(orm, "g"), h.const(0.4)


# ---------------------------------------------------------------- level

def build_level(data, river_mesh, river_mat):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    path = f"{MAP_DIR}/{MAP_NAME}"
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    unreal.SystemLibrary.collect_garbage()
    file = os.path.join(ROOT, "Content", "Maps", "Valley", MAP_NAME + ".umap")
    if os.path.exists(file):
        os.remove(file)
        unreal.AssetRegistryHelpers.get_asset_registry().scan_files_synchronous([file], True)
    if not level_sub.new_level(path):
        raise RuntimeError(f"could not create {path}")

    lib = unreal.LDSWorldLibrary
    for name, (mesh_paths, cull0, cull1, shadow) in TYPES.items():
        t = data["types"][name]["t"]
        xf = []
        for i in range(0, len(t), 8):
            x, y, z, p, yw, r, sxy, sz = t[i:i + 8]
            xf.append(unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=r, pitch=p, yaw=yw), unreal.Vector(sxy, sxy, sz)))
        owner = actors.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
        owner.set_actor_label(f"Cover_{name}")
        # A plain Actor's default root is movable, and a static HISM refuses to attach to it.
        owner.root_component.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        if name == "rock":
            # one HISM per rock shape: split the instances between the three variants
            for k, mp in enumerate(mesh_paths):
                # Rocks block players and bullets (as in the browser game) but not the camera: the 6,006 instances use the meshes' convex hulls.
                c = lib.add_instanced_mesh(owner, unreal.load_asset(mp), xf[k::3], cull0, cull1, True, shadow)
                c.set_collision_profile_name("BlockAll")
                c.set_collision_response_to_channel(unreal.CollisionChannel.ECC_CAMERA, unreal.CollisionResponseType.ECR_IGNORE)
        else:
            for mp in mesh_paths:
                lib.add_instanced_mesh(owner, unreal.load_asset(mp), xf, cull0, cull1, False, shadow)
        unreal.log(f"[cover] {name}: {len(xf)} instances")

    water = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
    water.set_actor_label("RiverWater")
    comp = water.static_mesh_component
    comp.set_static_mesh(river_mesh)
    comp.set_material(0, river_mat)
    comp.set_collision_profile_name("NoCollision")   # the profile, not set_collision_enabled: that is lost on load
    comp.set_cast_shadow(False)
    level_sub.save_current_level()
    unreal.log(f"[cover] saved {path}")


def main():
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
    data = json.load(open(DATA))
    os.makedirs(BUILD, exist_ok=True)
    os.makedirs(os.path.join(ROOT, "Content", "Maps", "Valley"), exist_ok=True)

    rock_mat = build_material("M_CoverRock", "/Game/Materials/Cover", rock_builder)
    river_mat = build_material("M_River", "/Game/Materials/Water", river_builder)

    for k, name in enumerate("ABC"):
        p = os.path.join(BUILD, f"SM_CoverRock_{name}.glb")
        write_glb(p, *make_rock(77 + k * 13))
        mesh = import_glb(p, MESH_DIR, f"SM_CoverRock_{name}")
        mesh.set_material(0, rock_mat)
        assets.save_loaded_asset(mesh)
    p = os.path.join(BUILD, "SM_RiverRibbon.glb")
    write_glb(p, *make_river_ribbon(data["river"]))
    ribbon = import_glb(p, MESH_DIR, "SM_RiverRibbon")
    ribbon.set_material(0, river_mat)
    assets.save_loaded_asset(ribbon)

    build_level(data, ribbon, river_mat)


state = {"frame": 0}


def tick(_dt):
    """Materials need a renderer, so this runs in the full editor: build on the 5th frame, then quit."""
    state["frame"] += 1
    if state["frame"] < 5:
        return
    unreal.unregister_slate_post_tick_callback(handle)
    try:
        main()
    except Exception as e:  # noqa: BLE001 - always quit, so a headless run doesn't hang
        import traceback
        unreal.log_error(f"[cover] failed: {e}\n{traceback.format_exc()}")
    unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
