"""Extract the Bentley Branch woods from the browser game into Data/woods_layout.json (+ SourceArt/Woods/scan_clean.json).

    python tools/data/extract_woods.py [browser_game_dir]

The browser's woods are small: the photogrammetry scan (scan/scan.glb, ~25 x 44 m, node transform identity, scan origin =
world origin, 1 unit = 1 m) plus
  * 10 scanned trunks (src/site.json "trees": [x, y, z, r, h] samples up the stem). Their foliage was melted into the scan
    mesh, so the browser throws the "junk" triangles away (buildScan) and regrows every tree procedurally (growTree);
  * the tree layout, src/layout.json "trees" (v2, same index order as site.json trees; entries past the 10th are trees
    "added" by hand): x, z (metres), rot (deg), height (m), style, thick (trunk girth multiplier), leaf (0 = bare), deleted;
  * src/site.json "brush": 790 [x, z, h] cells where the scan saw low leafy masses. buildBrush turns ~70 % of them into bare
    shrubs and ~26 % of those into mountain laurel (the Blender "bush" model);
  * buildUnder: ferns in drifts round every live tree and a laurel beside some (grass/weeds/clumps are skipped here).
Nothing in the woods uses assets/props: layout "objects" (degree tablets, throne room, ...) are editor-drawn procedural
meshes, not imported props, and the Blender trees (tree_oak ...) are only used for the town and hills in the browser.

Coordinates: browser (x, y-up, z) m -> Unreal (X = x*100, Y = z*100, Z = y*100) cm. three.js rotation.y = theta turns +X toward
-Z, so Unreal yaw = -theta (degrees). Ground Z comes from the Unreal landscape heightmap (SourceArt/Terrain), bilinear:
    X = -100800 + col*100, Y = -100800 + row*100, Z(cm) = 10200 + (v - 32768) / 128 * 100
The browser's own ground (site.json grid, 0.5 m, int16 cm) is also sampled, as `browser_ground_cm`, to compare.

Fields (woods_layout.json):
  trees[]   source_index, kind (scanned|added), style, mesh (species mapping below), bare, x/y/z (cm, z = landscape ground),
            yaw_deg (browser rot is 0 for all trees: a deterministic hash yaw is used so they don't all face the same way),
            height_m (layout "height"), thick, girth_scale (sqrt(thick) clamped, horizontal scale), trunk_r_m (scanned radius * thick),
            browser_ground_cm
            species mapping: forked -> tree_oak (open-grown, spreading), slender -> tree_hickory (narrow), spreading -> tree_sycamore,
            snag or leaf == 0 (bare) -> tree_dead
  shrubs[]  bare brush shrubs: x/y/z cm, yaw_deg, height_m  (UE: bush_stems)
  laurel[]  mountain laurel from brush cells + beside trees: x/y/z cm, yaw_deg, scale (UE: bush_leaves + bush_stems)
  ferns[]   ferns round the trees: x/y/z cm, yaw_deg, scale
  scan      transform (identity), plus scan_clean.json: triangle indices of the scan mesh the browser discards (foliage blobs and
            every scanned trunk that is not kept), with a few centroid checks (cm, UE space)
"""
import base64
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\.t3\scratch\2026-12-11-4-18-2026-glb-t3-e9825c86"
OUT = os.path.join(ROOT, "Data", "woods_layout.json")
OUT_CLEAN = os.path.join(ROOT, "SourceArt", "Woods", "scan_clean.json")
HM = os.path.join(ROOT, "SourceArt", "Terrain", "bentley_valley_2017.png")

site = json.load(open(os.path.join(SRC, "src", "site.json")))
layout = json.load(open(os.path.join(SRC, "src", "layout.json")))

# ------------------------------------------------------------------ helpers ported from main.js
def i32(v):
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v & 0x80000000 else v

def imul(a, b):
    return i32((a & 0xFFFFFFFF) * (b & 0xFFFFFFFF))

def mulberry32(a):
    st = [i32(a)]
    def f():
        st[0] = i32(st[0] + 0x6D2B79F5)
        a_ = st[0]
        t = imul(a_ ^ ((a_ & 0xFFFFFFFF) >> 15), 1 | a_)
        t = i32(i32(t + imul(t ^ ((t & 0xFFFFFFFF) >> 7), 61 | t)) ^ t)
        return (((t ^ ((t & 0xFFFFFFFF) >> 14)) & 0xFFFFFFFF)) / 4294967296.0
    return f

def hash2(i, j):
    h = i32(i * 374761393 + j * 668265263)
    h = imul(h ^ ((h & 0xFFFFFFFF) >> 13), 1274126177)
    return (((h ^ ((h & 0xFFFFFFFF) >> 16)) & 0xFFFFFFFF)) / 4294967296.0

def vnoise(x, z):
    i, j = math.floor(x), math.floor(z)
    fx, fz = x - i, z - j
    sx, sz = fx * fx * (3 - 2 * fx), fz * fz * (3 - 2 * fz)
    a, b, c, d = hash2(i, j), hash2(i + 1, j), hash2(i, j + 1), hash2(i + 1, j + 1)
    return a + (b - a) * sx + (c - a) * sz + (a - b - c + d) * sx * sz

def fbm(x, z):
    return 0.55 * vnoise(x, z) + 0.3 * vnoise(x * 2.1 + 7, z * 2.1 - 3) + 0.15 * vnoise(x * 4.3 - 11, z * 4.3 + 5)

def clamp(v, a, b):
    return min(b, max(a, v))

def jsround(v):
    return math.floor(v + 0.5)

# ------------------------------------------------------------------ ground
G = site["grid"]
raw = np.frombuffer(base64.b64decode(G["h"]), dtype="<i2").astype(np.float64) / 100.0
H = raw.reshape(G["nx"], G["nz"])  # index [i (x), j (z)]

def browser_ground(x, z):
    fx = clamp((x - G["x0"]) / G["cs"] - 0.5, 0, G["nx"] - 1.001)
    fz = clamp((z - G["z0"]) / G["cs"] - 0.5, 0, G["nz"] - 1.001)
    i, j = int(fx), int(fz)
    tx, tz = fx - i, fz - j
    return (H[i, j] * (1 - tx) * (1 - tz) + H[i + 1, j] * tx * (1 - tz) + H[i, j + 1] * (1 - tx) * tz + H[i + 1, j + 1] * tx * tz)

HMAP = np.asarray(Image.open(HM), dtype=np.float64)

def landscape_z_cm(X, Y):
    c, r = (X + 100800.0) / 100.0, (Y + 100800.0) / 100.0
    c0, r0 = int(math.floor(c)), int(math.floor(r))
    tc, tr = c - c0, r - r0
    v = (HMAP[r0, c0] * (1 - tc) * (1 - tr) + HMAP[r0, c0 + 1] * tc * (1 - tr) + HMAP[r0 + 1, c0] * (1 - tc) * tr + HMAP[r0 + 1, c0 + 1] * tc * tr)
    return 10200.0 + (v - 32768.0) / 128.0 * 100.0

def at(x_m, z_m):
    """Browser (x, z) metres -> (X, Y, Z) cm on the landscape."""
    X, Y = x_m * 100.0, z_m * 100.0
    return round(X, 2), round(Y, 2), round(landscape_z_cm(X, Y), 2)

# ------------------------------------------------------------------ trees
class Tree:
    pass

def make_tree(pts):
    t = Tree()
    t.pts = pts
    n = len(pts)
    t.k = n - 3 if n >= 6 else n - 1
    rs = sorted(q["r"] for q in pts)
    t.rMed = rs[n >> 1]
    t.cut = pts[t.k]["h"] - 0.1
    t.thin = t.rMed < 0.2
    return t

trees = [make_tree([dict(x=x, y=y, z=z, r=r, h=h) for x, y, z, r, h in tr]) for tr in site["trees"]]
n_scanned = len(trees)
for t in trees:
    t.base = (t.pts[0]["x"], t.pts[0]["z"])
    t.added = False

def default_params(t, ti):
    rnd = mulberry32(1000 + ti * 77)
    return {"x": t.base[0], "z": t.base[1], "rot": 0, "height": round((8.5 + t.rMed * 24 + rnd() * 2.5) * 10) / 10, "useScan": not t.thin}

params = []
for ti, s in enumerate(layout["trees"]):
    if s.get("added"):
        r = clamp(float(s.get("r", 0.12)), 0.05, 0.19)
        pts = [dict(x=s["x"], y=0, z=s["z"], r=r * (1 - 0.03 * i), h=i * 0.4) for i in range(7)]
        t = make_tree(pts)
        t.added, t.thin, t.rMed, t.base = True, True, r, (s["x"], s["z"])
        trees.append(t)
        ti_ = len(trees) - 1
    else:
        ti_ = ti
    p = {**default_params(trees[ti_], ti_), **s}
    params.append((ti_, p))
# trees[] of the browser = site trees (10) then added ones, in layout order
for ti_, p in params:
    trees[ti_].params = p

def keeps_scan(t):
    return t.params.get("useScan", False) and not t.thin and t.params.get("thick", 1) == 1

STYLE_MESH = {"forked": "tree_oak", "slender": "tree_hickory", "spreading": "tree_sycamore", "snag": "tree_dead"}
out_trees = []
for ti_, p in params:
    t = trees[ti_]
    if p.get("deleted"):
        continue
    thick = p.get("thick", 1)
    bare = p.get("leaf", 1) == 0 or p["style"] == "snag"
    style = p["style"] if p["style"] in STYLE_MESH else "forked"
    mesh = "tree_dead" if bare else STYLE_MESH[style]
    X, Y, Z = at(p["x"], p["z"])
    out_trees.append({
        "source_index": ti_, "kind": "added" if t.added else "scanned", "style": p["style"], "mesh": mesh, "bare": bare,
        "x": X, "y": Y, "z": Z, "yaw_deg": round(hash2(int(p["x"] * 10), int(p["z"] * 10)) * 360, 2),
        "height_m": p["height"], "thick": thick, "girth_scale": round(clamp(math.sqrt(thick), 0.8, 1.6), 3),
        "trunk_r_m": round(t.pts[0]["r"] * thick, 3), "browser_ground_cm": round(browser_ground(p["x"], p["z"]) * 100, 1),
        "browser_rot_deg": p.get("rot", 0)})

live = [t for t in trees if not t.params.get("deleted")]

# ------------------------------------------------------------------ brush shrubs, laurel, ferns (buildBrush / buildUnder)
shrubs, laurel_cells = [], []
rnd = mulberry32(4242)
for cx, cz, hh in site["brush"]:
    if rnd() < 0.3:
        continue
    x, z = cx + (rnd() - 0.5) * 0.5, cz + (rnd() - 0.5) * 0.5
    if any(math.hypot(x - t.pts[0]["x"], z - t.pts[0]["z"]) < 0.45 for t in live):
        continue
    if hh < 2.8 and hash2(jsround(cx * 7), jsround(cz * 7)) < 0.26:
        laurel_cells.append((x, z, hh))
        continue
    hgt = clamp(min(hh, 3.2) * (0.55 + rnd() * 0.45), 0.7, 3.0)
    # (the browser also draws 2-5 stems; their random draws are not reproduced, the shrub's height and spot are)
    X, Y, Z = at(x, z)
    shrubs.append({"x": X, "y": Y, "z": Z, "yaw_deg": round(hash2(jsround(x * 50), jsround(z * 50)) * 360, 1), "height_m": round(hgt, 2)})

rnd = mulberry32(9157)
LITE_K = 1.0
live_xy = [(t.params["x"], t.params["z"], t.pts[0]["r"]) for t in live]
def free(x, z, r):  # scanDist < 24 holds everywhere inside the scan; the trunks keep clear
    return all(math.hypot(x - tx, z - tz) > tr_ + r for tx, tz, tr_ in live_xy)
ferns_raw, bush_raw = [], []
for tx, tz, _ in live_xy:
    for _i in range(round((12 + rnd() * 12) * LITE_K)):
        a = rnd() * 6.283
        r = 1.0 + math.pow(rnd(), 0.8) * 6.5
        x, z = tx + math.cos(a) * r, tz + math.sin(a) * r
        if fbm(x * 0.35 + 3, z * 0.35 - 7) < 0.4 or not free(x, z, 0.5):
            continue
        ferns_raw.append((x, z, 0.78 + rnd() * 0.78, rnd() * 6.283))
    if rnd() < 0.55 * LITE_K + 0.2:
        a = rnd() * 6.283
        r = 2.2 + rnd() * 4
        x, z = tx + math.cos(a) * r, tz + math.sin(a) * r
        if free(x, z, 1.2):
            bush_raw.append((x, z, 0.65 + rnd() * 0.45, rnd() * 6.283))
for x, z, hh in laurel_cells:
    if free(x, z, 0.8):
        bush_raw.append((x, z, clamp(hh * 0.55, 0.6, 1.25), rnd() * 6.283))

def inst(lst):
    out = []
    for x, z, s, a in lst:
        X, Y, Z = at(x, z)
        out.append({"x": X, "y": Y, "z": Z, "yaw_deg": round(-math.degrees(a) % 360, 1), "scale": round(s, 3)})
    return out

# ------------------------------------------------------------------ the scan: which triangles the browser keeps (buildScan)
def read_glb(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    off = 20 + n + 8
    binchunk = b[off:]
    def acc(i):
        a = j["accessors"][i]
        bv = j["bufferViews"][a["bufferView"]]
        dt = {5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
        nc = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        arr = np.frombuffer(binchunk, dtype=dt, count=a["count"] * nc, offset=bv.get("byteOffset", 0) + a.get("byteOffset", 0))
        return arr.reshape(-1, nc) if nc > 1 else arr
    res = []
    for m in j["meshes"]:
        p = m["primitives"][0]
        res.append((acc(p["attributes"]["POSITION"]).astype(np.float64), acc(p["indices"]).astype(np.int64).reshape(-1, 3)))
    return res

def trunk_at(t, hag):
    p = t.pts
    top = p[-1]
    if hag > top["h"] + 0.45:
        return None
    if hag <= p[0]["h"]:
        return p[0]
    for i in range(1, len(p)):
        if hag <= p[i]["h"]:
            a, b = p[i - 1], p[i]
            f = (hag - a["h"]) / ((b["h"] - a["h"]) or 1)
            return {"x": a["x"] + (b["x"] - a["x"]) * f, "z": a["z"] + (b["z"] - a["z"]) * f, "r": a["r"] + (b["r"] - a["r"]) * f}
    return top

def ground_vec(x, z):
    fx = np.clip((x - G["x0"]) / G["cs"] - 0.5, 0, G["nx"] - 1.001)
    fz = np.clip((z - G["z0"]) / G["cs"] - 0.5, 0, G["nz"] - 1.001)
    i, j = fx.astype(int), fz.astype(int)
    tx, tz = fx - i, fz - j
    return H[i, j] * (1 - tx) * (1 - tz) + H[i + 1, j] * tx * (1 - tz) + H[i, j + 1] * (1 - tx) * tz + H[i + 1, j + 1] * tx * tz

scan_meshes = read_glb(os.path.join(SRC, "scan", "scan.glb"))
clean = {"note": "triangle indices (index buffer / 3) of each scan mesh the browser discards: foliage 'junk' and scanned trunks it hides",
         "meshes": []}
stat = []
for mi, (pos, idx) in enumerate(scan_meshes):
    hag = pos[:, 1] - ground_vec(pos[:, 0], pos[:, 2])
    a, b, c = idx[:, 0], idx[:, 1], idx[:, 2]
    hmax = np.maximum(np.maximum(hag[a], hag[b]), hag[c])
    cx = (pos[a, 0] + pos[b, 0] + pos[c, 0]) / 3
    cz = (pos[a, 2] + pos[b, 2] + pos[c, 2]) / 3
    ch = (hag[a] + hag[b] + hag[c]) / 3
    ok = hmax < 0.5
    stem = np.full(len(idx), -1)
    for k, t in enumerate(trees[:n_scanned]):
        if t.thin:
            continue
        cand = np.where((stem < 0) & (ch <= t.cut) & (ch > 0.25))[0]
        for q in cand:
            qq = trunk_at(t, ch[q])
            if qq and math.hypot(cx[q] - qq["x"], cz[q] - qq["z"]) < qq["r"] * 1.22 + 0.05:
                stem[q] = k
    removed = np.zeros(len(idx), bool)
    for q in np.where(stem >= 0)[0]:
        if not (not trees[stem[q]].params.get("deleted") and keeps_scan(trees[stem[q]])):
            removed[q] = True
    junk = (stem < 0) & ~ok
    removed |= junk
    rem = np.where(removed)[0]
    rng = np.random.default_rng(7 + mi)
    chk = rng.choice(len(idx), 24, replace=False)
    # centroid in Unreal cm: X = x*100, Y = z*100, Z = y*100
    cen = lambda q: [round(float(pos[idx[q], 0].mean() * 100), 2), round(float(pos[idx[q], 2].mean() * 100), 2), round(float(pos[idx[q], 1].mean() * 100), 2)]
    clean["meshes"].append({"index": mi, "triangles": int(len(idx)), "remove": rem.tolist(),
                            "checks": [{"tri": int(q), "centroid_cm": cen(q), "removed": bool(removed[q])} for q in chk]})
    stat.append((mi, len(idx), int(removed.sum()), int(junk.sum()), int((stem >= 0).sum())))
os.makedirs(os.path.dirname(OUT_CLEAN), exist_ok=True)
json.dump(clean, open(OUT_CLEAN, "w"))

# ------------------------------------------------------------------ write
doc = {
    "version": 1,
    "source": "browser game src/layout.json + src/site.json + scan/scan.glb",
    "units": "Unreal world cm; heights *_m in metres",
    "conventions": {"axis": "X = x*100, Y = z*100, Z = y*100", "yaw": "Unreal yaw = -three.js rotation.y (deg)", "ground": "landscape heightmap bilinear"},
    "scan": {"mesh": "/Game/Imported/BrowserGame/Scan/scan", "location_cm": [0, 0, 0], "yaw_deg": 0, "scale": 1, "clean_file": "SourceArt/Woods/scan_clean.json"},
    "species_mesh_map": STYLE_MESH,
    "trees": out_trees,
    "shrubs": shrubs,
    "laurel": inst([b for b in bush_raw]),
    "ferns": inst(ferns_raw),
    "skipped": ["layout.objects (procedural editor props: degree tablets, throne room, finds ...)", "grass/weeds/clumps (grass agent)", "digs and sculpt (ground edits; the landscape is the ground)", "logs/stumps/creek: none in the woods"],
}
os.makedirs(os.path.dirname(OUT), exist_ok=True)
json.dump(doc, open(OUT, "w"), indent=1)
print("trees", len(out_trees), "shrubs", len(shrubs), "laurel", len(doc["laurel"]), "ferns", len(doc["ferns"]))
print("scan meshes (idx, tris, removed, junk, stem):", stat)
for t in out_trees:
    print(t["source_index"], t["kind"], t["mesh"], "ground_ue", t["z"], "ground_browser", t["browser_ground_cm"], "h", t["height_m"], "thick", t["thick"])
