"""Scatter ground cover (grass, weeds, ferns, bushes, rocks) over the valley heightmap and write Data/ground_cover.json.

    python tools/data/scatter_ground_cover.py            # needs numpy, PIL, scipy; deterministic (seeded)

Everything is computed outside Unreal from SourceArt/Terrain/bentley_valley_2017.png (height, slope) and
bentley_valley.json (river_polyline_m, hollow_polyline_m). Coordinates follow the landscape: pixel (col,row) is world
X = -100800 + col*100, Y = -100800 + row*100 (cm); height z = 10200 + (v - 32768)/128*100 cm. Browser (x, z) metres is
Unreal (X, Y) in metres, so a browser coordinate and a map coordinate agree.

Masks mirror /Game/Materials/Landscape/M_ValleyGround: rock past ~25-35 degrees (no grass there), forest floor above 25 m,
mud below -33 m (the river channel). Meadow grass sits on the valley floor, ferns/weeds/bushes in the woods; rocks on slopes
and along the banks. Density is weighted by "play" areas (the woods around the scan origin, the hollow between the scan and
the river, the meadow around the town) so the budget goes where players are; elsewhere it is thin. The town block and the
street approach are kept clear (the town's local frame is centred on (420, 0) m: its streets and houses live in about
x 338..502, z -80..68, and its main street runs along z = 12).

Output (Data/ground_cover.json):
  types: {name: {"count": n, "t": [x, y, z, pitch, yaw, roll, scale_xy, scale_z] * n}}   cm and degrees, UE rotator
  river: {"half_width_cm", "stations": [[x_cm, y_cm, water_level_cm], ...]}              the water ribbon's centre line
"""
import json
import os

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
TERRAIN = os.path.join(ROOT, "SourceArt", "Terrain")
OUT = os.path.join(ROOT, "Data", "ground_cover.json")
SEED = 20261218

# Instance budgets (the sum stays near ~120k for a 6 GB GTX 1660 Super). Every type is Nanite: the cost is per instance in the Nanite
# culling and visibility buffer passes, not triangles (grass is 36 triangles), so the counts are the lever. perf_valley.py measured the
# whole cover at about 2 ms at the spawn on High (grass alone 1 to 1.5 ms, 90k instances), and these budgets are 20% down on that.
BUDGET = {"grass_clump": 72000, "weeds": 18000, "fern": 20000, "bush": 5000, "rock": 6000}

info = json.load(open(os.path.join(TERRAIN, "bentley_valley.json")))
N = info["size_px"]
RAW = np.asarray(Image.open(os.path.join(TERRAIN, info["heightmap"])), dtype=np.float64)
assert RAW.shape == (N, N)
H = 102.0 + (RAW - 32768.0) / 128.0           # metres, [row=Y, col=X]
X0 = info["landscape_location_cm"][0] / 100.0  # -1008 m
RIVER = np.array(info["river_polyline_m"], float)
rng = np.random.default_rng(SEED)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def patch_noise(scale_m, seed):
    """Smooth noise in 0..1 with features about scale_m across."""
    r = np.random.default_rng(seed)
    cells = max(2, int(N / scale_m))
    g = r.standard_normal((cells + 3, cells + 3))
    v = ndimage.zoom(g, (N / cells, N / cells), order=3)[:N, :N]
    return np.clip(0.5 + 0.28 * (v - v.mean()) / v.std(), 0, 1)


def bilinear(a, x, y):
    """Sample grid a at world metres (x, y) -> value."""
    c = np.clip((x - X0), 0, N - 1.001)
    r = np.clip((y - X0), 0, N - 1.001)
    c0, r0 = np.floor(c).astype(int), np.floor(r).astype(int)
    fc, fr = c - c0, r - r0
    return (a[r0, c0] * (1 - fc) * (1 - fr) + a[r0, c0 + 1] * fc * (1 - fr)
            + a[r0 + 1, c0] * (1 - fc) * fr + a[r0 + 1, c0 + 1] * fc * fr)


# ---------------------------------------------------------------- terrain fields
gy, gx = np.gradient(H, 1.0)                    # rows = Y, cols = X
NX, NY, NZ = -gx, -gy, np.ones_like(gx)
nl = np.sqrt(NX ** 2 + NY ** 2 + NZ ** 2)
NX, NY, NZ = NX / nl, NY / nl, NZ / nl
SLOPE = np.degrees(np.arccos(NZ))
XS = X0 + np.arange(N)
XX, YY = np.meshgrid(XS, XS)                    # world metres

# ---------------------------------------------------------------- river centre line, bed and water level
def resample(poly, step):
    pts = [poly[0]]
    for a, b in zip(poly[:-1], poly[1:]):
        n = max(1, int(np.hypot(*(b - a)) / step))
        for i in range(1, n + 1):
            pts.append(a + (b - a) * i / n)
    return np.array(pts)


dense = resample(RIVER, 2.0)
inside = (np.abs(dense[:, 0]) < 1000) & (np.abs(dense[:, 1]) < 1000)
dense = dense[inside]
tan = np.gradient(dense, axis=0)
tan /= np.linalg.norm(tan, axis=1, keepdims=True)
nrm = np.stack([-tan[:, 1], tan[:, 0]], 1)
bed = np.full(len(dense), np.inf)
for off in np.arange(-5, 5.1, 1.0):             # the channel's deepest point across the line
    p = dense + nrm * off
    bed = np.minimum(bed, bilinear(H, p[:, 0], p[:, 1]))
k = 41                                          # 80 m moving average: the surface should not follow bed noise
pad = np.pad(bed, k // 2, mode="edge")
bed_s = np.convolve(pad, np.ones(k) / k, mode="valid")
LEVEL = bed_s + 1.4                             # water surface, metres
WATER_HALF = 30.0
river_tree = cKDTree(dense)
rd, ri = river_tree.query(np.stack([XX.ravel(), YY.ravel()], 1), workers=-1)
RIVER_D = rd.reshape(N, N)
RIVER_LEVEL = LEVEL[ri].reshape(N, N)
UNDER_WATER = (RIVER_D < WATER_HALF) & (H < RIVER_LEVEL + 0.7)   # water plus a wet margin

# ---------------------------------------------------------------- masks
ROCK = np.clip((0.86 - NZ) * 9, 0, 1)           # as the ground material
MUD = np.clip((-33.0 - H) / 2.5, 0, 1)
HI = smooth(25, 55, H)                          # forest floor
MEADOW = 1 - smooth(-27, -14, H)
WOOD = 1 - MEADOW

# keep-out: the town block with a margin, the street approach along z = 12, the player's own spot
town = (XX > 322) & (XX < 518) & (YY > -88) & (YY < 76)
street = (XX > 190) & (XX <= 322) & (np.abs(YY - 12) < 9)
KEEP_OUT = town | street | UNDER_WATER

# play weighting
d0 = np.hypot(XX, YY)
core = np.exp(-(d0 / 85.0) ** 2)
hol = np.array(info["hollow_polyline_m"], float)
hol = hol[hol[:, 0] >= 0]
hd = cKDTree(resample(hol, 3.0)).query(np.stack([XX.ravel(), YY.ravel()], 1), workers=-1)[0].reshape(N, N)
corridor = np.exp(-(hd / 45.0) ** 2) * 0.6
dx = np.maximum(np.maximum(322 - XX, XX - 518), 0)
dy = np.maximum(np.maximum(-88 - YY, YY - 76), 0)
ring = np.exp(-(np.hypot(dx, dy) / 60.0) ** 2) * 0.6
PLAY = 0.005 + 0.97 * np.maximum(np.maximum(core, np.maximum(corridor, ring)), 0.05 * np.exp(-(d0 / 450.0) ** 2))

n1, n2, n3 = patch_noise(18, 1), patch_noise(9, 2), patch_noise(40, 3)

grass_ok = (1 - ROCK) * (1 - MUD) * (1 - smooth(28, 42, SLOPE) * 0.5)
dens = {
    "grass_clump": 4.0 * (0.3 + 0.7 * n1) * (0.45 + 0.55 * MEADOW) * (1 - 0.85 * HI) * grass_ok * PLAY,
    "weeds": 0.85 * (0.2 + 0.8 * n2) * (0.5 + 0.5 * MEADOW) * (1 - 0.5 * HI) * grass_ok * PLAY,
    "fern": 0.95 * smooth(0.35, 0.65, n3) * (0.12 + 0.88 * WOOD) * (1 - ROCK * 0.6) * (1 - MUD) * PLAY,
    "bush": 0.14 * smooth(0.5, 0.75, n1) * (0.25 + 0.75 * WOOD) * (1 - ROCK) * (1 - MUD) * PLAY,
}
# Rocks: on slopes, plus along the banks (a band just above the water) and the odd fieldstone. Less play-weighted.
bank = (RIVER_D < 38) & (H > RIVER_LEVEL - 0.2) & (H < RIVER_LEVEL + 2.5)
dens["rock"] = (0.002 + 0.02 * smooth(14, 32, SLOPE) + 0.015 * bank) * (0.35 + 0.65 * PLAY) * (0.4 + 0.6 * n2)
for kk in dens:
    dens[kk] = np.where(KEEP_OUT, 0.0, dens[kk])
    if kk != "rock":
        dens[kk] = np.where(d0 < 1.5, 0.0, dens[kk])
    else:
        dens[kk] = np.where(H < RIVER_LEVEL + 0.1, 0.0, dens[kk])

# ---------------------------------------------------------------- draw instances
SCALE = {  # (xy lo, xy hi, z jitter, tilt alignment to the slope, sink in cm per unit scale)
    "grass_clump": (0.65, 1.3, 0.2, 0.7, 2.0),
    "weeds": (0.7, 1.25, 0.2, 0.6, 2.0),
    "fern": (0.75, 1.5, 0.15, 0.5, 1.0),
    "bush": (0.6, 1.25, 0.15, 0.25, 4.0),
    "rock": (0.35, 2.2, 0.35, 0.9, 12.0),
}


def build_rotations(nx, ny, nz, align, rnd):
    up = np.stack([nx * align, ny * align, 1 - align + nz * align], 1)
    up += rnd.normal(0, 0.03, up.shape)         # a little random lean
    up /= np.linalg.norm(up, axis=1, keepdims=True)
    f0 = np.stack([np.ones(len(up)), np.zeros(len(up)), np.zeros(len(up))], 1)
    f0 -= up * np.sum(f0 * up, 1, keepdims=True)
    f0 /= np.linalg.norm(f0, axis=1, keepdims=True)
    th = rnd.uniform(0, 2 * np.pi, len(up))     # yaw about the local up
    f = f0 * np.cos(th)[:, None] + np.cross(up, f0) * np.sin(th)[:, None]
    y_ax = np.cross(up, f)
    pitch = np.degrees(np.arcsin(np.clip(f[:, 2], -1, 1)))
    yaw = np.degrees(np.arctan2(f[:, 1], f[:, 0]))
    roll = np.degrees(np.arctan2(-y_ax[:, 2], up[:, 2]))   # FRotationMatrix: Y.z = -sin(roll)cos(pitch), Z.z = cos(roll)cos(pitch)
    return pitch, yaw, roll


out = {"types": {}}
total = 0
for ti, (name, d) in enumerate(dens.items()):
    rnd = np.random.default_rng(SEED + 100 + ti)
    s = d.sum()
    scale = min(1.0, BUDGET[name] / s)           # thin the whole field if it is over budget
    cnt = rnd.poisson(d * scale)
    idx = np.repeat(np.arange(N * N), cnt.ravel())
    r, c = np.divmod(idx, N)
    x = XS[c] + rnd.random(len(idx)) - 0.5       # cell is centred on the pixel
    y = XS[r] + rnd.random(len(idx)) - 0.5
    z = bilinear(H, x, y)
    nxs, nys, nzs = bilinear(NX, x, y), bilinear(NY, x, y), bilinear(NZ, x, y)
    lo, hi, zj, align, sink = SCALE[name]
    sxy = rnd.uniform(lo, hi, len(x))
    if name != "rock":
        sxy *= 0.85 + 0.3 * (0.5 * MEADOW[r, c] + 0.5)   # slightly taller/fuller on the meadow
    sz = sxy * rnd.uniform(1 - zj, 1 + zj, len(x))
    pitch, yaw, roll = build_rotations(nxs, nys, nzs, align, rnd)
    zc = (z * 100.0) - sink * sxy
    arr = np.stack([x * 100.0, y * 100.0, zc, pitch, yaw, roll, sxy, sz], 1)
    # round to keep the file small
    arr[:, :3] = np.round(arr[:, :3], 0)
    arr[:, 3:6] = np.round(arr[:, 3:6], 1)
    arr[:, 6:] = np.round(arr[:, 6:], 3)
    out["types"][name] = {"count": int(len(arr)), "t": arr.ravel().tolist()}
    total += len(arr)
    print(f"{name:12s} density sum {s:9.0f} (scale {scale:.2f}) -> {len(arr)} instances")
print("total", total)
for name, v in out["types"].items():
    t = np.array(v["t"]).reshape(-1, 8)
    dd = np.hypot(t[:, 0], t[:, 1]) / 100
    print(f"  {name:12s} within 60 m of origin {int((dd < 60).sum()):6d}  within 30 m {int((dd < 30).sum()):6d}")

stations = dense[::4]            # every 8 m
sidx = river_tree.query(stations)[1]
out["river"] = {"half_width_cm": WATER_HALF * 100.0,
                "stations": [[round(float(p[0] * 100)), round(float(p[1] * 100)), round(float(LEVEL[i] * 100))]
                             for p, i in zip(stations, sidx)]}
print("river stations", len(stations), "level range m", LEVEL.min(), LEVEL.max())
json.dump(out, open(OUT, "w"), separators=(",", ":"))
print("wrote", OUT, os.path.getsize(OUT) // 1024, "KB")
