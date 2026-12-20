"""Create /Game/Maps/L_Valley: the browser game's 2 km valley as a Landscape, with an auto ground material.

Run in the full editor (landscape edit layers merge on the GPU, which a commandlet doesn't have):

    UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs path>/tools/unreal/create_valley_map.py"

The editor quits when it's done. Safe to re-run: it replaces the material and the map.

  * /Game/Materials/Landscape/M_ValleyGround: no painted layers. Rock on steep slopes (world normal), forest floor on high
    ground, mud in the low river bottom, grass elsewhere. World-aligned UVs sampled at two scales to hide tiling, and
    albedo fading to each texture's mean colour beyond 40 m so distant tiles don't alias into a grid. Set LDS_VALLEY_DEBUG=1
    (masks as colour), 2 (grass albedo) or 3 (rock albedo) to output a debug base colour.
  * Heightmap: SourceArt/Terrain/bentley_valley_2017.png, written by the browser-data tools at 1 m/px. Its .json gives the
    layout; stored values are 32768 + (h - Location.Z) * 128 / Scale.Z, so the import is exact.
  * Lighting as L_Sandbox, a PlayerStart on the ground at the browser's walk start, and the woods, town and ground-cover
    sub-levels streamed in (tools/unreal/attach_valley_sublevels.py).
"""
import json
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
TERRAIN = os.path.join(ROOT, "SourceArt", "Terrain")
MAP = "/Game/Maps/L_Valley"
MAT = "/Game/Materials/Landscape/M_ValleyGround"
TEX = "/Game/Imported/BrowserGame/Textures/Materials"

# Mean albedo of each source texture (sRGB bytes, measured from SourceArt/BrowserGame/Materials/*/albedo.jpg), as linear colours.
_MEAN_SRGB = {"ground_grass": (85, 88, 56), "ground_forest": (101, 82, 59), "ground_mud": (84, 73, 61), "rock_field": (126, 122, 109)}
FOREST_FAR = (0.045, 0.070, 0.030)   # linear: dark leafy green
MEAN_LINEAR = {k: tuple(((c / 255.0 + 0.055) / 1.055) ** 2.4 if c > 10 else c / 255.0 / 12.92 for c in v) for k, v in _MEAN_SRGB.items()}

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary


# ---------------------------------------------------------------- material

GRASS_DIR = "/Game/World/Grass"
VEG = "/Game/Imported/BrowserGame/Vegetation"


def build_grass_types():
    """/Game/World/Grass/LGT_Meadow: the browser's grass clump, dense, with a few weed clumps; Nanite meshes, no shadows, gone by ~55 m."""
    path = f"{GRASS_DIR}/LGT_Meadow"
    if assets.does_asset_exist(path):
        lgt = unreal.load_asset(path)
    else:
        factory = unreal.LandscapeGrassTypeFactory() if hasattr(unreal, "LandscapeGrassTypeFactory") else None
        lgt = unreal.AssetToolsHelpers.get_asset_tools().create_asset("LGT_Meadow", GRASS_DIR, unreal.LandscapeGrassType, factory)
    if lgt is None:
        unreal.log_warning("[valley] no grass type")
        return None

    def variety(mesh_path, density, cull, scale):
        v = unreal.GrassVariety()
        v.set_editor_property("grass_mesh", unreal.load_asset(mesh_path))
        v.set_editor_property("grass_density", unreal.PerPlatformFloat(default=density))
        v.set_editor_property("start_cull_distance", unreal.PerPlatformInt(default=cull[0]))
        v.set_editor_property("end_cull_distance", unreal.PerPlatformInt(default=cull[1]))
        v.set_editor_property("scaling", unreal.GrassScaling.UNIFORM)
        v.set_editor_property("scale_x", unreal.FloatInterval(min=scale[0], max=scale[1]))
        v.set_editor_property("random_rotation", True)
        v.set_editor_property("align_to_surface", True)
        v.set_editor_property("placement_jitter", 1.0)
        v.set_editor_property("cast_dynamic_shadow", False)
        return v

    lgt.set_editor_property("grass_varieties", [
        variety(f"{VEG}/grass_clump/grass_clump/StaticMeshes/grass_clump", 480.0, (2600, 4200), (0.55, 1.0)),
        variety(f"{VEG}/weeds/weeds/StaticMeshes/weeds", 6.0, (3000, 4500), (0.6, 1.0)),
    ])
    assets.save_loaded_asset(lgt)
    return lgt


def build_material():
    if assets.does_asset_exist(MAT):
        # rebuilt in place: the landscape and the loaded levels hold references, so the asset must not be deleted
        mat = unreal.load_asset(MAT)
        mel.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_ValleyGround", "/Game/Materials/Landscape", unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError(f"could not create {MAT}")

    y = [0]

    def node(cls, x=-1600):
        y[0] += 140
        return mel.create_material_expression(mat, cls, x, y[0])

    def const(v):
        n = node(unreal.MaterialExpressionConstant, -2400)
        n.set_editor_property("r", v)
        return n

    def op(cls, a, b, a_pin="", b_pin=""):
        n = node(cls, -1900)
        mel.connect_material_expressions(a, a_pin, n, "A")
        mel.connect_material_expressions(b, b_pin, n, "B")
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
        # Always set all four flags: a new ComponentMask defaults to R, G and B on, so setting only "b" would leave a float3
        # (and a per-channel lerp alpha, which tints the whole ground).
        n = node(unreal.MaterialExpressionComponentMask, x)
        for k in "rgba":
            n.set_editor_property(k, k in chans)
        mel.connect_material_expressions(src, "", n, "")
        return n

    def channel(src, c):
        return mask(src, c)

    # World XY in metres, and world Z in cm.
    wp = node(unreal.MaterialExpressionWorldPosition, -3000)
    xy = mask(wp, "rg", -2800)
    z = mask(wp, "b", -2800)
    xy_m = op(unreal.MaterialExpressionMultiply, xy, const(0.01))

    def plane(a, b):
        return op(unreal.MaterialExpressionMultiply, mask(wp, a + b, -2800), const(0.01))

    # World-aligned UVs in metres: top-down for the ground, and two side projections for cliffs, where a top-down
    # projection stretches the texture into streaks.
    planes = {"xy": xy_m, "xz": plane("r", "b"), "yz": plane("g", "b")}

    def uv(tile_m, proj="xy"):
        return op(unreal.MaterialExpressionMultiply, planes[proj], const(1.0 / tile_m))

    kinds = {
        "albedo": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
        "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
        "orm": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
    }

    def sample(name, kind, coords):
        tex = unreal.load_asset(f"{TEX}/{name}/{kind}")
        if not tex:
            raise RuntimeError(f"missing texture {TEX}/{name}/{kind}")
        n = node(unreal.MaterialExpressionTextureSample, -1300)
        n.set_editor_property("texture", tex)
        n.set_editor_property("sampler_type", kinds[kind])
        # Shared wrap samplers: 4 surfaces x 3 maps x 2 scales is past the 16-sampler limit otherwise.
        n.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        mel.connect_material_expressions(coords, "", n, "UVs")
        return n

    depth = node(unreal.MaterialExpressionPixelDepth, -2800)
    far_fade = saturate(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, depth, const(4000.0)),
                           const(1 / 8000.0)))

    def surface(name, tile_m, proj="xy", far_col=None):
        """Albedo, normal and ORM of one surface, the near tile blended with a 3.7x larger one to break repetition."""
        near, far = uv(tile_m, proj), uv(tile_m * 3.7, proj)
        out = {}
        for kind in kinds:
            a, b = sample(name, kind, near), sample(name, kind, far)
            out[kind] = lerp(a, b, const(0.35 if kind != "normal" else 0.25))
        # Far away the tiles alias into a visible grid: fade the albedo to the texture's own mean colour over 40-120 m.
        mean = node(unreal.MaterialExpressionConstant3Vector, -1500)
        mean.set_editor_property("constant", unreal.LinearColor(*(far_col or MEAN_LINEAR[name]), 1.0))
        out["albedo"] = lerp(out["albedo"], mean, far_fade)
        return out

    grass = surface("ground_grass", 2.0)
    # Distant hillsides read as a dark green canopy (the trees of L_Valley_Hills stand on them), not the bare litter's brown.
    forest = surface("ground_forest", 2.5, far_col=FOREST_FAR)
    mud = surface("ground_mud", 2.0)

    # Rock only shows on slopes, so it's projected from the side: X-facing slopes take the YZ projection, Y-facing the XZ one.
    vn = node(unreal.MaterialExpressionVertexNormalWS, -3000)
    abs_n = node(unreal.MaterialExpressionAbs, -2800)
    mel.connect_material_expressions(vn, "", abs_n, "")
    nx, ny = channel(abs_n, "r"), channel(abs_n, "g")
    # side = saturate((|nx| - |ny|) * 4 + 0.5): 1 on X-facing slopes, a short blend where the two meet.
    side = saturate(op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply,
                    op(unreal.MaterialExpressionSubtract, nx, ny), const(4.0)), const(0.5)))
    ROCK_FAR = tuple(c * 0.55 for c in MEAN_LINEAR["rock_field"])   # distant rock reads dark, not chalky
    rock_xz, rock_yz = surface("rock_field", 1.6, "xz", ROCK_FAR), surface("rock_field", 1.6, "yz", ROCK_FAR)
    rock_xy = surface("rock_field", 1.6, "xy", ROCK_FAR)
    # ...and from the top where the slope is gentler (|nz| > ~0.7), where the side projections stretch instead.
    top = saturate(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, channel(abs_n, "b"),
                      const(0.6)), const(5.0)))
    rock = {kind: lerp(lerp(rock_xz[kind], rock_yz[kind], side), rock_xy[kind], top) for kind in kinds}
    # The source rock is pale (mean 126,122,109) and reads chalky under the sun: darken it a quarter.
    rock["albedo"] = op(unreal.MaterialExpressionMultiply, rock["albedo"], const(0.72))

    # Masks. Slope from the landscape's world normal (1 = flat). Two world-position noises break the masks' contour lines:
    # a ~17 m one for patchiness and a ~140 m one for broad bands of grass vs. woods.
    def noise(scale, levels):
        n = node(unreal.MaterialExpressionNoise, -2600)
        n.set_editor_property("scale", scale)
        n.set_editor_property("levels", levels)
        n.set_editor_property("output_min", -1.0)
        n.set_editor_property("output_max", 1.0)
        mel.connect_material_expressions(wp, "", n, "Position")
        return n

    n_fine, n_broad = noise(0.0006, 3), noise(0.00007, 2)

    def mad(a, k, c):
        return op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, a, const(k)), const(c))

    nz = mask(vn, "b", -2800)
    nzn = op(unreal.MaterialExpressionAdd, nz, op(unreal.MaterialExpressionMultiply, n_fine, const(0.04)))
    # Bare rock only on the genuinely steep faces: rock = saturate((0.72 - nz) * 10): none under ~44 degrees, full past ~52.
    rock_face = saturate(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, const(0.72), nzn), const(10.0)))
    # Scree: patchy rock speckle on the moderately steep ground (~30-44 degrees) below the faces.
    scree = op(unreal.MaterialExpressionMultiply, saturate(op(unreal.MaterialExpressionMultiply,
               op(unreal.MaterialExpressionSubtract, const(0.86), nzn), const(6.0))), saturate(mad(n_fine, 1.6, -0.1)))
    rock_a = saturate(op(unreal.MaterialExpressionAdd, rock_face, op(unreal.MaterialExpressionMultiply, scree, const(0.4))))
    # forest floor = saturate((z + 2800) / 1800 + noise): the wooded hillsides, from the foot of the slope (the plain is at -30 m) upwards.
    forest_a = saturate(op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply,
                      op(unreal.MaterialExpressionAdd, z, const(2800.0)), const(1 / 1800.0)), op(unreal.MaterialExpressionMultiply, n_broad, const(0.3))))
    # mud = saturate((-3300 - z) / 250): the river channel. The valley floor is a plain at about -30 m and the channel
    # cuts down to -37 m, so mud starts 3 m below the plain and is full by -35.5 m.
    mud_a = saturate(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, const(-3300.0), z), const(1 / 250.0)))

    # Grass shifts between lush and dry-straw tints across the meadow; forest floor is darkened and greened.
    straw = node(unreal.MaterialExpressionConstant3Vector, -1500)
    straw.set_editor_property("constant", unreal.LinearColor(1.18, 1.08, 0.78, 1.0))
    grass["albedo"] = lerp(grass["albedo"], op(unreal.MaterialExpressionMultiply, grass["albedo"], straw), saturate(mad(n_broad, 0.9, 0.35)))
    shade = node(unreal.MaterialExpressionConstant3Vector, -1500)
    shade.set_editor_property("constant", unreal.LinearColor(0.58, 0.62, 0.38, 1.0))
    forest["albedo"] = lerp(forest["albedo"], op(unreal.MaterialExpressionMultiply, forest["albedo"], shade), const(1.0))

    out = {}
    for kind in kinds:
        v = lerp(grass[kind], forest[kind], forest_a)
        v = lerp(v, mud[kind], mud_a)
        out[kind] = lerp(v, rock[kind], rock_a)

    # LDS_VALLEY_DEBUG=1 shows the three masks as colour (R rock, G forest, B mud); =2 shows the grass albedo alone;
    # =3 shows rock albedo alone. Shoot it with r.BufferVisualizationTarget BaseColor.
    dbg = os.environ.get("LDS_VALLEY_DEBUG")
    if dbg == "1":
        a = node(unreal.MaterialExpressionAppendVector, -400)
        mel.connect_material_expressions(rock_a, "", a, "A")
        mel.connect_material_expressions(forest_a, "", a, "B")
        b = node(unreal.MaterialExpressionAppendVector, -300)
        mel.connect_material_expressions(a, "", b, "A")
        mel.connect_material_expressions(mud_a, "", b, "B")
        out["albedo"] = b
    elif dbg == "2":
        out["albedo"] = grass["albedo"]
    elif dbg == "3":
        out["albedo"] = rock["albedo"]

    ao, rough = channel(out["orm"], "r"), channel(out["orm"], "g")

    # Rain: the atmosphere director fills MPC_Atmosphere.Wetness (0..1). Wet ground goes darker and glossy, most on up-facing ground.
    coll = unreal.load_asset("/Game/Atmosphere/MPC_Atmosphere")
    if coll:
        wet_p = node(unreal.MaterialExpressionCollectionParameter, -2400)
        wet_p.set_editor_property("collection", coll)
        wet_p.set_editor_property("parameter_name", "Wetness")
        up = saturate(mad(nz, 2.0, -0.6))                      # 0 on cliffs, 1 on near-flat ground
        wet = op(unreal.MaterialExpressionMultiply, wet_p, mad(up, 0.4, 0.6))
        out["albedo"] = lerp(out["albedo"], op(unreal.MaterialExpressionMultiply, out["albedo"], const(0.55)), wet)
        rough = lerp(rough, const(0.25), wet)
    else:
        unreal.log_warning("[valley] MPC_Atmosphere missing: no wetness")

    # Landscape grass (LGT_Meadow, build_grass_types): on open ground only (not rock, forest floor or river mud), in patches, and
    # kept out of the town block and the scanned grove, where it would come up through floors, streets and the scan's own ground.
    lgt = build_grass_types()
    if lgt:
        keep = node(unreal.MaterialExpressionCustom, -2400)
        keep.set_editor_property("code", """
float2 p = WP.xy;
float town = (p.x > 36000 && p.x < 48500 && p.y > -5500 && p.y < 5500) ? 0 : 1;
float scan = (abs(p.x) < 1700 && abs(p.y) < 2700) ? 0 : 1;
return town * scan;
""")
        keep.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", "WP")
        keep.set_editor_property("inputs", [ci])
        mel.connect_material_expressions(wp, "", keep, "WP")
        open_a = op(unreal.MaterialExpressionMultiply,
                    op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, const(1.0), forest_a),
                       op(unreal.MaterialExpressionSubtract, const(1.0), mud_a)),
                    op(unreal.MaterialExpressionSubtract, const(1.0), rock_a))
        patch = saturate(mad(n_fine, 1.3, 0.75))
        g_w = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, open_a, patch), keep)
        go = node(unreal.MaterialExpressionLandscapeGrassOutput, -300)
        gi = unreal.GrassInput()
        gi.set_editor_property("name", "Meadow")
        gi.set_editor_property("grass_type", lgt)
        go.set_editor_property("grass_types", [gi])
        if not mel.connect_material_expressions(g_w, "", go, "Meadow"):
            unreal.log_warning("[valley] could not connect the grass weight")

    P = unreal.MaterialProperty
    for src, prop in ((out["albedo"], P.MP_BASE_COLOR), (out["normal"], P.MP_NORMAL), (rough, P.MP_ROUGHNESS),
                      (ao, P.MP_AMBIENT_OCCLUSION)):
        if not mel.connect_material_property(src, "", prop):
            unreal.log_warning(f"[valley] could not connect {prop}")
    mel.connect_material_property(const(0.0), "", P.MP_METALLIC)

    # Substrate: the front material is what renders. Feed the legacy inputs through a Shading Models node (what the engine's
    # legacy conversion builds) so the graph doesn't depend on a load-time conversion.
    front = getattr(P, "MP_FRONT_MATERIAL", None)
    if front is not None and hasattr(unreal, "MaterialExpressionSubstrateShadingModels"):
        sm = node(unreal.MaterialExpressionSubstrateShadingModels, -300)

        def pin(src, src_pin, names):
            for n in names:
                if mel.connect_material_expressions(src, src_pin, sm, n):
                    return
            unreal.log_warning(f"[valley] no pin {names} on the shading models node")

        pin(out["albedo"], "", ("BaseColor", "Base Color"))
        pin(out["normal"], "", ("Normal",))
        pin(rough, "", ("Roughness",))
        pin(const(0.0), "", ("Metallic",))
        pin(const(0.5), "", ("Specular",))
        if not mel.connect_material_property(sm, "", front):
            unreal.log_warning("[valley] could not connect the front material")

    mat.set_editor_property("used_with_static_lighting", False)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat)
    unreal.log_warning(f"[valley] material {MAT}: {mel.get_num_material_expressions(mat)} nodes")
    return mat


# ---------------------------------------------------------------- map

level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
land = unreal.get_editor_subsystem(unreal.LandscapeEditorSubsystem)


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    # rot is (roll, pitch, yaw), passed by keyword: Rotator's positional order is not (roll, pitch, yaw).
    actor = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if label:
        actor.set_actor_label(label)
    return actor


# Auto exposure may not brighten past EV100 MIN_EV: in the shaded woods it otherwise opened up two stops and blew out the
# sunlit slopes and the gun. The sunlit meadow meters above this, so it is unaffected.
MIN_EV = float(os.environ.get("LDS_VALLEY_MIN_EV", "-0.5"))


def set_exposure(ppv):
    pp = ppv.get_editor_property("settings")
    pp.set_editor_property("override_auto_exposure_min_brightness", True)
    pp.set_editor_property("auto_exposure_min_brightness", MIN_EV)
    ppv.set_editor_property("settings", pp)


def build_map(mat):
    info = json.load(open(os.path.join(TERRAIN, "bentley_valley.json")))
    png = os.path.join(TERRAIN, info["heightmap"])
    size = info["size_px"]
    scale = info["landscape_scale_cm"]
    corner = info["landscape_location_cm"]
    centre = [corner[0] + (size - 1) * scale[0] / 2, corner[1] + (size - 1) * scale[1] / 2, corner[2]]

    # The editor reopens the last map on start, and a loaded map can't be deleted: switch to an untitled one first, then
    # remove the file itself (delete_asset reloads the map it is deleting and then fails its own check).
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    unreal.SystemLibrary.collect_garbage()
    path = os.path.join(ROOT, "Content", "Maps", "L_Valley.umap")
    if os.path.exists(path):
        os.remove(path)
        unreal.AssetRegistryHelpers.get_asset_registry().scan_files_synchronous([path], True)
    if not level_subsystem.new_level(MAP):
        raise RuntimeError(f"could not create {MAP}")

    # 16 components x 2 sections x 63 quads = 2016 quads = 2017 vertices, the heightmap's size.
    ls = land.create_landscape(unreal.Vector(*centre), unreal.Rotator(), unreal.Vector(*scale),
                               unreal.IntPoint(16, 16), 2, 63, mat)
    ls.set_actor_label("Valley")
    res = land.get_landscape_resolution(ls)
    if (res.x, res.y) != (size, size):
        raise RuntimeError(f"landscape resolution {res.x}x{res.y}, heightmap {size}")
    land.import_heightmap_from_file(ls, "Layer", png)
    unreal.log(f"[valley] landscape at {ls.get_actor_location()}, heights from {png}")

    # spawn's rot is (roll, pitch, yaw). Mid-afternoon: high enough that the valley floor isn't all in hill shadow.
    sun = spawn(unreal.DirectionalLight, (0, 0, 30000), (0, -42, -35), "Sun")
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sc.set_editor_property("intensity", 10.0)
    sc.set_editor_property("atmosphere_sun_light", True)
    spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
    spawn(unreal.VolumetricCloud, label="Clouds")
    sky = spawn(unreal.SkyLight, (0, 0, 30000), label="SkyLight")
    kc = sky.get_component_by_class(unreal.SkyLightComponent)
    kc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    kc.set_editor_property("real_time_capture", True)
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, 0), label="HeightFog")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("enable_volumetric_fog", True)
    fc.set_editor_property("fog_density", 0.01)
    ppv = spawn(unreal.PostProcessVolume, label="PostProcess")
    ppv.set_editor_property("unbound", True)
    set_exposure(ppv)
    return ls


# The browser's walk-mode start, walk.pos (2.6, -13.5) m (main.js, const walk): the south edge of the Bentley Branch clearing,
# outside its undergrowth. The player faces the scan centre.
START_XY = (260.0, -1350.0)
START_YAW = math.degrees(math.atan2(-START_XY[1], -START_XY[0]))


def place_start(ls):
    """PlayerStart on the ground at the browser's walk start, facing into the woods."""
    lib = getattr(unreal, "LDSWorldLibrary", None)
    h = None
    if lib:
        r = lib.get_landscape_height(ls, unreal.Vector(START_XY[0], START_XY[1], 0))
        unreal.log(f"[valley] get_landscape_height -> {r}")
        # Python folds the bool return into the out value: a float, or None when Location is off the landscape.
        if isinstance(r, tuple):
            r = r[1] if r[0] else None
        h = r if isinstance(r, float) else None
    if h is None:
        unreal.log_warning("[valley] no landscape height at the start, using 0")
        h = 0.0
    spawn(unreal.PlayerStart, (START_XY[0], START_XY[1], h + 120), (0, 0, START_YAW), "PlayerStart")
    unreal.log(f"[valley] player start at ground height {h:.0f} cm")


# Landscape heights merge over the following frames: wait before reading them and saving.
state = {"frame": 0, "ls": None}


def tick(_dt):
    state["frame"] += 1
    f = state["frame"]
    try:
        if f == 5 and os.environ.get("LDS_VALLEY_MATERIAL_ONLY"):
            build_material()            # the ground material (and its grass types) only; the maps keep their landscapes
            unreal.unregister_slate_post_tick_callback(handle)
            unreal.SystemLibrary.quit_editor()
        elif f == 5:
            state["ls"] = build_map(build_material())
        elif f == 300:
            place_start(state["ls"])
        elif f == 320 and not os.environ.get("LDS_VALLEY_NO_SUBLEVELS"):
            # Stream the woods, town and ground-cover sub-levels back in (rebuilding the map drops them).
            import sys
            sys.path.insert(0, os.path.join(ROOT, "tools", "unreal"))
            import attach_valley_sublevels
            attach_valley_sublevels.attach(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world())
        elif f == 330:
            level_subsystem.save_all_dirty_levels()
            unreal.log(f"[valley] saved {MAP}")
        elif f == 340:
            unreal.unregister_slate_post_tick_callback(handle)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001 - always quit, so a headless run doesn't hang
        unreal.log_error(f"[valley] failed: {e}")
        unreal.unregister_slate_post_tick_callback(handle)
        unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
