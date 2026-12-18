"""Play in editor and screenshot every weapon's view model, idle and aimed, to review the arm poses.

  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/pie_arms_survey.py"
Shots: Saved/Screenshots/WindowsEditor/LDS_arms_<weapon>_{idle,ads}.png; the editor quits when done.
Optional: set the environment variable LDS_SURVEY to a comma-separated list of weapon keys to shoot only those.
"""
import csv
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
with open(os.path.join(ROOT, "Data", "weapons.csv"), newline="", encoding="utf-8") as f:
    ROWS = [r for r in csv.DictReader(f)]
only = [k for k in os.environ.get("LDS_SURVEY", "").split(",") if k]
ROWS = [r for r in ROWS if not only or r["Name"] in only]

STEPS = [(360, None, None)]
for r in ROWS:
    key, melee = r["Name"], r["Kind"] == "melee"
    STEPS += [(5, f"LDSWeapon give {key}", None), (100, None, f"LDS_arms_{key}_idle")]
    if not melee:
        STEPS += [(5, "LDSWeapon aim", None), (50, None, f"LDS_arms_{key}_ads"), (5, "LDSWeapon unaim", None)]
STEPS.append((60, None, None))

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Sandbox")
state = {"started": False, "frame": 0, "step": 0, "wait": STEPS[0][0], "handle": None, "quit_at": None}
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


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
    _, command, shot = STEPS[state["step"]]
    if command:
        unreal.SystemLibrary.execute_console_command(world, command, pc)
    if shot:
        unreal.SystemLibrary.execute_console_command(world, f"HighResShot 960x540 filename={shot}", pc)
        unreal.log(f"[survey] {shot}")
    state["step"] += 1
    if state["step"] >= len(STEPS):
        level_editor.editor_request_end_play()
        unreal.log("[survey] done")
        state["quit_at"] = state["frame"] + 60
    else:
        state["wait"] = STEPS[state["step"]][0]


state["handle"] = unreal.register_slate_post_tick_callback(tick)
