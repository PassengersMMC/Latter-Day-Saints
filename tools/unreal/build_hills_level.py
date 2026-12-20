"""Create /Game/Maps/Valley/L_Valley_Hills: wooded hillsides (trees and boulders), as a sub-level of L_Valley.

    python tools/data/scatter_hills.py            # once, writes Data/hills.json
    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_hills_level.py" -nosplash -unattended

Full editor (it compiles a material); quits when done. Re-runnable: it regenerates the far-tree mesh and material and replaces the map.

  * Trees: the browser's oak, hickory, sycamore (wood + leaves HISMs) and dead snag, scaled to each tree's height. The visible meshes have no
    collision (their imported hull wraps the whole crown); instead each tree gets an invisible trunk cylinder in one extra HISM
    (HillTrunks, /Game/Meshes/Collision/SM_TrunkProxy), BlockAll except Camera, so the player stops at trunks and shots hit them.
    Real trees are culled past ~NEAR_CULL cm. From there the same transforms are drawn as /Game/Meshes/Hills/SM_FarTree, a 330-triangle lumpy
    crown with M_HillsFarTree (per-instance green variation, darker underneath), no shadow and no collision, so the whole valley's
    hillsides stay wooded at a few hundred thousand triangles instead of hundreds of millions.
  * Boulders: SM_CoverRock_A/B/C (Content/Meshes/Cover) at 1.6-7 m on the steep faces, with collision (convex hulls are added to the meshes if they lack simple collision; Camera is ignored).
"""
import json
import math
import os
import struct

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "Data", "hills.json")
BUILD = os.path.join(ROOT, "Saved", "HillsBuild")
MAP_DIR, MAP_NAME = "/Game/Maps/Valley", "L_Valley_Hills"
# LDS_HILLS_TARGET=woods|town: the mountain ring of L_Woods or the hills round L_Town (Data/woods_ring_trees.json, town_hill_trees.json from
# tools/terrain/make_map_grounds.py). Reuses the far-tree mesh and material already built for L_Valley and puts no collision on the trees.
TARGET = os.environ.get("LDS_HILLS_TARGET")
if TARGET:
    DATA = os.path.join(ROOT, "Data", "woods_ring_trees.json" if TARGET == "woods" else "town_hill_trees.json")
    MAP_DIR, MAP_NAME = ("/Game/Maps/Woods", "L_Woods_Hills") if TARGET == "woods" else ("/Game/Maps/Town", "L_Town_Hills")
VEG = "/Game/Imported/BrowserGame/Vegetation"
MESH_DIR = "/Game/Meshes/Hills"
MAT_DIR = "/Game/Materials/Hills"
ROCKS = [f"/Game/Meshes/Cover/SM_CoverRock_{k}" for k in "ABC"]
COLL_DIR = "/Game/Meshes/Collision"
TRUNK_H = 650.0              # cm: the trunk blocker's height; shots above it pass over, like the browser's tree height cap
NEAR_CULL = (11000, 13000)
# LDS_HILLS_IMPOSTORS=1 (default): far trees are the impostor cards of /Game/World/Impostors (oak, hickory, sycamore) instead of SM_FarTree
IMPOSTORS = os.environ.get("LDS_HILLS_IMPOSTORS", "1") == "1"
IMP_MESHES = [f"/Game/World/Impostors/SM_Imp_{n}" for n in ("oak", "hickory", "sycamore")]   # cm: real trees fade out between these (random per instance)

# species -> (wood mesh, leaves mesh or None)
TREES = [
    (f"{VEG}/tree_oak/tree_oak/StaticMeshes/oak_wood", f"{VEG}/tree_oak/tree_oak/StaticMeshes/oak_leaves"),
    (f"{VEG}/tree_hickory/tree_hickory/StaticMeshes/hickory_wood", f"{VEG}/tree_hickory/tree_hickory/StaticMeshes/hickory_leaves"),
    (f"{VEG}/tree_sycamore/tree_sycamore/StaticMeshes/sycamore_wood", f"{VEG}/tree_sycamore/tree_sycamore/StaticMeshes/sycamore_leaves"),
    (f"{VEG}/tree_dead/tree_dead/StaticMeshes/tree_dead", None),
]

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log_warning(f"[hills] {msg}")


def load(path):
    a = unreal.load_asset(path)
    if a is None:
        raise RuntimeError(f"missing asset {path}")
    return a


def top_z(mesh):
    b = mesh.get_bounds()
    return b.origin.z + b.box_extent.z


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


# ---------------------------------------------------------------- far tree mesh and material

def make_far_tree(seed=5):
    """A tree 1 m tall (instances scale it to the tree's height): a six-sided trunk and a lumpy crown ellipsoid, 330 triangles.
    UV.x is 0 on the trunk and 1 on the crown, UV.y the height fraction, which the material reads."""
    import random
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
        f = nf                                                   # 320 triangles
    waves = [(rnd.uniform(2.0, 5.0), [rnd.gauss(0, 1) for _ in range(3)], rnd.uniform(0, 6.28)) for _ in range(5)]
    lump = [1.0 + sum(0.13 / (1 + i * 0.5) * math.sin(fr * (p[0] * d[0] + p[1] * d[1] + p[2] * d[2]) * 2 + ph)
                      for i, (fr, d, ph) in enumerate(waves)) for p in v]
    verts, norms, uvs, tris = [], [], [], []
    for p, k in zip(v, lump):
        q = (p[0] * 0.34 * k, p[1] * 0.34 * k, 0.60 + p[2] * 0.38 * k)
        verts.append(q)
        norms.append(unit((p[0], p[1], p[2] * 0.6)))
        uvs.append((1.0, q[2]))
    tris += f
    base = len(verts)
    for i in range(6):                                          # trunk: bottom ring then top ring
        ang = i / 6.0 * 2 * math.pi
        for z in (0.0, 0.55):
            verts.append((math.cos(ang) * 0.014, math.sin(ang) * 0.014, z))
            norms.append((math.cos(ang), math.sin(ang), 0.0))
            uvs.append((0.0, z))
    for i in range(6):
        a, b = base + i * 2, base + ((i + 1) % 6) * 2
        tris += [(a, b, a + 1), (b, b + 1, a + 1)]
    return verts, norms, uvs, tris


def far_tree_material():
    name = "M_HillsFarTree"
    if assets.does_asset_exist(f"{MAT_DIR}/{name}"):
        assets.delete_asset(f"{MAT_DIR}/{name}")
    mat = tools.create_asset(name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    y = [0]

    def node(cls, x=-900):
        y[0] += 140
        return mel.create_material_expression(mat, cls, x, y[0])

    def vec3(r, g, b):
        n = node(unreal.MaterialExpressionConstant3Vector, -1500)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
        return n

    def const(v):
        n = node(unreal.MaterialExpressionConstant, -1500)
        n.set_editor_property("r", v)
        return n

    def op(cls, a, b):
        n = node(cls, -1100)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def lerp(a, b, alpha):
        n = node(unreal.MaterialExpressionLinearInterpolate, -700)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        mel.connect_material_expressions(alpha, "", n, "Alpha")
        return n

    def mask(src, chans):
        n = node(unreal.MaterialExpressionComponentMask, -1300)
        for k in "rgba":
            n.set_editor_property(k, k in chans)
        mel.connect_material_expressions(src, "", n, "")
        return n

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    rand = node(unreal.MaterialExpressionPerInstanceRandom, -1700)
    uv = node(unreal.MaterialExpressionTextureCoordinate, -1700)
    is_crown, hfrac = mask(uv, "r"), mask(uv, "g")
    crown = lerp(vec3(0.016, 0.030, 0.010), vec3(0.040, 0.054, 0.016), rand)
    # darker in the lower crown, lighter at the top
    shade = lerp(const(0.55), const(1.25), op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, hfrac, const(0.25)), const(1.4)))
    base = lerp(vec3(0.030, 0.022, 0.015), op(unreal.MaterialExpressionMultiply, crown, shade), is_crown)
    rough = const(0.9)
    # Fade in with distance as the real trees fade out (nothing within ~90 m, all from ~130 m): each tree flips at its own random
    # distance (opacity mask = fade - random + 0.5 against the 0.5 clip), so the swap is spread out rather than a hard ring.
    depth = node(unreal.MaterialExpressionPixelDepth, -1700)
    fade = node(unreal.MaterialExpressionSaturate, -1100)
    mel.connect_material_expressions(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, depth, const(9000.0)),
                                        const(1 / 4000.0)), "", fade, "")
    dither = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionSubtract, fade, rand), const(0.5))
    mat.set_editor_property("opacity_mask_clip_value", 0.5)
    P = unreal.MaterialProperty
    mel.connect_material_property(dither, "", P.MP_OPACITY_MASK)
    mel.connect_material_property(base, "", P.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    mel.connect_material_property(const(0.0), "", P.MP_METALLIC)
    front = getattr(P, "MP_FRONT_MATERIAL", None)
    if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
        sm = node(unreal.MaterialExpressionSubstrateShadingModels, -300)
        for src, names in ((base, ("BaseColor", "Base Color")), (rough, ("Roughness",)), (const(0.0), ("Metallic",)), (const(0.3), ("Specular",))):
            if not any(mel.connect_material_expressions(src, "", sm, nm) for nm in names):
                unreal.log_warning(f"[hills] no pin {names} on the shading models node")
        if not mel.connect_material_property(sm, "", front):
            unreal.log_warning("[hills] could not connect the front material")
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    return mat


# ---------------------------------------------------------------- collision

def trunk_proxy():
    """/Game/Meshes/Collision/SM_TrunkProxy: a copy of the engine cylinder (100 cm across and tall, centred, simple collision)."""
    dst = f"{COLL_DIR}/SM_TrunkProxy"
    if not assets.does_asset_exist(dst):
        assets.make_directory(COLL_DIR)
        if assets.duplicate_asset("/Engine/BasicShapes/Cylinder", dst) is None:
            raise RuntimeError("could not duplicate the engine cylinder")
        assets.save_asset(dst)
    return load(dst)


def ensure_rock_collision(mesh):
    bs = mesh.get_editor_property("body_setup")
    n = bs.get_editor_property("agg_geom").get_editor_property("convex_elems") if bs else []
    if bs is None or len(n) == 0:
        unreal.EditorStaticMeshLibrary.set_convex_decomposition_collisions(mesh, 4, 8, 100000)
        assets.save_loaded_asset(mesh)
        log(f"{mesh.get_name()}: added convex collision")
    else:
        log(f"{mesh.get_name()}: already has {len(n)} convex elems")


def solid_no_camera(comp):
    """Blocks Pawn, Visibility and the rest, but not the camera; invisible when `hidden`."""
    comp.set_collision_profile_name("BlockAll")
    comp.set_collision_response_to_channel(unreal.CollisionChannel.ECC_CAMERA, unreal.CollisionResponseType.ECR_IGNORE)


# ---------------------------------------------------------------- level

def xf(x, y, z, pitch=0.0, yaw=0.0, roll=0.0, sx=1.0, sy=None, sz=None):
    sy = sx if sy is None else sy
    sz = sx if sz is None else sz
    return unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw), unreal.Vector(sx, sy, sz))


def build_level(data, far_mesh):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    path = f"{MAP_DIR}/{MAP_NAME}"
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    unreal.SystemLibrary.collect_garbage()
    file = os.path.join(ROOT, "Content", *MAP_DIR.split("/")[2:], MAP_NAME + ".umap")
    if os.path.exists(file):
        os.remove(file)
        unreal.AssetRegistryHelpers.get_asset_registry().scan_files_synchronous([file], True)
    if not level_sub.new_level(path):
        raise RuntimeError(f"could not create {path}")
    lib = unreal.LDSWorldLibrary

    def owner(label):
        a = actors.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
        a.set_actor_label(label)
        a.root_component.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        return a

    # Trees: real meshes near, the far proxy beyond.
    by_species = {}
    far = []
    for x, y, z, yaw, h_m, girth, sp in data["trees"]:
        wood_p, leaf_p = TREES[sp]
        wood = load(wood_p)
        top = max(top_z(wood), top_z(load(leaf_p)) if leaf_p else 0.0)
        k = h_m * 100.0 / top
        by_species.setdefault(sp, []).append(xf(x, y, z, yaw=yaw, sx=k * girth, sy=k * girth, sz=k))
        if sp != 3:
            far.append(xf(x, y, z, yaw=yaw, sx=h_m * girth * 1.1, sy=h_m * girth * 1.1, sz=h_m))
    for sp, trs in by_species.items():
        wood_p, leaf_p = TREES[sp]
        o = owner(f"HillTrees_{sp}")
        # No collision: the imported meshes' simple collision is a hull around the whole crown.
        cull = (30000, 40000) if sp == 3 else NEAR_CULL
        lib.add_instanced_mesh(o, load(wood_p), trs, cull[0], cull[1], False, True)
        if leaf_p:
            lib.add_instanced_mesh(o, load(leaf_p), trs, cull[0], cull[1], False, True)
        log(f"species {sp}: {len(trs)} trees")
    # Trunk blockers: radius from the browser's trunk fit (about 1.8% of the tree's height times its girth, 15-60 cm).
    trunks = []
    for x, y, z, yaw, h_m, girth, sp in ([] if TARGET else data["trees"]):
        r = min(60.0, max(15.0, 0.018 * h_m * 100.0 * girth * (1.35 if sp == 3 else 1.0)))
        trunks.append(xf(x, y, z + TRUNK_H / 2 - 50.0, sx=r * 2 / 100.0, sz=TRUNK_H / 100.0))
    if trunks:
        o = owner("HillTrunks")
        tc = lib.add_instanced_mesh(o, trunk_proxy(), trunks, 0, 0, True, False)
        solid_no_camera(tc)
        tc.set_hidden_in_game(True)
        tc.set_visibility(False)
        log(f"trunk blockers: {len(trunks)}")
    if IMPOSTORS:
        # camera-facing cards with the real trees' pictures (build_tree_impostors.py), same transforms as the real trees
        o = owner("HillTrees_far")
        for sp, trs in by_species.items():
            if sp < len(IMP_MESHES):
                lib.add_instanced_mesh(o, load(IMP_MESHES[sp]), trs, 0, 0, False, False)
        log(f"far impostors: {sum(len(t) for sp, t in by_species.items() if sp < len(IMP_MESHES))}")
    else:
        o = owner("HillTrees_far")
        lib.add_instanced_mesh(o, far_mesh, far, 0, 0, False, False)
        log(f"far proxies: {len(far)}")

    # Boulders.
    rocks = [load(p) for p in ROCKS]
    per = [[] for _ in rocks]
    for x, y, z, pitch, yaw, roll, sxy, sz, t in data["rocks"]:
        per[t].append(xf(x, y, z, pitch, yaw, roll, sxy, sxy, sz))
    o = owner("HillRocks") if data["rocks"] else None
    for m, trs in zip(rocks, per):
        if o is None:
            break
        ensure_rock_collision(m)
        c = lib.add_instanced_mesh(o, m, trs, 30000, 60000, True, True)
        if c is not None:
            solid_no_camera(c)
    log(f"rocks: {sum(len(p) for p in per)}")
    level_sub.save_current_level()
    log(f"saved {path}")


def main():
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
    data = json.load(open(DATA))
    os.makedirs(BUILD, exist_ok=True)
    if TARGET and assets.does_asset_exist(f"{MESH_DIR}/SM_FarTree"):
        mesh = load(f"{MESH_DIR}/SM_FarTree")   # built by the valley's hills level: its material and mesh stay as they are
    else:
        mat = far_tree_material()
        p = os.path.join(BUILD, "SM_FarTree.glb")
        write_glb(p, *make_far_tree())
        mesh = import_glb(p, MESH_DIR, "SM_FarTree")
        mesh.set_material(0, mat)
        assets.save_loaded_asset(mesh)
    build_level(data, mesh)


state = {"frame": 0}


def tick(_dt):
    """Materials need a renderer, so this runs in the full editor: build on the 5th frame, then quit."""
    state["frame"] += 1
    if state["frame"] < 5:
        return
    unreal.unregister_slate_post_tick_callback(handle)
    try:
        main()
    except Exception as e:  # noqa: BLE001 - always quit, so a run doesn't hang
        import traceback
        unreal.log_error(f"[hills] failed: {e}\n{traceback.format_exc()}")
    unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
