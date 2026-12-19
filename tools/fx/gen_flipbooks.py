"""Procedural flipbook generator for the weapon FX (numpy + scipy + PIL), run offline:

  python tools/fx/gen_flipbooks.py [fireball] [smoke] [dust] [lick] [--preview]

Writes 8x8 sheets (row-major, frame 0 top-left) to tools/fx/out/*.png; tools/unreal/build_fx_assets.py imports them to /Game/FX/Flipbooks.
  T_FX_Fireball_8x8  2048^2  RGB = premultiplied emission (sRGB-encoded, LDR; the material multiplies it up), A = opacity (1 - transmittance)
  T_FX_Smoke_8x8     2048^2  R,G = surface normal xy (0.5 = 0) from the density gradient, B = thickness, A = opacity   (lit in the material)
  T_FX_Dust_8x8      1024^2  same packing as the smoke (a fast ground burst)
  T_FX_Lick_8x8      1024^2  RGB premultiplied emission, A opacity: a vertical tongue of flame, base at the bottom, tip up
The volumes are ray-marched through FFT-synthesised fbm noise: density = billowing sphere eroded by noise, a temperature ramp for fire.
"""
import os
import sys
from multiprocessing import Pool

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
GRID = 8
_VOL = {}


def fbm_volume(n, slope, seed, cutoff):
    rng = np.random.default_rng(seed)
    f = np.fft.fftfreq(n)
    k = np.sqrt(f[:, None, None] ** 2 + f[None, :, None] ** 2 + f[None, None, :] ** 2)
    k[0, 0, 0] = 1.0
    spec = np.fft.fftn(rng.standard_normal((n, n, n))) * k ** (-slope)
    spec[0, 0, 0] = 0
    spec[(k * n) > cutoff] = 0   # band-limit so a pixel never steps over a whole feature (no sandy speckle)
    v = np.real(np.fft.ifftn(spec))
    v = (v - v.mean()) / v.std()
    return np.clip(0.5 + 0.2 * v, 0, 1).astype(np.float32)


def vols():
    if not _VOL:
        _VOL["lo"] = fbm_volume(96, 1.5, 11, 12)    # billows
        _VOL["hi"] = fbm_volume(96, 1.2, 23, 21)   # detail
    return _VOL


_ROT = {}


def rot(i):
    if i not in _ROT:
        q, _ = np.linalg.qr(np.random.default_rng(100 + i).standard_normal((3, 3)))
        _ROT[i] = q.astype(np.float32)
    return _ROT[i]


def noise(name, x, y, z, ri=0):
    if ri:
        m = rot(ri)
        x, y, z = (m[0, 0] * x + m[0, 1] * y + m[0, 2] * z), (m[1, 0] * x + m[1, 1] * y + m[1, 2] * z), (m[2, 0] * x + m[2, 1] * y + m[2, 2] * z)
    v = vols()[name]
    n = v.shape[0]
    c = np.stack([x.ravel(), y.ravel(), z.ravel()]) * n
    return map_coordinates(v, c, order=1, mode="grid-wrap").reshape(x.shape)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def ramp(T):
    """Temperature 0..1 -> linear colour (0..1): soot, deep red, orange, yellow, white."""
    stops = [0.0, 0.12, 0.3, 0.5, 0.72, 0.9, 1.0]
    cols = np.array([[0.0, 0.0, 0.0], [0.03, 0.003, 0.0], [0.26, 0.026, 0.0], [0.95, 0.24, 0.01],
                     [1.0, 0.55, 0.08], [1.0, 0.85, 0.4], [1.0, 0.97, 0.85]], dtype=np.float32)
    T = np.clip(T, 0, 1)
    return np.stack([np.interp(T, stops, cols[:, i]) for i in range(3)], -1).astype(np.float32)


def srgb(lin):
    lin = np.clip(lin, 0, 1)
    return np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(lin, 1 / 2.4) - 0.055)


def grid(N):
    ax = (np.arange(N) + 0.5) / N * 2 - 1
    X, Y = np.meshgrid(ax, -ax)   # row 0 = top = +y
    return X.astype(np.float32), Y.astype(np.float32)


# ------------------------------------------------------------------ fireball

def fireball_frame(args):
    i, N, nz, nframes = args
    t = i / (nframes - 1)
    X, Y = grid(N)
    R = 0.2 + 0.33 * (1 - np.exp(-6.0 * t))
    cy = -0.05 + 0.1 * t
    erode = 1.6 * smoothstep(0.28, 0.9, t) ** 1.2
    heat = 1.1 * np.exp(-2.3 * max(0.0, t - 0.12))
    acc = np.zeros((N, N, 3), np.float32)
    tr = np.ones((N, N), np.float32)
    zs = (np.arange(nz) + 0.5) / nz * 2 - 1
    dz = 2.0 / nz
    for z in zs:
        px, py, pz = X, (Y - cy) * 0.95, np.full_like(X, z)
        r = np.sqrt(px * px + py * py + pz * pz) / R
        qx, qy, qz = px / R, py / R, pz / R
        rise = 0.7 * t
        w = noise("lo", qx * 0.3 + 3.1, qy * 0.3 - rise * 0.3, qz * 0.3 + 1.7)
        n1 = noise("lo", qx * 0.55 + w * 0.9, qy * 0.55 - rise * 0.4, qz * 0.55 + w * 0.7 + 9.0, 1)
        n2 = noise("hi", qx * 0.95 + 5.0, qy * 0.95 - rise * 0.9, qz * 0.95 + 2.0, 2)
        n3 = noise("hi", qx * 1.6 + 1.0, qy * 1.6 - rise * 1.3, qz * 1.6 + 7.0, 3)
        n1 = np.clip(0.5 + (n1 - 0.5) * 1.7, 0, 1)
        n = 0.6 * n1 + 0.3 * n2 + 0.1 * n3
        f = (1.0 - r) + (n - 0.5) * 1.9 - erode
        d = smoothstep(0.0, 0.26, f)
        T = heat * np.clip(0.56 + 1.0 * (1 - r) + (n3 - 0.5) * 0.9 + (n2 - 0.5) * 0.6 + (0.5 - n1) * 0.5, 0, 1)
        col = ramp(T) * (np.clip(T, 0, 1) ** 1.1 * 1.2 + 0.1)[..., None]
        sigma = d * 16.0
        a = 1 - np.exp(-sigma * dz)
        acc += (tr * a)[..., None] * col
        tr *= 1 - a
    alpha = 1 - tr
    # white-hot flash on the first frames
    if t < 0.12:
        k = (1 - t / 0.12) ** 1.5
        acc += (alpha * k)[..., None] * np.array([1.0, 0.95, 0.8], np.float32) * 0.5
    return i, np.concatenate([srgb(np.clip(acc, 0, 1)), np.clip(alpha, 0, 1)[..., None]], -1)


# ------------------------------------------------------------------ smoke / dust

def smoke_frame(args):
    i, N, nz, nframes, P = args
    t = i / (nframes - 1)
    X, Y = grid(N)
    R = P["r0"] + (P["r1"] - P["r0"]) * (1 - np.exp(-P["grow"] * t)) / (1 - np.exp(-P["grow"]))
    cy = P["cy0"] + P["rise"] * t
    erode = P["erode"] * smoothstep(P["e0"], 1.0, t) ** P["ep"]
    dens = np.zeros((nz, N, N), np.float32)
    zs = (np.arange(nz) + 0.5) / nz * 2 - 1
    for k, z in enumerate(zs):
        px, py, pz = X, (Y - cy) / P["ay"], np.full_like(X, z)
        px = px / P["ax"]
        r = np.sqrt(px * px + py * py + pz * pz) / R
        qx, qy, qz = px / R, py / R, pz / R
        sc = P["scale"]
        w = noise("lo", qx * 0.3 + 1.3, qy * 0.3 - t * 0.2, qz * 0.3 + 5.1)
        n1 = noise("lo", qx * 0.6 * sc + w * 0.9, qy * 0.6 * sc - t * 0.25, qz * 0.6 * sc + w * 0.6 + 4.0, 1)
        n2 = noise("hi", qx * 1.1 * sc + 3.0, qy * 1.1 * sc - t * 0.4, qz * 1.1 * sc + 8.0, 2)
        n3 = noise("hi", qx * 1.7 * sc + 6.0, qy * 1.7 * sc - t * 0.6, qz * 1.7 * sc + 1.0, 3)
        n = 0.65 * n1 + 0.28 * n2 + 0.07 * n3
        f = (1.0 - r) + (n - 0.5) * P["bump"] - erode
        dens[k] = smoothstep(0.0, P["soft"], f)
    dens = gaussian_filter(dens, (0.8, N / 128.0 * 1.4, N / 128.0 * 1.4))
    gz, gy, gx = np.gradient(dens)
    gy = -gy   # rows go down
    tr = np.ones((N, N), np.float32)
    nacc = np.zeros((N, N, 3), np.float32)
    dacc = np.zeros((N, N), np.float32)
    dz = 2.0 / nz
    for k in range(nz):
        d = dens[k]
        a = 1 - np.exp(-d * P["k"] * dz)
        w = tr * a
        nacc[..., 0] += w * (-gx[k])
        nacc[..., 1] += w * (-gy[k])
        nacc[..., 2] += w * gz[k]
        dacc += w * d
        tr *= 1 - a
    alpha = np.clip(1 - tr, 0, 1)
    nrm = np.linalg.norm(nacc, axis=-1, keepdims=True)
    nv = np.where(nrm > 1e-6, nacc / np.maximum(nrm, 1e-6), 0.0)
    nv[..., 2] = np.abs(nv[..., 2])
    nv = nv / np.maximum(np.linalg.norm(nv, axis=-1, keepdims=True), 1e-6)
    thick = np.clip(dacc / np.maximum(alpha, 1e-4), 0, 1)
    # the normal of a pixel with almost no density is meaningless: relax it to flat
    flat = np.clip(alpha * 6.0, 0, 1)[..., None]
    nx = nv[..., 0:1] * flat
    ny = nv[..., 1:2] * flat
    out = np.concatenate([nx * 0.5 + 0.5, ny * 0.5 + 0.5, thick[..., None], alpha[..., None]], -1)
    return i, out


SMOKE = dict(r0=0.22, r1=0.56, grow=2.2, cy0=-0.12, rise=0.22, ax=1.0, ay=1.0, erode=1.45, e0=0.45, ep=1.2, scale=1.0, bump=1.9, soft=0.45, k=11.0)
DUST = dict(r0=0.14, r1=0.62, grow=5.5, cy0=-0.3, rise=0.14, ax=1.45, ay=0.72, erode=1.5, e0=0.3, ep=1.0, scale=1.0, bump=1.7, soft=0.45, k=9.0)


# ------------------------------------------------------------------ flame lick

def lick_frame(args):
    i, N, nz, nframes = args
    t = i / (nframes - 1)
    X, Y = grid(N)
    s = (Y + 0.96) / 1.92
    Ht = (0.35 + 0.65 * smoothstep(0.0, 0.3, t)) * (1.0 - 0.45 * smoothstep(0.65, 1.0, t))
    sp = s / Ht
    acc = np.zeros((N, N, 3), np.float32)
    tr = np.ones((N, N), np.float32)
    dz = 2.0 / nz
    heat = 1.0 - 0.55 * smoothstep(0.6, 1.0, t)
    for z in (np.arange(nz) + 0.5) / nz * 2 - 1:
        zz = np.full_like(X, z * 0.6)
        scroll = t * 2.4
        sway = (noise("lo", X * 0 + 0.3, s * 1.1 - scroll * 0.5, zz + 2.0) - 0.5) * 0.9
        dx = sway * np.clip(sp, 0, 1.2) ** 1.4
        w = 0.34 * np.clip(1 - np.clip(sp, 0, 1) ** 1.7, 0, 1) ** 0.8 * (0.8 + 0.2 * np.sin(np.clip(sp, 0, 1) * 3.0))
        rel = 1 - np.abs(X - dx) / np.maximum(w, 1e-3)
        n = noise("hi", X * 1.9 + 3.0, s * 2.6 - scroll, zz + 5.0)
        n2 = noise("hi", X * 4.5 + 1.0, s * 5.5 - scroll * 1.6, zz + 8.0)
        f = rel + (n - 0.5) * 1.1 * (0.25 + np.clip(sp, 0, 1.2)) + (n2 - 0.5) * 0.35
        d = smoothstep(0.0, 0.5, f) * (sp < 1.0) * smoothstep(0.0, 0.06, s)
        T = heat * np.clip((1 - np.clip(sp, 0, 1) ** 0.8) * (0.45 + 0.65 * np.clip(rel, 0, 1)) + (n2 - 0.5) * 0.3 + 0.12, 0, 1)
        col = ramp(T * 0.95) * (np.clip(T, 0, 1) ** 0.9 * 1.15 + 0.08)[..., None]
        a = 1 - np.exp(-d * 9.0 * dz)
        acc += (tr * a)[..., None] * col
        tr *= 1 - a
    alpha = np.clip(1 - tr, 0, 1)
    return i, np.concatenate([srgb(np.clip(acc, 0, 1)), alpha[..., None]], -1)


# ------------------------------------------------------------------ sheets

def assemble(frames, N):
    S = GRID * N
    img = np.zeros((S, S, 4), np.float32)
    for i, f in frames:
        r, c = divmod(i, GRID)
        img[r * N:(r + 1) * N, c * N:(c + 1) * N] = f
    return (np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)


def build(name, fn, args, N):
    n = GRID * GRID
    with Pool(max(1, min(os.cpu_count() or 2, 10))) as pool:
        frames = pool.map(fn, [(i,) + args for i in range(n)])
    img = assemble(frames, N)
    path = os.path.join(OUT, name + ".png")
    Image.fromarray(img, "RGBA").save(path, optimize=True)
    print("wrote", path, img.shape, flush=True)
    return img


def preview(name, img, over):
    """A few frames composited over a backdrop (premultiplied for the fire sheets) for a quick look."""
    N = img.shape[0] // GRID
    pick = [0, 3, 7, 12, 20, 30, 42, 55]
    tiles = []
    for i in pick:
        r, c = divmod(i, GRID)
        f = img[r * N:(r + 1) * N, c * N:(c + 1) * N].astype(np.float32) / 255
        bg = np.array(over, np.float32)
        if name.startswith("T_FX_Fire") or name.startswith("T_FX_Lick"):
            lin = np.where(f[..., :3] <= 0.04045, f[..., :3] / 12.92, ((f[..., :3] + 0.055) / 1.055) ** 2.4) * 2.2
            rgb = lin + bg * (1 - f[..., 3:4])
            rgb = srgb(rgb / (1 + rgb * 0.25) * 1.2)
        else:
            L = np.array([-0.5, 0.6, 0.62], np.float32)
            L /= np.linalg.norm(L)
            nx, ny = f[..., 0] * 2 - 1, f[..., 1] * 2 - 1
            nzv = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0, 1))
            ndl = np.clip(nx * L[0] + ny * L[1] + nzv * L[2], 0, 1)
            shade = (0.28 + 0.85 * ndl) * (1 - 0.4 * f[..., 2])
            rgb = bg * (1 - f[..., 3:4]) + (shade[..., None] * np.array([0.9, 0.88, 0.85], np.float32)) * f[..., 3:4]
        tiles.append(np.clip(rgb, 0, 1))
    row1 = np.concatenate(tiles[:4], 1)
    row2 = np.concatenate(tiles[4:], 1)
    out = (np.concatenate([row1, row2], 0) * 255).astype(np.uint8)
    Image.fromarray(out[..., :3]).save(os.path.join(OUT, name + "_preview.png"))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    what = [a for a in sys.argv[1:] if not a.startswith("--")] or ["fireball", "smoke", "dust", "lick"]
    prev = "--preview" in sys.argv
    sky = (0.25, 0.4, 0.7)
    if "fireball" in what:
        img = build("T_FX_Fireball_8x8", fireball_frame, (256, 48, 64), 256)
        if prev: preview("T_FX_Fireball_8x8", img, sky)
    if "smoke" in what:
        img = build("T_FX_Smoke_8x8", smoke_frame, (256, 48, 64, SMOKE), 256)
        if prev: preview("T_FX_Smoke_8x8", img, sky)
    if "dust" in what:
        img = build("T_FX_Dust_8x8", smoke_frame, (128, 32, 64, DUST), 128)
        if prev: preview("T_FX_Dust_8x8", img, sky)
    if "lick" in what:
        img = build("T_FX_Lick_8x8", lick_frame, (128, 8, 64), 128)
        if prev: preview("T_FX_Lick_8x8", img, sky)
