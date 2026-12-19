"""PIE on L_Valley: start survival and watch the atmosphere hook follow the wave director (log lines "Hook:" from LogLDSAtmos).
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/pie_atmos_hook.py" -nosplash -unattended -log=AtmosHook.txt
Start -> lull (Golden) -> skip -> wave 1 (RedMist) -> kill until the lull (Afternoon) -> skip -> wave 2 ... Shots atmos_hook_<k>.png."""
import unreal

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
S = {"f": 0, "t": 0, "phase": "load", "h": None, "n": 0}


def tick(_dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            level_editor.editor_request_begin_play()
            S["phase"] = "pie"
        return
    if S["phase"] == "quit":
        S["t"] += 1
        if S["t"] > 60:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0) if world else None
    if pawn is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    S["t"] += 1
    t = S["t"]
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    if t == 300:
        cmd("LDSAtmos auto")
        cmd("LDSWaves start")
    if t == 700:
        cmd("LDSAtmos status")
        cmd("HighResShot 1280x720 filename=atmos_hook_lull0")
    if t == 760:
        cmd("LDSWaves skip")
    if t == 1300:
        cmd("LDSAtmos status")
        cmd("HighResShot 1280x720 filename=atmos_hook_wave1")
    if 1400 <= t < 4200 and t % 90 == 0:
        cmd("LDSWaves kill")
        if t % 270 == 0:
            cmd("LDSAtmos status")
            S["n"] += 1
            if S["n"] % 2 == 0:
                cmd("LDSWaves skip")
    if t == 4300:
        cmd("LDSWaves stop")
    if t == 4800:
        cmd("LDSAtmos status")
        level_editor.editor_request_end_play()
        S["phase"], S["t"] = "quit", 0


S["h"] = unreal.register_slate_post_tick_callback(tick)
