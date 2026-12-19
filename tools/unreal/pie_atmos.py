"""PIE on L_Valley: every atmosphere preset at the woods spawn, the meadow and the town street; HighResShot + GPU CSV sample for each.

  set LDS_ATMOS_PRESETS=Afternoon,Golden,...   (default all)     set LDS_ATMOS_VIEWS=spawn,meadow,town    set LDS_ATMOS_CSV=0 (skip GPU samples)
  set LDS_ATMOS_MAP=L_Valley
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/pie_atmos.py" -nosplash -unattended -log=Atmos.txt
Shots: Saved/Screenshots/WindowsEditor/atmos_<view>_<preset>.png. Log lines "[perf] sample <view>|<preset> slate avg=" pair with tools/unreal/perf_summary.py.
"""
import math
import os

import unreal

# Variants: LDS_ATMOS_SPEC=<json file>: [{"name": "golden_b", "preset": "Golden", "cmds": ["LDSAtmosSet Golden ExposureMinEV -3"]}, ...]; else the presets as they are.
if os.environ.get("LDS_ATMOS_SPEC"):
    import json
    try:
        SPEC = json.load(open(os.environ["LDS_ATMOS_SPEC"], encoding="utf-8"))
    except Exception as e:  # noqa: BLE001
        unreal.log_error(f"[atmos] cannot read spec: {e}")   # fail fast: an idle editor holds the editor lock
        unreal.SystemLibrary.quit_editor()
        raise
else:
    SPEC = [{"name": p, "preset": p} for p in os.environ.get("LDS_ATMOS_PRESETS", "Afternoon,Golden,Dawn,Dusk,Night,Storm,RedMist,RedMistNight").split(",") if p]
PRESETS = [v["name"] for v in SPEC]
ALL_VIEWS = [("spawn", (260, -1350, 3000), None), ("meadow", (8000, 1500, 3000), 0.0), ("town", (37800, 1200, -2830), 0.0)]
VIEWS = [v for v in ALL_VIEWS if v[0] in os.environ.get("LDS_ATMOS_VIEWS", "spawn,meadow,town").split(",")]
CSV = os.environ.get("LDS_ATMOS_CSV", "1") == "1"
PRE = [c for c in os.environ.get("LDS_ATMOS_PRE", "").split(";") if c]
SETTLE_VIEW, SETTLE, SAMPLE = 500, int(os.environ.get("LDS_ATMOS_SETTLE", "240")), 120

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/" + os.environ.get("LDS_ATMOS_MAP", "L_Valley"))
S = {"f": 0, "phase": "load", "t": 0, "vi": 0, "pi": 0, "h": None, "dts": [], "shot": 0}


def cmd(world, pc, c):
    unreal.SystemLibrary.execute_console_command(world, c, pc)


def go(pc, pawn, loc):
    name, (x, y, z), yaw = loc
    pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
    if yaw is None:
        yaw = math.degrees(math.atan2(-y, -x))
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    unreal.log(f"[atmos] teleport {name}")


def tick(dt):
    try:
        tick2(dt)
    except Exception as e:  # noqa: BLE001
        import traceback
        unreal.log_error(f"[atmos] failed: {e}\n{traceback.format_exc()}")
        unreal.unregister_slate_post_tick_callback(S["h"])
        unreal.SystemLibrary.quit_editor()


def tick2(dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            level_editor.editor_request_begin_play()
            S["phase"], S["t"] = "pie", 0
        return
    if S["phase"] == "quit":
        S["t"] += 1
        if S["t"] > 60:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pawn is None:
        return
    S["t"] += 1
    t = S["t"]
    view = VIEWS[S["vi"]]
    if S["phase"] == "pie":
        if t == 1:
            for c in PRE:
                cmd(world, pc, c)
            cmd(world, pc, "LDSAtmos Afternoon 0")
            cmd(world, pc, "LDSAtmos status")
        if t == 450:   # let the sub-levels stream in first, or the pawn falls through the woods
            go(pc, pawn, view)
            S["phase"], S["t"] = "arrive", 0
        return
    if S["phase"] == "arrive":
        if t == 1 and S["vi"] > 0:
            pass
        if t == SETTLE_VIEW:
            S["phase"], S["t"] = "preset", 0
        return
    if S["phase"] == "preset":
        p = PRESETS[S["pi"]]
        if t == 1:
            for c in SPEC[S["pi"]].get("cmds", []):
                cmd(world, pc, c)
            cmd(world, pc, f"LDSAtmos {SPEC[S['pi']]['preset']} 0")
        if t == SETTLE:
            cmd(world, pc, f"HighResShot 1280x720 filename=atmos_{view[0]}_{p}")
            unreal.log(f"[atmos] shot {view[0]} {p}")
            cmd(world, pc, "LDSAtmos status")
        if t == SETTLE + 30:
            if CSV:
                cmd(world, pc, "csvprofile start")
                S["phase"], S["t"], S["dts"] = "sample", 0, []
            else:
                S["phase"], S["t"] = "next", 0
        return
    if S["phase"] == "sample":
        S["dts"].append(dt)
        if t == SAMPLE:
            cmd(world, pc, "csvprofile stop")
            ms = sorted(d * 1000 for d in S["dts"])
            unreal.log(f"[perf] sample {view[0]}|{PRESETS[S['pi']]} slate avg={sum(ms)/len(ms):.2f} p95={ms[int(len(ms)*.95)]:.2f}")
            S["phase"], S["t"] = "gap", 0
        return
    if S["phase"] in ("gap", "next"):
        if t >= (40 if S["phase"] == "gap" else 1):
            S["pi"] += 1
            S["phase"], S["t"] = "preset", 0
            if S["pi"] >= len(PRESETS):
                S["pi"] = 0
                S["vi"] += 1
                if S["vi"] >= len(VIEWS):
                    level_editor.editor_request_end_play()
                    S["phase"], S["t"] = "quit", 0
                    unreal.log("[atmos] done")
                    return
                cmd(world, pc, "LDSAtmos Afternoon 0")
                go(pc, pawn, VIEWS[S["vi"]])
                S["phase"], S["t"] = "arrive", 0


S["h"] = unreal.register_slate_post_tick_callback(tick)
