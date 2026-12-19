"""Play in editor and screenshot view model variants, for tuning the lds.vm.* framing console variables.

  set LDS_TUNE=<abs path to a JSON list>
  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/pie_vm_tune.py"
Each entry: {"name": "m4_a", "weapon": "carbine", "aim": false, "cvars": {"lds.vm.HipZ": -2}}.
Optional: "pre": ["LDSWeapon fire"] runs extra console commands first, "settle": N frames to wait before the shot
(default 150 on a new weapon, 40 otherwise; a swing wants ~12). Console variables persist from one entry to the next. Shots: Saved/Screenshots/WindowsEditor/LDS_tune_<name>.png.
"""
import json
import os
import unreal

SPEC = json.load(open(os.environ["LDS_TUNE"], encoding="utf-8"))
STEPS = [(360, [], None)]
last_weapon = None
for v in SPEC:
    cmds = [f"{k} {val}" for k, val in v.get("cvars", {}).items()]
    if v["weapon"] != last_weapon:
        cmds.append(f"LDSWeapon give {v['weapon']}")
        last_weapon = v["weapon"]
        settle = 150   # draw clip, shader compiles
    else:
        settle = 40
    cmds.append("LDSWeapon aim" if v.get("aim") else "LDSWeapon unaim")
    cmds.extend(v.get("pre", []))
    settle = v.get("settle", settle)
    STEPS.append((5, cmds, None))
    STEPS.append((settle, [], (f"LDS_tune_{v['name']}", v.get("res", [1280, 720]))))
    STEPS.append((45, [], None))   # let the async screenshot finish before anything changes
STEPS.append((30, [], None))

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/" + os.environ.get("LDS_TUNE_MAP", "L_Sandbox"))
state = {"started": False, "frame": 0, "step": 0, "wait": STEPS[0][0], "handle": None, "quit_at": None}


def tick(_dt):
    state["frame"] += 1
    if not state["started"]:
        if state["frame"] == 30:
            level_editor.editor_request_begin_play()
            state["started"] = True
        return
    if state["quit_at"] is not None:
        if state["frame"] >= state["quit_at"]:
            unreal.unregister_slate_post_tick_callback(state["handle"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    state["wait"] -= 1
    if state["wait"] > 0:
        return
    _, commands, shot = STEPS[state["step"]]
    for c in commands:
        unreal.SystemLibrary.execute_console_command(world, c, pc)
    if shot:
        shot, res = shot
        unreal.SystemLibrary.execute_console_command(world, f"HighResShot {res[0]}x{res[1]} filename={shot}", pc)
        unreal.log(f"[tune] {shot}")
    state["step"] += 1
    if state["step"] >= len(STEPS):
        level_editor.editor_request_end_play()
        unreal.log("[tune] done")
        state["quit_at"] = state["frame"] + 60
    else:
        state["wait"] = STEPS[state["step"]][0]


state["handle"] = unreal.register_slate_post_tick_callback(tick)
