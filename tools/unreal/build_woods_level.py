"""Create /Game/Maps/Valley/L_Valley_Woods: Bentley Branch, the browser game's scan woods, as a sub-level of L_Valley.

Run the commandlet (no GPU needed), after tools/data/extract_woods.py:

    UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/unreal/build_woods_level.py -unattended -nop4 -nosplash -stdout

Safe to re-run: it deletes and rebuilds the level and its generated meshes. Reads Data/woods_layout.json (Unreal world cm, ground Z baked
in from the landscape heightmap) and SourceArt/Woods/scan_clean.json.

What is in the level
  * ScanGround_0/1 (matte M_ScanGround_n from build_scan_material.py, smooth normals): the photogrammetry scan (/Game/Imported/BrowserGame/Scan/scan) at the world origin, identity transform. The browser
    throws away the scan's melted foliage and every scanned trunk (its trees are regrown), so copies of the two scan meshes are made
    (/Game/Maps/Valley/Woods/SM_ScanGround_n) with those triangles deleted. SCAN_CLEAN=False keeps the raw scan instead.
  * Trees: one HISM per imported mesh (oak/hickory/sycamore wood + leaves, dead snag), scaled so the mesh's top reaches the browser tree
    height, no collision on the meshes. Plus an invisible blocking cylinder per trunk (the imported meshes' collision is a hull around the whole tree).
  * Undergrowth the browser places by layout: bare brush shrubs (bush_stems), mountain laurel (bush_leaves + bush_stems), ferns round the
    trees. No grass, weeds or clumps.
"""
import json
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# LDS_WOODS_STANDALONE=1: the woods of the separate map L_Woods (docs/maps.md): /Game/Maps/Woods/L_Woods_Scan, on the browser's own ground
# (Data/woods_layout_flat.json: every Z re-based, the flat level at -30 m), sharing the cleaned scan meshes already built for L_Valley.
STANDALONE = os.environ.get("LDS_WOODS_STANDALONE") == "1"
LAYOUT = os.path.join(ROOT, "Data", "woods_layout_flat.json" if STANDALONE else "woods_layout.json")
CLEAN = os.path.join(ROOT, "SourceArt", "Woods", "scan_clean.json")
MAP = "/Game/Maps/Woods/L_Woods_Scan" if STANDALONE else "/Game/Maps/Valley/L_Valley_Woods"
MAP_FILE = os.path.join("Maps", "Woods", "L_Woods_Scan.umap") if STANDALONE else os.path.join("Maps", "Valley", "L_Valley_Woods.umap")
MESH_DIR = "/Game/Maps/Valley/Woods"   # the cleaned scan meshes; standalone reuses them, it never rebuilds them
VEG = "/Game/Imported/BrowserGame/Vegetation"
SCAN = "/Game/Imported/BrowserGame/Scan/scan/scan/StaticMeshes/scan_node_%d"
SCAN_CLEAN = os.environ.get("LDS_WOODS_RAW_SCAN") != "1"
SCAN_LIFT_CM = float(os.environ.get("LDS_WOODS_SCAN_LIFT", "6"))   # raise the scan over the landscape if they z-fight
GROUND_OFFSET_CM = json.load(open(LAYOUT)).get("ground_offset_cm", 0.0) if STANDALONE else 0.0   # browser Z (cm) -> Unreal Z (cm)

# species -> (wood mesh, leaves mesh or None)
TREE_MESH = {
    "tree_oak": (f"{VEG}/tree_oak/tree_oak/StaticMeshes/oak_wood", f"{VEG}/tree_oak/tree_oak/StaticMeshes/oak_leaves"),
    "tree_hickory": (f"{VEG}/tree_hickory/tree_hickory/StaticMeshes/hickory_wood", f"{VEG}/tree_hickory/tree_hickory/StaticMeshes/hickory_leaves"),
    "tree_sycamore": (f"{VEG}/tree_sycamore/tree_sycamore/StaticMeshes/sycamore_wood", f"{VEG}/tree_sycamore/tree_sycamore/StaticMeshes/sycamore_leaves"),
    "tree_dead": (f"{VEG}/tree_dead/tree_dead/StaticMeshes/tree_dead", None),
}
BUSH_STEMS = f"{VEG}/bush/bush/StaticMeshes/bush_stems"
BUSH_LEAVES = f"{VEG}/bush/bush/StaticMeshes/bush_leaves"
FERN = f"{VEG}/fern/fern/StaticMeshes/fern"
CYL = "/Engine/BasicShapes/Cylinder"

assets = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
lib = unreal.LDSWorldLibrary


def log(msg):
    unreal.log(f"[woods] {msg}")


def load(path):
    a = unreal.load_asset(path)
    if a is None:
        raise RuntimeError(f"missing asset {path}")
    return a


def top_z(mesh):
    b = mesh.get_bounds()
    return b.origin.z + b.box_extent.z


def spawn(cls, loc=(0, 0, 0), label=None, rot=(0, 0, 0)):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if label:
        a.set_actor_label(label)
    return a


def xf(x, y, z, yaw=0.0, sx=1.0, sy=None, sz=None):
    sy = sx if sy is None else sy
    sz = sx if sz is None else sz
    return unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw), unreal.Vector(sx, sy, sz))


# ---------------------------------------------------------------- scan
def clean_scan_mesh(idx, remove):
    """Duplicate scan_node_<idx> and delete the triangles the browser discards."""
    dst = f"{MESH_DIR}/SM_ScanGround_{idx}"
    if assets.does_asset_exist(dst):
        assets.delete_asset(dst)
    assets.make_directory(MESH_DIR)
    mesh = assets.duplicate_asset(SCAN % idx, dst)
    if mesh is None:
        raise RuntimeError("duplicate failed " + dst)
    md = mesh.get_static_mesh_description(0)
    for t in remove:
        md.delete_triangle(unreal.TriangleID(t))
    smooth_scan(mesh)
    mesh.build_from_static_mesh_descriptions([md])
    assets.save_asset(dst)
    log(f"{dst}: removed {len(remove)} triangles, {md.get_triangle_count()} left")
    return mesh


def smooth_scan(mesh):
    """The glTF scan is flat-shaded (a normal per triangle), which reads as facets: have the build recompute smooth normals."""
    try:
        models = mesh.get_editor_property("source_models")
        bs = models[0].get_editor_property("build_settings")
        for k, v in (("recompute_normals", True), ("recompute_tangents", True), ("use_mikk_t_space", True)):
            bs.set_editor_property(k, v)
        models[0].set_editor_property("build_settings", bs)
        mesh.set_editor_property("source_models", models)
    except Exception as e:  # noqa: BLE001 - cosmetic: keep the flat normals rather than fail the level build
        log(f"could not set smooth-normal build settings: {e}")


def ground_material(idx):
    """/Game/Materials/Landscape/M_ScanGround_n (tools/unreal/build_scan_material.py, full editor): matte, no metal sheen."""
    m = unreal.load_asset(f"/Game/Materials/Landscape/M_ScanGround_{idx}")
    if m is None:
        log(f"M_ScanGround_{idx} missing: run build_scan_material.py first; the scan keeps its glTF material")
    return m


def verify_triangle_order(idx, checks):
    mesh = load(SCAN % idx)
    md = mesh.get_static_mesh_description(0)
    for c in checks[:8]:
        vis = md.get_triangle_vertex_instances(unreal.TriangleID(c["tri"]))
        ps = [md.get_vertex_position(md.get_vertex_instance_vertex(v)) for v in vis]
        cen = [sum(p.x for p in ps) / 3, sum(p.y for p in ps) / 3, sum(p.z for p in ps) / 3]
        if max(abs(cen[i] - c["centroid_cm"][i]) for i in range(3)) > 1.0:
            return False
    return True


def build_scan():
    clean = json.load(open(CLEAN))
    for m in clean["meshes"]:
        idx = m["index"]
        mesh = load(SCAN % idx)
        gm = None
        if STANDALONE and os.path.exists(os.path.join(ROOT, "Content", "Maps", "Valley", "Woods", f"SM_ScanGround_{idx}.uasset")):   # (the registry misses them in a commandlet)
            mesh = load(f"{MESH_DIR}/SM_ScanGround_{idx}")   # shared with L_Valley_Woods: its material and smoothing are already on it
        else:
            if SCAN_CLEAN and verify_triangle_order(idx, m["checks"]):
                mesh = clean_scan_mesh(idx, m["remove"])
            elif SCAN_CLEAN:
                log(f"scan_node_{idx}: triangle order differs from the glb, keeping the raw scan")
            gm = ground_material(idx)
        if gm is not None:
            mesh.set_material(0, gm)
            assets.save_loaded_asset(mesh)
        # The scan keeps its own heights (browser y * 100); the standalone map's ground is re-based to -30 m, so lift it by the same offset.
        a = spawn(unreal.StaticMeshActor, (0, 0, SCAN_LIFT_CM + GROUND_OFFSET_CM), f"ScanGround_{idx}")
        c = a.static_mesh_component
        c.set_static_mesh(mesh)
        c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        # The landscape underneath is the walkable ground. Set the profile: a bare set_collision_enabled is overridden by
        # the default profile when the level loads, and the scan's collision then pushed the player under the landscape.
        c.set_collision_profile_name("NoCollision")
        c.set_cast_shadow(False)


# ---------------------------------------------------------------- vegetation
def hism(label, mesh, transforms, cull, collision, shadow=True):
    if not transforms:
        return
    owner = spawn(unreal.Actor, (0, 0, 0), label)
    lib.add_instanced_mesh(owner, mesh, transforms, cull[0], cull[1], collision, shadow)
    log(f"{label}: {len(transforms)} instances")


def build_trees(doc):
    by_mesh = {}
    blockers = []
    for t in doc["trees"]:
        wood_p, leaf_p = TREE_MESH[t["mesh"]]
        wood = load(wood_p)
        top = max(top_z(wood), top_z(load(leaf_p)) if leaf_p else 0.0)
        scale = t["height_m"] * 100.0 / top
        g = t["girth_scale"]
        by_mesh.setdefault(t["mesh"], []).append(xf(t["x"], t["y"], t["z"] - 2.0, t["yaw_deg"], scale * g, scale * g, scale))
        blockers.append((t, scale))
    for name, trs in by_mesh.items():
        wood_p, leaf_p = TREE_MESH[name]
        # No collision on the tree meshes: their imported simple collision is a hull around the whole tree, which swallowed
        # the spawn point and shoved the player under the landscape. The TrunkCollision cylinders below block the trunks.
        hism(f"Trees_{name}_wood", load(wood_p), trs, (0, 0), False)
        if leaf_p:
            hism(f"Trees_{name}_leaves", load(leaf_p), trs, (0, 0), False)
    cyl = load(CYL)   # 100 cm across, 100 cm tall, centred
    for t, scale in blockers:
        r_cm = max(t["trunk_r_m"] * 100.0, 12.0)
        h = 600.0
        a = spawn(unreal.StaticMeshActor, (t["x"], t["y"], t["z"] + h / 2), f"TrunkCollision_{t['source_index']}")
        c = a.static_mesh_component
        c.set_static_mesh(cyl)
        c.set_world_scale3d(unreal.Vector(r_cm * 2 / 100.0, r_cm * 2 / 100.0, h / 100.0))
        c.set_collision_profile_name("BlockAll")
        c.set_visibility(False)
        c.set_cast_shadow(False)
        c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        a.set_actor_hidden_in_game(True)
    return len(doc["trees"])


def build_undergrowth(doc):
    stems, leaves, fern = load(BUSH_STEMS), load(BUSH_LEAVES), load(FERN)
    stem_h = top_z(stems)
    sh = []
    for s in doc["shrubs"]:
        k = s["height_m"] * 100.0 / stem_h
        sh.append(xf(s["x"], s["y"], s["z"] - 5.0, s["yaw_deg"], k * 0.6, k * 0.6, k))
    hism("Brush_shrubs", stems, sh, (5000, 8000), False)
    lt = [xf(b["x"], b["y"], b["z"] - 3.0, b["yaw_deg"], b["scale"]) for b in doc["laurel"]]
    hism("Laurel_stems", stems, lt, (6000, 9000), False)
    hism("Laurel_leaves", leaves, lt, (6000, 9000), False)
    hism("Ferns", fern, [xf(f["x"], f["y"], f["z"] - 3.0, f["yaw_deg"], f["scale"]) for f in doc["ferns"]], (3000, 5000), False, shadow=False)


# ---------------------------------------------------------------- main
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
doc = json.load(open(LAYOUT))

unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
unreal.SystemLibrary.collect_garbage()
if assets.does_asset_exist(MAP):   # a previous run: the blank map is loaded, so the old level can go
    assets.delete_asset(MAP)
p = os.path.join(ROOT, "Content", MAP_FILE)
if os.path.exists(p):
    os.remove(p)
ar = unreal.AssetRegistryHelpers.get_asset_registry()
ar.scan_paths_synchronous([os.path.dirname(MAP)], True)
if assets.does_asset_exist(MAP):   # the registry still lists the deleted file: drop it by rescanning the missing path
    ar.scan_files_synchronous([p], True)
log(f"level asset still registered: {assets.does_asset_exist(MAP)}")
if not levels.new_level(MAP):
    raise RuntimeError("could not create " + MAP)

build_scan()
n = build_trees(doc)
build_undergrowth(doc)
levels.save_current_level()
log(f"saved {MAP}: {n} trees, {len(doc['shrubs'])} shrubs, {len(doc['laurel'])} laurel, {len(doc['ferns'])} ferns")
