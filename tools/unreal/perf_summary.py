"""Pair "[perf] sample loc|variant" lines of a log with the newest Saved/Profiling/CSV files and print mean GPU ms per variant x location.
usage: perf_summary.py <log>   (the csv files must be the ones this run wrote: the newest N)"""
import csv, glob, os, re, sys

log = sys.argv[1]
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Saved", "Profiling", "CSV")
samples = [m.groups() for m in (re.search(r"\[perf\] sample (\w+)\|(.+?) slate avg=([\d.]+)", l) for l in open(log, encoding="utf-8", errors="ignore")) if m]
files = sorted(glob.glob(os.path.join(root, "*.csv")), key=os.path.getmtime)[-len(samples):]
res, order, locs = {}, [], []
for (loc, var, slate), f in zip(samples, files):
    rows = [r for r in csv.reader(open(f)) if r and not r[0].startswith("[")]
    head, data = rows[0], rows[1:]
    def col(n):
        k = head.index(n) if n in head else None
        v = []
        for r in data:
            try:
                v.append(float(r[k]))
            except (ValueError, IndexError, TypeError):
                pass
        return sum(v) / len(v) if v else float("nan")
    res[(var, loc)] = (col("GPUTime"), col("FrameTime"), col("GameThreadTime"))
    if var not in order: order.append(var)
    if loc not in locs: locs.append(loc)
print(f"{'variant':34s}" + "".join(f"{l:>26s}" for l in locs) + "    (GPU / frame / game ms)")
for v in order:
    print(f"{v:34s}" + "".join("{:>26s}".format("%.1f / %.1f / %.1f" % res[(v, l)] if (v, l) in res else "-") for l in locs))
