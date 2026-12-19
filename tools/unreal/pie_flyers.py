"""PIE flyer check from the player's eye. Env: LDS_TYPE wisp|bee, LDS_COUNT, LDS_DIST (m), LDS_MAP, LDS_TIMES (secs after spawn),
LDS_PITCH, LDS_KILL_AT, LDS_FOV, LDS_END_AT, LDS_ORIGIN "x,y,z", LDS_FIRE_AT (carbine shots at that time), LDS_TAG. Shots: Saved/Screenshots/WindowsEditor/<tag>_<t>.png"""
import os
import unreal

TYPE = os.environ.get("LDS_TYPE", "wisp"); COUNT = os.environ.get("LDS_COUNT", "3"); DIST = os.environ.get("LDS_DIST", "10")
MAP = os.environ.get("LDS_MAP", "/Game/Maps/L_Sandbox"); TAG = os.environ.get("LDS_TAG", "fly_" + TYPE)
TIMES = [float(x) for x in os.environ.get("LDS_TIMES", "2,4,6").split(",")]
PITCH = float(os.environ.get("LDS_PITCH", "8")); KILL_AT = float(os.environ.get("LDS_KILL_AT", "99")); END_AT = float(os.environ.get("LDS_END_AT", "9"))
FOV = os.environ.get("LDS_FOV", "70"); ORIGIN = os.environ.get("LDS_ORIGIN", ""); FIRE_AT = float(os.environ.get("LDS_FIRE_AT", "99"))
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem); ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level(MAP)
st = {"f": 0, "started": False, "f0": None, "quit": None, "h": None, "ts": None, "done": set()}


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
    if st["f0"] is None:
        st["f0"] = f
    k = f - st["f0"]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    pawn = pc.get_controlled_pawn() if pc else None
    now = unreal.GameplayStatics.get_time_seconds(world)
    if k == 20:
        cmd("fov " + FOV)
        if ORIGIN and pawn:
            x, y, z = [float(v) for v in ORIGIN.split(",")]
            pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=PITCH, yaw=0))
    if k == 30:
        cmd(f"LDSFly {TYPE} {COUNT} {DIST}"); st["ts"] = now
        if FIRE_AT < 90:
            cmd("LDSWeapon give carbine")
    if st["ts"] is None:
        return
    t = now - st["ts"]
    if k > 30 and k % 40 == 0:
        es = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy"))
        p = pawn.get_actor_location()
        unreal.log(f"[fly] t={t:.1f} n={len(es)} dists={[round((e.get_actor_location()-p).length()/100,1) for e in es][:6]} z={[round(e.get_actor_location().z) for e in es][:4]}")
    for ts in TIMES:
        if t >= ts and ts not in st["done"]:
            st["done"].add(ts); cmd(f"HighResShot 1280x720 filename={TAG}_{ts:04.1f}s"); unreal.log(f"[fly] shot {ts}")
    if t >= FIRE_AT and t < FIRE_AT + 3 and k % 12 == 0:
        # aim at the nearest flyer and fire
        es = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy"))
        if es:
            p = pawn.get_pawn_view_location() if hasattr(pawn, "get_pawn_view_location") else pawn.get_actor_location()
            e = min(es, key=lambda e: (e.get_actor_location() - p).length()); d = e.get_actor_location() - p
            import math
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), yaw=math.degrees(math.atan2(d.y, d.x))))
        cmd("LDSWeapon fire")
    if t >= KILL_AT and "kill" not in st["done"]:
        st["done"].add("kill"); cmd("LDSSpawn hurt 99999")
    if t >= END_AT:
        le.editor_request_end_play(); st["quit"] = f + 60


st["h"] = unreal.register_slate_post_tick_callback(tick)
