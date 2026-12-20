"""Pack the tree impostor captures into atlases (step 2 of 3; see tools/unreal/bake_tree_impostors.py).

    python tools/art/impostor_atlas.py

Reads Saved/Impostors/<sp>_c<k> (PNG base colour) and <sp>_n<k> (EXR, half RGBA world normal, ZIP) for each species and writes
Saved/Impostors/T_Imp_<sp>_C.png (RGB base colour, A coverage) and T_Imp_<sp>_N.png (tree-space normal * 0.5 + 0.5), FRAMES frames in a
COLS x ROWS grid, each frame half the capture size. Coverage comes from the normal capture (no geometry = zero normal). The normal is
bent toward a crown sphere (a lone leaf card's normal makes a noisy, flat-looking crown at a distance), and colour is bled into the
empty texels so mips don't darken the edges.
"""
import json
import math
import os
import struct
import sys
import zlib

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DIR = os.path.join(ROOT, "Saved", "Impostors")
COLS, ROWS = 8, 1   # one row: a frame has no neighbour above or below, so distant mips never pull a trunk into the next frame
BEND = 0.55   # 0 = captured normals, 1 = crown sphere


def read_exr_half_zip(path):
    """Minimal OpenEXR reader: scanline, HALF channels, ZIP (16 lines) or ZIPS/none. Returns {channel: HxW float32}."""
    d = open(path, "rb").read()
    assert d[:4] == b"\x76\x2f\x31\x01", "not EXR"
    i = 8
    chans, comp, dw = [], 0, None
    while d[i] != 0:
        j = d.index(b"\0", i); name = d[i:j].decode(); i = j + 1
        j = d.index(b"\0", i); typ = d[i:j].decode(); i = j + 1
        size = struct.unpack_from("<i", d, i)[0]; i += 4
        val = d[i:i + size]; i += size
        if name == "channels":
            k = 0
            while val[k] != 0:
                e = val.index(b"\0", k); cn = val[k:e].decode(); k = e + 1
                pt = struct.unpack_from("<i", val, k)[0]; k += 16
                chans.append((cn, pt))
        elif name == "compression":
            comp = val[0]
        elif name == "dataWindow":
            dw = struct.unpack("<4i", val)
    i += 1
    w, h = dw[2] - dw[0] + 1, dw[3] - dw[1] + 1
    lines = {0: 1, 2: 1, 3: 16}[comp]
    nblocks = (h + lines - 1) // lines
    offs = struct.unpack_from(f"<{nblocks}Q", d, i)
    assert all(p == 1 for _, p in chans), "only HALF channels"
    out = {c: np.zeros((h, w), np.float32) for c, _ in chans}
    for o in offs:
        y, n = struct.unpack_from("<ii", d, o)
        raw = d[o + 8:o + 8 + n]
        nl = min(lines, h - (y - dw[1]))
        expect = nl * w * 2 * len(chans)
        if comp in (2, 3) and n < expect:
            t = np.frombuffer(zlib.decompress(raw), np.uint8).astype(np.int32)
            t = (np.cumsum(t - 128) + 128 + 0) & 0xFF  # undo predictor: t[i] = t[i-1] + t[i] - 128 (first byte kept)
            t[0] = np.frombuffer(zlib.decompress(raw), np.uint8)[0]
            t = t.astype(np.uint8)
            half = (len(t) + 1) // 2
            b = np.empty(len(t), np.uint8)
            b[0::2] = t[:half]
            b[1::2] = t[half:]
        else:
            b = np.frombuffer(raw, np.uint8)
        px = b.view("<f2").astype(np.float32).reshape(nl, len(chans), w)
        r0 = y - dw[1]
        for ci, (c, _) in enumerate(chans):
            out[c][r0:r0 + nl] = px[:, ci, :]
    return out


def bleed(rgb, mask, steps=24):
    """Push colour outwards into the empty texels (average of filled neighbours), so mip filtering keeps edge colours."""
    rgb = rgb.copy()
    m = mask.copy()
    for _ in range(steps):
        acc = np.zeros_like(rgb)
        cnt = np.zeros(m.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            acc += np.roll(np.roll(rgb * m[..., None], dy, 0), dx, 1)
            cnt += np.roll(np.roll(m, dy, 0), dx, 1)
        grow = (cnt > 0) & (m == 0)
        rgb[grow] = acc[grow] / cnt[grow][:, None]
        m = np.where(grow, 1.0, m)
    rgb[m == 0] = rgb[m > 0].mean(0)
    return rgb


def species(sp):
    meta = json.load(open(os.path.join(DIR, f"{sp}.json")))
    frames, res = meta["frames"], meta["res"]
    half = res // 2
    col_atlas = np.zeros((ROWS * half, COLS * half, 4), np.float32)
    nrm_atlas = np.zeros((ROWS * half, COLS * half, 3), np.float32)
    size, bottom = meta["size_cm"], meta["bottom_cm"]
    for k in range(frames):
        c = np.asarray(Image.open(os.path.join(DIR, f"{sp}_c{k}")).convert("RGB"), np.float32) / 255.0
        e = read_exr_half_zip(os.path.join(DIR, f"{sp}_n{k}"))
        n = np.stack([e["R"], e["G"], e["B"]], -1)
        ln = np.linalg.norm(n, axis=-1)
        if k == 0:
            print(sp, "normal range", float(n.min()), float(n.max()), "len", float(ln[ln > 0.1].mean()) if (ln > 0.1).any() else 0)
        mask = (ln > 0.3).astype(np.float32)
        n = n / np.maximum(ln, 1e-4)[..., None]
        # crown sphere normal: camera k sits at azimuth k*360/F looking back at the trunk; image x is camera right, y is down
        az = math.radians(k * 360.0 / frames)
        view = np.array([math.cos(az), math.sin(az), 0.0])
        right = np.array([math.sin(az), -math.cos(az), 0.0])
        ys, xs = np.mgrid[0:res, 0:res].astype(np.float32)
        u = (xs + 0.5) / res - 0.5          # -0.5..0.5 across the frame
        zc = (1 - (ys + 0.5) / res) * size + bottom          # height of the texel, cm above the mesh origin
        cov = mask > 0
        rows_any = np.where(cov.any(1))[0]
        top = (1 - (rows_any.min() + 0.5) / res) * size + bottom if len(rows_any) else size
        crown_mid = bottom + (top - bottom) * 0.62
        crown_r = max((top - bottom) * 0.45, 1.0)
        sx = u * size / crown_r
        sy = (zc - crown_mid) / crown_r
        sz = np.sqrt(np.clip(1 - sx * sx - sy * sy, 0.0, 1.0))
        sph = sx[..., None] * right + sy[..., None] * np.array([0, 0, 1.0]) + sz[..., None] * view
        sph /= np.maximum(np.linalg.norm(sph, axis=-1), 1e-4)[..., None]
        nb = n * (1 - BEND) + sph * BEND
        nb /= np.maximum(np.linalg.norm(nb, axis=-1), 1e-4)[..., None]
        c = bleed(c, mask)
        nb = bleed(nb, mask)
        # half size (box filter), coverage averaged so the alpha edge is soft
        def down(a):
            return a.reshape(half, 2, half, 2, *a.shape[2:]).mean((1, 3))
        r, q = divmod(k, COLS)
        sl = (slice(r * half, (r + 1) * half), slice(q * half, (q + 1) * half))
        col_atlas[sl][..., :3] = down(c)
        col_atlas[sl][..., 3] = down(mask)
        nrm_atlas[sl] = down(nb) * 0.5 + 0.5
    Image.fromarray((np.clip(col_atlas, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(DIR, f"T_Imp_{sp}_C.png"))
    Image.fromarray((np.clip(nrm_atlas, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB").save(os.path.join(DIR, f"T_Imp_{sp}_N.png"))
    print(sp, "atlas written")


if __name__ == "__main__":
    for sp in sys.argv[1:] or ("oak", "hickory", "sycamore"):
        species(sp)
