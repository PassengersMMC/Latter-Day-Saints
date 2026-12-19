"""Probe: GPU cost while the atmosphere blends (moving sun) under cvar variants. Run via the editor (-ExecCmds=py ...). Logs [probe] lines."""
import math
import unreal
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
VARIANTS = [("steady", []), ("blend", ["LDSAtmos Dusk 600"]),
            ("mov1", ["r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving 1"]), ("mov2", ["r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving 2"]),
            ("mov3", ["r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving 3"]), ("mov0_last15", ["r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving 0", "r.Shadow.Virtual.Clipmap.LastLevel 15"]),
            ("last13", ["r.Shadow.Virtual.Clipmap.LastLevel 13"]), ("last11", ["r.Shadow.Virtual.Clipmap.LastLevel 11"]),
            ("last18_nanitelod", ["r.Shadow.Virtual.Clipmap.LastLevel 18", "r.Shadow.Virtual.NonNanite.IncludeInCoarsePages 0"]),
            ("cache_off_nanite", ["r.Nanite.Streaming.Async 1"]), ("shadowq1", ["sg.ShadowQuality 1"]), ("shadowq0", ["sg.ShadowQuality 0"])]
S = {"f": 0, "k": 0, "phase": "load", "i": 0, "dts": [], "h": None, "w": 0}
SETTLE, N = 300, 120


def tick(dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            le.editor_request_begin_play(); S["phase"] = "pie"
        return
    w = ed.get_game_world()
    if S["phase"] == "quit":
        S["k"] += 1
        if S["k"] > 60:
            unreal.unregister_slate_post_tick_callback(S["h"]); unreal.SystemLibrary.quit_editor()
        return
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0) if w else None
    if pawn is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(w, c, pc)
    S["k"] += 1
    k = S["k"]
    if k == 100:
        pawn.set_actor_location(unreal.Vector(260, -1350, 3000), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=math.degrees(math.atan2(1350, -260))))
        return
    if k < 400:
        return
    if S["phase"] == "pie":
        name, cmds = VARIANTS[S["i"]]
        for c in cmds:
            cmd(c)
        S["phase"], S["w"], S["dts"] = "settle", 0, []
        return
    if S["phase"] == "settle":
        S["w"] += 1
        if S["w"] > 60:
            S["phase"] = "sample"
        return
    if S["phase"] == "sample":
        S["dts"].append(dt)
        if len(S["dts"]) >= N:
            ms = sorted(d * 1000 for d in S["dts"])
            unreal.log(f"[probe] {VARIANTS[S['i']][0]} avg={sum(ms)/len(ms):.1f} p50={ms[len(ms)//2]:.1f} max={ms[-1]:.1f}")
            S["i"] += 1
            if S["i"] >= len(VARIANTS):
                le.editor_request_end_play(); S["phase"], S["k"] = "quit", 0
            else:
                S["phase"] = "pie"


S["h"] = unreal.register_slate_post_tick_callback(tick)
