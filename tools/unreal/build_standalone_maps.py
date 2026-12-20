"""Create /Game/Maps/L_Woods and /Game/Maps/L_Town: the browser's two sites as two separate maps (docs/maps.md).

Full editor (landscape edit layers merge on the GPU):

    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_standalone_maps.py" -nosplash -unattended

    LDS_MAP_STEP=ground   (default) create both persistent maps: landscape (heightmaps from tools/terrain/make_map_grounds.py), sun,
                          sky, fog, post process, PlayerStart, NavMeshBoundsVolumes. Drops any sub-levels already attached.
    LDS_MAP_STEP=attach   stream the sub-levels that exist back into both maps (run after their build scripts) and save.
    LDS_MAPS=woods,town   which maps (default both)

  L_Woods  ground = the browser's Bentley Branch grid + the mountain ring (L_Woods_Scan, _Fort, _Hills, _Campaign stream in; Maps/Woods)
  L_Town   ground = the browser's town bench, bank, river bed and hills; Chapmanville stays at X = +42000 so every town-local
           number in the code (wave rise zones, drops, ambience, the data json) keeps working. Streams L_Valley_Town and
           L_Valley_Gameplay (shared with L_Valley), L_Town_Portals and L_Town_Hills.
Both grounds sit at Z = -3000 cm, the level M_ValleyGround's forest/mud masks are written for.
"""
import json
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MAPS_DIR = os.path.join(ROOT, "SourceArt", "Maps")
MAT = "/Game/Materials/Landscape/M_ValleyGround"
STEP = os.environ.get("LDS_MAP_STEP", "ground")
WANT = os.environ.get("LDS_MAPS", "woods,town").split(",")
MIN_EV = float(os.environ.get("LDS_VALLEY_MIN_EV", "-0.5"))
FLOOR = -3000.0

MAPS = {
    "woods": {
        "path": "/Game/Maps/L_Woods", "file": "L_Woods.umap", "centre": (0.0, 0.0),
        # the browser's walk start (2.6, -13.5) m, facing the scan; survival rings (4, 2) +- 9..17 m
        "start": (260.0, -1350.0), "start_yaw": math.degrees(math.atan2(1350.0, -260.0)),
        "nav": {"Nav_Woods": (0.0, 0.0, -2600.0, 6000.0, 6800.0, 1800.0)},
        "subs": ["/Game/Maps/Woods/L_Woods_Scan", "/Game/Maps/Woods/L_Woods_Hills", "/Game/Maps/Woods/L_Woods_Fort",
                 "/Game/Maps/Woods/L_Woods_Campaign"],
    },
    "town": {
        "path": "/Game/Maps/L_Town", "file": "L_Town.umap", "centre": (42000.0, 0.0),
        # survival starts in the town square: townSpot([[-3, 10, 3, 13]]), facing the house (main.js 8878)
        "start": (42000.0, 1150.0), "start_yaw": -90.0,
        "nav": {"Nav_Town": (42000.0, 0.0, -2800.0, 6800.0, 6400.0, 2500.0)},
        "subs": ["/Game/Maps/Valley/L_Valley_Town", "/Game/Maps/Valley/L_Valley_Gameplay", "/Game/Maps/Town/L_Town_Portals",
                 "/Game/Maps/Town/L_Town_Hills"],
    },
}

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
land = unreal.get_editor_subsystem(unreal.LandscapeEditorSubsystem)


def log(msg):
    unreal.log(f"[maps] {msg}")


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    # rot is (roll, pitch, yaw), passed by keyword: Rotator's positional order is not (roll, pitch, yaw).
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if label:
        a.set_actor_label(label)
    return a


def set_exposure(ppv):
    pp = ppv.get_editor_property("settings")
    pp.set_editor_property("override_auto_exposure_min_brightness", True)
    pp.set_editor_property("auto_exposure_min_brightness", MIN_EV)
    ppv.set_editor_property("settings", pp)


def ground_z(ls, x, y):
    r = unreal.LDSWorldLibrary.get_landscape_height(ls, unreal.Vector(x, y, 0))
    if isinstance(r, tuple):
        r = r[1] if r[0] else None
    return r if isinstance(r, float) else None


def new_map(cfg):
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    unreal.SystemLibrary.collect_garbage()
    path = os.path.join(ROOT, "Content", "Maps", cfg["file"])
    if os.path.exists(path):
        os.remove(path)
        unreal.AssetRegistryHelpers.get_asset_registry().scan_files_synchronous([path], True)
    if not level_subsystem.new_level(cfg["path"]):
        raise RuntimeError(f"could not create {cfg['path']}")


def build_ground(name):
    cfg = MAPS[name]
    info = json.load(open(os.path.join(MAPS_DIR, f"{name}_ground.json")))
    png = os.path.join(MAPS_DIR, info["heightmap"])
    size, scale, corner = info["size_px"], info["landscape_scale_cm"], info["landscape_location_cm"]
    centre = [corner[0] + (size - 1) * scale[0] / 2, corner[1] + (size - 1) * scale[1] / 2, corner[2]]
    new_map(cfg)
    mat = unreal.load_asset(MAT)
    if mat is None:
        raise RuntimeError(f"missing {MAT}")
    # 8 x 8 components x 2 x 2 sections x 63 quads = 1008 quads = 1009 vertices, the heightmap's size.
    ls = land.create_landscape(unreal.Vector(*centre), unreal.Rotator(), unreal.Vector(*scale), unreal.IntPoint(8, 8), 2, 63, mat)
    ls.set_actor_label(name.capitalize())
    res = land.get_landscape_resolution(ls)
    if (res.x, res.y) != (size, size):
        raise RuntimeError(f"landscape resolution {res.x}x{res.y}, heightmap {size}")
    land.import_heightmap_from_file(ls, "Layer", png)
    log(f"{name}: landscape at {ls.get_actor_location()}, heights from {png}")

    cx, cy = cfg["centre"]
    # Mid-afternoon sun as the valley; the atmosphere director (ULDSAtmosphereSubsystem) takes over the look in game.
    sun = spawn(unreal.DirectionalLight, (cx, cy, FLOOR + 30000), (0, -42, -35), "Sun")
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sc.set_editor_property("intensity", 10.0)
    sc.set_editor_property("atmosphere_sun_light", True)
    spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
    spawn(unreal.VolumetricCloud, label="Clouds")
    sky = spawn(unreal.SkyLight, (cx, cy, FLOOR + 30000), label="SkyLight")
    kc = sky.get_component_by_class(unreal.SkyLightComponent)
    kc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    kc.set_editor_property("real_time_capture", True)
    # the fog rides at the ground, not at Z = 0 (the valley's plain is also at -30 m, but its fog was tuned from the scan at the origin)
    fog = spawn(unreal.ExponentialHeightFog, (cx, cy, FLOOR + 100), label="HeightFog")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("enable_volumetric_fog", True)
    fc.set_editor_property("fog_density", 0.01)
    ppv = spawn(unreal.PostProcessVolume, label="PostProcess")
    ppv.set_editor_property("unbound", True)
    set_exposure(ppv)

    for label, (x, y, z, hx, hy, hz) in cfg["nav"].items():
        v = spawn(unreal.NavMeshBoundsVolume, (x, y, z), label=label)
        v.set_actor_scale3d(unreal.Vector(hx / 100.0, hy / 100.0, hz / 100.0))   # the default brush is a 200 cm cube
    return ls


def place_start(name, ls):
    cfg = MAPS[name]
    x, y = cfg["start"]
    h = ground_z(ls, x, y)
    if h is None:
        log(f"{name}: no landscape height at the start, using the floor")
        h = FLOOR
    spawn(unreal.PlayerStart, (x, y, h + 120), (0, 0, cfg["start_yaw"]), "PlayerStart")
    log(f"{name}: player start at ground {h:.0f} cm")


def attach(name):
    cfg = MAPS[name]
    level_subsystem.load_level(cfg["path"])
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    have = {lvl.get_outermost().get_name() for lvl in unreal.EditorLevelUtils.get_levels(world)}
    for path in cfg["subs"]:
        if not assets.does_asset_exist(path):
            log(f"{name}: {path} missing, skipped")
            continue
        if path in have:
            continue
        if not unreal.EditorLevelUtils.add_level_to_world(world, path, unreal.LevelStreamingAlwaysLoaded):
            log(f"{name}: could not add {path}")
    level_subsystem.save_all_dirty_levels()
    log(f"{name}: attached, saved {cfg['path']}")


state = {"f": 0, "i": 0, "ls": None, "phase": "build"}
names = [n for n in WANT if n in MAPS]


def tick(_dt):
    state["f"] += 1
    f = state["f"]
    try:
        if f < 5:
            return
        if STEP == "attach":
            if state["i"] < len(names):
                attach(names[state["i"]])
                state["i"] += 1
                state["wait"] = f + 120
                return
            if f > state.get("wait", 0):
                finish()
            return
        # ground: per map, build -> wait 300 frames for the heights to merge -> start + save
        if state["i"] >= len(names):
            finish()
            return
        name = names[state["i"]]
        if state["phase"] == "build":
            state["ls"] = build_ground(name)
            state["phase"], state["at"] = "settle", f + 300
        elif state["phase"] == "settle" and f >= state["at"]:
            place_start(name, state["ls"])
            level_subsystem.save_all_dirty_levels()
            log(f"{name}: saved {MAPS[name]['path']}")
            state["i"] += 1
            state["phase"] = "build"
    except Exception as e:  # noqa: BLE001 - always quit, so a headless run doesn't hang
        import traceback
        unreal.log_error(f"[maps] failed: {e}\n{traceback.format_exc()}")
        finish()


def finish():
    unreal.unregister_slate_post_tick_callback(handle)
    unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
