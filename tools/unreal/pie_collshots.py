"""PIE: shots with `show Collision` from given spots (for invisible blockers). LDS_PIE_MAP, LDS_SPOTS="x,y,tx,ty;..." (cm; eye 170 above floor)."""
import math, os
import unreal
MAP = os.environ.get("LDS_PIE_MAP", "L_Woods")
SPOTS = [tuple(float(v) for v in s.split(",")) for s in os.environ.get("LDS_SPOTS", "500,-1800,500,-300").split(";")]
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level(f"/Game/Maps/{MAP}")
st = {"f": 0, "started": False, "i": 0, "w": 200, "pend": None}
def say(m): unreal.log_warning(f"[coll] {m}")
def ground(world, x, y):
    h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[5].z if h else 0
def tick(_):
    st["f"] += 1
    if not st["started"]:
        if st["f"] > 60:
            le.editor_request_begin_play(); st["started"] = True
        return
    world = ed.get_game_world()
    if world is None: return
    pc = unreal.GameplayStatics.get_player_controller(world, 0); pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pc is None or pawn is None: return
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    st["w"] -= 1
    if st["w"] > 0: return
    if st["i"] >= len(SPOTS) * 2:
        say("done"); unreal.unregister_slate_post_tick_callback(st["h"]); unreal.SystemLibrary.quit_editor(); return
    x, y, tx, ty = SPOTS[st["i"] // 2]
    if st["pend"]:
        cmd(f"HighResShot 1600x900 filename={st['pend']}"); st["pend"] = None; st["i"] += 1; st["w"] = 40; return
    cmd("LDSAtmos Afternoon")
    if not st.get("hid"):
        st["hid"] = True
        hide = [h for h in os.environ.get("LDS_HIDE_LABELS", "").split(",") if h]
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
            if any(a.get_actor_label() == h for h in hide):
                a.set_actor_hidden_in_game(True); say(f"hid {a.get_actor_label()}")
    if os.environ.get("LDS_NO_COLL") and st["i"] % 2 == 1:
        st["i"] += 1; return
    coll = st["i"] % 2 == 1
    cmd("show Collision" if coll != st.get("coll", False) else "")
    st["coll"] = coll
    z = ground(world, x, y)
    pawn.set_actor_location(unreal.Vector(x, y, z + 100), False, True)
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-5, yaw=math.degrees(math.atan2(ty - y, tx - x))))
    st["pend"] = f"coll{os.environ.get('LDS_TAG', '')}_{MAP}_{st['i'] // 2}_{'c' if coll else 'n'}"; st["w"] = 30
st["h"] = unreal.register_slate_post_tick_callback(tick)
