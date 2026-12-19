"""Measure L_Valley GPU/frame times in PIE at the spawn, the meadow and the town street, with optional variant sweeps.

  set LDS_PERF_TAG=before                 (label for the log; default "run")
  set LDS_PERF_VARIANTS=<path to json>    list of {"name": str, "on": [console cmds], "off": [console cmds]}; each is measured
                                          at every location after the always-first "base" entry. Default: just base.
  set LDS_PERF_BASE=r.ScreenPercentage 189;sg.X 2   (';' separated console commands applied once PIE is up)
  set LDS_PERF_LOCS=town                  (comma list of spawn,meadow,town; default all)
  set LDS_PERF_PROFILEGPU=1               (also dump a ProfileGPU tree per location, for the base entry)
  UnrealEditor.exe LatterDaySaints.uproject "-ExecCmds=py <abs>/tools/unreal/perf_valley.py" -nosplash -unattended -log=Perf.txt
Per location it teleports the pawn, waits, then for each variant applies "on", settles, records SAMPLE frames with `csvprofile`, logs
"[perf] sample <loc>|<variant> ..." and applies "off". tools/unreal/perf_summary.py pairs those log lines with Saved/Profiling/CSV.
Note: the PIE viewport in a -unattended editor is 1014x550, so emulate 1080p internal with r.ScreenPercentage 189
(1917x1040 internal); tools/unreal/run_standalone.sh measures a true 1920x1080 game window at the spawn.
"""
import json
import math
import os

import unreal

TAG = os.environ.get("LDS_PERF_TAG", "run")
BASE = [c.strip() for c in os.environ.get("LDS_PERF_BASE", "").split(";") if c.strip()]
PROFGPU = os.environ.get("LDS_PERF_PROFILEGPU") == "1"
VARIANTS = [{"name": "base", "on": [], "off": []}]
if os.environ.get("LDS_PERF_VARIANTS"):
    VARIANTS += json.load(open(os.environ["LDS_PERF_VARIANTS"], encoding="utf-8"))
LOCS = [
    ("spawn", [260, -1350, 3000], None),
    ("meadow", [8000, 1500, 3000], 0.0),
    ("town", [37800, 1200, -2830], 0.0),
]
if os.environ.get("LDS_PERF_LOCS"):
    LOCS = [l for l in LOCS if l[0] in os.environ["LDS_PERF_LOCS"].split(",")]
SETTLE0, SETTLE, SAMPLE = 700, 160, 150

GAME = os.environ.get("LDS_PERF_GAME") == "1"   # standalone `-game` window: the map is already loaded, no PIE
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def game_world():
    if editor is not None:
        return editor.get_game_world()
    for fn in (lambda: unreal.EditorLevelLibrary.get_game_world(), lambda: unreal.load_object(None, "/Game/Maps/L_Valley.L_Valley")):
        try:
            w = fn()
            if w is not None:
                return w
        except Exception:  # noqa: BLE001
            pass
    return None


if not GAME:
    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    level_editor.load_level("/Game/Maps/L_Valley")
S = {"f": 0, "phase": "pie" if GAME else "load", "i": 0, "v": 0, "t": 0, "handle": None, "dts": []}


def cmd(world, pc, c):
    unreal.SystemLibrary.execute_console_command(world, c, pc)


def hide(world, prefixes, classes, hidden):
    """Hide/show PIE actors whose label starts with one of prefixes or whose class name is in classes."""
    n = 0
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name() in classes or any(a.get_actor_label().startswith(p) for p in prefixes):
            a.set_actor_hidden_in_game(hidden)
            n += 1
    unreal.log(f"[perf] hide={hidden} {prefixes}{classes}: {n} actors")


ORIG = {}


def set_cull(world, spec, restore):
    """spec: {"Cover_grass": [start, end]} (per label prefix); restore puts the original distances back."""
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        lab = a.get_actor_label()
        for pre, (c0, c1) in spec.items():
            if lab.startswith(pre):
                for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                    key = comp.get_path_name()
                    if key not in ORIG:
                        ORIG[key] = (comp.get_editor_property("instance_start_cull_distance"), comp.get_editor_property("instance_end_cull_distance"))
                    o = ORIG[key]
                    comp.set_cull_distances(*(o if restore else (c0, c1)))


def set_noshadow(world, prefixes, off):
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if any(a.get_actor_label().startswith(p) for p in prefixes):
            for comp in a.get_components_by_class(unreal.PrimitiveComponent):
                comp.set_cast_shadow(not off)


def dump_actors(world):
    seen = {}
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        k = (a.get_class().get_name(), a.get_actor_label().rstrip("0123456789_"))
        seen[k] = seen.get(k, 0) + 1
    for (c, l), n in sorted(seen.items(), key=lambda kv: -kv[1])[:25]:
        unreal.log(f"[perf] actor {c} '{l}' x{n}")
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_actor_label().startswith("Cover_"):
            for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                m = comp.get_editor_property("static_mesh")
                try:
                    tri = m.get_num_triangles(0) if hasattr(m, "get_num_triangles") else -1
                except Exception:  # noqa: BLE001
                    tri = -1
                nan = m.get_editor_property("nanite_settings").get_editor_property("enabled")
                unreal.log(f"[perf] cover {a.get_actor_label()} {m.get_name()} inst={comp.get_instance_count()} nanite={nan} lod0tris={tri} "
                           f"cull={comp.get_editor_property('instance_start_cull_distance')}-{comp.get_editor_property('instance_end_cull_distance')} "
                           f"shadow={comp.get_editor_property('cast_shadow')}")


def tick(dt):
    try:
        tick2(dt)
    except Exception as e:  # noqa: BLE001
        import traceback
        unreal.log_error(f"[perf] failed: {e}\n{traceback.format_exc()}")
        unreal.unregister_slate_post_tick_callback(S["handle"])
        unreal.SystemLibrary.quit_editor()


def tick2(dt):
    S["f"] += 1
    if S["phase"] == "load":
        if S["f"] == 60:
            level_editor.editor_request_begin_play()
            S["phase"] = "pie"
            S["t"] = 0
        return
    if S["phase"] == "quit":
        S["t"] += 1
        if S["t"] > 60:
            unreal.unregister_slate_post_tick_callback(S["handle"])
            if GAME:
                unreal.SystemLibrary.execute_console_command(game_world(), "quit")
            unreal.SystemLibrary.quit_editor()
        return
    world = game_world()
    if world is None:
        return
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
    if pawn is None:
        return
    S["t"] += 1
    name = LOCS[S["i"]][0]
    var = VARIANTS[S["v"]]
    if S["phase"] == "pie":
        if S["t"] == 1:
            unreal.log(f"[perf] PIE up, tag={TAG}")
            for c in BASE:
                cmd(world, pc, c)
            dump_actors(world)
        if S["t"] == 150:
            go(pc, pawn, LOCS[0])
            S["phase"], S["t"] = "arrive", 0
        return
    if S["phase"] == "arrive":
        if S["t"] == SETTLE0:
            S["phase"], S["t"] = "apply", 0
        return
    if S["phase"] == "apply":
        if S["t"] == 1:
            for c in var["on"]:
                cmd(world, pc, c)
            if var.get("hide") or var.get("hide_class"):
                hide(world, var.get("hide", []), var.get("hide_class", []), True)
            if var.get("cull"):
                set_cull(world, var["cull"], False)
            if var.get("noshadow"):
                set_noshadow(world, var["noshadow"], True)
        if S["t"] == SETTLE:
            if PROFGPU and var["name"] == "base":
                cmd(world, pc, "ProfileGPU")
        if S["t"] == SETTLE + 20 and var.get("shot"):
            safe = "".join(ch if ch.isalnum() else "_" for ch in f"{name}_{var['name']}")
            cmd(world, pc, f"HighResShot 1280x720 filename=perf_{TAG}_{safe}")
        if S["t"] == SETTLE + 40:
            cmd(world, pc, "csvprofile start")
            S["phase"], S["t"], S["dts"] = "sample", 0, []
        return
    if S["phase"] == "sample":
        S["dts"].append(dt)
        if S["t"] == SAMPLE:
            cmd(world, pc, "csvprofile stop")
            ms = sorted(d * 1000 for d in S["dts"])
            unreal.log(f"[perf] sample {name}|{var['name']} slate avg={sum(ms)/len(ms):.2f} p95={ms[int(len(ms)*.95)]:.2f}")
            for c in var["off"]:
                cmd(world, pc, c)
            if var.get("hide") or var.get("hide_class"):
                hide(world, var.get("hide", []), var.get("hide_class", []), False)
            if var.get("cull"):
                set_cull(world, var["cull"], True)
            if var.get("noshadow"):
                set_noshadow(world, var["noshadow"], False)
            S["phase"], S["t"] = "gap", 0
        return
    if S["phase"] == "gap":
        if S["t"] == 40:   # let the CSV flush
            S["v"] += 1
            if S["v"] >= len(VARIANTS):
                S["v"] = 0
                S["i"] += 1
                if S["i"] >= len(LOCS):
                    if not GAME:
                        level_editor.editor_request_end_play()
                    S["phase"], S["t"] = "quit", 0
                    unreal.log("[perf] done")
                    return
                go(pc, pawn, LOCS[S["i"]])
                S["phase"], S["t"] = "arrive", 0
            else:
                S["phase"], S["t"] = "apply", 0


def go(pc, pawn, loc):
    name, (x, y, z), yaw = loc
    pawn.set_actor_location(unreal.Vector(x, y, z), False, True)   # gravity lands the capsule on the terrain
    if yaw is None:   # the spawn faces the woods at the origin
        yaw = math.degrees(math.atan2(-y, -x))
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    unreal.log(f"[perf] teleport {name} -> {x},{y},{z} yaw {yaw:.0f}")


S["handle"] = unreal.register_slate_post_tick_callback(tick)
