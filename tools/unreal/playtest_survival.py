"""Frame-counted PIE bot on L_Valley: starts survival, aims/fires at the nearest enemy, cycles weapons per wave, moves and
teleport-hops, logs per second, takes `shot showui` screenshots, and detects stuck enemies / falling / leaving bounds.

Run via tools/playtest/run_playtest.sh (takes the editor lock, then builds the report with tools/playtest/report.py).
Env: LDS_PT_OUT (output dir, required), LDS_PT_WAVES (default 4), LDS_PT_MINUTES (default 6), LDS_PT_SHOT_EVERY (s, default 30),
     LDS_PT_WEAPONS (comma keys), LDS_PT_HOP_EVERY (s, default 45), LDS_PT_MAP (default /Game/Maps/L_Valley).
Writes <out>/runtime.json (samples, stuck enemies, falls, events). Never edits game files.
"""
import json
import math
import os
import time

import unreal

OUT = os.environ.get("LDS_PT_OUT", os.path.join(unreal.Paths.project_saved_dir(), "Playtest", "adhoc"))
MAX_WAVES = int(os.environ.get("LDS_PT_WAVES", "4"))
MAX_SECONDS = float(os.environ.get("LDS_PT_MINUTES", "6")) * 60
SHOT_EVERY = float(os.environ.get("LDS_PT_SHOT_EVERY", "30"))
HOP_EVERY = float(os.environ.get("LDS_PT_HOP_EVERY", "45"))
MAP = os.environ.get("LDS_PT_MAP", "/Game/Maps/L_Valley")
WEAPONS = [w for w in os.environ.get("LDS_PT_WEAPONS",
           "carbine,pistol,smg,pump,lmg,lever,revolver,rail,crossbow,sawn,flame,rocket,nade,minigun,plasma,sword").split(",") if w]
STUCK_SECONDS, STUCK_MOVE_CM, STUCK_MIN_DIST = 10.0, 60.0, 1500.0
PROGRESS_SECONDS, PROGRESS_CM = 8.0, 100.0   # no closing of the distance to the player by PROGRESS_CM in this long = pinned
FALL_Z, BOUNDS = -9000.0, (-25000.0, 75000.0, -15000.0, 15000.0)   # xmin, xmax, ymin, ymax
HOPS = [("woods", (260, -1350, 3000)), ("meadow", (8000, 1500, 3000)), ("town", (37800, 1200, -2830)),
        ("east", (30000, -2000, 3000)), ("woods2", (-2000, 3000, 3000))]

os.makedirs(OUT, exist_ok=True)
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level(MAP)
ENEMY = unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy")
S = {"f": 0, "phase": "load", "h": None, "t0": None, "wall0": None, "k": 0, "last_log": -1, "wave": 0, "wi": 0, "pts": None, "hop": 0,
     "next_shot": 5.0, "next_hop": HOP_EVERY, "enemies": {}, "stuck": {}, "falls": [], "events": [], "samples": [], "shots": [],
     "dts": [], "prev_n": 0, "wave_t": 0.0, "end_reason": None, "quit_at": None, "wave_prop": None, "health_ok": None}


def ev(kind, **kw):
    kw.update(kind=kind, t=round(time.time() - S["wall0"], 1) if S["wall0"] else 0)
    S["events"].append(kw)
    unreal.log(f"[playtest] EVENT {json.dumps(kw)}")


def v3(v):
    return [round(v.x), round(v.y), round(v.z)]


def get_wave(world):
    """Wave is not UFUNCTION-exposed; try the replicated property on the director, else fall back to our own count."""
    if S["wave_prop"] is False:
        return None
    try:
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
            if a.get_class().get_name() == "LDSWaveDirector":
                S["wave_prop"] = True
                return int(a.get_editor_property("wave"))
    except Exception:  # noqa: BLE001
        S["wave_prop"] = False
    return None


def get_health(pawn, pc=None):
    """Best-effort: the ASC lives on the player state; read the attribute set's Health (BlueprintReadOnly) via get_spawned_attributes."""
    if S["health_ok"] is False:
        return None
    try:
        asc = None
        for src in (pawn, pc.player_state if pc else None):
            if src is not None:
                asc = src.get_component_by_class(unreal.AbilitySystemComponent)
                if asc:
                    break
        for a in (asc.get_spawned_attributes() if asc else []):
            h = a.get_editor_property("health")
            S["health_ok"] = True
            return round(float(h.get_editor_property("current_value")), 1)
    except Exception as e:  # noqa: BLE001
        if S["health_ok"] is None:
            unreal.log(f"[playtest] health probe failed: {e}")
    if S["health_ok"] is None:
        S["health_ok"] = False
    return None


def is_dead(e):
    """IsDead() is not a UFUNCTION; a dead enemy has its capsule collision switched off."""
    try:
        return e.get_component_by_class(unreal.CapsuleComponent).get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION
    except Exception:  # noqa: BLE001
        return False


def aim_at(pc, frm, to):
    d = to - frm
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))),
                                           yaw=math.degrees(math.atan2(d.y, d.x))))


def finish(reason):
    S["end_reason"] = reason
    S["phase"] = "ending"
    S["k"] = 0


def write_runtime():
    dts = sorted(S["dts"])
    data = {"map": MAP, "end_reason": S["end_reason"], "waves_played": S["wave"], "weapons": WEAPONS,
            "samples": S["samples"], "stuck_enemies": list(S["stuck"].values()), "falls": S["falls"], "events": S["events"],
            "shots": S["shots"], "wave_property_available": S["wave_prop"], "health_available": S["health_ok"],
            "frame_ms": {"avg": 1000 * sum(dts) / len(dts) if dts else None, "p95": 1000 * dts[int(len(dts) * .95)] if dts else None,
                         "max": 1000 * dts[-1] if dts else None}}
    with open(os.path.join(OUT, "runtime.json"), "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1)


def tick(dt):
    try:
        tick2(dt)
    except Exception as e:  # noqa: BLE001
        import traceback
        unreal.log_error(f"[playtest] bot failed: {e}\n{traceback.format_exc()}")
        S["end_reason"] = f"bot exception: {e}"
        try:
            write_runtime()
        finally:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()


def tick2(dt):
    S["f"] += 1
    f = S["f"]
    if S["phase"] == "load":
        if f == 60:
            level_editor.editor_request_begin_play()
            S["phase"] = "pie"
        return
    world = editor.get_game_world()
    if S["phase"] == "ending":
        S["k"] += 1
        if S["k"] == 1:
            write_runtime()
            level_editor.editor_request_end_play()
        if S["k"] >= 90:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()
        return
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    if pawn is None:
        return
    cmd = lambda c: unreal.SystemLibrary.execute_console_command(world, c, pc)
    if S["t0"] is None:
        S["t0"], S["wall0"] = f, time.time()
        unreal.log(f"[playtest] PIE ready at editor frame {f}; pawn {pawn.get_name()} at {v3(pawn.get_actor_location())}")
    k = f - S["t0"]
    t = time.time() - S["wall0"]
    S["dts"].append(dt)
    p = pawn.get_actor_location()
    if k == 120:
        cmd(f"LDSWeapon give {WEAPONS[0]}")
        cmd("LDSWaves start")
        ev("waves_start", weapon=WEAPONS[0])
        S["wave_t"] = t
        return
    if k == 100:
        try:
            for c in pawn.get_components_by_class(unreal.ActorComponent):
                unreal.log(f"[playtest] pawn component {c.get_name()} : {c.get_class().get_name()}")
            asc = pawn.get_component_by_class(unreal.AbilitySystemComponent)
            unreal.log(f"[playtest] asc={asc} methods={[m for m in dir(asc) if 'attrib' in m.lower()] if asc else None}")
            ps = pc.player_state
            unreal.log(f"[playtest] playerstate={ps.get_class().get_name()} props={[m for m in dir(ps) if 'health' in m.lower() or 'point' in m.lower()]}")
        except Exception as e:  # noqa: BLE001
            unreal.log(f"[playtest] probe failed {e}")
    if k < 120:
        return

    enemies = list(unreal.GameplayStatics.get_all_actors_of_class(world, ENEMY))
    live = [e for e in enemies if not is_dead(e)]

    # --- wave pacing: give weapons per wave, skip lulls, force progress if a wave drags on
    if k == 180:
        cmd("LDSWaves skip")
    n = len(live)
    wp = get_wave(world)
    if wp is not None and wp != S["wave"]:
        S["wave"] = wp
        S["wave_t"] = t
        S["wi"] += 1
        key = WEAPONS[S["wi"] % len(WEAPONS)]
        cmd(f"LDSWeapon give {key}")
        ev("wave", wave=wp, weapon=key, enemies=n)
    elif wp is None and S["prev_n"] > 0 and n == 0 and t - S["wave_t"] > 8:   # fallback: a wave cleared
        S["wave"] += 1
        S["wave_t"] = t
        S["wi"] += 1
        key = WEAPONS[S["wi"] % len(WEAPONS)]
        cmd(f"LDSWeapon give {key}")
        cmd("LDSWaves skip")
        ev("wave_cleared", wave=S["wave"], weapon=key)
    if n == 0 and t - S["wave_t"] > 6 and k % 120 == 0:
        cmd("LDSWaves skip")                        # lulls are 12-100 s; don't wait them out
    if t - S["wave_t"] > 150 and live and k % 300 == 0:
        ev("wave_dragging", enemies=n, secs=round(t - S["wave_t"]))
        cmd("LDSWaves kill")
    S["prev_n"] = n

    # --- aim and fire
    if live:
        e = min(live, key=lambda e: (e.get_actor_location() - p).length())
        ep = e.get_actor_location()
        if k % 4 == 0:
            aim_at(pc, p + unreal.Vector(0, 0, 60), ep + unreal.Vector(0, 0, 40))
        if (k // 30) % 3 != 2 and k % 10 == 0:      # bursts: 1 s of fire, 0.5 s pause
            cmd("LDSWeapon fire")
        if k % 400 == 0:
            cmd("LDSWeapon reload")
        if k % 500 == 250:
            cmd("LDSWeapon aim")
        if k % 500 == 400:
            cmd("LDSWeapon unaim")
        # keep a bit of distance and strafe
        d = ep - p
        d.z = 0
        dist = d.length()
        if dist > 1e-3:
            fwd = d / dist
            side = unreal.Vector(-fwd.y, fwd.x, 0)
            strafe = 1 if (k // 90) % 2 else -1
            pawn.add_movement_input(side * strafe, 1.0)
            if dist > 2500:
                pawn.add_movement_input(fwd, 0.7)
            elif dist < 800:
                pawn.add_movement_input(fwd, -1.0)
    else:
        pawn.add_movement_input(unreal.Vector(1, 0, 0) if (k // 200) % 2 else unreal.Vector(0, 1, 0), 0.5)
    if k % 150 == 0:
        pawn.jump() if hasattr(pawn, "jump") else None

    # --- hops
    if t >= S["next_hop"]:
        name, pos = HOPS[S["hop"] % len(HOPS)]
        S["hop"] += 1
        S["next_hop"] = t + HOP_EVERY
        pawn.set_actor_location(unreal.Vector(*pos), False, False)
        ev("hop", to=name, pos=list(pos))

    # --- fall / bounds
    if p.z < FALL_Z or not (BOUNDS[0] < p.x < BOUNDS[1] and BOUNDS[2] < p.y < BOUNDS[3]):
        if not S["falls"] or t - S["falls"][-1]["t"] > 5:
            S["falls"].append({"t": round(t, 1), "pos": v3(p), "last_hop": HOPS[(S["hop"] - 1) % len(HOPS)][0] if S["hop"] else None})
            ev("player_out_of_world", pos=v3(p))
        pawn.set_actor_location(unreal.Vector(260, -1350, 3000), False, False)   # recover and carry on

    # --- stuck enemies
    for e in live:
        key = e.get_name()
        ep = e.get_actor_location()
        rec = S["enemies"].get(key)
        if rec is None:
            S["enemies"][key] = {"spawn": v3(ep), "ref": ep, "ref_t": t, "best": (ep - p).length(), "best_t": t, "pos8": ep}
            continue
        dnow = (ep - p).length()
        if dnow < rec["best"] - PROGRESS_CM:
            rec["best"], rec["best_t"], rec["pos8"] = dnow, t, ep
        elif t - rec["best_t"] > PROGRESS_SECONDS and dnow > STUCK_MIN_DIST and (ep - rec["pos8"]).length() < 1200.0 and key not in S["stuck"]:
            S["stuck"][key] = {"name": key, "spawn": rec["spawn"], "stuck_at": v3(ep), "t": round(t, 1), "dist_to_player_cm": round(dnow),
                               "class": e.get_class().get_name(), "why": "no progress toward the player for 8 s"}
            ev("stuck_enemy", name=key, spawn=rec["spawn"], at=v3(ep))
        if (ep - rec["ref"]).length() > STUCK_MOVE_CM:
            rec["ref"], rec["ref_t"] = ep, t
        elif t - rec["ref_t"] > STUCK_SECONDS and (ep - p).length() > STUCK_MIN_DIST and key not in S["stuck"]:
            S["stuck"][key] = {"name": key, "spawn": rec["spawn"], "stuck_at": v3(ep), "t": round(t, 1), "dist_to_player_cm": round((ep - p).length()),
                               "class": e.get_class().get_name()}
            ev("stuck_enemy", name=key, spawn=rec["spawn"], at=v3(ep))

    # --- per-second log
    sec = int(t)
    if sec != S["last_log"]:
        S["last_log"] = sec
        recent = S["dts"][-60:]
        fps = len(recent) / sum(recent) if recent else 0
        ps = pc.player_state
        pts = ps.get_points() if ps and hasattr(ps, "get_points") else None
        hp = get_health(pawn, pc)
        near = sorted(round((e.get_actor_location() - p).length() / 100, 1) for e in live)[:3]
        if pts is not None and S.get("pts") is not None and pts < S["pts"] - 150 and S["pts"] > 0:   # points only drop on a match reset
            ev("match_reset_player_died", points_before=S["pts"], points_after=pts, pos=v3(p), enemies=n)
        S["pts"] = pts
        samp = {"t": sec, "fps": round(fps, 1), "enemies": n, "near_m": near, "health": hp, "points": pts, "wave": S["wave"], "pos": v3(p)}
        S["samples"].append(samp)
        unreal.log(f"[playtest] {json.dumps(samp)}")

    # --- screenshots (with UI)
    if t >= S["next_shot"]:
        S["next_shot"] = t + SHOT_EVERY
        name = f"pt_{int(t):04d}"
        cmd(f"shot showui")
        S["shots"].append({"t": int(t), "name": name})
        unreal.log(f"[playtest] shot {name}")

    # --- end conditions
    if S["wave"] >= MAX_WAVES and n == 0:
        finish(f"completed {S['wave']} waves")
    elif t > MAX_SECONDS:
        finish(f"time limit {MAX_SECONDS:.0f}s, wave {S['wave']}")


S["h"] = unreal.register_slate_post_tick_callback(tick)
