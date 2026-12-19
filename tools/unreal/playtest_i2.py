"""I2 scenario bot on L_Valley: drives the survival loop, interaction, wipe + restart, HUD shots and the pause menu with console
commands, as a generator (yield N = wait N frames; yield ("sec", s) = wait s seconds of wall time). Everything is logged as
`[i2] ...` lines plus `[state]` lines from `LDSState`; read them with grep from the editor log, and look at the `shot showui` images.

Run: tools/playtest/run_playtest.sh playtest_i2.py <label>   (env LDS_I2_PART = all | loop | buy | wipe | menu, default all)
Never edits game files.
"""
import json
import math
import os
import time

import unreal

OUT = os.environ.get("LDS_PT_OUT", os.path.join(unreal.Paths.project_saved_dir(), "Playtest", "adhoc_i2"))
PART = os.environ.get("LDS_I2_PART", "all")
MAP = os.environ.get("LDS_PT_MAP", "/Game/Maps/L_Valley")
os.makedirs(OUT, exist_ok=True)
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level(MAP)
S = {"f": 0, "h": None, "gen": None, "wait": 0, "wake": 0.0, "begun": False, "done": False, "k": 0}
CLS = {}


def L(msg):
    unreal.log(f"[i2] {msg}")


def cls(name):
    if name not in CLS:
        CLS[name] = unreal.load_class(None, f"/Script/LatterDaySaints.{name}")
    return CLS[name]


def actors(world, name):
    c = cls(name)
    return list(unreal.GameplayStatics.get_all_actors_of_class(world, c)) if c else []


def scenario(world_fn):
    world = world_fn()
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn()

    def cmd(c):
        unreal.SystemLibrary.execute_console_command(world_fn(), c, pc)

    def pts():
        return pc.player_state.get_points()

    def state(tag):
        L(f"--- {tag} (points {pts()})")
        cmd("LDSState")

    def shot(tag):
        L(f"SHOT {tag}")
        cmd("shot showui")

    def goto(actor, back=170.0, face=True):
        a = actor.get_actor_location()
        yaw = actor.get_actor_rotation().yaw
        r = math.radians(yaw)
        # stand in front of the actor (its +X) looking at it
        p = unreal.Vector(a.x + math.cos(r) * back, a.y + math.sin(r) * back, a.z + 110.0)
        pawn.set_actor_location(p, False, True)
        if face:
            d = a - p
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=-8, yaw=math.degrees(math.atan2(d.y, d.x))))

    def nearest(name, ref=None):
        ref = ref or pawn.get_actor_location()
        al = actors(world_fn(), name)
        al.sort(key=lambda a: (a.get_actor_location() - ref).length())
        return al

    def set_points(n):
        cur = pts()
        cmd(f"LDSPoints {n - cur}")

    yield 60
    L(f"pawn at {pawn.get_actor_location()} points {pts()}")
    state("boot")
    L(f"counts: doors {len(actors(world, 'LDSDoor'))} wallbuys {len(actors(world, 'LDSWallBuy'))} perks {len(actors(world, 'LDSPerkMachine'))} "
      f"boxes {len(actors(world, 'LDSMysteryBox'))} bells {len(actors(world, 'LDSMusterBell'))} breaches {len(actors(world, 'LDSBreach'))} "
      f"forges {len(actors(world, 'LDSForge'))} portals {len(actors(world, 'LDSPortal'))}")
    cmd("LDSProgress show")

    if PART in ("all", "loop"):
        cmd("LDSWaves start")
        yield 30
        state("match started (lull)")
        shot("lull_hud")
        yield 90
        # muster bell
        bells = nearest("LDSMusterBell")
        if bells:
            goto(bells[0], 200)
            yield 40
            cmd("LDSUse")
            L("bell used")
            yield 30
            cmd("LDSUse")   # a second ring: must not double up
            yield 200
            state("after bell")
        cmd("LDSWaves skip")
        yield 120
        state("wave 1 under way")
        shot("wave1")
        yield 200
        cmd("LDSSpawn rig 1 12")
        yield 150
        shot("rig_bossbar")
        cmd("LDSSpawn clear")
        cmd("LDSWaves kill")
        yield 200
        state("after kill all (wave 1 cleared?)")
        shot("lull_after_wave1")
        cmd("LDSProgress show")

    if PART in ("all", "buy"):
        # --- poor: every purchase must fail cleanly
        set_points(0) if pts() > 0 else None
        for nm in ("LDSDoor", "LDSWallBuy", "LDSPerkMachine", "LDSMysteryBox", "LDSForge"):
            al = nearest(nm)
            if not al:
                L(f"no {nm}")
                continue
            goto(al[0])
            yield 45
            L(f"POOR use {nm} {al[0].get_name()} points {pts()}")
            cmd("LDSUse")
            yield 25
            shot(f"poor_{nm}")
            L(f"POOR result {nm}: points {pts()}")
        # --- rich: buy one of each
        cmd("LDSPoints 50000")
        yield 5
        for nm in ("LDSDoor", "LDSWallBuy", "LDSPerkMachine", "LDSForge"):
            al = nearest(nm)
            if not al:
                continue
            goto(al[0])
            yield 45
            before = pts()
            cmd("LDSUse")
            yield 40
            L(f"RICH use {nm} {al[0].get_name()}: points {before} -> {pts()}")
            cmd("LDSUse")   # a repeat use must not charge twice
            yield 40
            L(f"RICH repeat {nm}: points {pts()}")
            shot(f"rich_{nm}")
        # --- the mystery box: 10 draws, watch it move
        boxes = nearest("LDSMysteryBox")
        if boxes:
            for i in range(10):
                b = actors(world_fn(), "LDSMysteryBox")[0]
                goto(b, 150)
                yield 40
                before = pts()
                cmd("LDSUse")
                yield 150
                L(f"BOX draw {i + 1} at {b.get_actor_location()} points {before} -> {pts()}")
                if i == 3:
                    shot("box_roll")
                yield 260   # the relocation timer is 3.8 s
            state("after 10 box draws")
        # --- breaches
        cmd("LDSBreach tear all")
        yield 5
        cmd("LDSBreach tear all")
        cmd("LDSBreach goto 0")
        yield 45
        before = pts()
        cmd("LDSUse")
        yield 40
        cmd("LDSUse")
        yield 40
        L(f"BREACH board x2: points {before} -> {pts()}")
        state("breaches torn")
        shot("breach")
        cmd("LDSOpenDoors")
        yield 120
        state("all doors open")

    if PART in ("all", "wipe"):
        cmd("LDSWaves start")
        yield 30
        cmd("LDSDrop honey")
        cmd("LDSDrop double")
        cmd("LDSDrop relic 3")
        yield 20
        cmd("LDSWaves skip")
        yield 180
        cmd("LDSSpawn zouave 3 10")
        yield 60
        state("pre wipe")
        shot("pre_wipe")
        cmd("LDSProgress show")
        cmd("LDSHurtSelf 99999")
        yield 60
        state("just wiped")
        shot("wiped")
        for i in range(8):
            yield 60
            if i in (3, 6):
                state(f"wipe +{i + 1}s")
        shot("after_restart")
        state("after restart")
        cmd("LDSProgress show")
        yield 60
        # a second wipe on the fresh match: progress must not double count
        cmd("LDSWaves skip")
        yield 120
        cmd("LDSHurtSelf 99999")
        yield 600
        state("after second wipe")
        cmd("LDSProgress show")
        cmd("LDSProgress save")

    if PART in ("all", "extra"):
        cmd("LDSWaves start")
        yield 30
        cmd("LDSPoints 5000")
        for w in actors(world, "LDSWallBuy")[:3]:
            goto(w, 100)
            yield 45
            before = pts()
            L(f"WALLBUY {w.get_name()} pawn {pawn.get_actor_location()} wall {w.get_actor_location()}")
            cmd("LDSUse")
            yield 40
            L(f"WALLBUY result points {before} -> {pts()}")
            cmd("LDSUse")
            yield 30
            shot("wallbuy")
        cmd("LDSBreach tear all")
        cmd("LDSBreach tear all")
        cmd("LDSBreach goto 0")
        yield 60
        L(f"BREACH pawn at {pawn.get_actor_location()}")
        before = pts()
        cmd("LDSUse")
        yield 50
        cmd("LDSUse")
        yield 50
        L(f"BREACH board x2: points {before} -> {pts()}")
        cmd("LDSBreach list")
        shot("breach_boarded")
        pawn.set_actor_location(unreal.Vector(260, -1350, 300), False, True)
        yield 60
        cmd("LDSProgress show")
        cmd("LDSSpawn rig 1 15")
        yield 200
        shot("rig_bar_early")
        yield 400
        shot("rig_bar_a")
        yield 100
        cmd("LDSProgress show")
        cmd("LDSSpawn hurt 1000000")
        yield 200
        L("rig killed")
        cmd("LDSProgress show")
        shot("rig_dead")

    if PART in ("all", "menu", "extra"):
        cmd("LDSMenu pause")
        yield 40
        cmd("LDSMenu status")
        shot("pause_menu")
        yield 40
        cmd("LDSMenu resume")
        yield 40
        cmd("LDSMenu status")
        shot("after_resume")
        cmd("LDSMenu pause")
        yield 20
        cmd("LDSMenu status")
        cmd("LDSMenu nav down")
        cmd("LDSMenu status")
        cmd("LDSMenu resume")
        yield 20
    L("scenario complete")


def tick(dt):
    try:
        tick2(dt)
    except Exception as e:  # noqa: BLE001
        import traceback
        unreal.log_error(f"[i2] bot failed: {e}\n{traceback.format_exc()}")
        finish()


def finish():
    try:
        unreal.unregister_slate_post_tick_callback(S["h"])
    finally:
        unreal.SystemLibrary.quit_editor()


def tick2(dt):
    S["f"] += 1
    f = S["f"]
    if f == 60:
        level_editor.editor_request_begin_play()
        return
    if f < 60:
        return
    world = editor.get_game_world()
    if S["done"]:
        S["k"] += 1
        if S["k"] == 1:
            level_editor.editor_request_end_play()
        if S["k"] > 90:
            finish()
        return
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    if pc is None or pc.get_controlled_pawn() is None or pc.player_state is None:
        return
    if S["gen"] is None:
        S["gen"] = scenario(lambda: editor.get_game_world())
    if S["wait"] > 0:
        S["wait"] -= 1
        return
    try:
        w = next(S["gen"])
        S["wait"] = int(w) if isinstance(w, (int, float)) else 0
    except StopIteration:
        S["done"] = True


S["h"] = unreal.register_slate_post_tick_callback(tick)
