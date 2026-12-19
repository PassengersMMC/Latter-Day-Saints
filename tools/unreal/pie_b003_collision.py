"""PIE on L_Valley: walk the pawn into a hill tree and a hill boulder, and line-trace (ECC_Visibility) at their trunk/body, plus check spawn.
Run: -ExecCmds="py <abs>/pie_b003_collision.py"; results are logged with the [b003] prefix."""
import json
import math
import os

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
d = json.load(open(os.path.join(ROOT, "Data", "hills.json")))
tree = next(t for t in d["trees"] if t[6] == 0 and 15 < t[4] < 20)
rocks = [r for r in d["rocks"] if r[6] < 4.5][:5]
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
level_editor.load_level("/Game/Maps/L_Valley")
st = {"f": 0, "begun": False, "t0": None, "phase": 0, "queue": [], "name": "", "pt": 0, "h": None, "res": {}}


def log(m):
    unreal.log(f"[b003] {m}")


def tick(_dt):
    st["f"] += 1
    if not st["begun"]:
        if st["f"] == 30:
            level_editor.editor_request_begin_play()
            st["begun"] = True
        return
    world = editor.get_game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = pc.get_controlled_pawn() if pc else None
    if pawn is None:
        return
    now = unreal.GameplayStatics.get_time_seconds(world)
    if st["t0"] is None:
        st["t0"] = now
    t = now - st["t0"]
    p = st["phase"]
    if p == 0 and t > 3:
        loc = pawn.get_actor_location()
        log(f"spawn pawn at {loc.x:.0f},{loc.y:.0f},{loc.z:.0f} (expect ~260,-1350 standing)")
        st["queue"] = [("TREE", tree)] + [(f"ROCK{i}", r) for i, r in enumerate(rocks)]
        st["phase"] = 2
    elif p == 2:
        if not st["queue"]:
            unreal.unregister_slate_post_tick_callback(st["h"])
            unreal.SystemLibrary.quit_editor()
            return
        st["name"], tgt = st["queue"].pop(0)
        st["tgt"], st["pt"], st["phase"] = tgt, t, 1
        pawn.set_actor_location(unreal.Vector(tgt[0] + 500, tgt[1], tgt[2] + 120), False, True)
    elif p == 1:
        tgt = st["tgt"]
        loc = pawn.get_actor_location()
        dx, dy = tgt[0] - loc.x, tgt[1] - loc.y
        dist = math.hypot(dx, dy)
        if t - st["pt"] > 2.5 and t - st["pt"] < 7:
            pawn.add_movement_input(unreal.Vector(dx / dist, dy / dist, 0), 1.0, False)
            st["min"] = min(st.get("min", 1e9), dist)
        if t - st["pt"] >= 7:
            log(f"{st['name']} (scale {tgt[5]}) walk: start 500 cm, closest {st['min']:.0f} cm, final {dist:.0f} cm, z {loc.z:.0f} vs base {tgt[2]:.0f}")
            # trace from the pawn toward the target, 100 cm above its own height
            eye = unreal.Vector(loc.x, loc.y, loc.z + 40)
            end = unreal.Vector(tgt[0], tgt[1], loc.z + 40)
            hit = unreal.SystemLibrary.line_trace_single(world, eye, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [pawn],
                                                         unreal.DrawDebugTrace.NONE, True)
            log(f"{st['name']} trace Visibility: hit={hit is not None and hit.to_tuple()[0]} " + (f"actor={hit.to_tuple()[9].get_name() if hit.to_tuple()[9] else None}" if hit else ""))
            st.pop("min", None)
            st["phase"] = 2


st["h"] = unreal.register_slate_post_tick_callback(tick)
