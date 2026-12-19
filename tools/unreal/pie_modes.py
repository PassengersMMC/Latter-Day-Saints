"""Plays the single-player modes (Face the Rig, Among monsters, Explore, the three scenic walks) with console commands, taking `shot showui` shots.
Self-driving; quits when done. Run via tools/unreal/run_modes_check.sh (takes the editor lock): a standalone game on L_Valley, unattended (so no mode
starts by itself; the script starts each with `LDSMode`).
Env LDS_MODES = comma list of rig,monsters,explore,walks (default all).  Logs "[modecheck] ..." lines; shots Saved/Screenshots/**/modecheck_*.png
"""
import math
import os
import time

import unreal

WANT = os.environ.get("LDS_MODES", "rig,monsters,explore,walks").split(",")
try:
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
except Exception:  # noqa: BLE001
    editor = None
S = {"f": 0, "gen": None, "wait": None, "h": None, "t": 0.0, "quit": False}


def say(m):
    unreal.log(f"[modecheck] {m}")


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


def actors(world, name):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_class().get_name() == name]


def script():
    world = game_world()
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn()
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    def shot(n):
        """A generator: take the shot, then give the capture a second to land before the script moves on."""
        cmd(f"shot showui filename=modecheck_{n}")
        say(f"shot {n}")
        yield 1.5

    say(f"game mode {unreal.GameplayStatics.get_game_mode(world).get_class().get_name()}")
    cmd("LDSAtmos Afternoon 0")

    if "rig" in WANT:
        cmd("LDSMode rig")
        yield 1.0
        yield from shot("rig_card")
        yield 3.5
        say(f"rigs: {len(actors(world, 'LDSRigBoss'))}")
        yield from shot("rig_awakens")
        yield 3.0
        rigs = actors(world, 'LDSRigBoss')
        if rigs:
            l = rigs[0].get_actor_location()
            p = pawn.get_actor_location()
            say(f"rig at ({l.x:.0f}, {l.y:.0f}, {l.z:.0f}); player ({p.x:.0f}, {p.y:.0f}, {p.z:.0f}); dist {math.hypot(l.x - p.x, l.y - p.y) / 100:.0f} m")
            yaw = math.degrees(math.atan2(l.y - p.y, l.x - p.x))
            pitch = math.degrees(math.atan2(l.z + 150 - p.z - 60, math.hypot(l.x - p.x, l.y - p.y)))
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
        yield 0.5
        yield from shot("rig_fight")
        yield 4.0   # the first helper comes nine seconds after the Rig rises
        say(f"shamblers: {len(actors(world, 'LDSZouave'))} brutes: {len(actors(world, 'LDSCraftsman'))} bees: {len(actors(world, 'LDSBee'))}")
        yield from shot("rig_helpers")
        cmd("LDSMode status")
        cmd("LDSMode win")
        yield 2.0
        yield from shot("rig_silenced")
        yield 3.0
        yield from shot("rig_results_won")
        cmd("LDSMode status")
        cmd("LDSMode again")
        yield 5.0
        cmd("LDSMode lose")
        yield 2.0
        yield from shot("rig_lost")
        yield 3.5
        yield from shot("rig_results_lost")
        cmd("LDSMode status")
        say("rig done")

    if "monsters" in WANT:
        cmd("LDSMode monsters")
        yield 1.5
        yield from shot("monsters_card")
        yield 12.0
        say(f"zouaves {len(actors(world, 'LDSZouave'))} hounds {len(actors(world, 'LDSHound'))} brutes {len(actors(world, 'LDSCraftsman'))} wisps {len(actors(world, 'LDSWisp'))} bees {len(actors(world, 'LDSBee'))}")
        yield from shot("monsters_fight")
        cmd("LDSSpawn hurt 100000")
        yield 1.0
        cmd("LDSMode status")
        cmd("LDSMode lose")
        yield 1.5
        yield from shot("monsters_down")
        yield 3.5
        yield from shot("monsters_back")
        cmd("LDSMode status")
        cmd("LDSMode stop")
        say("monsters done")

    if "explore" in WANT:
        cmd("LDSMode explore")
        yield 1.5
        yield from shot("explore_start")
        yield 5.0
        yield from shot("explore_dark")
        stones = {a.get_number(): a for a in actors(world, "LDSDegreeStone")}
        say(f"{len(stones)} stones")

        def beside(n, dist=85.0):
            """Stand at the stone's face, `dist` cm out, looking at it (inside the 160 cm reach)."""
            a = stones[n]
            l = a.get_actor_location()
            f = a.get_actor_forward_vector()
            pawn.set_actor_location(unreal.Vector(l.x + f.x * dist, l.y + f.y * dist, l.z + 130), False, True)
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-8, yaw=math.degrees(math.atan2(-f.y, -f.x))))

        cmd("LDSMode stone 1")
        yield 1.5
        yield from shot("explore_beacon")
        beside(3)   # not the next stone: the warning
        yield 1.0
        yield from shot("explore_warning")
        beside(1)   # reaching it lights it
        yield 0.8
        say(f"stone 1 lit: {stones[1].is_lit()}")
        yield from shot("explore_stone1_caption")
        yield 4.5
        yield from shot("explore_stone1_lit")
        cmd("LDSMode lit 3")
        beside(4)   # the first of the Lodge of Perfection
        yield 0.8
        say(f"stone 4 lit: {stones[4].is_lit()}")
        yield from shot("explore_body_caption")
        yield 4.5
        yield from shot("explore_stone4_card")
        cmd("LDSMode lit 14")
        yield 10.0
        beside(15)
        yield 4.0
        yield from shot("explore_dawn")
        cmd("LDSMode lit 32")
        yield 10.0
        beside(33, 120.0)
        yield 1.5
        yield from shot("explore_complete")
        yield 5.0
        yield from shot("explore_golden")
        cmd("LDSMode status")
        say("explore done")

    if "walks" in WANT:
        for k in ("woods", "town", "river"):
            cmd(f"LDSMode walk {k}")
            yield 6.0
            yield from shot(f"walk_{k}")
            p = pawn.get_actor_location()
            say(f"walk {k}: player at ({p.x:.0f}, {p.y:.0f}, {p.z:.0f})")
            yield 2.0
            yield from shot(f"walk_{k}_b")
        say("walks done")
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


S["h"] = unreal.register_slate_post_tick_callback(tick)
