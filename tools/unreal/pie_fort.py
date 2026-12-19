"""PIE test of the fort on L_Valley (full editor, frame-driven, quits when done):

  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/pie_fort.py" -nosplash -unattended -log=FortPie.txt

Logs "[fortpie] ..." lines: the player's start, the breach list, tearing and boarding planks (API and the LDSBreach console command),
walking into the woods portals (0 -> town 4, 2 -> 3) and the teleport, the points paid for planks, and screenshots
(Saved/Screenshots/WindowsEditor/fortpie_*.png).
"""
import math

import unreal

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
st = {"f": 0, "started": False, "t0": None, "quit": None, "h": None, "ctx": {}}
Breach = unreal.LDSBreach
Portal = unreal.LDSPortal


def say(msg):
    unreal.log(f"[fortpie] {msg}")


def aim(pc, frm, to):
    d = to - frm
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), yaw=math.degrees(math.atan2(d.y, d.x))))


def tick(_dt):
    st["f"] += 1
    f = st["f"]
    if not st["started"]:
        if f == 30:
            level_editor.editor_request_begin_play()
            st["started"] = True
        return
    if st["quit"] is not None:
        if f >= st["quit"]:
            unreal.unregister_slate_post_tick_callback(st["h"])
            unreal.SystemLibrary.quit_editor()
        return
    world = editor.get_game_world()
    if world is None:
        return
    if st["t0"] is None:
        st["t0"] = f
    k = f - st["t0"]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    breaches = sorted(unreal.GameplayStatics.get_all_actors_of_class(world, Breach), key=lambda b: b.get_editor_property("breach_index"))
    portals = {p.get_actor_label(): p for p in unreal.GameplayStatics.get_all_actors_of_class(world, Portal)}
    wp = lambda i: next(p for n, p in portals.items() if n.endswith(f"_{i}"))
    ctx = st["ctx"]

    if k == 240 and pawn:   # the start: standing at (260, -1350) with nothing in the way
        p = pawn.get_actor_location()
        say(f"start at ({p.x:.0f}, {p.y:.0f}, {p.z:.0f}); breaches {len(breaches)}, portals {len(portals)}")
        ctx["start"] = p
        cmd("LDSBreach list")
    if k == 300 and pawn:
        p = pawn.get_actor_location()
        say(f"still at ({p.x:.0f}, {p.y:.0f}, {p.z:.0f}) after settling; moved {(p - ctx['start']).length():.1f} cm")
        # planks: API
        b = breaches[1]
        say(f"breach 1 planks={b.num_planks()} open={b.is_open()}")
        torn = [b.tear_plank() for _ in range(5)]
        say(f"tore 5: {torn} planks={b.num_planks()} open={b.is_open()}")
        say(f"tear on an open breach -> {b.tear_plank()}")
        ps = pc.player_state
        pts0 = ps.get_points()
        say(f"board 1 -> {b.board_plank(pawn)} planks={b.num_planks()} points {pts0} -> {ps.get_points()}")
        say(f"board again at once (rate limit) -> {b.board_plank(pawn)} planks={b.num_planks()}")
        ctx["b"], ctx["pts0"] = b, pts0
    if k in (330, 360, 390, 420) and ctx.get("b"):
        b = ctx["b"]
        ok = b.board_plank(pawn)
        say(f"board -> {ok} planks={b.num_planks()} points={pc.player_state.get_points()}")
    if k == 450:   # the console command
        cmd("LDSBreach goto 1")
    if k == 470:
        cmd("LDSBreach tear 1")
        cmd("LDSBreach tear 1")
        cmd("LDSBreach tear 1")
        nb = Breach.find_nearest_breach(world, pawn.get_actor_location(), False)
        say(f"nearest breach to the player: #{nb.get_editor_property('breach_index')} planks={nb.num_planks()}")
    if k == 500:
        p = breaches[1].get_actor_location()
        aim(pc, pawn.get_actor_location() + unreal.Vector(0, 0, 70), p + unreal.Vector(0, 0, 120))
        cmd("HighResShot 1280x720 filename=fortpie_breach_torn")
    if k == 540:
        cmd("LDSBreach reset all")
    if k == 560:
        aim(pc, pawn.get_actor_location() + unreal.Vector(0, 0, 70), breaches[1].get_actor_location() + unreal.Vector(0, 0, 120))
        cmd("HighResShot 1280x720 filename=fortpie_breach_boarded")
    # a pawn-only blocker: walk at a boarded breach from inside, then check we didn't pass
    if k == 600:
        b = breaches[1]
        out = b.get_actor_forward_vector()
        inside = b.get_actor_location() - out * 300 + unreal.Vector(0, 0, 100)
        pawn.set_actor_location(inside, False, True)
        ctx["walk"] = (inside, out)
    if 620 <= k < 760 and "walk" in ctx:
        pawn.add_movement_input(ctx["walk"][1], 1.0, False)
    if k == 760:
        inside, out = ctx["walk"]
        p = pawn.get_actor_location()
        along = (p - inside).dot(out)
        say(f"walked 140 frames at a boarded breach: advanced {along:.0f} cm toward the opening (blocked if < 330)")
    # portals: woods 2 -> 3
    if k == 800:
        a = wp(2)
        fwd = a.get_actor_forward_vector()
        pawn.set_actor_location(a.get_actor_location() + fwd * 350 + unreal.Vector(0, 0, 100), False, True)
        ctx["pa"] = a
        say(f"portal 2 at {a.get_actor_location()} open={a.is_portal_open()} partner={a.get_editor_property('partner').get_actor_label()}")
        aim(pc, pawn.get_actor_location() + unreal.Vector(0, 0, 70), a.get_actor_location() + unreal.Vector(0, 0, 120))
        cmd("HighResShot 1280x720 filename=fortpie_portal_front")
    if 840 <= k < 1000 and "pa" in ctx and "teleported" not in ctx:
        a = ctx["pa"]
        d = a.get_actor_location() - pawn.get_actor_location()
        d.z = 0
        pawn.add_movement_input(d.normal(), 1.0, False)
        aim(pc, pawn.get_actor_location(), pawn.get_actor_location() + d)
        pp = a.get_editor_property("partner")
        if (pawn.get_actor_location() - pp.get_actor_location()).length() < 400:
            ctx["teleported"] = k
            q = pawn.get_actor_location()
            yaw = pc.get_control_rotation().yaw
            say(f"TELEPORTED at k={k}: now ({q.x:.0f}, {q.y:.0f}, {q.z:.0f}), partner at {pp.get_actor_location()}, view yaw {yaw:.1f} (partner yaw {pp.get_actor_rotation().yaw:.1f})")
    if k == 1010 and "teleported" not in ctx:
        say("FAILED: never reached the partner portal")
    if k == 1060:
        cmd("HighResShot 1280x720 filename=fortpie_portal_arrived")
    # woods 0 -> the town
    if k == 1100:
        a = wp(0)
        fwd = a.get_actor_forward_vector()
        pawn.set_actor_location(a.get_actor_location() + fwd * 350 + unreal.Vector(0, 0, 100), False, True)
        ctx["pa"] = a
        ctx.pop("teleported", None)
    if 1130 <= k < 1300 and "pa" in ctx and "teleported" not in ctx and k > 1100:
        a = ctx["pa"]
        d = a.get_actor_location() - pawn.get_actor_location()
        d.z = 0
        pawn.add_movement_input(d.normal(), 1.0, False)
        aim(pc, pawn.get_actor_location(), pawn.get_actor_location() + d)
        pp = a.get_editor_property("partner")
        if (pawn.get_actor_location() - pp.get_actor_location()).length() < 400:
            ctx["teleported"] = k
            q = pawn.get_actor_location()
            say(f"TELEPORTED to the town at k={k}: now ({q.x:.0f}, {q.y:.0f}, {q.z:.0f})")
    if k == 1360:
        cmd("HighResShot 1280x720 filename=fortpie_town_portal")
        q = pawn.get_actor_location()
        say(f"town arrival z={q.z:.0f}")
    # shut while a wave is under way
    if k == 1380:
        cmd("LDSWaves start")
    if k == 1400:
        a = wp(4)
        say(f"town portal 4 open during the lull={a.is_portal_open()}")
    if k == 1420:
        cmd("LDSWaves skip")
    if k == 1520:
        say(f"town portal 4 open during a wave={wp(4).is_portal_open()}")
        cmd("LDSWaves stop")
    if k == 1540:   # an obelisk, from the field side
        ob = next(a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.StaticMeshActor) if a.get_actor_label() == "Fort_Obelisk_0")
        o = ob.get_actor_location()
        c = unreal.Vector(0, 0, o.z)
        d = (c - o)
        d.z = 0
        d = d.normal()
        pawn.set_actor_location(o + d * 650 + unreal.Vector(0, 0, 150), False, True)
        ctx["look"] = o + unreal.Vector(0, 0, 220)
    if k == 1600 and "look" in ctx:
        aim(pc, pawn.get_actor_location() + unreal.Vector(0, 0, 70), ctx["look"])
    if k == 1620:
        cmd("HighResShot 1280x720 filename=fortpie_obelisk")
    if k == 1660:   # graves and wire, from outside breach 1 looking out
        b = breaches[1]
        out = b.get_actor_forward_vector()
        pawn.set_actor_location(b.get_actor_location() + out * 500 + unreal.Vector(0, 0, 150), False, True)
        ctx["look"] = b.get_actor_location() + out * 1500 + unreal.Vector(0, 0, 60)
    if k == 1720:
        aim(pc, pawn.get_actor_location() + unreal.Vector(0, 0, 70), ctx["look"])
    if k == 1740:
        cmd("HighResShot 1280x720 filename=fortpie_graves")
    if k == 1780:   # the wire from the inside, along the south side
        b = breaches[0]
        out = b.get_actor_forward_vector()
        pawn.set_actor_location(b.get_actor_location() - out * 400 + unreal.Vector(0, 0, 150), False, True)
        ctx["look"] = b.get_actor_location() + unreal.Vector(0, 1500, 60) if False else b.get_actor_location() + out * 60 + b.get_actor_right_vector() * 1500 + unreal.Vector(0, 0, 60)
    if k == 1840:
        aim(pc, pawn.get_actor_location() + unreal.Vector(0, 0, 70), ctx["look"])
    if k == 1860:
        cmd("HighResShot 1280x720 filename=fortpie_wire")
    if k == 1900:
        st["quit"] = f + 40
        level_editor.editor_request_end_play()


st["h"] = unreal.register_slate_post_tick_callback(tick)
