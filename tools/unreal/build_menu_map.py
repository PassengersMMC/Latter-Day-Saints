"""Build /Game/Maps/L_MainMenu: the title-screen backdrop. Run in the full editor:

    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_menu_map.py" -nosplash -unattended

The persistent level holds only a camera (tagged LDSMenuCamera); the valley itself is streamed in always-loaded: L_Valley (landscape, sun, sky,
fog) and its woods, town, ground-cover and hills sub-levels. The game mode is ALDSMenuGameMode, which lowers the sun to golden hour at start
and drifts the camera. Override the camera with LDS_MENU_CAM="x,y,z,lookx,looky,lookz" (Unreal cm). Safe to re-run: it replaces the map.
"""
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MAP = "/Game/Maps/L_MainMenu"
SUBLEVELS = ["/Game/Maps/L_Valley", "/Game/Maps/Valley/L_Valley_Woods", "/Game/Maps/Valley/L_Valley_Town",
             "/Game/Maps/Valley/L_Valley_Cover", "/Game/Maps/Valley/L_Valley_Hills"]
# Over the valley floor south-east of Chapmanville, looking up the street at golden hour with the town on the right of the frame.
CAM = [33000, 3500, -1500, 42000, -3500, -2300]
if os.environ.get("LDS_MENU_CAM"):
    CAM = [float(v) for v in os.environ["LDS_MENU_CAM"].split(",")]

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
st = {"f": 0}


def build():
    path = os.path.join(ROOT, "Content", "Maps", "L_MainMenu.umap")
    if os.path.exists(path):
        os.remove(path)
        unreal.AssetRegistryHelpers.get_asset_registry().scan_files_synchronous([path], True)
    if not level_editor.new_level(MAP):
        raise RuntimeError("could not create " + MAP)
    world = ues.get_editor_world()
    for p in SUBLEVELS:
        if not unreal.EditorAssetLibrary.does_asset_exist(p):
            unreal.log_warning(f"[menumap] {p} missing")
            continue
        ok = unreal.EditorLevelUtils.add_level_to_world(world, p, unreal.LevelStreamingAlwaysLoaded)
        unreal.log(f"[menumap] sublevel {p}: {bool(ok)}")

    loc = unreal.Vector(*CAM[:3])
    d = [CAM[3 + i] - CAM[i] for i in range(3)]
    rot = unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d[2], math.hypot(d[0], d[1]))), yaw=math.degrees(math.atan2(d[1], d[0])))
    cam = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.CameraActor, loc, rot)
    cam.set_actor_label("MenuCamera")
    cam.tags = [unreal.Name("LDSMenuCamera")]
    cc = cam.get_component_by_class(unreal.CameraComponent)
    cc.set_editor_property("field_of_view", 72.0)

    cls = unreal.load_class(None, "/Script/LatterDaySaints.LDSMenuGameMode")
    world.get_world_settings().set_editor_property("default_game_mode", cls)
    unreal.log(f"[menumap] game mode {cls.get_name() if cls else None}")


def tick(_dt):
    st["f"] += 1
    if st["f"] == 5:
        build()
    elif st["f"] == 120:
        level_editor.save_all_dirty_levels()
        unreal.log("[menumap] saved " + MAP)
    elif st["f"] == 180:
        unreal.unregister_slate_post_tick_callback(h)
        unreal.SystemLibrary.quit_editor()


h = unreal.register_slate_post_tick_callback(tick)
