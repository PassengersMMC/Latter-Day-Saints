"""PIE checks of the two standalone maps (docs/maps.md). Full editor, frame-driven, quits when done.

  set LDS_PIE_MAP=L_Woods | L_Town        the map to open (default L_Town)
  set LDS_PIE_MODE=shots | survival | trip
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/pie_maps.py" -nosplash -unattended -log=MapsPie.txt

  shots     `LDSAtmos Afternoon`, a shot from the player start, a high overview (the debug third-person camera far above), two close views.
  survival  `LDSWaves start` + skip the lull: wave 1 rises; logs the dead's distance to the player every 2 s (they must close in), the points
            and the navmesh state; a shot mid-wave. Runs ~90 s.
  trip      gives points, starts the waves, goes through the pillars (town pair 0 <-> woods pair 0), logs map, wave, points, gun and health
            on each side, and goes back.
Lines are "[mapspie] ..." in the log; screenshots in Saved/Screenshots/WindowsEditor/mapspie_*.png.
"""
import math
import os

import unreal

MAP = os.environ.get("LDS_PIE_MAP", "L_Town")
MODE = os.environ.get("LDS_PIE_MODE", "shots")
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level(f"/Game/Maps/{MAP}")
st = {"f": 0, "started": False, "t0": None, "h": None, "ctx": {}, "world": None, "wk": 0}


def say(msg):
    unreal.log(f"[mapspie] {msg}")


def aim(pc, frm, to):
    d = to - frm
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), yaw=math.degrees(math.atan2(d.y, d.x))))


def shot(cmd, name):
    cmd(f"HighResShot 1600x900 filename=mapspie_{name}")


def finish():
    unreal.unregister_slate_post_tick_callback(st["h"])
    unreal.SystemLibrary.quit_editor()


def status(world, pc, pawn, tag):
    ps = pc.player_state if pc else None
    pts = ps.get_points() if ps else -1
    wave = lull = running = None
    for d in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSWaveDirector):
        wave, lull, running = d.get_wave(), d.is_lull(), d.is_running()
    gun = ""
    hp = ""
    if pawn:
        w = pawn.get_component_by_class(unreal.LDSWeaponComponent)
        if w:
            cur = w.get_current_weapon()
            gun = f"{cur.key}:{cur.ammo}"
        p = pawn.get_actor_location()
        hp = f"({p.x:.0f},{p.y:.0f},{p.z:.0f})"
    say(f"{tag}: map={world.get_name()} wave={wave} lull={lull} running={running} points={pts} gun={gun} at {hp}")


def tick(_dt):
    st["f"] += 1
    f = st["f"]
    if not st["started"]:
        if f == 30:
            level_editor.editor_request_begin_play()
            st["started"] = True
        return
    world = editor.get_game_world()
    if world is None:
        return
    if st["world"] is not world:   # a map change in PIE (the pillars): restart the clock of the phase
        st["world"] = world
        st["wk"] = 0
        say(f"world is now {world.get_name()}")
    st["wk"] += 1
    wk = st["wk"]
    if st["t0"] is None:
        st["t0"] = f
    k = f - st["t0"]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    ctx = st["ctx"]
    if pawn is None:
        return

    if MODE == "shots":
        if wk == 20:
            cmd("LDSAtmos Afternoon 0")
        if wk == 300:
            p = pawn.get_actor_location()
            say(f"start at ({p.x:.0f}, {p.y:.0f}, {p.z:.0f}) yaw {pc.get_control_rotation().yaw:.0f}")
            shot(cmd, f"{MAP}_start")
        if wk == 360:
            ctx["p0"] = pawn.get_actor_location()
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-30, yaw=0 if MAP == "L_Woods" else -90))
            cmd("LDSThirdPerson on 9000")
        if wk == 480:
            shot(cmd, f"{MAP}_overview")
        if wk == 520:
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-12, yaw=90))
            cmd("LDSThirdPerson on 2500")
        if wk == 640:
            shot(cmd, f"{MAP}_mid")
        if wk == 660:
            cmd("LDSThirdPerson off")
            if MAP == "L_Woods":   # at the north breach, looking out at the graves and the mountains beyond the wire
                pawn.set_actor_location(unreal.Vector(0, 4400, 0) + unreal.Vector(0, 0, ctx["p0"].z + 50), False, True)
                pc.set_control_rotation(unreal.Rotator(roll=0, pitch=2, yaw=90))
            else:   # on the street, looking up it at the hills
                pawn.set_actor_location(unreal.Vector(42000, -2500, ctx["p0"].z + 50), False, True)
                pc.set_control_rotation(unreal.Rotator(roll=0, pitch=2, yaw=-90))
        if wk == 780:
            shot(cmd, f"{MAP}_edge")
        if wk == 820:
            finish()

    elif MODE == "walk":
        # the start is usable: the pawn walks 5+ m each way from it; lists the portals so arrivals can be compared with them
        if wk == 60:
            ctx["p0"] = pawn.get_actor_location()
            say(f"start at {ctx['p0'].x:.0f},{ctx['p0'].y:.0f},{ctx['p0'].z:.0f}")
            for p in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSPortal):
                l = p.get_actor_location()
                say(f"portal {p.get_actor_label()} id={p.get_editor_property('portal_id')} dest={p.get_editor_property('dest_map')} at {l.x:.0f},{l.y:.0f},{l.z:.0f}")
            for p in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart):
                l = p.get_actor_location()
                say(f"PlayerStart at {l.x:.0f},{l.y:.0f},{l.z:.0f}")
        dirs = [(1, 0), (-1, 0), (0, 1), (0, -1)]
        if os.environ.get("LDS_WALK_REV"):
            dirs = [(0, -1), (0, 1), (-1, 0), (1, 0)]
        if wk == 70:
            cmd("LDSAtmos Afternoon 0")
        if wk == 80:
            shot(cmd, f"{MAP}_walk_fp")
        if wk == 84:
            cmd("LDSThirdPerson on 500")
        if wk == 94:
            shot(cmd, f"{MAP}_walk_tp")
        if wk == 98:
            cmd("LDSThirdPerson off")
        if 100 <= wk < 100 + 120 * 4:
            i = (wk - 100) // 120
            if (wk - 100) % 120 == 0:
                ctx["pa"] = pawn.get_actor_location()
            pawn.add_movement_input(unreal.Vector(dirs[i][0], dirs[i][1], 0), 1.0, False)
            if (wk - 100) % 120 == 119:
                q = pawn.get_actor_location()
                say(f"walk {dirs[i]}: moved {(q - ctx['pa']).length() / 100.0:.1f} m")
                pawn.set_actor_location(ctx["p0"], False, True)
        if wk == 100 + 120 * 4 + 5:
            finish()
    elif MODE == "scan":
        # looks for a start that is not boxed in: grid of candidates, each tried in four directions for 20 frames
        if "cands" not in ctx:
            cx, cy = (42000, 1150)
            ctx["cands"] = sorted(((x, y) for x in range(40800, 43300, 200) for y in range(0, 2500, 200)), key=lambda c: (c[0] - cx) ** 2 + (c[1] - cy) ** 2)[:80]
            if os.environ.get("LDS_SCAN_CANDS"):
                ctx["cands"] = [tuple(int(v) for v in c.split(",")) for c in os.environ["LDS_SCAN_CANDS"].split(";")]
            ctx["res"] = []
            ctx["z"] = pawn.get_actor_location().z
        if wk >= 60:
            i, t = divmod(wk - 60, 95)
            if i >= len(ctx["cands"]):
                finish()
                return
            x, y = ctx["cands"][i]
            dirs = [(1, 0), (-1, 0), (0, 1), (0, -1)]
            if t == 0:
                pawn.set_actor_location(unreal.Vector(x, y, ctx["z"]), False, True)
                ctx["m"] = []
            if t >= 10:
                d = (t - 10) // 20
                if d < 4:
                    if (t - 10) % 20 == 0:
                        ctx["pa"] = pawn.get_actor_location()
                    pawn.add_movement_input(unreal.Vector(dirs[d][0], dirs[d][1], 0), 1.0, False)
                    if (t - 10) % 20 == 19:
                        ctx["m"].append(round((pawn.get_actor_location() - ctx["pa"]).length() / 100.0, 1))
                        pawn.set_actor_location(unreal.Vector(x, y, ctx["z"]), False, True)
            if t == 94:
                say(f"cand {x},{y}: moves {ctx['m']} z0={ctx['z']:.0f}")
    elif MODE == "survival":
        if wk == 20:
            cmd("LDSAtmos Afternoon 0")
        if wk == 120:
            cmd("LDSWaves start")
        if wk == 160:
            cmd("LDSWaves skip")
        if wk >= 160 and wk % 120 == 0:
            es = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSEnemy)
            pl = pawn.get_actor_location()
            ds = sorted(((e.get_actor_location() - pl).length() / 100.0 for e in es))
            say(f"t={wk}: {len(es)} enemies, nearest {', '.join(f'{d:.0f}m' for d in ds[:5])}; points {pc.player_state.get_points()}")
        if wk == 700:
            shot(cmd, f"{MAP}_survival")
        if wk == 5400:
            finish()

    elif MODE == "trip":
        # points first, so the carry-over is visible; a lull is open for 100 s
        if wk == 20 and "trips" not in ctx and "world_seen" not in ctx:   # the first map only: a second `LDSWaves start` would reset the carried state
            cmd("LDSAtmos Afternoon 0")
            cmd("LDSWaves start")
            cmd("LDSPoints 1234")
            cmd("LDSWeapon give lmg")
        if wk == 120 and "trips" not in ctx:
            ctx["trips"] = 0
            status(world, pc, pawn, "before")
            ps = [p for p in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSPortal) if p.get_editor_property("portal_id") == 0]
            say(f"portals with id 0: {[p.get_actor_label() for p in ps]}")
            if ps:
                a = ps[0]
                ctx["a"] = a
                pawn.set_actor_location(a.get_actor_location() + a.get_actor_forward_vector() * 450 + unreal.Vector(0, 0, 100), False, True)
                shot(cmd, f"trip_{MAP}_front")
        if 150 <= wk < 600 and "a" in ctx and not ctx.get("crossed"):
            a = ctx["a"]
            d = a.get_actor_location() - pawn.get_actor_location()
            d.z = 0
            pawn.add_movement_input(d.normal(), 1.0, False)
            aim(pc, pawn.get_actor_location(), pawn.get_actor_location() + d)
        if wk == 700 and ctx.get("trips", 0) == 0 and "a" in ctx and not ctx.get("crossed"):
            say("FAILED: still in the first map after 700 frames")
        if wk == 90 and ctx.get("trips", 0) >= 1 and not ctx.get("shot2"):
            ctx["shot2"] = True
            status(world, pc, pawn, "after")
            shot(cmd, f"trip_{world.get_name()}_arrived")
        if wk == 150 and ctx.get("shot2") and not ctx.get("back"):
            ctx["back"] = True
            status(world, pc, pawn, "settled")
            ps = [p for p in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSPortal) if p.get_editor_property("portal_id") == 0]
            if ps:
                a = ps[0]
                ctx["a"], ctx["crossed"] = a, False
                pawn.set_actor_location(a.get_actor_location() + a.get_actor_forward_vector() * 450 + unreal.Vector(0, 0, 100), False, True)
        if wk == 1500 and ctx.get("back"):
            status(world, pc, pawn, "end")
            finish()
        # the travel itself runs inside the portal; this script only watches the world change
        if "world_seen" not in ctx:
            ctx["world_seen"] = world.get_name()
        elif ctx["world_seen"] != world.get_name():
            ctx["world_seen"] = world.get_name()
            ctx["trips"] = ctx.get("trips", 0) + 1
            ctx["crossed"] = True
            ctx["shot2"] = False if ctx["trips"] == 1 else ctx.get("shot2")
        if wk > 3000:
            say("FAILED: timeout")
            finish()


st["h"] = unreal.register_slate_post_tick_callback(tick)
