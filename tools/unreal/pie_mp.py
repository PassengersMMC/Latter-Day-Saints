"""Two-machine multiplayer check (P7): one listen-server host and one client, each a standalone game running this script.
Run both through tools/unreal/run_mp_check.sh (takes the editor lock). Role: env LDS_ROLE=host|client; scenario: env LDS_SCENARIO=coop|duel|gungame.
Both log "[mpcheck] ..." lines and ask the game for "[netcheck] ..." dumps (the LDSNet console command); compare the two logs.
The host drives the phases and tells the client through Saved/mp/phase.txt (one integer; the client reads it).
"""
import math
import os
import time

import unreal

ROLE = os.environ.get("LDS_ROLE", "host")
SCEN = os.environ.get("LDS_SCENARIO", "coop")
PHASE_FILE = os.path.join(unreal.Paths.project_saved_dir(), "mp", "phase.txt")
S = {"gen": None, "wait": None, "h": None, "t": 0.0, "quit": False, "f": 0}


def say(m):
    unreal.log(f"[mpcheck] {ROLE}: {m}")


def game_world():
    # Under -game there is no editor: the loaded map package's world is the game world (as tools/unreal/pie_modes.py does).
    for fn in (lambda: unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world(),
               lambda: unreal.load_object(None, "/Game/Maps/L_Valley.L_Valley")):
        try:
            w = fn()
            if w is not None:
                return w
        except Exception:  # noqa: BLE001
            pass
    return None


def actors(world, cls_name):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_class().get_name() == cls_name]


def set_phase(n):
    os.makedirs(os.path.dirname(PHASE_FILE), exist_ok=True)
    with open(PHASE_FILE, "w") as f:
        f.write(str(n))


def get_phase():
    try:
        with open(PHASE_FILE) as f:
            return int(f.read().strip() or 0)
    except Exception:  # noqa: BLE001
        return 0


def until(pred, timeout):
    """A generator step: wait for pred() or the timeout."""
    end = time.time() + timeout
    while time.time() < end and not pred():
        yield 0.25


def put(actor, x, y, z):
    """Teleport an actor (the server's copy of a client's pawn too: the client is corrected to it)."""
    actor.set_actor_location(unreal.Vector(x, y, z), False, True)


def other_pawns(world, me):
    return [a for a in actors(world, "LDSCharacter") if a != me]


def aim_at(pc, pawn, target, up=60.0):
    l, p = target.get_actor_location(), pawn.get_actor_location()
    yaw = math.degrees(math.atan2(l.y - p.y, l.x - p.x))
    pitch = math.degrees(math.atan2(l.z + up - p.z - 60, math.hypot(l.x - p.x, l.y - p.y)))
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))


def script():
    world = game_world()
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    me = pc.get_controlled_pawn()
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    say(f"in the game as {me.get_name()} (scenario {SCEN})")

    # ---- wait for both players
    def two_players():
        gs = unreal.GameplayStatics.get_game_state(world)
        return gs is not None and len(gs.player_array) >= 2 and len(other_pawns(world, me)) >= 1
    yield from until(two_players, 180)
    say(f"players seen: {len(unreal.GameplayStatics.get_game_state(world).player_array)}")
    yield 3.0
    cmd("LDSNet join")

    if SCEN == "coop":
        yield from coop(world, pc, me, cmd)
    else:
        yield from pvp(world, pc, me, cmd)
    say("DONE")


def coop(world, pc, me, cmd):
    host = ROLE == "host"
    # ---- phase 1: waves start on the host; the client watches them replicate
    if host:
        cmd("LDSWaves start")
        yield 1.0
        cmd("LDSWaves skip")
        set_phase(1)
    else:
        yield from until(lambda: get_phase() >= 1, 60)
    yield 14.0
    for i in range(3):
        cmd(f"LDSNet waves{i}")
        yield 3.0

    # ---- phase 2: shooting. The client is put 8 m from an enemy; it aims and fires; the server's copy of the enemy loses health
    if host:
        es = [e for e in actors(world, "LDSZouave")] or actors(world, "LDSEnemy")
        others = other_pawns(world, me)
        if es and others:
            e = es[0]
            el = e.get_actor_location()
            put(others[0], el.x - 700, el.y, el.z + 40)
            say(f"put the client 7 m from {e.get_name()}")
        set_phase(2)
    else:
        yield from until(lambda: get_phase() >= 2, 60)
    yield 2.0
    if not host:
        es = [e for e in actors(world, "LDSZouave") if not e.is_actor_being_destroyed()] or actors(world, "LDSEnemy")
        if es:
            es.sort(key=lambda e: (e.get_actor_location() - me.get_actor_location()).size())
            target = es[0]
            cmd("LDSNet before_shots")
            for _ in range(24):
                aim_at(pc, me, target)
                cmd("LDSWeapon fire")
                yield 0.2
            cmd("LDSNet after_shots")
    else:
        yield 6.0
        cmd("LDSNet host_after_client_shots")
    yield 3.0

    # ---- phase 3: economy. Points, then doors, perks, the box, the forge, bought and seen from the client
    if host:
        cmd("LDSPoints 6000")
        set_phase(3)
    else:
        yield from until(lambda: get_phase() >= 3, 60)
    yield 2.0
    cmd("LDSNet points")
    spots = {}
    if host:
        for cls, key in (("LDSDoor", "door"), ("LDSPerkMachine", "perk"), ("LDSMysteryBox", "box"), ("LDSForge", "forge"), ("LDSWallBuy", "wall"), ("LDSMusterBell", "bell")):
            a = actors(world, cls)
            say(f"{key}: {len(a)} in the world")
    for step, (cls, key) in enumerate((("LDSDoor", "door"), ("LDSPerkMachine", "perk"), ("LDSMysteryBox", "box"), ("LDSForge", "forge"))):
        if host:
            a = actors(world, cls)
            others = other_pawns(world, me)
            if a and others:
                l = a[0].get_actor_location()
                f = a[0].get_actor_forward_vector()
                put(others[0], l.x + f.x * 90, l.y + f.y * 90, l.z + 100)
            set_phase(10 + step * 2)
        else:
            yield from until(lambda s=step: get_phase() >= 10 + s * 2, 60)
        yield 2.0
        if not host:
            # face the thing (the client owns its own rotation), then press F
            a = actors(world, cls)
            if a:
                aim_at(pc, me, a[0], up=0)
            yield 0.5
            cmd("LDSUseNow")
            say(f"pressed F at the {key}")
            yield 4.0 if key == "box" else 1.5
        else:
            yield 4.0 if key == "box" else 1.5
        cmd(f"LDSNet after_{key}")
        yield 1.0
        if host:
            set_phase(11 + step * 2)
        else:
            yield from until(lambda s=step: get_phase() >= 11 + s * 2, 60)

    # ---- phase 4: down and raise
    if host:
        set_phase(30)
        cmd("LDSDownOther")
        yield 2.0
        cmd("LDSNet client_down")
        others = other_pawns(world, me)
        if others:
            l = others[0].get_actor_location()
            put(me, l.x - 100, l.y, l.z)
            aim_at(pc, me, others[0], up=0)
        yield 1.5
        cmd("LDSUseNow")
        yield 2.0
        cmd("LDSNet client_raised")
        set_phase(31)
    else:
        yield from until(lambda: get_phase() >= 30, 60)
        yield 3.0
        cmd("LDSNet i_am_down")
        yield from until(lambda: get_phase() >= 31, 60)
        yield 2.0
        cmd("LDSNet i_am_up")
    yield 2.0
    if host:
        cmd("LDSWaves kill")
        yield 2.0
        cmd("LDSNet end")


def pvp(world, pc, me, cmd):
    host = ROLE == "host"
    yield 4.0
    cmd("LDSNet pvp_start")
    yield 3.0
    if host:
        set_phase(1)
    else:
        yield from until(lambda: get_phase() >= 1, 60)
    # shoot each other: both aim at the other and fire for a while
    for rnd in range(6 if SCEN == "duel" else 12):
        others = other_pawns(world, me)
        if others:
            for _ in range(20):
                aim_at(pc, me, others[0], up=40)
                cmd("LDSWeapon fire")
                yield 0.2
        cmd(f"LDSNet pvp_round{rnd}")
        yield 3.0
    if host:
        cmd("LDSPvp status")
    yield 3.0
    cmd("LDSNet pvp_end")


def tick(dt):
    S["f"] += 1
    if S["quit"]:
        return
    world = game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0) if pc else None
    if pc is None or pawn is None:
        return
    if S["gen"] is None:
        S["t"] = time.time() + 3.0
        S["gen"] = script()
        S["wait"] = lambda: time.time() > S["t"]
    w = S["wait"]
    if callable(w) and not w():
        return
    try:
        nxt = next(S["gen"])
    except StopIteration:
        S["quit"] = True
        unreal.unregister_slate_post_tick_callback(S["h"])
        unreal.SystemLibrary.execute_console_command(world, "quit", pc)
        unreal.SystemLibrary.quit_editor()
        return
    except Exception as e:  # noqa: BLE001
        import traceback
        say(f"!! script error: {e!r}\n{traceback.format_exc()}")
        S["quit"] = True
        unreal.SystemLibrary.execute_console_command(world, "quit", pc)
        unreal.SystemLibrary.quit_editor()
        return
    if isinstance(nxt, (int, float)):
        end = time.time() + nxt
        S["wait"] = lambda: time.time() > end
    else:
        S["wait"] = nxt


S["h"] = unreal.register_slate_post_tick_callback(tick)
