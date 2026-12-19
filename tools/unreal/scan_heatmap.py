"""Plain-Python (PIL) analysis of <dir>/scan.json: python scan_heatmap.py <dir>. Writes heatmap.png, scan_report.json, scan_report.md.
Flags: no_ground, drop (>300 cm to a neighbour, not near water), spawn_blocked (capsule overlaps blocking geometry)."""
import json
import math
import os
import sys

from PIL import Image, ImageDraw

d = sys.argv[1]
J = json.load(open(os.path.join(d, "scan.json"), encoding="utf-8"))
nx, ny, step, x0, y0 = J["nx"], J["ny"], J["step"], J["x0"], J["y0"]
C = J["cells"]
at = lambda ix, iy: C[iy * nx + ix] if 0 <= ix < nx and 0 <= iy < ny else None
flags = {}
for iy in range(ny):
    for ix in range(nx):
        c = at(ix, iy)
        if c is None:
            continue
        f = []
        if c["z"] is None:
            f.append("no_ground")
        else:
            worst = 0
            for dx, dy in ((1, 0), (0, 1), (1, 1), (-1, 1)):
                n = at(ix + dx, iy + dy)
                if n and n["z"] is not None and not (c["w"] or n["w"]):
                    worst = max(worst, abs(n["z"] - c["z"]))
            if worst > 300:
                f.append(("drop", round(worst)))
            if c["b"]:
                f.append(("spawn_blocked", c["b"]))
        if f:
            flags[(ix, iy)] = f
S = 4
img = Image.new("RGB", (nx * S, ny * S), (20, 20, 20))
px = img.load()
zs = [c["z"] for c in C if c and c["z"] is not None]
zmin, zmax = (min(zs), max(zs)) if zs else (0, 1)
for iy in range(ny):
    for ix in range(nx):
        c = at(ix, iy)
        if c is None:
            continue
        if c["z"] is None:
            col = (255, 0, 255)
        else:
            g = int(40 + 120 * (c["z"] - zmin) / max(1, zmax - zmin))
            col = (g // 2, g, g // 2)
            if c["w"]:
                col = (30, 60, 160)
        fl = flags.get((ix, iy), [])
        if any(isinstance(x, tuple) and x[0] == "spawn_blocked" for x in fl):
            col = (255, 140, 0)
        if any(isinstance(x, tuple) and x[0] == "drop" for x in fl):
            col = (255, 0, 0)
        if "no_ground" in fl:
            col = (255, 0, 255)
        for yy in range(S):   # image y up = +Y
            for xx in range(S):
                px[ix * S + xx, (ny - 1 - iy) * S + yy] = col
img.save(os.path.join(d, "heatmap.png"))
spots = []
for (ix, iy), fl in flags.items():
    for x in fl:
        kind = x if isinstance(x, str) else x[0]
        sev = 1000000 if kind == "no_ground" else (x[1] if kind == "drop" else 500)
        spots.append({"kind": kind, "x": round(x0 + ix * step), "y": round(y0 + iy * step), "z": at(ix, iy)["z"],
                      "detail": None if isinstance(x, str) else x[1], "score": sev})
# cluster: report worst per ~20 m tile
tiles = {}
for s in sorted(spots, key=lambda s: -s["score"]):
    key = (s["kind"], s["x"] // 2000, s["y"] // 2000)
    tiles.setdefault(key, {"count": 0, "worst": s})
    tiles[key]["count"] += 1
worst = sorted(tiles.values(), key=lambda t: (-t["worst"]["score"] if t["worst"]["kind"] != "spawn_blocked" else 0, -t["count"]))[:40]
summary = {k: sum(1 for s in spots if s["kind"] == k) for k in ("no_ground", "drop", "spawn_blocked")}
summary["cells"] = nx * ny
summary["ground_cells"] = len(zs)
rep = {"summary": summary, "info": J["info"], "worst": [{"count": t["count"], **t["worst"]} for t in worst], "z_range": [zmin, zmax]}
json.dump(rep, open(os.path.join(d, "scan_report.json"), "w"), indent=1)
md = ["# Map scan", f"- {summary}", f"- landscape bounds: {J['info'].get('landscape_bounds')}", f"- z range {zmin}..{zmax}", "", "| kind | x | y | z | detail | cells in 20 m tile |", "|---|---|---|---|---|---|"]
md += [f"| {t['worst']['kind']} | {t['worst']['x']} | {t['worst']['y']} | {t['worst']['z']} | {t['worst']['detail']} | {t['count']} |" for t in worst]
md += ["", "## Collision audit (actor class | label | component | profile | enabled | response to Pawn : instances)"]
md += [f"- {k} : {v}" for k, v in J["info"].get("collision_audit", {}).items()]
open(os.path.join(d, "scan_report.md"), "w", encoding="utf-8").write("\n".join(md) + "\n")
print("\n".join(md[:30]))
