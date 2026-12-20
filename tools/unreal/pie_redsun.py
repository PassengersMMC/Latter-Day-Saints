"""PIE on L_Valley: snap to the RedSun preset with a few shamblers up and shoot toward and away from the sun (redsun_*)."""
import time
import unreal

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
S = {"f": 0, "phase": "load", "t0": None, "done": set()}


def tick(_dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            level_editor.editor_request_begin_play()
            S["phase"] = "pie"
        return
    if S["phase"] == "quit":
        if S["f"] > S["qf"] + 60:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    pc = unreal.GameplayStatics.get_player_controller(world, 0) if world else None
    if pc is None or unreal.GameplayStatics.get_player_pawn(world, 0) is None:
        return
    now = time.time()
    S["t0"] = S["t0"] or now
    el = now - S["t0"]
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    steps = [
        (6, "setup", lambda: [cmd(c) for c in ("god", "LDSAtmos RedSun 0.5", "LDSSpawn shambler 3 12", "LDSSpawn brute 1 16")]),
        (14, "look_sun", lambda: pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=3.0, yaw=200.0))),
        (16, "shot_sun", lambda: cmd("HighResShot 1280x720 filename=redsun_sun")),
        (19, "look_away", lambda: pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=3.0, yaw=20.0))),
        (21, "shot_away", lambda: cmd("HighResShot 1280x720 filename=redsun_away")),
    ]
    for t, name, fn in steps:
        if el > t and name not in S["done"]:
            S["done"].add(name)
            fn()
            unreal.log("[REDSUN] " + name)
    if el > 26:
        level_editor.editor_request_end_play()
        S["phase"], S["qf"] = "quit", S["f"]


S["h"] = unreal.register_slate_post_tick_callback(tick)
