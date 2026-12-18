"""Play in editor and screenshot the first-person view model through its states (idle, ADS, fire, reload, knife).

Run with the full editor:
  UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs>/tools/unreal/pie_viewmodel_check.py"
Shots land in Saved/Screenshots/WindowsEditor/LDS_vm_*.png; the editor quits when done.
The weapon is driven with the character's LDSWeapon console command (not in shipping builds).
"""
import unreal

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_Sandbox")

# (frames to wait before this step, console command or None, screenshot name or None)
STEPS = [
    (360, None, "LDS_vm_idle"),
    (5, "LDSWeapon aim", None),
    (50, None, "LDS_vm_ads"),
    (5, "LDSWeapon unaim", None),
    (40, "LDSWeapon fire", None),
    (3, None, "LDS_vm_fire"),
    (40, "LDSWeapon reload", None),
    (35, None, "LDS_vm_reload"),
    (120, "LDSWeapon slot 3", None),
    (60, None, "LDS_vm_knife"),
    (5, "LDSWeapon fire", None),
    (6, None, "LDS_vm_knife_slash"),
    (60, None, None),
]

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
        unreal.log(f"[vmcheck] {command}")
    if shot:
        unreal.SystemLibrary.execute_console_command(world, f"HighResShot 1600x900 filename={shot}", pc)
        unreal.log(f"[vmcheck] shot {shot}")

    state["step"] += 1
    if state["step"] >= len(STEPS):
        level_editor.editor_request_end_play()
        unreal.log("[vmcheck] done")
        state["quit_at"] = state["frame"] + 60
    else:
        state["wait"] = STEPS[state["step"]][0]


state["handle"] = unreal.register_slate_post_tick_callback(tick)
