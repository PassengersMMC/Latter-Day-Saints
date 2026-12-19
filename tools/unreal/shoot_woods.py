"""Editor screenshots of L_Valley_Woods over the L_Valley landscape (the woods level is added IN MEMORY, nothing is saved).

  set LDS_WOODS_SHOTS=<json list of {"name","loc":[x,y,z],"look":[x,y,z]}>   (optional; defaults below)
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/shoot_woods.py" -nosplash -unattended
Shots land in Saved/Screenshots/WindowsEditor/woods_<name>.png.
"""
import json, math, os
import unreal

DEFAULT = [
    {"name": "overview", "loc": [2600, -1300, 700], "look": [450, -250, 100]},
    {"name": "trees_close", "loc": [1500, -900, 0], "look": [650, -300, 250]},
    {"name": "ground", "loc": [-900, 60, -120], "look": [500, -250, 250]},
    {"name": "top", "loc": [400, -200, 3500], "look": [400, -200, 0]},
]
SHOTS = json.loads(os.environ["LDS_WOODS_SHOTS"]) if "LDS_WOODS_SHOTS" in os.environ else DEFAULT
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
state = {"f": 0, "i": 0, "next": 0}
def rot(loc, look):
    d = [look[i] - loc[i] for i in range(3)]
    yaw = math.degrees(math.atan2(d[1], d[0])); pitch = math.degrees(math.atan2(d[2], math.hypot(d[0], d[1])))
    return unreal.Rotator(roll=0, pitch=pitch, yaw=yaw)
def tick(dt):
    state["f"] += 1; f = state["f"]
    if f == 20:
        w = ues.get_editor_world()
        unreal.EditorLevelUtils.add_level_to_world(w, "/Game/Maps/Valley/L_Valley_Woods", unreal.LevelStreamingAlwaysLoaded)
        unreal.log("[shoot] level added")
    if f >= 60 and f >= state["next"] and state["i"] < len(SHOTS)*2:
        k = state["i"]; s = SHOTS[k // 2]
        if k % 2 == 0:
            ues.set_level_viewport_camera_info(unreal.Vector(*s["loc"]), rot(s["loc"], s["look"]))
            state["next"] = f + 150
        else:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, "woods_" + s["name"] + ".png")
            state["next"] = f + 90
        state["i"] += 1
    elif state["i"] >= len(SHOTS)*2 and f >= state["next"]:
        unreal.unregister_slate_post_tick_callback(h); unreal.SystemLibrary.quit_editor()
h = unreal.register_slate_post_tick_callback(tick)
