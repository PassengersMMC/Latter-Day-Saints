"""Build report.json + report.md for a playtest run: python report.py <outdir> <editor log> [start_epoch]
Reads <outdir>/runtime.json (from playtest_survival.py), parses the log, copies screenshots newer than start_epoch."""
import collections
import glob
import json
import os
import re
import shutil
import sys

out, log = sys.argv[1], sys.argv[2]
start = float(sys.argv[3]) if len(sys.argv) > 3 else 0
rt = {}
if os.path.exists(os.path.join(out, "runtime.json")):
    rt = json.load(open(os.path.join(out, "runtime.json"), encoding="utf-8"))
lines = open(log, encoding="utf-8", errors="replace").read().splitlines() if os.path.exists(log) else []

PAT = {
    "error": re.compile(r"\]\[\s*\d+\](\w+): Error:"),
    "ensure": re.compile(r"Ensure condition failed|Ensure failed|ensure\(", re.I),
    "script_stack": re.compile(r"Script Stack|Script call stack", re.I),
    "warning": re.compile(r"\]\[\s*\d+\](\w+): Warning:"),
    "py_traceback": re.compile(r"Traceback \(most recent call last\)"),
    "accessed_none": re.compile(r"Accessed None", re.I),
    "fatal": re.compile(r"Fatal error|Assertion failed|Unhandled Exception|=== Critical error", re.I),
}
IGNORE_WARN = re.compile(r"LogPython|LogSlate|LogLinker|LogEOS|LogOnline", re.I)
found = collections.defaultdict(list)
cats = collections.defaultdict(collections.Counter)
for i, ln in enumerate(lines):
    for k, p in PAT.items():
        m = p.search(ln)
        if m:
            if k in ("error", "warning"):
                cat = m.group(1)
                cats[k][cat] += 1
            found[k].append((i + 1, ln.strip()[:300]))
# python log_error comes through LogPython: Error; keep. Group repeated messages.
def grouped(items, n=15):
    c = collections.Counter(re.sub(r"\[\d{4}\.[^\]]*\]\[\s*\d+\]", "", t)[:200] for _, t in items)
    first = {}
    for ln, t in items:
        first.setdefault(re.sub(r"\[\d{4}\.[^\]]*\]\[\s*\d+\]", "", t)[:200], ln)
    return [{"count": v, "first_line": first[k], "text": k} for k, v in c.most_common(n)]

crashed = bool(found["fatal"]) or (rt.get("end_reason") is None and bool(rt) is False) or not rt
res = {"log": log, "log_lines": len(lines), "crash_or_fatal": found["fatal"][:5], "runtime_missing": not rt,
       "counts": {k: len(v) for k, v in found.items()},
       "categories": {k: dict(v.most_common(12)) for k, v in cats.items()},
       "errors": grouped(found["error"]), "ensures": grouped(found["ensure"]), "script_stacks": grouped(found["script_stack"]),
       "python_tracebacks": grouped(found["py_traceback"]), "accessed_none": grouped(found["accessed_none"]),
       "warnings": grouped([x for x in found["warning"] if not IGNORE_WARN.search(x[1])], 20), "runtime": {k: v for k, v in rt.items() if k != "samples"}}
samples = rt.get("samples", [])
if samples:
    fp = sorted(s["fps"] for s in samples if s["fps"])
    res["fps"] = {"min": fp[0], "median": fp[len(fp) // 2], "max": fp[-1]} if fp else None
    res["max_enemies"] = max(s["enemies"] for s in samples)
    res["final"] = samples[-1]
shots = []
if start:
    for d in glob.glob(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(out))), "Screenshots", "*")):
        for p in sorted(glob.glob(os.path.join(d, "*.png")), key=os.path.getmtime):
            if os.path.getmtime(p) >= start:
                os.makedirs(os.path.join(out, "shots"), exist_ok=True)
                dst = os.path.join(out, "shots", os.path.basename(p))
                shutil.copy2(p, dst)
                shots.append(dst)
res["screenshots"] = shots
json.dump(res, open(os.path.join(out, "report.json"), "w", encoding="utf-8"), indent=1)

md = [f"# Playtest report", f"- log: `{log}` ({len(lines)} lines)", f"- end: {rt.get('end_reason')}", f"- waves played: {rt.get('waves_played')}"]
if not rt:
    md.append("- **runtime.json missing: the bot never finished (crash or hang?)**")
if found["fatal"]:
    md.append("- **FATAL/CRASH lines:**")
    md += [f"  - L{n}: `{t}`" for n, t in found["fatal"][:5]]
if "fps" in res and res["fps"]:
    md.append(f"- fps min/median/max: {res['fps']['min']}/{res['fps']['median']}/{res['fps']['max']}; max enemies {res['max_enemies']}; final {res['final']}")
md.append(f"- counts: {res['counts']}")
md.append(f"- health readable: {rt.get('health_available')}; wave property readable: {rt.get('wave_property_available')}")
for title, key in (("Errors", "errors"), ("Ensures", "ensures"), ("Script stacks", "script_stacks"), ("Python tracebacks", "python_tracebacks"),
                   ("Accessed None", "accessed_none"), ("Warnings (non-noise)", "warnings")):
    md.append(f"\n## {title}")
    md += [f"- x{g['count']} (L{g['first_line']}) `{g['text']}`" for g in res[key]] or ["- none"]
md.append("\n## Stuck enemies")
md += [f"- {s['name']} ({s['class']}) spawn {s['spawn']} stuck at {s['stuck_at']} t={s['t']}s dist {s['dist_to_player_cm']}cm" for s in rt.get("stuck_enemies", [])] or ["- none"]
md.append("\n## Player out of world")
md += [f"- t={s['t']}s at {s['pos']} (last hop: {s['last_hop']})" for s in rt.get("falls", [])] or ["- none"]
md.append("\n## Events")
md += [f"- {json.dumps(e)}" for e in rt.get("events", [])[:80]]
md.append("\n## Screenshots")
md += [f"- {s}" for s in shots] or ["- none"]
open(os.path.join(out, "report.md"), "w", encoding="utf-8").write("\n".join(md) + "\n")
print("\n".join(md[:40]))
