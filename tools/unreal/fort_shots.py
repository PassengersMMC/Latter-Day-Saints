"""PIE screenshots of the fort at a few distances (HighResShot). Output: Saved/Screenshots/WindowsEditor/. Logs [fortshot] lines."""
import unreal
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
SHOTS = [("fort_wire_close", (300, -5000, 3000), -90.0, 8), ("fort_breach", (0, -6300, 3000), 90.0, 8),
         ("fort_overview_graves", (0, -7800, 3000), 90.0, 8), ("fort_inside_far", (0, -2500, 3000), -90.0, 8)]
S = {"f": 0, "k": 0, "phase": "load", "i": 0, "w": 0, "h": None}


def tick(dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            le.editor_request_begin_play(); S["phase"] = "pie"
        return
    w = ed.get_game_world()
    if S["phase"] == "quit":
        S["k"] += 1
        if S["k"] > 120:
            unreal.unregister_slate_post_tick_callback(S["h"]); unreal.SystemLibrary.quit_editor()
        return
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0) if w else None
    if pawn is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    S["k"] += 1
    if S["k"] < 150:
        return
    name, (x, y, z), yaw, _ = SHOTS[S["i"]]
    if S["phase"] == "pie":
        pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-3, yaw=yaw))
        S["phase"], S["w"] = "settle", 0
    elif S["phase"] == "settle":
        S["w"] += 1
        if S["w"] == 400:
            unreal.SystemLibrary.execute_console_command(w, f"HighResShot 1280x720 filename={name}", pc)
            unreal.log(f"[fortshot] {name} at {pawn.get_actor_location()}")
        if S["w"] == 460:
            S["i"] += 1
            if S["i"] >= len(SHOTS):
                le.editor_request_end_play(); S["phase"], S["k"] = "quit", 0
            else:
                S["phase"] = "pie"


S["h"] = unreal.register_slate_post_tick_callback(tick)
