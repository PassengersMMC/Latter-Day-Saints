"""PIE on L_Valley: start survival, skip to wave 2+, log the mix, look at the nearest wisp/bee and shoot at it."""
import math
import unreal

le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem); ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
import os
le.load_level(os.environ.get("LDS_MAP", "/Game/Maps/L_Valley"))
st = {"f": 0, "started": False, "t0": None, "quit": None, "h": None, "n": 0}
ENEMY = unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy")


def tick(_dt):
    st["f"] += 1; f = st["f"]
    if not st["started"]:
        if f == 30:
            le.editor_request_begin_play(); st["started"] = True
        return
    if st["quit"] is not None:
        if f >= st["quit"]:
            unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor()
        return
    world = ed.get_game_world()
    if world is None:
        return
    if st["t0"] is None:
        st["t0"] = f
    k = f - st["t0"]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    pawn = pc.get_controlled_pawn() if pc else None
    if k == 200:
        cmd("LDSWeapon give carbine"); cmd("LDSWaves start")
    for kk, c in ((240, "skip"), (360, "kill"), (400, "skip"), (520, "kill"), (560, "skip")):
        if k == kk:
            cmd("LDSWaves " + c)
    es = unreal.GameplayStatics.get_all_actors_of_class(world, ENEMY)
    if k > 240 and k % 120 == 0 and pawn:
        names = {}
        for e in es:
            n = e.get_class().get_name(); names[n] = names.get(n, 0) + 1
        unreal.log(f"[fw] k={k} {names}")
    fl = [e for e in es if e.get_class().get_name() in ("LDSWisp", "LDSBee") and not e.is_dead()] if es else []
    if k > 700 and pawn and fl:
        p = pawn.get_actor_location()
        e = min(fl, key=lambda e: (e.get_actor_location() - p).length())
        d = e.get_actor_location() - (p + unreal.Vector(0, 0, 60))
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), yaw=math.degrees(math.atan2(d.y, d.x))))
        if k % 150 == 0 and st["n"] < 6:
            st["n"] += 1; cmd(f"HighResShot 1280x720 filename=fw_{st['n']}"); unreal.log(f"[fw] shot {st['n']} at {e.get_class().get_name()} {round(d.length()/100,1)}m")
        if k % 15 == 0 and d.length() < 2500:
            cmd("LDSWeapon fire")
    if k == 2400:
        le.editor_request_end_play(); st["quit"] = f + 60


st["h"] = unreal.register_slate_post_tick_callback(tick)
