"""Play "The gold of Bentley Branch" through with kill commands and dig spots, taking `shot showui` screenshots. Self-driving; quits when done.

Run via tools/unreal/run_campaign_check.sh (takes the editor lock). Standalone game on L_Valley?mode=campaign, or in the editor (PIE) when
LDS_CAMP_PIE=1 (then the game mode has no ?mode option, so the script starts the campaign with `LDSCampaign start`).
Logs "[campcheck] ..." lines. Screenshots: Saved/Screenshots/**/campcheck_*.png
Env: LDS_CAMP_QUICK=1 skips the chapter-two/three/four waves that only matter for text (jumps straight to the dig).
"""
import math
import os
import time

import unreal

PIE = os.environ.get("LDS_CAMP_PIE") == "1"
QUICK = os.environ.get("LDS_CAMP_QUICK") == "1"
try:
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
except Exception:  # noqa: BLE001
    editor = None
if PIE:
    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    level_editor.load_level("/Game/Maps/L_Valley")
S = {"f": 0, "gen": None, "wait": None, "h": None, "pie": False, "t": 0.0, "quit": False}


def say(m):
    unreal.log(f"[campcheck] {m}")


def game_world():
    if editor is not None:
        try:
            w = editor.get_game_world()
            if w is not None:
                return w
        except Exception:  # noqa: BLE001
            pass
    for fn in (lambda: unreal.EditorLevelLibrary.get_game_world(), lambda: unreal.load_object(None, "/Game/Maps/L_Valley.L_Valley")):
        try:
            w = fn()
            if w is not None:
                return w
        except Exception:  # noqa: BLE001
            pass
    return None


def cls(name):
    return unreal.load_class(None, f"/Script/LatterDaySaints.{name}")


def find(world, name):
    return unreal.GameplayStatics.get_all_actors_of_class(world, cls(name))


def director(world):
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name() == "LDSCampaignDirector":
            return a
    return None


def script():
    """A generator: yield seconds to wait, or a callable that returns True when the wait is over."""
    world = game_world()
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn()
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    shot = lambda n: (cmd(f"shot showui filename=campcheck_{n}"), say(f"shot {n}"))
    D = director(world)
    say(f"director: {D.get_name() if D else None}; game mode {unreal.GameplayStatics.get_game_mode(world).get_class().get_name()}")
    if D is None:
        cmd("LDSCampaign start")
        yield 1.0
        D = director(world)
    cmd("LDSCampaign start")
    yield 2.0
    spots = {s.get_actor_label()[4:]: s for s in find(world, "LDSCampaignDigSpot")}   # labels are Dig_<key>
    say(f"{len(spots)} dig spots: {sorted(spots)}")
    for k, s in sorted(spots.items()):
        l = s.get_actor_location()
        say(f"spot {k}: ({l.x:.0f}, {l.y:.0f}, {l.z:.0f}) hidden={s.is_hidden_ed() if hasattr(s, "is_hidden_ed") else "?"}")
    say(f"status: wave={D.get_wave()} chapter={D.get_chapter()} lull={D.is_lull()} running={D.is_running()} numbers={D.get_numbers_text()}")

    def kill_wave(n, shots=None, limit=240):
        """Kills enemies as they rise until wave n is cleared (the director back in a lull on n, or the finale)."""
        t0 = time.time()
        k = 0
        while time.time() - t0 < limit:
            cmd("LDSSpawn hurt 100000")
            yield 1.0
            k += 1
            if shots and k in shots:
                shot(shots[k])
            if D.get_wave() == n and (D.is_lull() or not D.is_running()):
                say(f"wave {n} cleared after {time.time() - t0:.0f}s (numbers {D.get_numbers_text()})")
                return
        say(f"!! wave {n} not cleared in {limit}s: wave={D.get_wave()} remaining={D.get_remaining()}")

    def d2(a, b):
        return math.hypot(a.x - b.x, a.y - b.y)

    def to_spot(key, dist=75.0):
        """Stand beside the spot, within use range, on a free side (teleport fails inside collision) that keeps every other spot
        farther away than this one, looking down at it."""
        s = spots[key]
        l = s.get_actor_location()
        others = [o.get_actor_location() for k, o in spots.items() if d2(o.get_actor_location(), l) > 20.0]
        cands = []
        for r in (70.0, 100.0, 130.0, 160.0):
            for i in range(24):
                a = math.radians(i * 15.0)
                p = unreal.Vector(l.x + math.cos(a) * r, l.y + math.sin(a) * r, l.z + 100.0)
                margin = min([d2(o, p) for o in others] + [999.0]) - d2(l, p)
                if margin > 5.0:
                    cands.append((margin - r * 0.2, p, a))
        cands.sort(key=lambda c: -c[0])
        if S.get("pos_" + key) is not None:
            cands.insert(0, S["pos_" + key])
        for c in cands[:40]:
            _, p, a = c
            pawn.set_actor_location(p, True, True)   # a swept move stops short of anything in the way
            q = pawn.get_actor_location()
            if math.hypot(q.x - p.x, q.y - p.y) < 3.0 and abs(q.z - p.z) < 3.0:
                S["pos_" + key] = c
                pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-35, yaw=math.degrees(a) + 180.0))
                return True
        say(f"!! no free standing place by {key}")
        pawn.set_actor_location(unreal.Vector(l.x + 60, l.y, l.z + 100), False, True)
        return False

    def dig(key, extra=0.5):
        to_spot(key)
        yield 0.6
        cmd("LDSUse")
        s = spots[key]
        say(f"dig {key}: avail={s.is_available()} dug={s.is_dug()}")
        yield 0.5
        t0 = time.time()
        while not s.is_dug() and time.time() - t0 < 8.0:
            to_spot(key)
            yield 0.3
        say(f"dig {key} done={s.is_dug()} after {time.time() - t0:.1f}s")
        yield extra

    # ---- chapter one (LDS_CAMP_FULL=1 plays the intro and waves 1-4; the default goes to the boss)
    if os.environ.get("LDS_CAMP_FULL") == "1":
        cmd("LDSCampaign wave 1")
        yield 1.2
        shot("c1_intro1")
        yield 7.0
        shot("c1_intro2")
        yield 7.0
        shot("c1_intro3")
        yield 4.0
        yield from kill_wave(1, {8: "c1_w1_fight"})
        yield 1.0
        shot("c1_w1_held")
    # wave 5: the captain; leave him alive for the boss bar, then kill him
    cmd("LDSCampaign wave 5")
    yield 2.0
    shot("c1_w5_bossline")
    t0 = time.time()
    while time.time() - t0 < 150 and not find(world, "LDSCaptain"):
        cmd("LDSSpawn hurt 100000")
        yield 1.0
    caps = find(world, "LDSCaptain")
    say(f"captain risen: {len(caps)} after {time.time() - t0:.0f}s; wave={D.get_wave()}")
    if caps:
        l = caps[0].get_actor_location()
        pawn.set_actor_location(unreal.Vector(l.x - 900, l.y, l.z + 100), False, True)
        yield 1.5
        shot("c1_w5_bossbar")
        yield 0.5
    cmd("LDSSpawn hurt 100000")
    pawn.set_actor_location(spots["node"].get_actor_location() + unreal.Vector(250, 250, 110), False, True)   # back to open ground by the survey
    yield from kill_wave(5, {1: "c1_w5_clue"})
    yield 2.0
    shot("c1_w5_clue2")
    yield 7.0
    shot("c1_w5_won")
    yield 6.0
    say(f"after the captain: numbers {D.get_numbers_text()}")

    # ---- clue two, then the survey
    cmd("LDSCampaign wave 10")
    yield 2.0
    yield from kill_wave(10, {1: "c2_w10"})
    yield 8.0
    shot("c2_w10_clue")
    say(f"numbers {D.get_numbers_text()}")
    cmd("LDSCampaign wave 11")
    yield 3.0
    shot("c3_intro")
    yield from kill_wave(11)
    cmd("LDSAtmos Golden 0")   # the dig shots in light (the chapter's night preset has been looked at above)
    # the dig: node, then chain and the serpent stone
    yield from dig("node")
    shot("dig_node")
    yield 3.0
    yield from dig("chain")
    yield from dig("ouro")
    shot("dig_ouro")
    yield 4.5
    shot("look_ouro")
    yield 6.0
    yield from kill_wave(D.get_wave())   # the three hounds the serpent stone sets loose
    cmd("LDSCampaign wave 16")
    yield 2.0
    cmd("LDSCampaign kill")
    yield 1.0
    for k in ("cap", "pocket"):
        yield from dig(k)
    shot("dig_pocket")
    yield from dig("wall")
    shot("dig_wall")
    yield 4.5
    shot("look_wall")
    yield 4.0
    cmd("LDSCampaign kill")
    yield from dig("cross")
    shot("dig_cross")
    yield 4.5
    shot("look_cross")
    yield 9.0
    # the last wave and the colonel
    cmd("LDSCampaign wave 20")
    yield 2.0
    shot("c4_w20_bossline")
    t0 = time.time()
    while time.time() - t0 < 150 and not find(world, "LDSColonel"):
        cmd("LDSSpawn hurt 100000")
        yield 1.0
    cols = find(world, "LDSColonel")
    say(f"colonel risen: {len(cols)}")
    if cols:
        l = cols[0].get_actor_location()
        pawn.set_actor_location(unreal.Vector(l.x - 900, l.y, l.z + 100), False, True)
        yield 1.5
        shot("c4_w20_bossbar")
        yield 0.5
    cmd("LDSSpawn hurt 100000")
    pawn.set_actor_location(spots["node"].get_actor_location() + unreal.Vector(250, 250, 110), False, True)
    yield from kill_wave(20)
    yield 3.0
    say(f"finale: fin={D.get_finale()} numbers {D.get_numbers_text()}")
    shot("c4_won")
    yield 9.0
    yield from dig("gold")
    shot("dig_gold")
    yield 4.5
    shot("look_gold")
    yield 4.5
    shot("ending_card")
    say(f"ending card; fin={D.get_finale()}")
    yield 1.0   # the shot is taken a frame after the command: let it see the card before the choice removes it
    cmd("LDSCampaign ending seal")
    yield 1.5
    shot("ending_sealed")
    say(f"ending={D.get_ending()} fin={D.get_finale()}")
    yield 2.0
    say("DONE")


def tick(dt):
    S["f"] += 1
    world = game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pc is None or pawn is None:
        return
    if S["gen"] is None:
        S["t"] = time.time() + 4.0
        S["gen"] = script()
        S["wait"] = lambda: time.time() > S["t"]
    if S["quit"]:
        return
    w = S["wait"]
    if callable(w) and not w():
        return
    try:
        nxt = next(S["gen"])
    except StopIteration:
        S["quit"] = True
        unreal.unregister_slate_post_tick_callback(S["h"])
        if not PIE:
            unreal.SystemLibrary.execute_console_command(world, "quit")
        unreal.SystemLibrary.quit_editor()
        return
    except Exception as e:  # noqa: BLE001
        say(f"!! script error: {e!r}")
        import traceback
        say(traceback.format_exc())
        S["quit"] = True
        unreal.SystemLibrary.quit_editor()
        return
    if isinstance(nxt, (int, float)):
        end = time.time() + nxt
        S["wait"] = lambda: time.time() > end
    else:
        S["wait"] = nxt


def start_tick(dt):
    # PIE: wait a little, then request play
    if PIE and not S["pie"]:
        if S["f"] < 30:
            S["f"] += 1
            return
        S["pie"] = True
        level_editor.editor_request_begin_play()
        return
    tick(dt)


S["h"] = unreal.register_slate_post_tick_callback(start_tick)
