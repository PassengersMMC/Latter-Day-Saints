"""P5c PIE check on L_Valley (full editor):  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/audio/pie_audio_p5c.py" -nosplash -unattended -log=AudioP5c.txt
Look for '[p5c]' lines (and 'LogLDSAudio'). Steps, all listen-free:
  1. ambience actor alive, weather beds present; 'lds.Audio.Verbose 1' logs every play
  2. LDSAtmos Storm -> storm / rain levels rise; LDSAtmos flash 0.1 -> 'play thunder...' within a second
  3. LDSAtmos Night -> night level rises, rain falls to zero
  4. scan the town for a roofed, walled spot, teleport there: 'Interior reverb ON'; teleport to the street: 'Interior reverb OFF'
  5. gunshot / footstep / enemy voice at 30 m and 400 m: culled beyond range, played inside
"""
import math
import unreal

level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
V = unreal.Vector
S = {"f": 0, "phase": "load", "t": 0, "h": None, "cands": [], "scan": [], "found": None}
Q1 = unreal.TraceTypeQuery.TRACE_TYPE_QUERY1


def cmd(world, pc, c):
    unreal.SystemLibrary.execute_console_command(world, c, pc)


def hit(world, a, b, pawn):
    r = unreal.SystemLibrary.line_trace_single(world, a, b, Q1, False, [pawn], unreal.DrawDebugTrace.NONE, True)
    if isinstance(r, tuple):
        ok = r[0] if isinstance(r[0], bool) else True
        h = r[-1]
        return (ok, h)
    return (True, r)


def blocked(world, a, b, pawn):
    ok, h = hit(world, a, b, pawn)
    try:
        return bool(h.blocking_hit)
    except Exception:  # noqa: BLE001
        return bool(ok)


def probe(world, x, y, z, pawn):
    """Same test the game runs (roof within 7 m, walls on >= 5 of 8 sides within 9 m), plus: standing room (floor within 2.5 m, start not inside geometry)."""
    p = V(x, y, z)
    ok, h = hit(world, p, V(x, y, z + 450), pawn)
    if not h.blocking_hit or h.start_penetrating:
        return 0
    if not blocked(world, p, V(x, y, z - 250), pawn):
        return 0
    n = 0
    for i in range(8):
        a = math.radians(i * 45)
        if blocked(world, p, V(x + 900 * math.cos(a), y + 900 * math.sin(a), z), pawn):
            n += 1
    return n


def amb(world):
    a = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LDSAmbienceActor)
    return a[0] if a else None


def levels(world, tag):
    a = amb(world)
    if a:
        unreal.log("[p5c] %s rain=%.2f storm=%.2f night=%.2f interior=%s room=%.0f" % (
            tag, a.get_editor_property("rain_level"), a.get_editor_property("storm_level"), a.get_editor_property("night_level"),
            a.get_editor_property("interior"), a.get_editor_property("room_size")))


def tick(dt):
    try:
        step(dt)
    except Exception as e:  # noqa: BLE001
        import traceback
        unreal.log_error("[p5c] failed: %s\n%s" % (e, traceback.format_exc()))
        unreal.unregister_slate_post_tick_callback(S["h"])
        unreal.SystemLibrary.quit_editor()


def step(dt):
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
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0) if world else None
    if pawn is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    S["t"] += 1
    t = S["t"]
    ph = S["phase"]
    if ph == "pie":
        if t == 1:
            cmd(world, pc, "lds.Audio.Verbose 2")
            cmd(world, pc, "LDSAtmos Afternoon 0")
        if t == 450:
            pawn.set_actor_location(V(37800, 1200, -2830), False, True)
            S["phase"], S["t"] = "street", 0
        return
    if ph == "street":
        if t == 200:
            levels(world, "afternoon street")
            cmd(world, pc, "LDSAtmos Storm 1")
            unreal.log("[p5c] -> Storm")
        if t == 700:
            levels(world, "storm")
            cmd(world, pc, "LDSAtmos flash 0.1")
        if t == 900:
            for _ in range(4):
                cmd(world, pc, "LDSAtmos flash 0.05")
        if t == 1200:
            cmd(world, pc, "LDSAtmos Night 1")
            unreal.log("[p5c] -> Night")
        if t == 1900:
            levels(world, "night")
            cmd(world, pc, "LDSAtmos Afternoon 0")
            S["phase"], S["t"] = "scan", 0
            S["scan"] = sorted([(x, y) for x in range(36000, 48001, 200) for y in range(-5000, 5001, 200)], key=lambda p: -((p[0] - 41000) ** 2 + p[1] ** 2))   # pop() takes the nearest first
            unreal.log("[p5c] scanning %d points for an interior" % len(S["scan"]))
        return
    if ph == "scan":
        for _ in range(60):
            if not S["scan"] or len(S["cands"]) >= 3:
                break
            x, y = S["scan"].pop()
            if probe(world, x, y, -2760, pawn) >= 5 and not any(abs(x - cx) < 1200 and abs(y - cy) < 1200 for cx, cy in S["cands"]):
                S["cands"].append((x, y))
                unreal.log("[p5c] interior candidate %d,%d" % (x, y))
        if not S["scan"] or len(S["cands"]) >= 3:
            unreal.log("[p5c] scan done: %d candidates" % len(S["cands"]))
            S["phase"], S["t"] = "inside", 0
            if S["cands"]:
                x, y = S["cands"][0]
                pawn.set_actor_location(V(x, y, -2830), False, True)
                unreal.log("[p5c] teleported into %d,%d: pawn now at %s" % (x, y, pawn.get_actor_location()))
        return
    if ph == "inside":
        if t == 150:
            levels(world, "inside (auto trace)")
        if t == 160:
            cmd(world, pc, "LDSAtmos Storm 0")   # rain on the roof
        if t == 500:
            levels(world, "inside, storm")
            pawn.set_actor_location(V(37800, 1200, -2830), False, True)
            cmd(world, pc, "LDSAtmos Afternoon 0")
        if t == 700:
            levels(world, "back on the street")
            cmd(world, pc, "lds.Audio.Interior 1")
        if t == 760:
            levels(world, "forced interior")
            cmd(world, pc, "lds.Audio.Interior -1")
        if t == 830:
            levels(world, "automatic again")
            loc = pawn.get_actor_location()
            near = V(loc.x + 1500, loc.y, loc.z)   # 15 m: everything plays
            unreal.log("[p5c] distance test 15 m")
            unreal.LDSSound.play_gunshot(world, unreal.LDSGunFamily.PISTOL, near, 1.0)
            unreal.LDSSound.play_footstep(world, unreal.LDSSurface.DIRT, near, True)
            unreal.LDSSound.play_enemy_sound(world, unreal.LDSEnemySound.ZOUAVE, unreal.LDSEnemyEvent.ALERT, near, 1.0)
        if t == 850:
            loc = pawn.get_actor_location()
            far = V(loc.x + 40000, loc.y, loc.z)   # 400 m: all three are beyond their range and must be culled
            unreal.log("[p5c] distance test 400 m (expect only cull lines)")
            unreal.LDSSound.play_gunshot(world, unreal.LDSGunFamily.PISTOL, far, 1.0)
            unreal.LDSSound.play_footstep(world, unreal.LDSSurface.DIRT, far, True)
            unreal.LDSSound.play_enemy_sound(world, unreal.LDSEnemySound.ZOUAVE, unreal.LDSEnemyEvent.ALERT, far, 1.0)
        if t == 870:
            loc = pawn.get_actor_location()
            for n in ("dig", "plank_tear", "plank_board", "portal_whoosh", "relic_spawn", "relic_take", "forge_hammer", "forge_quench", "thunder_2", "thunder_3"):
                unreal.LDSSound.play_named_at_location(world, n, loc, unreal.LDSAttenuation.WORLD, 1.0, 1.0)
        if t == 950:
            level_editor.editor_request_end_play()
            S["phase"], S["t"] = "quit", 0
            unreal.log("[p5c] done")


S["h"] = unreal.register_slate_post_tick_callback(tick)
