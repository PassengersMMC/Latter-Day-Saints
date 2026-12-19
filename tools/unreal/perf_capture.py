"""Fixed-point perf capture (4 points) on L_Valley in PIE. Dual mode:
  in the editor (via tools/playtest/run_perf_capture.sh):   records slate frame times + csvprofile per point, logs "[perfcap] sample <name> ..."
  plain python:  python tools/unreal/perf_capture.py <log> <outdir>   -> pairs the newest CSVs with the samples, writes perf.json/perf.md
The detailed GPU/variant sweeps stay in perf_valley.py (not reused: it has 3 points and no stable report). Env: LDS_PERFCAP_SETTLE (frames, 500)
"""
import glob
import json
import os
import re
import sys

try:
    import unreal
except ImportError:
    unreal = None

POINTS = [("spawn", (260, -1350, 3000), None), ("meadow", (8000, 1500, 3000), 0.0), ("town", (37800, 1200, -2830), 0.0),
          ("east_hills", (30000, -5000, 3000), 90.0),
          ("fort_south", (0, -7500, 3000), 90.0), ("fort_breach", (0, -6200, 3000), 90.0)]
SETTLE, SAMPLE = int(os.environ.get("LDS_PERFCAP_SETTLE", "500")), 200


def summarize(log, outdir):
    rows = []
    for ln in open(log, encoding="utf-8", errors="ignore"):
        m = re.search(r"\[perfcap\] sample (\w+) avg=([\d.]+) p95=([\d.]+) max=([\d.]+)", ln)
        if m:
            rows.append({"name": m.group(1), "slate_avg_ms": float(m.group(2)), "slate_p95_ms": float(m.group(3)), "slate_max_ms": float(m.group(4))})
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Saved", "Profiling", "CSV")
    files = sorted(glob.glob(os.path.join(root, "*.csv")), key=os.path.getmtime)[-len(rows):] if rows else []
    import csv
    for r, f in zip(rows, files):
        data = [x for x in csv.reader(open(f)) if x and not x[0].startswith("[")]
        if not data:
            continue
        head = data[0]
        for col, key in (("FrameTime", "frame_ms"), ("GameThreadTime", "game_ms"), ("RenderThreadTime", "render_ms"), ("GPUTime", "gpu_ms")):
            if col in head:
                k = head.index(col)
                v = []
                for x in data[1:]:
                    try:
                        v.append(float(x[k]))
                    except (ValueError, IndexError):
                        pass
                r[key] = round(sum(v) / len(v), 2) if v else None
        r["csv"] = os.path.basename(f)
    os.makedirs(outdir, exist_ok=True)
    json.dump(rows, open(os.path.join(outdir, "perf.json"), "w"), indent=1)
    md = ["# Perf capture (PIE, 1014x550 editor viewport)", "", "| point | slate avg ms | p95 | max | frame | game | render | gpu |", "|---|---|---|---|---|---|---|---|"]
    for r in rows:
        md.append(f"| {r['name']} | {r['slate_avg_ms']} | {r['slate_p95_ms']} | {r['slate_max_ms']} | {r.get('frame_ms')} | {r.get('game_ms')} | {r.get('render_ms')} | {r.get('gpu_ms')} |")
    open(os.path.join(outdir, "perf.md"), "w").write("\n".join(md) + "\n")
    print("\n".join(md))


if unreal is None:
    summarize(sys.argv[1], sys.argv[2])
else:
    le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    le.load_level("/Game/Maps/L_Valley")
    S = {"f": 0, "phase": "load", "i": 0, "t": 0, "dts": [], "h": None}

    def go(pc, pawn, p):
        import math
        name, (x, y, z), yaw = p
        pawn.set_actor_location(unreal.Vector(x, y, z), False, True)
        pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=math.degrees(math.atan2(-y, -x)) if yaw is None else yaw))
        unreal.log(f"[perfcap] teleport {name}")

    def tick(dt):
        S["f"] += 1
        if S["phase"] == "load":
            if S["f"] == 60:
                le.editor_request_begin_play()
                S["phase"] = "pie"
            return
        if S["phase"] == "quit":
            S["t"] += 1
            if S["t"] > 60:
                unreal.unregister_slate_post_tick_callback(S["h"])
                unreal.SystemLibrary.quit_editor()
            return
        w = ed.get_game_world()
        pawn = unreal.GameplayStatics.get_player_pawn(w, 0) if w else None
        if pawn is None:
            return
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
        cmd = lambda c: unreal.SystemLibrary.execute_console_command(w, c, pc)
        S["t"] += 1
        if S["phase"] == "load" or S["phase"] == "pie":
            if S["t"] == 150:
                go(pc, pawn, POINTS[0])
                S["phase"], S["t"] = "settle", 0
        elif S["phase"] == "settle":
            if S["t"] == SETTLE:
                cmd("csvprofile start")
                S["phase"], S["t"], S["dts"] = "sample", 0, []
        elif S["phase"] == "sample":
            S["dts"].append(dt)
            if S["t"] == SAMPLE:
                cmd("csvprofile stop")
                ms = sorted(d * 1000 for d in S["dts"])
                unreal.log(f"[perfcap] sample {POINTS[S['i']][0]} avg={sum(ms)/len(ms):.2f} p95={ms[int(len(ms)*.95)]:.2f} max={ms[-1]:.2f}")
                S["i"] += 1
                S["phase"], S["t"] = "gap", 0
        elif S["phase"] == "gap" and S["t"] == 40:
            if S["i"] >= len(POINTS):
                le.editor_request_end_play()
                S["phase"], S["t"] = "quit", 0
            else:
                go(pc, pawn, POINTS[S["i"]])
                S["phase"], S["t"] = "settle", 0

    S["h"] = unreal.register_slate_post_tick_callback(tick)
