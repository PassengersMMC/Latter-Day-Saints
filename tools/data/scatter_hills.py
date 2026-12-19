"""Scatter the valley's hillside trees and boulders and write Data/hills.json (read by tools/unreal/build_hills_level.py).

    python tools/data/scatter_hills.py            # numpy, PIL, scipy; deterministic (seeded)

Heights and slope come from SourceArt/Terrain/bentley_valley_2017.png (pixel (col,row) -> world X = -100800 + col*100,
Y = -100800 + row*100 cm; z = 10200 + (v - 32768)/128*100 cm). Trees go on the wooded hillsides (above the ~-30 m plain, under
~48 degrees), clumped by a smooth noise so there are glades and denser stands; boulders sit on the steep faces and on the
scree below them. The woods around the scan (Bentley Branch), the spawn and the town are kept clear.

Output (Data/hills.json), world cm and degrees, ground Z baked in:
  trees:  [[x, y, z, yaw, height_m, girth, species], ...]       species 0 oak, 1 hickory, 2 sycamore, 3 dead snag
  rocks:  [[x, y, z, pitch, yaw, roll, scale_xy, scale_z, type], ...]   type 0..2 = SM_CoverRock_A..C
"""
import json
import os

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
TERRAIN = os.path.join(ROOT, "SourceArt", "Terrain")
OUT = os.path.join(ROOT, "Data", "hills.json")
SEED = 20261219
TREE_BUDGET = 9000
ROCK_BUDGET = 1800
CELL_M = 12.0

info = json.load(open(os.path.join(TERRAIN, "bentley_valley.json")))
N = info["size_px"]
RAW = np.asarray(Image.open(os.path.join(TERRAIN, info["heightmap"])), dtype=np.float64)
H = 10200.0 + (RAW - 32768.0) / 128.0 * 100.0          # cm
ORIGIN = -100800.0
rng = np.random.default_rng(SEED)

# Slope from a lightly smoothed height field (m rise per m run).
Hs = ndimage.gaussian_filter(H / 100.0, 1.5)
gy, gx = np.gradient(Hs)
SLOPE = np.degrees(np.arctan(np.hypot(gx, gy)))


def sample(a, x, y):
    c = (x - ORIGIN) / 100.0
    r = (y - ORIGIN) / 100.0
    return ndimage.map_coordinates(a, [r, c], order=1, mode="nearest")


def smooth_noise(x, y, wavelength_m, seed):
    """Cheap value noise in [-1, 1] on a coarse random grid, bilinearly interpolated."""
    g = np.random.default_rng(seed).uniform(-1, 1, (int(2100 / wavelength_m) + 3,) * 2)
    return ndimage.map_coordinates(g, [(y - ORIGIN) / 100.0 / wavelength_m, (x - ORIGIN) / 100.0 / wavelength_m], order=1, mode="wrap")


def clear_mask(x, y):
    """True where nothing should be placed: the scan woods and spawn, the town block, and the river bed."""
    d_woods = np.hypot(x - 500.0, y + 300.0)                 # the scan woods (trees within ~10 m of this)
    d_spawn = np.hypot(x - 260.0, y + 1350.0)
    town = (np.abs(x - 42000.0) < 14000.0) & (np.abs(y) < 12000.0)
    return (d_woods < 1800.0) | (d_spawn < 900.0) | town


def scatter_trees():
    step = CELL_M * 100.0
    xs = np.arange(-98000.0, 98000.0, step)
    gxs, gys = np.meshgrid(xs, xs)
    x = gxs.ravel() + rng.uniform(-0.45, 0.45, gxs.size) * step
    y = gys.ravel() + rng.uniform(-0.45, 0.45, gxs.size) * step
    z = sample(H, x, y)
    s = sample(SLOPE, x, y)
    clump = 0.5 + 0.5 * smooth_noise(x, y, 90.0, 3) + 0.25 * smooth_noise(x, y, 25.0, 4)
    # Wooded band: above ~8 m over the plain (-30 m), ramping in over 10 m; thinning towards the bare ridge tops.
    above = np.clip((z + 2200.0) / 1000.0, 0.0, 1.0)
    ridge = np.clip((22500.0 - z) / 3000.0, 0.0, 1.0)
    steep = np.clip((50.0 - s) / 12.0, 0.0, 1.0)
    p = 0.85 * above * ridge * steep * np.clip(clump * 1.3, 0.0, 1.0)
    keep = (rng.uniform(0, 1, x.size) < p) & ~clear_mask(x, y)
    idx = np.flatnonzero(keep)
    if idx.size > TREE_BUDGET:
        idx = rng.choice(idx, TREE_BUDGET, replace=False)
    x, y, z, s = x[idx], y[idx], z[idx], s[idx]
    n = x.size
    u = rng.uniform(0, 1, n)
    zm = z / 100.0
    # Species: sycamores low and wet, hickory mid, oaks everywhere, a few dead snags.
    sp = np.where(u < 0.50, 0, 1)
    sp = np.where((zm < 90.0) & (u > 0.7), 2, sp)
    sp = np.where(u > 0.955, 3, sp)
    height = rng.uniform(15.0, 26.0, n) * np.clip(1.15 - s / 120.0, 0.7, 1.0)
    height = np.where(sp == 3, height * 0.75, height)
    girth = rng.uniform(0.85, 1.2, n)
    yaw = rng.uniform(0, 360, n)
    return [[round(float(a), 1), round(float(b), 1), round(float(c) - 20.0, 1), round(float(d), 1), round(float(e), 2),
             round(float(f), 2), int(g)] for a, b, c, d, e, f, g in zip(x, y, z, yaw, height, girth, sp)]


def scatter_rocks():
    n = 120000
    x = rng.uniform(-98000, 98000, n)
    y = rng.uniform(-98000, 98000, n)
    z = sample(H, x, y)
    s = sample(SLOPE, x, y)
    clump = 0.5 + 0.5 * smooth_noise(x, y, 35.0, 9)
    p = np.clip((s - 28.0) / 14.0, 0.0, 1.0) * np.clip(clump * 1.4, 0, 1) * (z > -2500.0)
    keep = (rng.uniform(0, 1, n) < p * 0.12) & ~clear_mask(x, y)
    idx = np.flatnonzero(keep)
    if idx.size > ROCK_BUDGET:
        idx = rng.choice(idx, ROCK_BUDGET, replace=False)
    out = []
    for i in idx:
        sc = float(np.exp(rng.uniform(np.log(1.6), np.log(5.5))))
        out.append([round(float(x[i]), 1), round(float(y[i]), 1), round(float(z[i]) - 25.0 * sc, 1),
                    round(float(rng.uniform(-12, 12)), 1), round(float(rng.uniform(0, 360)), 1), round(float(rng.uniform(-12, 12)), 1),
                    round(sc * float(rng.uniform(0.9, 1.4)), 2), round(sc * float(rng.uniform(0.6, 1.0)), 2), int(rng.integers(0, 3))])
    return out


trees = scatter_trees()
rocks = scatter_rocks()
os.makedirs(os.path.dirname(OUT), exist_ok=True)
json.dump({"version": 1, "trees": trees, "rocks": rocks}, open(OUT, "w"), separators=(",", ":"))
print(f"{len(trees)} trees, {len(rocks)} rocks -> {OUT}")
