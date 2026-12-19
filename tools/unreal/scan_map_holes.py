"""Grid-trace the walkable valley in PIE (so streamed sub-levels are loaded) and dump JSON for scan_heatmap.py.
Per grid cell: multi downward Visibility trace (finds the landscape/ground height + water), then a Pawn-profile capsule
(r42, hh92) sweep sitting on that ground to find spawns inside blocking geometry.
Env: LDS_SCAN_OUT (dir), LDS_SCAN_STEP (cm, default 300), LDS_SCAN_X (default -5000,50000), LDS_SCAN_Y (default -8000,8000),
     LDS_SCAN_MAP. Writes <out>/scan.json. Run via tools/playtest/run_scan.sh.
"""
import json
import os
import re

import unreal

OUT = os.environ.get("LDS_SCAN_OUT", os.path.join(unreal.Paths.project_saved_dir(), "Playtest", "scan_adhoc"))
STEP = float(os.environ.get("LDS_SCAN_STEP", "300"))
XR = [float(v) for v in os.environ.get("LDS_SCAN_X", "-5000,50000").split(",")]
YR = [float(v) for v in os.environ.get("LDS_SCAN_Y", "-8000,8000").split(",")]
MAP = os.environ.get("LDS_SCAN_MAP", "/Game/Maps/L_Valley")
PER_TICK = 150
WATER = re.compile(r"river|water|creek|stream|lake|pond|waterfall", re.I)
os.makedirs(OUT, exist_ok=True)
le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
le.load_level(MAP)
S = {"f": 0, "phase": "load", "h": None, "i": 0, "cells": None, "nx": 0, "ny": 0, "t0": 0, "info": {}, "ignore": [], "err": 0}


def parse_hit(h):
    t = h.to_tuple()
    actor = next((x for x in t if isinstance(x, unreal.Actor)), None)
    comp = next((x for x in t if isinstance(x, unreal.PrimitiveComponent)), None)
    return t, actor, comp


def trace_down(world, x, y):
    # object-type trace: returns every WorldStatic thing along the line, not just the first visibility blocker
    r = unreal.SystemLibrary.line_trace_multi_for_objects(world, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                          [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1], True, [], unreal.DrawDebugTrace.NONE, True)
    hits = (r[1] if isinstance(r, tuple) else r) or []
    out = []
    for h in hits:
        t, a, c = parse_hit(h)
        out.append((t[4].z, t[7].z if hasattr(t[7], "z") else 1.0, a.get_actor_label() if a else "?", a.get_class().get_name() if a else "?", a))
    out.sort(key=lambda h: -h[0])
    return out


def capsule_blocked(world, x, y, z, ignore_extra):
    s = unreal.Vector(x, y, z + 92 + 3)
    r = unreal.SystemLibrary.capsule_trace_single_by_profile(world, s, s + unreal.Vector(0, 0, 1), 42, 92, "Pawn", False, S["ignore"] + ignore_extra,
                                                             unreal.DrawDebugTrace.NONE, True)
    # Python collapses (bool, OutHit): None = no hit, a HitResult = a blocking hit, or a tuple of both
    if r is None:
        return None
    if isinstance(r, tuple):
        ok, hit = r[0], (r[1] if len(r) > 1 else None)
    elif isinstance(r, bool):
        ok, hit = r, None
    else:
        ok, hit = True, r
    if S.get("raw") is None:
        S["raw"] = 1
        unreal.log(f"[scan] capsule result type {type(r)} {r if not isinstance(r, tuple) else [type(q) for q in r]}")
    if not ok:
        return None
    if hit is None or not hasattr(hit, "to_tuple"):
        try:
            near = unreal.SystemLibrary.capsule_overlap_actors(world, s, 42, 92, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1], None, S["ignore"] + ignore_extra)
            near = near[1] if isinstance(near, tuple) else near
            names = sorted({a.get_actor_label() for a in (near or [])})
            return ",".join(names)[:80] or "?"
        except Exception:  # noqa: BLE001
            return "?"
    t, a, c = parse_hit(hit)
    return (a.get_actor_label() if a else "?") + "/" + (c.get_name() if c else "?")


def tick(dt):
    try:
        tick2()
    except Exception as e:  # noqa: BLE001
        import traceback
        unreal.log_error(f"[scan] failed: {e}\n{traceback.format_exc()}")
        S["err"] += 1
        if S["err"] > 3:
            unreal.unregister_slate_post_tick_callback(S["h"])
            unreal.SystemLibrary.quit_editor()


def tick2():
    S["f"] += 1
    f = S["f"]
    if S["phase"] == "load":
        if f == 60:
            le.editor_request_begin_play()
            S["phase"] = "settle"
            S["t0"] = f
        return
    w = ed.get_game_world()
    if w is None:
        return
    if S["phase"] == "settle":
        if f - S["t0"] < 700:           # let sub-levels stream in
            return
        pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
        S["ignore"] = [pawn] if pawn else []
        for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
            if a.get_class().get_name() in ("Landscape", "LandscapeProxy", "LandscapeStreamingProxy"):
                o, e = a.get_actor_bounds(False)
                S["info"].setdefault("landscape_bounds", []).append([round(o.x - e.x), round(o.x + e.x), round(o.y - e.y), round(o.y + e.y)])
        S["info"]["levels"] = sorted({a.get_outermost().get_name() for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor)})[:40]
        audit = {}
        for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
            lab = re.sub(r"[\d_]+$", "", a.get_actor_label())
            for comp in a.get_components_by_class(unreal.PrimitiveComponent):
                try:
                    key = f"{a.get_class().get_name()}|{lab}|{comp.get_class().get_name()}|{comp.get_collision_profile_name()}|{comp.get_collision_enabled().name}|pawn={comp.get_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN).name}"
                except Exception:  # noqa: BLE001
                    continue
                n = comp.get_instance_count() if hasattr(comp, "get_instance_count") else 1
                audit[key] = audit.get(key, 0) + n
        S["info"]["collision_audit"] = dict(sorted(audit.items(), key=lambda kv: -kv[1])[:150])
        S["nx"] = int((XR[1] - XR[0]) // STEP) + 1
        S["ny"] = int((YR[1] - YR[0]) // STEP) + 1
        S["cells"] = [None] * (S["nx"] * S["ny"])
        unreal.log(f"[scan] grid {S['nx']}x{S['ny']} step {STEP}; info {S['info']}")
        S["phase"] = "scan"
        return
    if S["phase"] == "scan":
        n = S["nx"] * S["ny"]
        for _ in range(PER_TICK):
            i = S["i"]
            if i >= n:
                break
            S["i"] += 1
            ix, iy = i % S["nx"], i // S["nx"]
            x, y = XR[0] + ix * STEP, YR[0] + iy * STEP
            hits = trace_down(w, x, y)
            water = any(WATER.search(h[2]) or WATER.search(h[3]) for h in hits)
            land = [h for h in hits if h[3].startswith("Landscape")]
            ground, gh = None, None
            kind = "none"
            if land:
                ground, kind = land[0][0], "landscape"
                gh = land[0]
            else:                         # no landscape: the lowest upward-facing surface (roofs and floors above it don't count)
                ups = [h for h in hits if h[1] > 0.7]
                gh = ups[-1] if ups else None
                if gh:
                    ground, kind = gh[0], "mesh:" + gh[2]
            ign = [h[4] for h in hits if h[3].startswith("Landscape") and h[4]] + ([gh[4]] if gh and gh[4] else [])
            blocked = capsule_blocked(w, x, y, ground, ign) if ground is not None else None
            S["cells"][i] = {"z": None if ground is None else round(ground, 1), "k": kind, "w": water, "b": blocked,
                             "top": round(hits[0][0], 1) if hits else None, "n": len(hits)}
        if S["i"] % 3000 < PER_TICK:
            unreal.log(f"[scan] {S['i']}/{n}")
        if S["i"] >= n:
            with open(os.path.join(OUT, "scan.json"), "w", encoding="utf-8") as fo:
                json.dump({"x0": XR[0], "y0": YR[0], "step": STEP, "nx": S["nx"], "ny": S["ny"], "info": S["info"], "cells": S["cells"]}, fo)
            unreal.log(f"[scan] wrote {OUT}/scan.json")
            S["phase"] = "end"
            S["t0"] = f
            unreal.log("[scan] quitting")
        return
    if S["phase"] == "end" and f - S["t0"] > 5:      # (end_play first hung the editor once; just quit)
        unreal.unregister_slate_post_tick_callback(S["h"])
        unreal.SystemLibrary.quit_editor()


S["h"] = unreal.register_slate_post_tick_callback(tick)
