"""Walk the player's own capsule across a map in PIE and log what stops it (invisible walls, stray collision). Full editor, frame-driven.

  set LDS_PIE_MAP=L_Woods | L_Town
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/pie_sweep.py" -nosplash -unattended -log=Sweep.txt

The pawn is stood 45 cm above the ground at each lane's start and moved along it in 80 cm steps with a swept move (what walking does);
on a block the hit is logged and the pawn hops past it. Lines are "[sweep] ..." (one per blocking component, with counts and where);
then shots of the town doors from 3 m ("door_<n>.png", Saved/Screenshots/WindowsEditor) for the flicker check.
"""
import math
import os

import unreal

MAP = os.environ.get("LDS_PIE_MAP", "L_Town")
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level(f"/Game/Maps/{MAP}")
st = {"f": 0, "started": False, "h": None, "phase": "wait", "wait": 240, "shots": [], "quit": None}

AREAS = {
    "L_Woods": (-5600, 5600, -6200, 6200, 400),
    "L_Town": (37000, 47500, -4500, 4500, 400),
}


def say(msg):
    unreal.log_warning(f"[sweep] {msg}")


def ground(world, x, y, ignore):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore, unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None
    t = hit.to_tuple()
    return t[5].z   # impact point


def sweep(world, pawn):
    x0, x1, y0, y1, step = AREAS.get(MAP, AREAS["L_Town"])
    found = {}
    lanes = 0
    for axis in (0, 1):
        a0, a1, b0, b1 = (x0, x1, y0, y1) if axis == 0 else (y0, y1, x0, x1)
        b = b0
        while b <= b1:
            lanes += 1
            a = a0
            cur = None
            while a < a1:
                x, y = (a, b) if axis == 0 else (b, a)
                if cur is None:
                    gz = ground(world, x, y, [pawn])
                    if gz is None:
                        a += 200
                        continue
                    pawn.set_actor_location(unreal.Vector(x, y, gz + 135), False, True)
                    cur = a
                    a += 80
                    continue
                gz = ground(world, x, y, [pawn])
                if gz is None:
                    cur = None
                    a += 200
                    continue
                target = unreal.Vector(x, y, max(gz + 135, pawn.get_actor_location().z - 60))
                r = pawn.set_actor_location(target, True, False)
                hit = r[1] if isinstance(r, tuple) else r
                if hit is None:
                    a += 80
                    continue
                t = hit.to_tuple()
                if t[0]:   # blocking hit
                    actor = t[9] if len(t) > 9 else None
                    comp = t[10] if len(t) > 10 else None
                    try:
                        aname = actor.get_actor_label() if actor else "None"
                    except Exception:
                        aname = str(actor)
                    cname = comp.get_name() if comp else "None"
                    vis = comp.is_visible() if comp else None
                    hidden = actor.is_hidden_ed() if actor else None
                    p = t[4]
                    key = f"{aname}/{cname}"
                    rec = found.setdefault(key, {"n": 0, "vis": vis, "cls": actor.get_class().get_name() if actor else "?", "at": []})
                    rec["n"] += 1
                    if len(rec["at"]) < 4:
                        rec["at"].append(f"({round(p.x)},{round(p.y)},{round(p.z)})")
                    cur = None
                    a += 160
                    continue
                a += 80
            b += step
    say(f"{MAP}: {lanes} lanes")
    for key, rec in sorted(found.items(), key=lambda kv: -kv[1]["n"]):
        say(f"{MAP} BLOCK {key} cls={rec['cls']} visible={rec['vis']} hits={rec['n']} at {' '.join(rec['at'])}")


def tick(_dt):
    st["f"] += 1
    if not st["started"]:
        if st["f"] > 60:
            level_editor.editor_request_begin_play()
            st["started"] = True
        return
    world = editor.get_game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pc is None or pawn is None:
        return
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    if st["phase"] == "wait":
        st["wait"] -= 1
        if st["wait"] <= 0:
            cmd("LDSAtmos Afternoon")
            try:
                sweep(world, pawn)
            except Exception as e:
                say(f"sweep failed: {e}")
            doors = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_class().get_name() == "LDSDoor"]
            st["shots"] = doors[:8]
            st["phase"] = "doors"
            st["wait"] = 30
            st["i"] = 0
        return
    if st["phase"] == "doors":
        st["wait"] -= 1
        if st["wait"] > 0:
            return
        if st["i"] >= len(st["shots"]) * 2:
            st["phase"] = "quit"
            st["wait"] = 90
            return
        d = st["shots"][st["i"] // 2]
        side = 1 if st["i"] % 2 == 0 else -1
        loc = d.get_actor_location()
        fwd = d.get_actor_forward_vector()
        eye = loc + fwd * (300 * side) + unreal.Vector(0, 0, 160)
        pawn.set_actor_location(eye - unreal.Vector(0, 0, 70), False, True)
        tgt = loc + unreal.Vector(0, 0, 120)
        dd = tgt - eye
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(dd.z, math.hypot(dd.x, dd.y))), yaw=math.degrees(math.atan2(dd.y, dd.x))))
        if st.get("pending"):
            cmd(f"HighResShot 1600x900 filename={st['pending']}")
            st["pending"] = None
            st["i"] += 1
            st["wait"] = 40
        else:
            st["pending"] = f"door_{MAP}_{st['i'] // 2}_{'out' if side > 0 else 'in'}"
            st["wait"] = 20
        return
    if st["phase"] == "quit":
        st["wait"] -= 1
        if st["wait"] <= 0:
            say("done")
            unreal.unregister_slate_post_tick_callback(st["h"])
            unreal.SystemLibrary.quit_editor()


st["h"] = unreal.register_slate_post_tick_callback(tick)
