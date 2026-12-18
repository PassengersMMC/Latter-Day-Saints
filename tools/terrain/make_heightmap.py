"""Blockout heightmap for the Bentley Branch / Chapmanville valley (Unreal Landscape import).

The browser game's real scan covers only ~25 x 43 m (site.json `known` mask); the rest of its
100 x 110 m grid was extrapolated, and its mountains were a sine-noise ring. This script keeps the
scan heights at the centre and designs the valley around them:

  * Bentley Branch hollow running east (downhill ~8%, as the scan itself slopes) from the scan
  * Chapmanville on flat bottomland centred 420 m east (the browser game's town offset)
  * the Guyandotte entering from the south-west and bending east past the south of the town
  * a ridged Appalachian mountain mass (120-270 m above the bottomland) that the river valley
    and the hollow are carved into with smooth-min blends

Coordinates: browser (x, y-up, z) -> Unreal (X = x, Y = z, Z = y), metres here; Unreal uses cm.
Output: 2017 x 2017 px at 1 m/px (a valid Landscape size: 63 quads x 2 sections x 16 components),
16-bit PNG, Z scale 100 (1 unit = 1/128 m, range +-256 m), centred on the scan (world 0,0).

Usage: python tools/terrain/make_heightmap.py [out_dir]
"""
import base64
import json
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "SourceArt", "Terrain")
SITE = os.path.join(ROOT, "SourceArt", "BrowserGame", "site.json")

N = 2017            # pixels per side
RES = 1.0           # metres per pixel
HALF = (N - 1) / 2 * RES
TOWN_X, TOWN_Y = 420.0, 0.0       # town centre (browser TOWN.ox, oz)
TOWN_FLOOR = -30.0                # bottomland height relative to the scan
RIVER_Y = -95.0                   # river centreline (south of town; browser bank drops at z < -50)
RIVER_HALF_WIDTH = 28.0
RIVER_DEPTH = 4.0
SEED = 1863

rng = np.random.default_rng(SEED)
coords = (np.arange(N) * RES) - HALF
X, Y = np.meshgrid(coords, coords)  # rows = Y, columns = X


def fbm(octaves, base_cells, gain=0.5):
    """Smooth value-noise fBm in [-1, 1] built from upsampled random grids."""
    total = np.zeros((N, N), np.float32)
    amp, norm, cells = 1.0, 0.0, base_cells
    for _ in range(octaves):
        grid = rng.standard_normal((cells + 3, cells + 3)).astype(np.float32)
        layer = ndimage.zoom(grid, (N / cells, N / cells), order=3)[:N, :N]
        total += amp * layer / (np.abs(layer).max() + 1e-6)
        norm += amp
        amp *= gain
        cells *= 2
    return total / norm


def smoothstep(e0, e1, v):
    t = np.clip((v - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def ridged(octaves, base_cells, gain=0.55):
    """Ridged multifractal in [0, 1]: sharp crests, rounded hollows."""
    total = np.zeros((N, N), np.float32)
    amp, norm, cells = 1.0, 0.0, base_cells
    for _ in range(octaves):
        grid = rng.standard_normal((cells + 3, cells + 3)).astype(np.float32)
        layer = ndimage.zoom(grid, (N / cells, N / cells), order=3)[:N, :N]
        layer = layer / (np.abs(layer).max() + 1e-6)
        total += amp * (1 - np.abs(layer)) ** 2
        norm += amp
        amp *= gain
        cells *= 2
    return total / norm


def seg_dist(px, py, pts):
    """Distance from every pixel to a polyline, and the 0..1 position along it."""
    best = np.full(px.shape, np.inf, np.float32)
    along = np.zeros(px.shape, np.float32)
    lengths = [np.hypot(*(np.subtract(pts[i + 1], pts[i]))) for i in range(len(pts) - 1)]
    total, run = sum(lengths), 0.0
    for i in range(len(pts) - 1):
        (ax, ay), (bx, by) = pts[i], pts[i + 1]
        dx, dy = bx - ax, by - ay
        t = np.clip(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0, 1)
        d = np.hypot(px - (ax + t * dx), py - (ay + t * dy))
        closer = d < best
        best = np.where(closer, d, best)
        along = np.where(closer, (run + t * lengths[i]) / total, along)
        run += lengths[i]
    return best, along


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


# domain warp so nothing runs ruler-straight
warp_x = 60 * fbm(3, 5)
warp_y = 60 * fbm(3, 5)
WX, WY = X + warp_x, Y + warp_y

# --- the mountain mass: ridged Appalachian country, 120-260 m above the bottomland ------------
ridge_noise = ridged(5, 4, gain=0.5)
mass = TOWN_FLOOR + 110 + 160 * ridge_noise + 25 * fbm(3, 3)

# --- Guyandotte valley: river enters from the south-west, bends east past the town ------------
river_pts = [(-200, -1100), (40, -420), (190, -150), (330, -95), (520, -105), (760, -60), (1100, -140)]
d_river, along_river = seg_dist(WX * 0.3 + X * 0.7, WY * 0.3 + Y * 0.7, river_pts)
d_river = ndimage.gaussian_filter(d_river, 12)
river_floor = TOWN_FLOOR + 4.0 * (1 - along_river) - 1.0     # falls gently downstream
valley_half = 130.0 + 90.0 * smoothstep(0.35, 0.55, along_river)  # broad bottomland at the town
valley = river_floor + 0.5 * np.clip(d_river - valley_half, 0, None) ** 1.12

# --- Bentley Branch hollow: from the scan east to the river, and up to its head in the west ----
hollow_pts = [(-520, 60), (-260, 20), (0, 0), (180, -15), (330, -40)]
d_hollow, along_hollow = seg_dist(WX * 0.5 + X * 0.5, WY * 0.5 + Y * 0.5, hollow_pts)
d_hollow = ndimage.gaussian_filter(d_hollow, 6)
x_on = np.interp(along_hollow, [0, 0.31, 0.6, 1.0], [-520, -260, 0, 330])
hollow_floor = np.where(x_on < 0, -0.10 * x_on, -0.078 * x_on)  # 10% up to the head, 8% down to the river
hollow_floor = np.maximum(hollow_floor, TOWN_FLOOR)
hollow_half = 22.0 + 25.0 * smoothstep(0.6, 1.0, along_hollow)
hollow = hollow_floor + 0.55 * np.clip(d_hollow - hollow_half, 0, None) ** 1.1

carved = smin(valley, hollow, 25.0)
height = smin(mass, carved, 35.0)
# spurs and side gullies run down the carved slopes: reuse the ridge pattern, fading out on the flats
above = height - np.minimum(river_floor, hollow_floor)
height += (ridge_noise - ridge_noise.mean()) * 90 * smoothstep(4, 70, above) * smoothstep(0, 20, mass - height)
height += 0.8 * fbm(5, 120) * smoothstep(3, 30, above)

# --- town terrace: dead flat where the streets go --------------------------------------------
town_mask = np.exp(-(((X - TOWN_X) / 95) ** 4 + ((Y - TOWN_Y - 5) / 80) ** 4))
height = height * (1 - town_mask) + TOWN_FLOOR * town_mask

# --- river channel ----------------------------------------------------------------------------
river_c_d, _ = seg_dist(X, Y, river_pts)
bed = river_floor - 2.5 - RIVER_DEPTH * (1 - (river_c_d / RIVER_HALF_WIDTH) ** 2).clip(0, 1)
bank = smoothstep(RIVER_HALF_WIDTH, RIVER_HALF_WIDTH + 25, river_c_d)
height = np.minimum(height, height * bank + bed * (1 - bank))

# --- the scan: exact heights where it was captured, feathered into the blockout ----------------
g = json.load(open(SITE))["grid"]
H = np.frombuffer(base64.b64decode(g["h"]), dtype="<i2").astype(np.float32).reshape(g["nx"], g["nz"]) / 100
known = np.unpackbits(np.frombuffer(base64.b64decode(g["known"]), dtype=np.uint8))[: g["nx"] * g["nz"]]
known = known.reshape(g["nx"], g["nz"]).astype(np.float32)
# H is [x index, z index] at 0.5 m; resample onto the 1 m landscape grid (rows = Y = z, cols = X = x)
sx = (X - g["x0"]) / g["cs"] - 0.5
sz = (Y - g["z0"]) / g["cs"] - 0.5
inside = (sx >= 0) & (sx <= g["nx"] - 1) & (sz >= 0) & (sz <= g["nz"] - 1)
scan_h = ndimage.map_coordinates(H, [sx, sz], order=1, mode="nearest")
scan_w = ndimage.map_coordinates(ndimage.gaussian_filter(known, 6) * 1.4, [sx, sz], order=1, mode="constant").clip(0, 1)
scan_w = np.where(inside, scan_w, 0)
# shift the blockout so it meets the scan without a step
offset = np.average(scan_h - height, weights=scan_w + 1e-9)
height = height + offset * np.exp(-((X / 160) ** 2 + (Y / 160) ** 2))
height = height * (1 - scan_w) + scan_h * scan_w

# --- encode -----------------------------------------------------------------------------------
Z_SCALE = 100.0                     # Landscape actor Z scale
units_per_m = 128.0 * 100.0 / Z_SCALE
z_offset = float(np.round((height.min() + height.max()) / 2))   # Landscape actor sits at this height
raw = np.round(32768 + (height - z_offset) * units_per_m)
if raw.min() < 0 or raw.max() > 65535:
    raise SystemExit(f"height out of range: {height.min():.1f}..{height.max():.1f} m")
os.makedirs(OUT, exist_ok=True)
png = os.path.join(OUT, "bentley_valley_2017.png")
Image.fromarray(raw.astype(np.uint16)).save(png)

gy, gx = np.gradient(height, RES)
nrm = np.dstack([-gx, -gy, np.ones_like(gx)])
nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
sun = np.array([-0.5, -0.6, 0.62]); sun /= np.linalg.norm(sun)
shade = np.clip(nrm @ sun, 0, 1)
t = ((height - height.min()) / np.ptp(height))[..., None]
low, high = np.array([86, 104, 62]), np.array([196, 186, 160])
rgb = (low * (1 - t) + high * t) * (0.35 + 0.75 * shade[..., None])
rgb[(river_c_d < RIVER_HALF_WIDTH)] = [60, 80, 110]
Image.fromarray(rgb.clip(0, 255).astype(np.uint8)).resize((1024, 1024), Image.LANCZOS).save(
    os.path.join(OUT, "bentley_valley_preview.png"))

meta = {
    "heightmap": os.path.basename(png),
    "size_px": N,
    "metres_per_px": RES,
    "landscape_scale_cm": [RES * 100, RES * 100, Z_SCALE],
    "landscape_location_cm": [-HALF * 100, -HALF * 100, z_offset * 100],
    "height_range_m": [float(height.min()), float(height.max())],
    "scan_origin_world_cm": [0, 0, 0],
    "town_centre_world_cm": [TOWN_X * 100, TOWN_Y * 100, TOWN_FLOOR * 100],
    "river_polyline_m": river_pts,
    "hollow_polyline_m": hollow_pts,
    "landscape_components": "2017 px = 16 x 16 components, 2 x 2 sections, 63 quads per section",
    "seed": SEED,
    "note": "Blockout. Rows are Unreal +Y (browser z), columns Unreal +X (browser x).",
}
json.dump(meta, open(os.path.join(OUT, "bentley_valley.json"), "w"), indent=2)
print(json.dumps(meta, indent=2))
