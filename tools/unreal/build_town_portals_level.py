"""Create /Game/Maps/Town/L_Town_Portals: the town's two pairs of pillars, the way back to the woods, as a sub-level of L_Town.

    UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/build_town_portals_level.py" -nosplash -unattended

Full editor (it traces the floor in the loaded L_Town: the town's own ground mesh and street). Re-runnable. Run
build_standalone_maps.py with LDS_MAP_STEP=attach afterwards.

The browser's town portals (main.js 7071-7079, SourceArt/Town/chapmanville_data.json "portals"): town pair i leads to the woods' pair i. In
L_Valley they are paired in-level (build_fort_level.py); here each is a cross-map ALDSPortal: DestMap L_Woods, DestPortalId i (the woods'
PortalId i, build_fort_level.py with LDS_FORT_TARGET=woods). Walking between the pillars carries the run over (Game/LDSTravel).
"""
import json
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DATA = os.path.join(ROOT, "SourceArt", "Town", "chapmanville_data.json")
CENTRE = (42000.0, 0.0, -3000.0)       # the town's root: bentley_valley.json town_centre_world_cm
LIFT_CM = float(os.environ.get("LDS_TOWN_LIFT_CM", "6"))
MAP_DIR, MAP_NAME = "/Game/Maps/Town", "L_Town_Portals"


def log(msg):
    unreal.log(f"[town-portals] {msg}")


def below(world, x, y, z_expect, up=200.0, down=500.0):
    r = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z_expect + up), unreal.Vector(x, y, z_expect - down),
                                               unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    h = r[-1] if isinstance(r, tuple) else r
    try:
        return h.to_tuple()[5].z
    except Exception:  # noqa: BLE001
        return z_expect


state = {"f": 0, "phase": "start"}


def tick(_dt):
    state["f"] += 1
    f = state["f"]
    try:
        if state["phase"] == "start" and f >= 5:
            unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Town")
            state["phase"], state["at"] = "wait", f + 240
        elif state["phase"] == "wait" and f >= state["at"]:
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            spots = []
            for i, q in enumerate(json.load(open(DATA))["portals"]):
                lx, ly, lz = q["local"]
                x, y, z = CENTRE[0] + lx * 100, CENTRE[1] + lz * 100, CENTRE[2] + LIFT_CM + ly * 100
                spots.append((i, x, y, below(world, x, y, z), 90 - math.degrees(q.get("a", 0))))
                log(f"portal {i}: ({x:.0f}, {y:.0f}) floor {spots[-1][3]:.0f}")
            level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
            unreal.SystemLibrary.collect_garbage()
            file = os.path.join(ROOT, "Content", "Maps", "Town", MAP_NAME + ".umap")
            if os.path.exists(file):
                os.remove(file)
                unreal.AssetRegistryHelpers.get_asset_registry().scan_files_synchronous([file], True)
            if not level_sub.new_level(f"{MAP_DIR}/{MAP_NAME}"):
                raise RuntimeError("could not create the level")
            for i, x, y, z, yaw in spots:
                a = actors.spawn_actor_from_class(unreal.LDSPortal, unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
                a.set_actor_label(f"Town_Portal_{i}")
                a.set_editor_property("portal_id", i)
                a.set_editor_property("dest_map", "L_Woods")
                a.set_editor_property("dest_portal_id", i)
                a.set_editor_property("arrival_title", "Chapmanville")
                a.set_editor_property("arrival_sub", "The town on the Guyandotte, 1863")
            level_sub.save_current_level()
            log(f"saved {MAP_DIR}/{MAP_NAME}: {len(spots)} portals")
            state["phase"] = "done"
        elif state["phase"] == "done":
            unreal.unregister_slate_post_tick_callback(handle)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001 - always quit, so a headless run doesn't hang
        import traceback
        unreal.log_error(f"[town-portals] failed: {e}\n{traceback.format_exc()}")
        unreal.unregister_slate_post_tick_callback(handle)
        unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
