"""Heightmaps and layouts for the two standalone maps, L_Woods and L_Town, from the BROWSER's own ground (docs/maps.md).

    python tools/terrain/make_map_grounds.py [browser_game_dir]        # numpy, PIL

Both maps are a 1009 x 1009 landscape at 1 m/px (8 x 8 components, 2 x 2 sections, 63 quads), 1008 m a side, with the ground
level at Unreal Z = -3000 cm (the same -30 m "plain" the valley's M_ValleyGround masks are written for: grass on the flat, forest
floor up the hills, mud below -33 m, rock on the steep).

L_Woods (landscape centred on the world origin = the scan's origin = the browser's x, z origin)
  The browser's ground is src/site.json "grid": 200 x 220 cells of 0.5 m over x -50..50, z -55..55, int16 centimetres, read by
  baseY() = sampleGrid(H) (main.js 273-302), clamped at the edges. It is flat (-2.3 m) apart from the scan's lumps and the
  Bentley Branch cut (-3.84 .. +0.36). The mesh is drawn 5 cm under H. Beyond it is a flat skirt, then "the valley the wood lies
  in" (main.js 600-650): mh(r, a), mountains standing all round, climbing from r = 118 m, three ridge lines at ~197, ~332 and
  ~535 m. Ground Z = -3000 + (sampleGrid - 0.05 - H[0]) * 100 + mh * 100.
L_Town (landscape centred on the town's world origin, X = 42000, Y = 0)
  The browser's town ground (main.js 6715-6720): twSurf() (the bench, the bank, the river bed; the town glb carries its own ground
  mesh over x -96..96, z -48..64, flat at y = 0) plus hill(x, z), which rises to the north (z > 62), the south beyond the river
  (z < -104) and the east and west (|x| > 92). Ground Z = -3000 + (twSurf + hill) * 100.

Writes SourceArt/Maps/{woods,town}_ground.png + .json (landscape import data), Data/woods_layout_flat.json (woods_layout.json with
every Z re-based onto the browser ground and the +OFFSET that puts the browser's flat level at -30 m), Data/woods_ring_trees.json
and Data/town_hill_trees.json (the far trees on the mountains/hills, Data/hills.json's format).
"""
import base64
import json
import math
import os
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\.t3\scratch\2026-12-11-4-18-2026-glb-t3-e9825c86"
OUT = os.path.join(ROOT, "SourceArt", "Maps")
os.makedirs(OUT, exist_ok=True)

N = 1009                  # vertices a side; 1 m apart
HALF = (N - 1) // 2       # 504 m
FLOOR_CM = -3000.0        # the ground level of both maps


# ------------------------------------------------------------------ the browser's noise (main.js 36-60)
def hash2(i, j):
    """main.js hash2, vectorised over int arrays (wraps like Math.imul)."""
    i = np.asarray(i, dtype=np.int64)
    j = np.asarray(j, dtype=np.int64)
    m = np.int64(0xFFFFFFFF)
    h = (i * 374761393 + j * 668265263) & m
    h = ((h ^ (h >> 13)) * 1274126177) & m
    return ((h ^ (h >> 16)) & m) / 4294967296.0


def vnoise(x, z):
    i, j = np.floor(x), np.floor(z)
    fx, fz = x - i, z - j
    sx, sz = fx * fx * (3 - 2 * fx), fz * fz * (3 - 2 * fz)
    i, j = i.astype(np.int64), j.astype(np.int64)
    a, b, c, d = hash2(i, j), hash2(i + 1, j), hash2(i, j + 1), hash2(i + 1, j + 1)
    return a + (b - a) * sx + (c - a) * sz + (a - b - c + d) * sx * sz


def fbm(x, z):
    return 0.55 * vnoise(x, z) + 0.3 * vnoise(x * 2.1 + 7, z * 2.1 - 3) + 0.15 * vnoise(x * 4.3 - 11, z * 4.3 + 5)


def clamp(v, a, b):
    return np.minimum(b, np.maximum(a, v))


def mulberry32(a):
    """main.js mulberry32 (lines 41-47): the browser's seeded generator."""
    state = [a & 0xFFFFFFFF]

    def rnd():
        state[0] = (state[0] + 0x6D2B79F5) & 0xFFFFFFFF
        t = state[0]
        t = ((t ^ (t >> 15)) * (t | 1)) & 0xFFFFFFFF
        t = (t ^ ((t + (((t ^ (t >> 7)) * (t | 61)) & 0xFFFFFFFF)) & 0xFFFFFFFF)) & 0xFFFFFFFF
        return ((t ^ (t >> 14)) & 0xFFFFFFFF) / 4294967296.0
    return rnd


# ------------------------------------------------------------------ the woods' ground
site = json.load(open(os.path.join(SRC, "src", "site.json")))
g = site["grid"]
GH = (np.frombuffer(base64.b64decode(g["h"]), dtype="<i2").astype(np.float64) / 100.0).reshape(g["nx"], g["nz"])
H0 = float(GH[0, 0])


def sample_grid(x, z):
    """main.js sampleGrid(H, x, z), vectorised. H is [x index, z index], cell centres at x0 + (i + 0.5) cs."""
    fx = np.clip((x - g["x0"]) / g["cs"] - 0.5, 0, g["nx"] - 1.001)
    fz = np.clip((z - g["z0"]) / g["cs"] - 0.5, 0, g["nz"] - 1.001)
    i, j = np.floor(fx).astype(int), np.floor(fz).astype(int)
    tx, tz = fx - i, fz - j
    return (GH[i, j] * (1 - tx) * (1 - tz) + GH[i + 1, j] * tx * (1 - tz) + GH[i, j + 1] * (1 - tx) * tz + GH[i + 1, j + 1] * tx * tz)


def mh(r, a):
    """The mountains' height above the flat skirt, metres (main.js 604-620)."""
    n = np.sin(a * 3 + 1.3) * 0.5 + np.sin(a * 7 + r * 0.008) * 0.3 + np.sin(a * 11 + 2) * 0.2
    rise = clamp((r - 118) / 190, 0, 1) ** 1.3 * (64 + n * 30) + np.maximum(r - 300, 0) * 0.2
    rng = (1 - np.abs(np.sin(r * 0.0205 + np.sin(a * 2) * 1.7 + n * 1.4))) ** 1.6 * 22 * clamp((r - 170) / 90, 0, 1)
    x, z = np.cos(a) * r, np.sin(a) * r
    fold = (fbm(x * 0.018, z * 0.018) - 0.5) * 24

    def spine(d, width, high):
        return high * np.exp(-(((r - d - fold) / width) ** 2))
    near = spine(197 + 25 * np.sin(5 * a), 37, 27 + 11 * np.cos(3 * a + 1.7))
    mid = spine(332 + 34 * np.sin(3 * a + 1), 51, 49 + 13 * np.sin(6 * a))
    back = spine(535 + 55 * np.cos(4 * a), 78, 81 + 22 * np.sin(3 * a + 2))
    return rise * 0.63 + rng * 0.56 + (near + mid + back + fold * 0.78) * clamp((r - 118) / 61, 0, 1)


def woods_height_m(x, z):
    """Browser ground height (m, y up) at (x, z), mountains included."""
    r = np.hypot(x, z)
    a = np.arctan2(z, x)
    return sample_grid(x, z) - 0.05 + np.where(r > 118, mh(np.maximum(r, 1e-6), a), 0.0)


def encode(height_m_rel):
    """height (m, relative to nothing: absolute UE metres) -> (uint16 array, z_offset_m); Landscape Z scale 100."""
    z_offset = float(np.round((height_m_rel.min() + height_m_rel.max()) / 2))
    raw = np.round(32768 + (height_m_rel - z_offset) * 128.0)
    if raw.min() < 0 or raw.max() > 65535:
        raise SystemExit(f"height out of range: {height_m_rel.min():.1f}..{height_m_rel.max():.1f} m")
    return raw.astype(np.uint16), z_offset


def write_map(name, height_m, centre_cm, extra):
    raw, z_offset = encode(height_m)
    Image.fromarray(raw).save(os.path.join(OUT, f"{name}_ground.png"))
    meta = {
        "heightmap": f"{name}_ground.png", "size_px": N, "metres_per_px": 1.0,
        "landscape_scale_cm": [100.0, 100.0, 100.0],
        "landscape_location_cm": [centre_cm[0] - HALF * 100.0, centre_cm[1] - HALF * 100.0, z_offset * 100.0],
        "height_range_m": [float(height_m.min()), float(height_m.max())],
        "floor_cm": FLOOR_CM,
        "landscape_components": "1009 px = 8 x 8 components, 2 x 2 sections, 63 quads per section",
        "note": "Rows are Unreal +Y (browser z), columns Unreal +X (browser x). Heights are absolute Unreal metres.",
    }
    meta.update(extra)
    json.dump(meta, open(os.path.join(OUT, f"{name}_ground.json"), "w"), indent=2)
    print(name, "heights", float(height_m.min()), float(height_m.max()), "z_offset", z_offset)


xs = np.arange(-HALF, HALF + 1, dtype=np.float64)
X, Z = np.meshgrid(xs, xs)          # rows = z (UE Y), cols = x (UE X)
wood_rel = woods_height_m(X, Z) - H0                       # metres above the flat skirt
write_map("woods", FLOOR_CM / 100.0 + wood_rel, (0.0, 0.0), {"browser_flat_level_m": H0})

# ------------------------------------------------------------------ the town's ground
def tw_surf(x, z):
    """main.js twSurf(x, z, 1) outside the buildings: the bench, the bank, the quay, the river bed."""
    y = np.zeros_like(x)
    y = np.where(z < -50, np.where(np.abs(x) < 8, np.where(z < -52, -2.9, 0.0), -2.9 * clamp((-50 - z) / 6, 0, 1)), y)
    y = np.where(z < -62, -2.9 - clamp((-62 - z) / 5, 0, 1) * 1.7, y)
    return y


def town_hill(x, z):
    n = np.sin(x * 0.021 + 1.3) * 0.5 + np.sin(x * 0.047 + z * 0.013) * 0.3 + np.sin(z * 0.031 + 0.7) * 0.2
    s = clamp((z - 62) / 100, 0, 1) ** 1.3 * (62 + n * 26)
    nn = clamp((-104 - z) / 90, 0, 1) ** 1.2 * (70 + n * 30) + clamp((-98 - z) / 8, 0, 1) * 4.6
    side = clamp((np.abs(x) - 92) / 110, 0, 1) ** 1.4 * (46 + n * 18) * (1 - np.exp(-(((z + 82) / 34) ** 2)))
    return s + nn + side


town_rel = tw_surf(X, Z) + town_hill(X, Z)
write_map("town", FLOOR_CM / 100.0 + town_rel, (42000.0, 0.0), {"town_origin_cm": [42000.0, 0.0, FLOOR_CM]})

# ------------------------------------------------------------------ woods layout, re-based onto the browser ground
OFFSET_CM = FLOOR_CM - H0 * 100.0          # browser Z (cm) -> Unreal Z (cm) on the flat skirt: -3000 - (-230) = -2770
lay = json.load(open(os.path.join(ROOT, "Data", "woods_layout.json")))


def rebase(entries):
    for e in entries:
        e["z"] = float((sample_grid(np.array(e["x"] / 100.0), np.array(e["y"] / 100.0)) * 100.0) + OFFSET_CM)


for key in ("trees", "shrubs", "laurel", "ferns"):
    rebase(lay[key])
lay["ground_offset_cm"] = OFFSET_CM
# the ground itself, 1 m cells over the grid's footprint, for scripts that place things on it (build_campaign_level.py)
gx = np.arange(-50, 51, 1.0)
gz = np.arange(-55, 56, 1.0)
GX, GZ = np.meshgrid(gx, gz)
lay["ground_grid"] = {"x0_m": -50.0, "z0_m": -55.0, "cs_m": 1.0, "nx": len(gx), "nz": len(gz),
                      "h_cm": [[round(float(v), 1) for v in row] for row in (sample_grid(GX, GZ) * 100.0 + OFFSET_CM)]}   # [z][x]
lay["note"] = ("Z re-based onto the browser's own ground grid (tools/terrain/make_map_grounds.py): Unreal Z = browser y * 100 + "
               "ground_offset_cm. L_Woods only.")
json.dump(lay, open(os.path.join(ROOT, "Data", "woods_layout_flat.json"), "w"), separators=(",", ":"))
print("woods layout: offset", OFFSET_CM, {k: len(lay[k]) for k in ("trees", "shrubs", "laurel", "ferns")})

# ------------------------------------------------------------------ far trees on the mountains and the hills (hills.json format)
def far_trees(rnd, want, pick, ground_cm_fn, centre):
    out = []
    tries = 0
    while len(out) < want and tries < want * 6:
        tries += 1
        got = pick(rnd)
        if got is None:
            continue
        x, z, h = got
        u = rnd()
        # the browser's FAR_KINDS: oak/hickory 0.34, maple 0.26, poplar 0.22, hemlock 0.18 (no snags here: species 3 is the dead tree)
        sp = 0 if u < 0.34 else 1 if u < 0.60 else 2
        height = (10 if sp != 2 else 12) + rnd() * 6
        out.append([round(centre[0] + x * 100.0, 1), round(centre[1] + z * 100.0, 1), round(ground_cm_fn(x, z), 1),
                    round(rnd() * 360.0, 1), round(height, 2), round(0.8 + rnd() * 0.25, 3), sp])
    return out


rw = mulberry32(1863)


def pick_woods(rnd):
    a = rnd() * 6.283
    r = math.sqrt(118 * 118 + rnd() * (480 * 480 - 118 * 118))
    h = float(mh(np.array(r), np.array(a)))
    return (math.cos(a) * r, math.sin(a) * r, h) if h >= 1.5 else None


def woods_ground_cm(x, z):
    return float(FLOOR_CM + (woods_height_m(np.array(x), np.array(z)) - H0) * 100.0)


woods_trees = far_trees(rw, 8000, pick_woods, woods_ground_cm, (0.0, 0.0))
json.dump({"version": 1, "trees": woods_trees, "rocks": []}, open(os.path.join(ROOT, "Data", "woods_ring_trees.json"), "w"), separators=(",", ":"))

rt = mulberry32(1864)


def pick_town(rnd):
    x = (rnd() * 2 - 1) * 228
    z = -198 + rnd() * 364
    hh = float(town_hill(np.array(x), np.array(z)))
    if hh < 2 or (abs(x) < 80 and -64 < z < 56):
        return None
    return x, z, hh


def town_ground_cm(x, z):
    return float(FLOOR_CM + (tw_surf(np.array(x), np.array(z)) + town_hill(np.array(x), np.array(z))) * 100.0)


town_trees = far_trees(rt, 5500, pick_town, town_ground_cm, (42000.0, 0.0))
json.dump({"version": 1, "trees": town_trees, "rocks": []}, open(os.path.join(ROOT, "Data", "town_hill_trees.json"), "w"), separators=(",", ":"))
print("far trees: woods", len(woods_trees), "town", len(town_trees))
