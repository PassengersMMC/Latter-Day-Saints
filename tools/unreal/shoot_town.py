"""Editor screenshots of L_Valley_Town over the L_Valley landscape (the town level is added IN MEMORY, nothing is saved).

  set LDS_TOWN_SHOTS=<json list of {"name","loc":[x,y,z],"look":[x,y,z]}>   (optional; defaults below, Unreal cm)
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/shoot_town.py" -nosplash -unattended
Shots land in Saved/Screenshots/WindowsEditor/town_<name>.png.
Town centre is (42000, 0, -3000); the browser's street runs along +X at Y = 900..1500 (browser z 9..15).
"""
import json, math, os
import unreal

DEFAULT = [
    {"name": "street_east", "loc": [37800, 1200, -2830], "look": [42000, 1200, -2700]},
    {"name": "street_west", "loc": [46000, 1200, -2830], "look": [41000, 1200, -2700]},
    {"name": "hospital", "loc": [41700, 1500, -2830], "look": [42000, 500, -2650]},
    {"name": "overview", "loc": [42000, 9000, -500], "look": [42000, 300, -2800]},
    {"name": "far", "loc": [42000, 30000, 4000], "look": [42000, 0, -2900]},
]
SHOTS = json.loads(os.environ["LDS_TOWN_SHOTS"]) if "LDS_TOWN_SHOTS" in os.environ else DEFAULT
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
state = {"f": 0, "i": 0, "next": 0}
def rot(loc, look):
    d = [look[i] - loc[i] for i in range(3)]
    yaw = math.degrees(math.atan2(d[1], d[0])); pitch = math.degrees(math.atan2(d[2], math.hypot(d[0], d[1])))
    return unreal.Rotator(roll=0, pitch=pitch, yaw=yaw)
def check_collision():
    """Line traces against the streamed-in town: the ground under the street, and a building wall."""
    w = ues.get_editor_world()
    def trace(name, a, b):
        try:
            hits = unreal.SystemLibrary.line_trace_multi(w, unreal.Vector(*a), unreal.Vector(*b), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
            out = (hits[1] if isinstance(hits, tuple) else hits) or []
            for h in out:
                t = h.to_tuple()
                actor = next((x for x in t if isinstance(x, unreal.Actor)), None)
                unreal.log(f"[shoot] {name}: hit {actor.get_actor_label() if actor else '?'} at {t[4]}")
            if not out:
                unreal.log(f"[shoot] {name}: no hit")
        except Exception as e:  # noqa: BLE001
            unreal.log_warning(f"[shoot] {name}: trace failed: {e}")
    trace("street_down", (42000, 1200, 0), (42000, 1200, -6000))
    trace("grass_down", (44500, 2800, 0), (44500, 2800, -6000))
    trace("grass_down2", (39000, 2800, 0), (39000, 2800, -6000))
    trace("edge_down", (42000, 9500, 0), (42000, 9500, -6000))
    trace("wall_hospital", (42000, 1200, -2700), (42000, -400, -2700))
    trace("cell_floor", (42000, 300, -2400), (42000, 300, -6000))
def tick(dt):
    state["f"] += 1; f = state["f"]
    if f == 20:
        w = ues.get_editor_world()
        unreal.EditorLevelUtils.add_level_to_world(w, "/Game/Maps/Valley/L_Valley_Town", unreal.LevelStreamingAlwaysLoaded)
        unreal.log("[shoot] level added")
    if f == 100:
        check_collision()
    if f >= 120 and f >= state["next"] and state["i"] < len(SHOTS)*2:
        k = state["i"]; s = SHOTS[k // 2]
        if k % 2 == 0:
            ues.set_level_viewport_camera_info(unreal.Vector(*s["loc"]), rot(s["loc"], s["look"]))
            state["next"] = f + 200
        else:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, "town_" + s["name"] + ".png")
            state["next"] = f + 120
        state["i"] += 1
    elif state["i"] >= len(SHOTS)*2 and f >= state["next"]:
        unreal.unregister_slate_post_tick_callback(h); unreal.SystemLibrary.quit_editor()
h = unreal.register_slate_post_tick_callback(tick)
