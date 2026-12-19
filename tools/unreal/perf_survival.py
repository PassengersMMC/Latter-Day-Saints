"""Time-resolved PIE profile of survival waves: standing at the spawn, starts waves, gives a weapon per wave, skips lulls.
Records csvprofile for the whole run (FrameTime/GameThread/RenderThread/GPU per frame) and logs "[perfsurv] ..." events with the
frame index and wall time so the CSV can be lined up. Dual mode like perf_capture.py: plain python  perf_survival.py <log> <out>  summarises.
Env: LDS_PS_SECONDS (default 110), LDS_PS_WALK (1 = walk forward like the bot)"""
import glob, json, math, os, re, sys, time
try:
    import unreal
except ImportError:
    unreal = None
MODE = os.environ.get("LDS_PS_MODE", "both")   # both (give a weapon and skip the lull) | skip (skip only)
SECONDS = float(os.environ.get("LDS_PS_SECONDS", "110"))


def summarize(log, out):
    import csv
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Saved", "Profiling", "CSV")
    f = sorted(glob.glob(os.path.join(root, "*.csv")), key=os.path.getmtime)[-1]
    rows = [x for x in csv.reader(open(f)) if x and not x[0].startswith("[")]
    head = rows[0]
    ev = []
    for ln in open(log, encoding="utf-8", errors="ignore"):
        m = re.search(r"\[perfsurv\] (\w+) f=(\d+) t=([\d.]+)(.*)", ln)
        if m:
            ev.append((m.group(1), int(m.group(2)), float(m.group(3)), m.group(4).strip()))
    os.makedirs(out, exist_ok=True)
    col = lambda n: head.index(n) if n in head else None
    ci = {k: col(k) for k in ("FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime")}
    data = []
    for x in rows[1:]:
        try:
            data.append({k: float(x[i]) for k, i in ci.items() if i is not None})
        except (ValueError, IndexError):
            pass
    json.dump({"csv": f, "events": ev, "frames": data}, open(os.path.join(out, "surv.json"), "w"))
    # per-second table
    lines = ["| sec | frames | avg ms | max ms | gt | rt | gpu | events |", "|---|---|---|---|---|---|---|---|"]
    t = 0.0
    sec = 0
    bucket = []
    for d in data:
        bucket.append(d)
        t += d.get("FrameTime", 0) / 1000
        if t >= 1:
            ev_s = "; ".join(f"{e[0]} {e[3]}" for e in ev if sec <= e[2] - ev[0][2] < sec + 1) if ev else ""
            av = lambda k: sum(b.get(k, 0) for b in bucket) / len(bucket)
            lines.append(f"| {sec} | {len(bucket)} | {av('FrameTime'):.1f} | {max(b.get('FrameTime', 0) for b in bucket):.0f} | {av('GameThreadTime'):.1f} | {av('RenderThreadTime'):.1f} | {av('GPUTime'):.1f} | {ev_s} |")
            sec += 1
            t = 0
            bucket = []
    open(os.path.join(out, "surv.md"), "w").write("\n".join(lines) + "\n")
    print("\n".join(lines))


if unreal is None:
    summarize(sys.argv[1], sys.argv[2])
else:
    le = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ed = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    le.load_level("/Game/Maps/L_Valley")
    ENEMY = unreal.load_class(None, "/Script/LatterDaySaints.LDSEnemy")
    S = {"f": 0, "phase": "load", "k": 0, "t0": None, "h": None, "n": 0, "wi": 0, "last_n_change": 0, "csv": False}
    WEAPONS = ["carbine", "pistol", "smg", "pump", "lmg", "lever", "revolver", "rail"]

    def log(kind, f, t, extra=""):
        unreal.log(f"[perfsurv] {kind} f={f} t={t:.3f} {extra}")

    def tick(dt):
        S["f"] += 1
        f = S["f"]
        if S["phase"] == "load":
            if f == 60:
                le.editor_request_begin_play()
                S["phase"] = "pie"
            return
        w = ed.get_game_world()
        if S["phase"] == "quit":
            S["k"] += 1
            if S["k"] > 60:
                unreal.unregister_slate_post_tick_callback(S["h"])
                unreal.SystemLibrary.quit_editor()
            return
        pawn = unreal.GameplayStatics.get_player_pawn(w, 0) if w else None
        if pawn is None:
            return
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
        cmd = lambda c: unreal.SystemLibrary.execute_console_command(w, c, pc)
        S["k"] += 1
        k = S["k"]
        if k == 100:
            pawn.set_actor_location(unreal.Vector(260, -1350, 3000), False, True)
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=0, yaw=math.degrees(math.atan2(1350, -260))))
            return
        if k == 400:     # settled
            cmd("csvprofile start")
            S["t0"] = time.time()
            log("csv_start", f, 0)
            return
        if S["t0"] is None:
            return
        t = time.time() - S["t0"]
        if dt > 0.05:
            log("hitch", f, t, f"dt_ms={dt*1000:.0f}")
        if t > SECONDS:
            cmd("csvprofile stop")
            S["phase"], S["k"] = "quit", 0
            le.editor_request_end_play()
            return
        if not S["csv"]:
            S["csv"] = True
            cmd("LDSWeapon give carbine")
            log("give", f, t, "carbine")
            cmd("LDSWaves start")
            log("waves_start", f, t)
        n = len([e for e in unreal.GameplayStatics.get_all_actors_of_class(w, ENEMY) if not e.is_dead()]) if hasattr(unreal.LDSEnemy, "is_dead") else len(unreal.GameplayStatics.get_all_actors_of_class(w, ENEMY))
        if n != S["n"]:
            log("enemies", f, t, f"n={n}")
            S["n"] = n
            S["last_n_change"] = t
        if S["n"] > 0 and (f % 90 == 0):
            # kill the nearest at range with the console to keep waves moving: just kill after 12 s
            if t - S["last_n_change"] > 12:
                cmd("LDSWaves kill")
                log("kill", f, t)
                S["last_n_change"] = t
        if S["n"] == 0 and f % 120 == 0 and t - S["last_n_change"] > 4:
            S["wi"] += 1
            key = WEAPONS[S["wi"] % len(WEAPONS)]
            if MODE in ("both",):
                cmd(f"LDSWeapon give {key}")
                log("give", f, t, key)
            if MODE in ("both", "skip"):
                cmd("LDSWaves skip")
                log("skip", f, t)
            S["last_n_change"] = t

    S["h"] = unreal.register_slate_post_tick_callback(tick)
