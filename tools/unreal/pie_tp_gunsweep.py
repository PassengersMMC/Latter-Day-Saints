"""Sweeps the held gun's rotation on the hand grip (lds.body.GunRot) in third person and shoots each. Shots LDS_gs_<pitch>_<yaw>_<roll>.
Env LDS_GS_WEAPON (default carbine), LDS_GS_POS (default "0 0 0"). Run like pie_thirdperson.py."""
import os
import unreal

WS = os.environ.get("LDS_GS_WEAPON", "carbine").split(",")
POS = os.environ.get("LDS_GS_POS", "0 0 0")
ROTS = [(0, y, r) for y in (0, 90, 180, 270) for r in (0, 90, 180, 270)] + [(p, y, 0) for p in (90, -90) for y in (0, 90, 180, 270)]
if os.environ.get("LDS_GS_ROTS"):
    ROTS = [tuple(int(v) for v in t.split(",")) for t in os.environ["LDS_GS_ROTS"].split(";")]
S = {"f": 0, "step": 0, "wait": 60, "h": None, "quit": None, "started": False}
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
le.load_level("/Game/Maps/L_Valley")
STEPS = [("LDSMode explore", 60), ("tele", None), ("LDSAtmos Afternoon 0", 200), ("LDSThirdPerson on 170", 30), ("lds.body.CamYaw -90", 5), ("lds.body.CamUp 35", 5)]
for W in WS:
    STEPS += [(f"LDSWeapon give {W}", 40), (f"lds.body.GunPos {POS}", 5)]
    for p, y, r in ROTS:
        STEPS += [(f"lds.body.GunRot {p} {y} {r}", 25), (f"HighResShot 960x540 filename=LDS_gs_{W}_{p}_{y}_{r}", 15)]


def tick(_dt):
    S["f"] += 1
    if not S["started"]:
        if S["f"] == 30:
            le.editor_request_begin_play(); S["started"] = True
        return
    if S["quit"] is not None:
        if S["f"] >= S["quit"]:
            unreal.unregister_slate_post_tick_callback(S["h"]); unreal.SystemLibrary.quit_editor()
        return
    w = editor.get_game_world()
    pc = unreal.GameplayStatics.get_player_controller(w, 0) if w else None
    pawn = pc.get_controlled_pawn() if pc else None
    if pawn is None:
        return
    S["wait"] -= 1
    if S["wait"] > 0:
        return
    if S["step"] >= len(STEPS):
        le.editor_request_end_play(); S["quit"] = S["f"] + 60
        return
    c, nxt = STEPS[S["step"]]
    if c == "tele":
        pawn.set_actor_location(unreal.Vector(8000, 1500, 3000), False, True)
        nxt = 300
    else:
        unreal.SystemLibrary.execute_console_command(w, c, pc)
    S["step"] += 1
    S["wait"] = nxt or 5


S["h"] = unreal.register_slate_post_tick_callback(tick)
