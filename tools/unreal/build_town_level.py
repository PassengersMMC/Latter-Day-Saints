"""Create /Game/Maps/Valley/L_Valley_Town: Chapmanville, the browser game's town, as a sub-level of L_Valley.

Run the commandlet (no GPU needed), after tools/town/export_town.sh has written SourceArt/Town/chapmanville.glb:

    UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script=<abs>/tools/unreal/build_town_level.py -unattended -nop4 -nosplash -stdout

Safe to re-run: it deletes /Game/Imported/BrowserGame/Town and re-imports it, and empties then refills the level.
  LDS_TOWN_SKIP_IMPORT=1   reuse the imported assets (only rebuild collision and the level)
  LDS_TOWN_LIFT_CM=6       raise the town over the landscape (its ground mesh is coplanar with the flat town pad otherwise)

The glb is the browser's own town builder run headless (tools/town/export_town.cjs), in metres relative to the town group.
Interchange imports one StaticMesh per glTF mesh node with the node transform baked in, and maps (x, y, z) -> (X, Y, Z) =
(x, z, y) * 100, which is exactly the browser-to-Unreal mapping, so every mesh actor sits at the town root with an identity transform.
The root (a TargetPoint named Chapmanville_Root) is put at town_centre_world_cm from SourceArt/Terrain/bentley_valley.json.

What is in the level
  * Chapmanville_Root and ~300 StaticMeshActors (buildings' exterior and interior shells, trim, signs, doors, barricades, props,
    ground, ...) attached to it, with complex-as-simple collision on everything except glass and sign decals.
  * Chapmanville_Lamps: a PointLight per browser lamp (warm, unshadowed, Movable).
  * Gameplay marker actors (TargetPoints with tags, in the "Town/Markers" outliner folder): TownDoor (name, cost, w, h),
    TownBell, TownChalk, TownFire, TownPortal. Positions come from SourceArt/Town/chapmanville_data.json.
Not ported: the browser's grass cards, ferns and weeds (ground cover), the shimmering river plane (the valley has its own), the
procedural per-pixel materials (blood, puddles, wards' shadow baking) and the rolling hills round the town (the landscape provides them).
"""
import json
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GLB = os.path.join(ROOT, "SourceArt", "Town", "chapmanville.glb")
DATA = os.path.join(ROOT, "SourceArt", "Town", "chapmanville_data.json")
VALLEY = os.path.join(ROOT, "SourceArt", "Terrain", "bentley_valley.json")
DEST = "/Game/Imported/BrowserGame/Town"
MESH_DIR = f"{DEST}/chapmanville/StaticMeshes"
MAP = "/Game/Maps/Valley/L_Valley_Town"
SKIP_IMPORT = os.environ.get("LDS_TOWN_SKIP_IMPORT") == "1"
LIFT_CM = float(os.environ.get("LDS_TOWN_LIFT_CM", "6"))
FOLDER = "Town"
TEX = "/Game/Imported/BrowserGame/Textures/Materials"
GROUND_MAT = "/Game/Materials/Town/M_TownGround"
GLASS_MAT = "/Game/Materials/Town/M_TownGlass"
GLASS_PANE_MATS = ("M43_Chapmanville_blown_glass_proc",)   # every window sash pane, merged into one mesh: the browser draws it with a procedural node, the glb carries white emissive
SKIP_MESHES = ("N004_part004",)   # the browser's procedural street puddle/frost sheet: exports as an opaque white emissive plane
GLASS_OPACITY = float(os.environ.get("LDS_TOWN_GLASS_OPACITY", "0.6"))
GLOW_FRACTION = float(os.environ.get("LDS_TOWN_GLOW_FRACTION", "0.18"))
GLASS_DAY = float(os.environ.get("LDS_TOWN_GLASS_EMISSIVE", "0.03"))   # lit windows are bright at night; the valley is lit by day

assets = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def log(msg):
    unreal.log(f"[town] {msg}")


# ---------------------------------------------------------------- import

def import_glb():
    if SKIP_IMPORT and assets.does_directory_exist(MESH_DIR):
        log("skipping import (LDS_TOWN_SKIP_IMPORT=1)")
        return
    if not os.path.exists(GLB):
        raise RuntimeError(f"{GLB} is missing: run tools/town/export_town.sh")
    if assets.does_directory_exist(DEST):
        assets.delete_directory(DEST)
    task = unreal.AssetImportTask()
    task.filename = GLB
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    log(f"imported {len(task.imported_object_paths)} assets from {os.path.basename(GLB)}")


def mesh_paths():
    out = []
    for p in sorted(assets.list_assets(MESH_DIR, recursive=False, include_folder=False)):
        out.append(p.split(".")[0])
    return out


def glb_json():
    with open(GLB, "rb") as f:
        f.read(12)
        n = int.from_bytes(f.read(4), "little")
        f.read(4)
        return json.loads(f.read(n))


def is_translucent(mesh):
    """Glass and sign decals: drawn blended, nothing to collide with."""
    mats = [m.material_interface for m in mesh.static_materials if m.material_interface]
    if not mats:
        return False
    for mi in mats:
        if mi.get_path_name().startswith(GLASS_MAT):
            continue
        try:
            ov = mi.get_editor_property("base_property_overrides")
            bm = ov.get_editor_property("blend_mode")
        except Exception:  # noqa: BLE001
            return False
        if bm not in (unreal.BlendMode.BLEND_TRANSLUCENT, unreal.BlendMode.BLEND_ADDITIVE,
                      unreal.BlendMode.BLEND_TRANSLUCENT_COLORED_TRANSMITTANCE):
            return False
    return True


def dim_glass(j):
    """Window glass and glow cards are emissive-only in the browser (bright at night). Scale them down for daytime."""
    mel = unreal.MaterialEditingLibrary
    n = 0
    for m in j["materials"]:
        p = m.get("pbrMetallicRoughness", {})
        base = p.get("baseColorFactor", [1, 1, 1, 1])
        if "emissiveTexture" not in m or sum(base[:3]) > 0.01:
            continue
        mic = unreal.load_asset(f"{DEST}/chapmanville/Materials/{m['name']}")
        if not isinstance(mic, unreal.MaterialInstanceConstant):
            continue
        for name in mel.get_vector_parameter_names(mic):
            if str(name).lower().startswith("emissivefactor"):
                e = m.get("emissiveFactor", [1, 1, 1])   # absolute, so re-running doesn't dim twice
                mel.set_material_instance_vector_parameter_value(mic, name, unreal.LinearColor(e[0] * GLASS_DAY, e[1] * GLASS_DAY, e[2] * GLASS_DAY, 1.0))
                n += 1
        mel.update_material_instance(mic)
        assets.save_loaded_asset(mic, only_if_is_dirty=False)
    log(f"dimmed {n} emissive glass materials x{GLASS_DAY}")


def set_collision(paths):
    solid = 0
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        bs = mesh.get_editor_property("body_setup")
        if bs is None:
            continue
        if is_translucent(mesh):
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
        else:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            solid += 1
        assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    log(f"complex-as-simple collision on {solid} of {len(paths)} meshes")


# ---------------------------------------------------------------- ground material

def build_ground_material():
    """Grass / dirt road / river mud blended by the splat weights the export packs into the vertex colour (R road, G mud, B shade/1.2),
    sampled in world space like the browser's splatGround (tiles 2 m, 4 m and 3 m)."""
    mel = unreal.MaterialEditingLibrary
    folder = GROUND_MAT.rsplit("/", 1)[0]
    if assets.does_asset_exist(GROUND_MAT):
        mat = unreal.load_asset(GROUND_MAT)   # rebuilt in place: the town meshes hold references
        mel.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_TownGround", folder, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError(f"could not create {GROUND_MAT}")
    y = [0]

    def node(cls, x=-1600):
        y[0] += 140
        return mel.create_material_expression(mat, cls, x, y[0])

    def const(v):
        n = node(unreal.MaterialExpressionConstant, -2400)
        n.set_editor_property("r", v)
        return n

    def op(cls, a, b):
        n = node(cls, -1900)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def lerp(a, b, alpha):
        n = node(unreal.MaterialExpressionLinearInterpolate, -800)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        mel.connect_material_expressions(alpha, "", n, "Alpha")
        return n

    def saturate(a):
        n = node(unreal.MaterialExpressionSaturate, -1700)
        mel.connect_material_expressions(a, "", n, "")
        return n

    def mask(src, chans, x=-500):
        n = node(unreal.MaterialExpressionComponentMask, x)
        for k in "rgba":
            n.set_editor_property(k, k in chans)
        mel.connect_material_expressions(src, "", n, "")
        return n

    def ramp(a, lo, hi):   # saturate((a - lo) / (hi - lo))
        return saturate(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, a, const(lo)), const(1.0 / (hi - lo))))

    xy = op(unreal.MaterialExpressionMultiply, mask(node(unreal.MaterialExpressionWorldPosition, -3000), "rg", -2800), const(0.01))
    kinds = {"albedo": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
             "orm": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}

    def surface(name, tile_m):
        uv = op(unreal.MaterialExpressionMultiply, xy, const(1.0 / tile_m))
        out = {}
        for kind, st in kinds.items():
            tex = unreal.load_asset(f"{TEX}/{name}/{kind}")
            if not tex:
                raise RuntimeError(f"missing texture {TEX}/{name}/{kind}")
            n = node(unreal.MaterialExpressionTextureSample, -1300)
            n.set_editor_property("texture", tex)
            n.set_editor_property("sampler_type", st)
            n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
            mel.connect_material_expressions(uv, "", n, "UVs")
            out[kind] = n
        return out

    grass, road, mud = surface("ground_grass", 2.0), surface("ground_road", 4.0), surface("ground_mud", 3.0)
    vc = node(unreal.MaterialExpressionVertexColor, -2800)
    rw = ramp(mask(vc, "r"), 0.22, 0.79)
    mw = ramp(mask(vc, "g"), 0.17, 0.82)
    shade = op(unreal.MaterialExpressionMultiply, mask(vc, "b"), const(1.2))
    out = {}
    for kind in kinds:
        out[kind] = lerp(lerp(grass[kind], road[kind], rw), mud[kind], mw)
    albedo = op(unreal.MaterialExpressionMultiply, out["albedo"], shade)
    ao, rough = mask(out["orm"], "r"), mask(out["orm"], "g")
    # Rain: MPC_Atmosphere.Wetness (0..1) darkens the ground and makes it glossy.
    coll = unreal.load_asset("/Game/Atmosphere/MPC_Atmosphere")
    if coll:
        wet = node(unreal.MaterialExpressionCollectionParameter, -2400)
        wet.set_editor_property("collection", coll)
        wet.set_editor_property("parameter_name", "Wetness")
        albedo = lerp(albedo, op(unreal.MaterialExpressionMultiply, albedo, const(0.55)), wet)
        rough = lerp(rough, const(0.25), wet)

    P = unreal.MaterialProperty
    for src, prop in ((albedo, P.MP_BASE_COLOR), (out["normal"], P.MP_NORMAL), (rough, P.MP_ROUGHNESS), (ao, P.MP_AMBIENT_OCCLUSION)):
        if not mel.connect_material_property(src, "", prop):
            unreal.log_warning(f"[town] could not connect {prop}")
    mel.connect_material_property(const(0.0), "", P.MP_METALLIC)
    front = getattr(P, "MP_FRONT_MATERIAL", None)
    if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
        sm = node(unreal.MaterialExpressionSubstrateShadingModels, -300)
        for src, names in ((albedo, ("BaseColor", "Base Color")), (out["normal"], ("Normal",)), (rough, ("Roughness",)),
                           (const(0.0), ("Metallic",)), (const(0.5), ("Specular",))):
            if not any(mel.connect_material_expressions(src, "", sm, n) for n in names):
                unreal.log_warning(f"[town] no pin {names} on the shading models node")
        mel.connect_material_property(sm, "", front)
    # The town ground mesh is Nanite: packaged builds never set usage flags at load, so save it on the material.
    mat.set_editor_property("used_with_nanite", True)
    # no recompile here: a commandlet has no renderer; the editor compiles the shaders when the material is first used
    assets.save_loaded_asset(mat)
    log(f"material {GROUND_MAT}: {mel.get_num_material_expressions(mat)} nodes")
    return mat


def assign_ground(paths, mat):
    for p in paths:
        if p.endswith("_ground"):
            mesh = unreal.load_asset(p)
            for i in range(len(mesh.static_materials)):
                mesh.set_material(i, mat)
            assets.save_loaded_asset(mesh, only_if_is_dirty=False)
            log(f"ground material on {p}")



# ---------------------------------------------------------------- window glass material

def build_glass_material():
    """Dark, glossy window glass for the browser's flat emissive panes: Substrate slab with a near-black tint, roughness 0.05 (the Lumen
    reflections and sky give the sheen) and a faint warm interior glow on a hashed ~GLOW_FRACTION of the panes. The browser's emissive
    texture (white pane / dark muntins) is kept as the glow and tint mask."""
    mel = unreal.MaterialEditingLibrary
    folder = GLASS_MAT.rsplit("/", 1)[0]
    if assets.does_asset_exist(GLASS_MAT):
        assets.delete_asset(GLASS_MAT)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_TownGlass", folder, unreal.Material, unreal.MaterialFactoryNew())
    y = [0]

    def node(cls, x=-1000):
        y[0] += 140
        return mel.create_material_expression(mat, cls, x, y[0])

    def const(v):
        n = node(unreal.MaterialExpressionConstant, -1800)
        n.set_editor_property("r", v)
        return n

    def vec(r, g, b):
        n = node(unreal.MaterialExpressionConstant3Vector, -1800)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1))
        return n

    def op(cls, a, b):
        n = node(cls, -1400)
        mel.connect_material_expressions(a, "", n, "A")
        mel.connect_material_expressions(b, "", n, "B")
        return n

    def un(cls, a):
        n = node(cls, -1200)
        mel.connect_material_expressions(a, "", n, "")
        return n

    # per-pane-ish hash of the world position in 6 m cells, relative to the town centre to keep sin() well conditioned
    rel = op(unreal.MaterialExpressionSubtract, node(unreal.MaterialExpressionWorldPosition, -2200), vec(42000.0, 0.0, -3000.0))
    cell = un(unreal.MaterialExpressionFloor, op(unreal.MaterialExpressionMultiply, rel, const(1.0 / 600.0)))
    d = op(unreal.MaterialExpressionDotProduct, cell, vec(12.9898, 78.233, 37.719))
    h = un(unreal.MaterialExpressionFrac, op(unreal.MaterialExpressionMultiply, un(unreal.MaterialExpressionSine, d), const(43758.5453)))
    lit = op(unreal.MaterialExpressionSubtract, const(1.0), un(unreal.MaterialExpressionFloor, op(unreal.MaterialExpressionAdd, h, const(1.0 - GLOW_FRACTION))))
    # lit = 1 where h < GLOW_FRACTION

    glow_mask = const(1.0)
    # warm lamplight behind the pane, in front of a very dark window: ~0.5 nit-ish after exposure, so it only shows in shade
    emissive = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, vec(1.0, 0.55, 0.22), lit), op(unreal.MaterialExpressionMultiply, glow_mask, const(0.35)))
    base = vec(0.004, 0.006, 0.008)
    rough = const(0.05)
    metal = const(0.0)
    P = unreal.MaterialProperty
    for src, prop in ((base, P.MP_BASE_COLOR), (rough, P.MP_ROUGHNESS), (metal, P.MP_METALLIC), (emissive, P.MP_EMISSIVE_COLOR), (const(GLASS_OPACITY), P.MP_OPACITY)):
        mel.connect_material_property(src, "", prop)
    front = getattr(P, "MP_FRONT_MATERIAL", None)
    if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
        sm = node(unreal.MaterialExpressionSubstrateShadingModels, -300)
        for src, names in ((base, ("BaseColor", "Base Color")), (rough, ("Roughness",)), (metal, ("Metallic",)), (const(1.0), ("Specular",))):
            if not any(mel.connect_material_expressions(src, "", sm, nm) for nm in names):
                unreal.log_warning(f"[town] no pin {names} on the glass shading models node")
        mel.connect_material_property(sm, "", front)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    assets.save_loaded_asset(mat)
    log(f"material {GLASS_MAT}: {mel.get_num_material_expressions(mat)} nodes")
    return mat


def assign_glass(paths, mat):
    n = 0
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        for i, sm in enumerate(mesh.static_materials):
            mi = sm.material_interface
            if mi and mi.get_name() in GLASS_PANE_MATS + ("M_TownGlass",):
                mesh.set_material(i, mat)
                n += 1
        assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    log(f"glass material on {n} slots")


# ---------------------------------------------------------------- level

def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None, folder=None):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if a is None:
        raise RuntimeError(f"could not spawn {cls}")
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    return a


def to_world(root_loc, p):
    """browser/glTF local metres (x, y up, z) -> Unreal world cm"""
    return (root_loc[0] + p[0] * 100.0, root_loc[1] + p[2] * 100.0, root_loc[2] + p[1] * 100.0)


def build_level(paths):
    valley = json.load(open(VALLEY))
    cx, cy, cz = valley["town_centre_world_cm"]
    root_loc = (cx, cy, cz + LIFT_CM)
    data = json.load(open(DATA))

    # Re-run: open the saved level and clear it (deleting a map asset and re-creating it at the same path isn't reliable).
    if assets.does_asset_exist(MAP) or os.path.exists(os.path.join(ROOT, "Content", "Maps", "Valley", "L_Valley_Town.umap")):
        if not levels.load_level(MAP):
            raise RuntimeError(f"could not load {MAP}")
        for a in actors.get_all_level_actors():
            if not isinstance(a, (unreal.Brush, unreal.WorldSettings)):
                actors.destroy_actor(a)
    elif not levels.new_level(MAP):
        raise RuntimeError(f"could not create {MAP}")

    root = spawn(unreal.TargetPoint, root_loc, label="Chapmanville_Root", folder=FOLDER)
    root.get_component_by_class(unreal.SceneComponent).set_mobility(unreal.ComponentMobility.STATIC)

    n = 0
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        name = p.rsplit("/", 1)[1]
        if name in SKIP_MESHES:
            continue
        a = spawn(unreal.StaticMeshActor, root_loc, label=name, folder=f"{FOLDER}/Meshes")
        c = a.static_mesh_component
        c.set_mobility(unreal.ComponentMobility.STATIC)
        c.set_static_mesh(mesh)
        a.attach_to_actor(root, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)
        n += 1
    log(f"{n} mesh actors")

    # lamps
    for i, p in enumerate(data["lamps"]):
        a = spawn(unreal.PointLight, to_world(root_loc, p), label=f"Lamp_{i:02d}", folder=f"{FOLDER}/Lamps")
        lc = a.get_component_by_class(unreal.PointLightComponent)
        lc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        lc.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        lc.set_editor_property("intensity", 18.0)           # cd: ~2 lux at 3 m: a soft warm pool by day, a clear glow at dusk
        lc.set_editor_property("attenuation_radius", 400.0)
        lc.set_editor_property("source_radius", 6.0)
        lc.set_editor_property("light_color", unreal.Color(r=255, g=150, b=70, a=255))   # oil-lamp orange (~2000 K); NB positional Color args are (b, g, r, a)
        lc.set_editor_property("use_temperature", False)
        lc.set_editor_property("cast_shadows", False)
        a.attach_to_actor(root, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)
    log(f"{len(data['lamps'])} lamps")

    # gameplay markers
    def marker(label, tag, loc, extra=()):
        a = spawn(unreal.TargetPoint, loc, label=label, folder=f"{FOLDER}/Markers")
        a.tags = [unreal.Name(tag)] + [unreal.Name(str(t)) for t in extra]
        a.attach_to_actor(root, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)

    for i, d in enumerate(data["doors"]):
        marker(f"Door_{i}_{d['name'].replace(' ', '_')}", "TownDoor", to_world(root_loc, d["local"]),
               [f"name={d['name']}", f"cost={d['cost']}", f"w={d['w']}", f"h={d['h']}", f"ry={d['ry']}"])
    bells = [b for b in data["bells"] if abs(b[0]) < 200 and abs(b[1]) < 200]   # the others ring at the woods portals
    for i, b in enumerate(bells):
        # bells[] are in browser world metres relative to the town origin on x/z only
        marker(f"Bell_{i}", "TownBell", (root_loc[0] + b[0] * 100.0, root_loc[1] + b[1] * 100.0, root_loc[2]))
    for i, d in enumerate(data["chalks"]):
        marker(f"Chalk_{i}", "TownChalk", to_world(root_loc, d["local"]), [f"key={d['key']}", f"cost={d['cost']}", f"ry={d['ry']}"])
    if data.get("fire"):
        f = data["fire"]
        marker("Campfire", "TownFire", (root_loc[0] + f[0] * 100.0, root_loc[1] + f[1] * 100.0, root_loc[2]))
    for i, q in enumerate(q for q in data.get("portals", []) if abs(q["local"][0]) < 200):
        marker(f"Portal_{i}", "TownPortal", to_world(root_loc, q["local"]), [f"a={q.get('a')}", f"pair={q.get('pair')}"])
    log(f"{len(data['doors'])} doors, {len(bells)} bells, {len(data['chalks'])} chalks")

    levels.save_current_level()
    log(f"saved {MAP}")


def main():
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
    import_glb()
    paths = mesh_paths()
    if not paths:
        raise RuntimeError(f"no static meshes under {MESH_DIR}")
    dim_glass(glb_json())
    assign_ground(paths, build_ground_material())
    assign_glass(paths, build_glass_material())
    set_collision(paths)
    build_level(paths)
    log("done")


main()
