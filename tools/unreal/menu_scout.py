"""Scout camera positions for the main-menu backdrop: L_Valley with the sun lowered, editor-viewport screenshots (nothing saved).

  set LDS_MENU_SHOTS=<json list of {"name","loc":[x,y,z],"look":[x,y,z],"sun":[pitch,yaw]}>   (Unreal cm)
Shots: Saved/Screenshots/WindowsEditor/menuscout_<name>.png
"""
import json
import math
import os

import unreal

DEFAULT = [
    {"name": "a", "loc": [30000, -4500, -1200], "look": [42000, 0, -2400], "sun": [-9, 200]},
]
SHOTS = json.loads(os.environ["LDS_MENU_SHOTS"]) if "LDS_MENU_SHOTS" in os.environ else DEFAULT
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
state = {"f": 0, "i": 0, "next": 0}


def rot(loc, look):
    d = [look[i] - loc[i] for i in range(3)]
    return unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d[2], math.hypot(d[0], d[1]))), yaw=math.degrees(math.atan2(d[1], d[0])))


def tick(_dt):
    state["f"] += 1
    f = state["f"]
    if f >= 300 and f >= state["next"] and state["i"] < len(SHOTS) * 2:
        k = state["i"]
        s = SHOTS[k // 2]
        if k % 2 == 0:
            ues.set_level_viewport_camera_info(unreal.Vector(*s["loc"]), rot(s["loc"], s["look"]))
            w = ues.get_editor_world()
            for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.DirectionalLight):
                a.set_actor_rotation(unreal.Rotator(roll=0, pitch=s["sun"][0], yaw=s["sun"][1]), False)
                c = a.get_component_by_class(unreal.DirectionalLightComponent)
                c.set_editor_property("light_color", unreal.Color(r=255, g=170, b=100, a=255))
            state["next"] = f + 300
        else:
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, "menuscout_" + s["name"] + ".png")
            state["next"] = f + 120
        state["i"] += 1
    elif state["i"] >= len(SHOTS) * 2 and f >= state["next"]:
        unreal.unregister_slate_post_tick_callback(handle)
        unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
