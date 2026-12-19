"""Editor-viewport screenshots of the whole valley: L_Valley with its streamed sub-levels (nothing is saved).

  set LDS_VALLEY_SHOTS=<json list of {"name","loc":[x,y,z],"look":[x,y,z]}>   (optional, Unreal cm; defaults below)
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/shoot_valley.py" -nosplash -unattended
Shots: Saved/Screenshots/WindowsEditor/valley_<name>.png. The scan origin (woods) is (0, 0, -260), the town centre (42000, 0, -3000).
"""
import json
import math
import os

import unreal

DEFAULT = [
    {"name": "woods_spawn", "loc": [-600, -1800, -80], "look": [600, 800, 300]},
    {"name": "woods_above", "loc": [-4500, -5000, 3500], "look": [0, 0, -200]},
    {"name": "meadow_to_town", "loc": [8000, 1500, -300], "look": [42000, 0, -2700]},
    {"name": "town_street", "loc": [37800, 1200, -2830], "look": [42000, 1200, -2700]},
    {"name": "aerial", "loc": [-12000, 26000, 16000], "look": [22000, 0, -2500]},
]
SHOTS = json.loads(os.environ["LDS_VALLEY_SHOTS"]) if "LDS_VALLEY_SHOTS" in os.environ else DEFAULT

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
state = {"f": 0, "i": 0, "next": 0}


def rot(loc, look):
    d = [look[i] - loc[i] for i in range(3)]
    return unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d[2], math.hypot(d[0], d[1]))),
                          yaw=math.degrees(math.atan2(d[1], d[0])))


def tick(_dt):
    state["f"] += 1
    f = state["f"]
    if f >= 300 and f >= state["next"] and state["i"] < len(SHOTS) * 2:   # 300 frames: shaders and streaming settle
        k = state["i"]
        s = SHOTS[k // 2]
        if k % 2 == 0:
            ues.set_level_viewport_camera_info(unreal.Vector(*s["loc"]), rot(s["loc"], s["look"]))
            state["next"] = f + 240
        else:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, "valley_" + s["name"] + ".png")
            state["next"] = f + 120
        state["i"] += 1
    elif state["i"] >= len(SHOTS) * 2 and f >= state["next"]:
        unreal.unregister_slate_post_tick_callback(handle)
        unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
