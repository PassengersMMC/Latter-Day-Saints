#!/usr/bin/env python
"""Synthesises every sound effect for Latter day saints into SourceArt/Audio/*.wav (44.1 kHz, 16-bit).

The recipes start from the browser game's WebAudio code (src/main.js: tone/hiss/bell/gunSound/swish/boom/growl,
footstep, the crickets/birds/owl in soundFrame, src/ambience.js noise beds) and are then layered for a modern FPS:
a transient crack, a body, a sub thump and a reverb tail on every gun, formant voices for the creatures, and so on.

Usage:  python tools/audio/synth_sfx.py [name ...]      (no names = everything)
Needs numpy and scipy. Deterministic: every sound seeds its own RNG from its name.
"""
import os, sys, zlib, wave
import numpy as np
from scipy import signal

SR = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "SourceArt", "Audio")

R = np.random.default_rng(1)


# ---------------------------------------------------------------- primitives
def T(dur):
    return np.arange(int(dur * SR)) / SR


def noise(dur):
    return R.uniform(-1, 1, int(dur * SR))


def brown(dur):
    x = np.cumsum(R.normal(0, 1, int(dur * SR)))
    x = signal.sosfilt(signal.butter(1, 12, "hp", fs=SR, output="sos"), x)
    return x / (np.abs(x).max() + 1e-9)


def filt(x, kind, f, q=None, order=2):
    """kind: lp hp bp. q (bp only) gives the band as f/q wide."""
    nyq = SR / 2 - 100
    if kind == "bp":
        bw = f / (q or 1.0)
        lo, hi = max(20, f - bw / 2), min(nyq, f + bw / 2)
        if hi <= lo + 5:
            hi = lo + 10
        sos = signal.butter(order, [lo, hi], "bp", fs=SR, output="sos")
    else:
        sos = signal.butter(order, min(f, nyq), kind, fs=SR, output="sos")
    return signal.sosfilt(sos, x)


def env(n, a=0.002, tau=0.1, hold=0.0):
    """Fast attack, optional hold, exponential decay with time constant tau (seconds)."""
    t = np.arange(n) / SR
    e = np.exp(-np.maximum(t - a - hold, 0) / tau)
    e *= np.minimum(1, t / max(a, 1e-4))
    return e


def fit(x, n):
    return np.pad(x, (0, max(0, n - len(x))))[:n]


def mix(*parts, n=None):
    n = n or max(len(p) for p in parts)
    out = np.zeros(n)
    for p in parts:
        out += fit(p, n)
    return out


def at(x, t0, n):
    """Place x at t0 seconds inside a buffer of n samples."""
    out = np.zeros(n)
    i = int(t0 * SR)
    if i < n:
        out[i:i + len(x)] = x[:n - i]
    return out


def sweep(f0, f1, dur, exp=True):
    t = T(dur)
    if exp:
        f = f0 * (f1 / f0) ** (t / dur)
    else:
        f = np.linspace(f0, f1, len(t))
    return f


def osc(freq, kind="sine", n=None):
    """freq scalar or per-sample array. kind: sine saw square tri."""
    f = np.full(n, freq, float) if np.isscalar(freq) else np.asarray(freq, float)
    ph = np.cumsum(f) / SR
    if kind == "sine":
        return np.sin(2 * np.pi * ph)
    if kind == "saw":
        return 2 * (ph % 1) - 1
    if kind == "square":
        return np.sign(np.sin(2 * np.pi * ph))
    if kind == "tri":
        return 2 * np.abs(2 * (ph % 1) - 1) - 1
    raise ValueError(kind)


def tone(freq, dur, vol=1.0, kind="sine", glide=0, a=0.004, tau=None):
    """Browser tone(): a note with a short rise and an exponential fall; glide = end freq multiplier."""
    n = int(dur * SR)
    f = np.full(n, freq, float) if not glide else sweep(freq, freq * glide, dur)[:n]
    return osc(f, kind, n) * env(n, a, tau or dur / 4.5) * vol


def hiss(dur, vol, kind, f, q=0.8, a=0.006, tau=None):
    n = int(dur * SR)
    return filt(noise(dur), kind, f, q) * env(n, a, tau or dur / 4.5) * vol


def reverb(x, tail=0.8, damp=3500, wet=0.3, seed=0):
    """Cheap convolution reverb: exponentially-decaying filtered noise impulse response."""
    g = np.random.default_rng(seed + 7)
    n = int(tail * SR)
    ir = g.normal(0, 1, n) * np.exp(-np.arange(n) / SR / (tail / 5.5))
    ir = filt(ir, "lp", damp)
    ir[:int(0.004 * SR)] *= np.linspace(0, 1, int(0.004 * SR))
    ir /= np.sqrt((ir ** 2).sum()) + 1e-9
    wetsig = signal.fftconvolve(x, ir)[:len(x) + n]
    out = np.zeros(len(wetsig))
    out[:len(x)] += x
    return out + wetsig * wet * 2.2


def drive(x, k=2.0):
    return np.tanh(x * k) / np.tanh(k)


def vibrato(f0, rate, depth, n):
    t = np.arange(n) / SR
    return f0 * (1 + depth * np.sin(2 * np.pi * rate * t))


def formants(x, fs, qs=None, gains=None):
    qs = qs or [6] * len(fs)
    gains = gains or [1] * len(fs)
    return sum(filt(x, "bp", f, q) * g for f, q, g in zip(fs, qs, gains))


def fade_edges(x, ms=4):
    k = int(ms / 1000 * SR)
    if k > 1 and len(x) > 2 * k:
        x = x.copy()
        x[:k] *= np.linspace(0, 1, k)
        x[-k:] *= np.linspace(1, 0, k)
    return x


def peak(x, level=0.89):
    m = np.abs(x).max()
    return x * (level / m) if m > 0 else x


def loopable(x, xf):
    """Make x loop without a click: crossfade the last xf seconds into the first xf seconds."""
    k = int(xf * SR)
    head, tail = x[:k].copy(), x[-k:].copy()
    w = np.linspace(0, 1, k)
    if x.ndim == 2:
        w = w[:, None]
    body = x[:-k].copy()
    body[:k] = head * w + tail * (1 - w)
    return body


def stereo(l, r=None):
    return np.stack([l, l if r is None else r], axis=1)


def widen(x, delay_ms=11):
    """Haas-ish stereo from mono for ambience beds."""
    d = int(delay_ms / 1000 * SR)
    return np.stack([x, np.roll(x, d)], axis=1)


# ---------------------------------------------------------------- guns
def gun(p=1.0, ln=0.12, w=0.8, tail=0.9, crack=1.0, thump=1.0, sub=1.0, bright=1.0, click=True):
    """Layered firearm. p, ln, w are the browser's snd [pitch, length, weight]."""
    total = max(0.6, ln * 3 + tail)
    n = int(total * SR)
    # 1. transient crack: very short, very bright
    crk = filt(noise(0.05), "hp", 2200 * bright) * env(int(0.05 * SR), 0.0004, 0.004 / p)
    crk2 = filt(noise(0.03), "bp", 4200 * bright, 0.7) * env(int(0.03 * SR), 0.0003, 0.002)
    # 2. body: the browser's lowpassed hiss at 2600*p
    body = filt(noise(ln * 2.5), "lp", 2600 * p) * env(int(ln * 2.5 * SR), 0.001, ln * 0.45)
    mid = filt(noise(ln * 2), "bp", 900 * p, 0.8) * env(int(ln * 2 * SR), 0.001, ln * 0.35)
    # 3. thump: sine sweep from 130*p*2 down to 130*p*0.5 (browser: 130*p, glide 0.4)
    th_n = int(ln * 3 * SR)
    th = osc(sweep(260 * p, 60 * p, ln * 3)[:th_n], "sine", th_n) * env(th_n, 0.001, ln * 0.8)
    # 4. sub boom
    sb_n = int(ln * 5 * SR)
    sb = osc(sweep(95 * p, 38, ln * 5)[:sb_n], "sine", sb_n) * env(sb_n, 0.002, ln * 1.1)
    dry = (mix(crk * 1.0 * crack, crk2 * 0.6 * crack, n=n) + mix(body * 1.1, mid * 0.7, n=n) * w
           + mix(th * 0.9, n=n) * thump * w + mix(sb * 0.7, n=n) * sub * w)
    dry = drive(dry, 1.6)
    # 5. tail: outdoor slap-back reverb with a darker colour
    wet = reverb(dry, tail=tail, damp=2200 + 1200 * p, wet=0.22 + 0.06 * w, seed=int(p * 100))
    out = fit(wet, n)
    if click:  # tiny mechanical tick just before the bang gives it snap
        out = out + at(filt(noise(0.006), "bp", 3000, 2) * env(int(0.006 * SR), 0.0002, 0.0015) * 0.15, 0.0, n)
    return peak(fade_edges(out, 2))


def sfx_pistol():       return gun(1.0, 0.12, 0.7, 0.7)
def sfx_revolver():     return gun(0.7, 0.2, 1.1, 1.0, sub=1.2)
def sfx_mpistol():      return gun(1.25, 0.08, 0.5, 0.55, bright=1.2)
def sfx_smg():          return gun(1.15, 0.09, 0.6, 0.55, bright=1.15)
def sfx_carbine():      return gun(0.9, 0.12, 0.85, 0.9)
def sfx_battle():       return gun(0.75, 0.16, 1.1, 1.1, sub=1.2)
def sfx_lever():        return gun(0.65, 0.2, 1.2, 1.2, sub=1.2)
def sfx_bolt():         return gun(0.45, 0.4, 1.7, 1.8, sub=1.5, thump=1.3)
def sfx_lmg():          return gun(0.8, 0.13, 1.0, 0.9)
def sfx_sawn():         return gun(0.5, 0.3, 1.5, 1.2, sub=1.6, thump=1.3)
def sfx_pump():         return gun(0.5, 0.32, 1.6, 1.3, sub=1.6, thump=1.3)
def sfx_autoshot():     return gun(0.55, 0.26, 1.4, 1.0, sub=1.4)
def sfx_nade():
    g = gun(0.4, 0.3, 1.2, 0.8, sub=1.5, bright=0.5)
    n = len(g)
    bloop = tone(190, 0.18, 0.5, "sine", glide=0.35, tau=0.05)  # the tube "thoonk"
    return peak(mix(g, bloop, n=n))


def sfx_musket():
    """Black powder: flash-pan hiss, a beat, then a huge dull boom with a long tail and rolling echo."""
    n = int(2.6 * SR)
    pan = hiss(0.07, 0.35, "hp", 3500, a=0.003, tau=0.025)
    boom = gun(0.38, 0.4, 1.7, 1.6, sub=1.6, thump=1.2, bright=0.7, click=False)
    smoke = hiss(0.5, 0.18, "bp", 700, 0.7, tau=0.2)
    out = mix(at(pan, 0, n), at(boom, 0.07, n), at(smoke, 0.1, n), n=n)
    return peak(out)


def sfx_rocket_launch():
    n = int(1.6 * SR)
    th = fit(gun(0.35, 0.5, 1.6, 0.6, sub=1.3, click=False), n) * 0.7
    # ignition whoosh: noise band sweeping up then fading, plus a rocket-motor roar
    t = T(1.6)
    sweepf = 500 + 3000 * (t / 1.6)
    whoosh = filt(noise(1.6), "lp", 1800) * 0.5
    whoosh = filt(whoosh, "bp", 900, 0.5) * env(n, 0.04, 0.45)
    roar = filt(brown(1.6), "lp", 700) * env(n, 0.03, 0.55) * 1.2
    hissy = hiss(1.2, 0.25, "hp", 2500, tau=0.3)
    return peak(mix(th, whoosh * 0.9, roar * 0.8, hissy, n=n))


def sfx_explosion():
    n = int(4.0 * SR)
    t = T(4.0)
    crack = filt(noise(0.06), "hp", 1500) * env(int(0.06 * SR), 0.0004, 0.01)
    # rumble: brown noise whose lowpass closes from 2.5 kHz to 120 Hz
    rum = brown(4.0)
    chunks = []
    seg = 400
    out_r = np.zeros(n)
    for i in range(0, n, seg):
        f = 2500 * (120 / 2500) ** min(1, (i / SR) / 1.8)
        out_r[i:i + seg] = rum[i:i + seg]
    out_r = filt(out_r, "lp", 700)
    blast = filt(noise(4.0), "lp", 1800) * env(n, 0.002, 0.28)
    sub = osc(sweep(80, 28, 4.0)[:n], "sine", n) * env(n, 0.004, 0.9)
    deb = np.zeros(n)  # debris crackles falling after the bang
    for _ in range(70):
        tt = 0.25 + R.exponential(0.7)
        if tt < 3.5:
            deb += at(filt(noise(0.03), "bp", R.uniform(800, 4000), 1.5) * env(int(0.03 * SR), 0.0005, 0.008) * R.uniform(0.1, 0.4) * np.exp(-tt / 1.2), tt, n)
    d = mix(at(crack, 0, n) * 1.2, blast * 1.0, out_r * 0.9 * env(n, 0.005, 0.7), sub * 1.1, deb, n=n)
    d = drive(d, 1.8)
    return peak(fade_edges(reverb(d, 1.8, 1800, 0.25)[:n], 8))


def sfx_crossbow():
    n = int(1.0 * SR)
    # plucked-string twang (Karplus-Strong) + wooden thunk + bolt whoosh
    f0 = 165
    L = int(SR / f0)
    buf = R.uniform(-1, 1, L)
    ks = np.zeros(n)
    for i in range(n):
        j = i % L
        ks[i] = buf[j]
        buf[j] = 0.4985 * (buf[j] + buf[(j + 1) % L])
    ks = filt(ks, "lp", 3500) * env(n, 0.001, 0.35)
    thunk = osc(sweep(180, 70, 0.12)[:int(0.12 * SR)], "sine", int(0.12 * SR)) * env(int(0.12 * SR), 0.001, 0.03)
    clack = filt(noise(0.02), "bp", 2500, 1.5) * env(int(0.02 * SR), 0.0003, 0.005)
    wh = hiss(0.3, 0.2, "bp", 1800, 1.0, a=0.03, tau=0.1)
    return peak(mix(ks * 0.55, at(thunk, 0, n) * 0.8, clack * 0.8, wh, n=n))


def sfx_rail():
    n = int(1.8 * SR)
    chg = tone(300, 0.18, 0.4, "saw", glide=5, a=0.02, tau=0.25)  # whine-up
    chg = chg * np.linspace(0.2, 1, len(chg))
    zt = int(0.9 * SR)
    zap = osc(sweep(5200, 180, 0.9)[:zt], "saw", zt) * env(zt, 0.001, 0.12) * 0.7
    ring = (osc(1250, "sine", zt) + 0.5 * osc(2510, "sine", zt)) * env(zt, 0.005, 0.5) * 0.5
    crack = filt(noise(0.05), "hp", 2000) * env(int(0.05 * SR), 0.0003, 0.008)
    sub = osc(sweep(120, 40, 0.5)[:int(0.5 * SR)], "sine") * env(int(0.5 * SR), 0.002, 0.15)
    d = mix(at(chg, 0, n) * 0.5, at(zap, 0.17, n), at(ring, 0.17, n), at(crack, 0.17, n) * 1.2, at(sub, 0.17, n) * 0.9, n=n)
    return peak(reverb(drive(d, 1.3), 1.0, 5000, 0.2)[:n])


def sfx_plasma():
    n = int(0.55 * SR)
    # browser: saw 1250 -> *0.14, square 620 -> *0.2, hiss hp 2600. Added FM wobble and a crunchy thump.
    t = T(0.55)
    f = sweep(1400, 220, 0.55)[:n]
    fm = f * (1 + 0.08 * np.sin(2 * np.pi * 70 * t[:n]))
    a = osc(fm, "saw", n) * env(n, 0.002, 0.12)
    b = osc(fm * 0.5, "square", n) * env(n, 0.002, 0.16)
    h = hiss(0.15, 0.7, "hp", 2600, tau=0.04)
    th = osc(sweep(160, 50, 0.2)[:int(0.2 * SR)], "sine") * env(int(0.2 * SR), 0.001, 0.06)
    x = mix(a * 0.5, b * 0.35, h, at(th, 0, n) * 0.9, n=n)
    return peak(reverb(drive(filt(x, "lp", 7000), 1.5), 0.5, 4000, 0.15)[:n])


def sfx_ray():
    n = int(0.55 * SR)
    t = T(0.55)
    # browser: saw 2300 ->0.08, square 1150 ->0.1, sine 3400, sine 90, hp hiss
    a = osc(sweep(2300, 190, 0.34)[:int(0.34 * SR)], "saw") * env(int(0.34 * SR), 0.002, 0.08)
    b = osc(sweep(1150, 120, 0.36)[:int(0.36 * SR)], "square") * env(int(0.36 * SR), 0.002, 0.08)
    c = osc(sweep(3400, 1700, 0.1)[:int(0.1 * SR)], "sine") * env(int(0.1 * SR), 0.001, 0.03)
    d = osc(sweep(180, 70, 0.2)[:int(0.2 * SR)], "sine") * env(int(0.2 * SR), 0.001, 0.06)
    h = hiss(0.12, 0.8, "hp", 3200, tau=0.03)
    x = mix(a * 0.5, b * 0.35, c * 0.4, d * 0.8, h, n=n)
    # pew with slight chorus ring
    x = x + 0.25 * np.roll(x, int(0.0123 * SR))
    return peak(reverb(x, 0.5, 6000, 0.12)[:n])


def sfx_flare():
    n = int(2.0 * SR)
    pop = gun(0.55, 0.35, 1.4, 0.6, sub=1.0, click=False)
    sizz = hiss(1.6, 0.4, "hp", 3000, a=0.05, tau=0.7)
    fw = hiss(1.0, 0.5, "bp", 1400, 0.6, a=0.02, tau=0.3)
    crackle = np.zeros(n)
    for _ in range(40):
        tt = 0.1 + R.uniform(0, 1.6)
        crackle += at(filt(noise(0.012), "hp", 3000) * env(int(0.012 * SR), 0.0002, 0.003) * R.uniform(0.1, 0.5) * np.exp(-tt / 1.0), tt, n)
    return peak(mix(fit(pop, n), sizz * 0.4, at(fw, 0.0, n) * 0.6, crackle, n=n))


def sfx_minigun_shot():
    return gun(1.05, 0.07, 0.6, 0.35, bright=1.2)


def _minigun_cycle(rate=25.0, dur=0.8):
    """A periodic burst train so the loop is seamless. One shot is ~20 ms of its own length plus a decaying tail that wraps."""
    n = int(dur * SR)
    shot = gun(1.05, 0.05, 0.6, 0.12, bright=1.2)[: int(0.12 * SR)]
    out = np.zeros(n + len(shot))
    k = int(dur * rate)
    for i in range(k):
        j = int(i / rate * SR + R.integers(-30, 30))
        j = max(0, j)
        out[j:j + len(shot)] += shot * R.uniform(0.85, 1.0)
    out[:len(shot)] += out[n:n + len(shot)]  # wrap tail
    return out[:n]


def sfx_minigun_loop():
    return peak(_minigun_cycle(), 0.88)


def sfx_minigun_spin():
    """Spin-up whine that settles into a motor hum (loopable spin sustain made in the _loop variant)."""
    n = int(0.9 * SR)
    f = sweep(40, 320, 0.9, exp=False)[:n]
    w = osc(f, "saw", n) * 0.4
    w = filt(w, "lp", 1200) * np.linspace(0.1, 1, n) ** 1.5
    mech = hiss(0.9, 0.2, "bp", 600, 1, a=0.2, tau=0.5)
    return peak(mix(w, mech, n=n), 0.8)


def sfx_flame_loop():
    dur = 2.0
    n = int(dur * SR)
    r = filt(brown(dur), "lp", 800) * 1.6
    # fuel roar: bandpassed noise amplitude-modulated at a few Hz
    t = T(dur)
    am = 0.7 + 0.3 * np.sin(2 * np.pi * 3 * t) + 0.15 * np.sin(2 * np.pi * 8.5 * t)
    roar = filt(noise(dur), "bp", 520, 0.7) * am
    hi = filt(noise(dur), "bp", 1800, 0.6) * (0.4 + 0.3 * np.sin(2 * np.pi * 5 * t + 1))
    crackle = np.zeros(n)
    for _ in range(90):
        tt = R.uniform(0, dur)
        crackle += at(filt(noise(0.01), "hp", 2500) * env(int(0.01 * SR), 0.0002, 0.002) * R.uniform(0.2, 0.7), tt, n)
    x = mix(r * 0.7, roar * 0.8, hi * 0.35, crackle * 0.6, n=n)
    x = loopable(np.concatenate([x, x[:int(0.1 * SR)]]), 0.1)
    return peak(x, 0.85)


def sfx_flame_end():
    n = int(0.7 * SR)
    return peak(mix(hiss(0.7, 0.9, "lp", 600, tau=0.18), hiss(0.5, 0.3, "bp", 1800, tau=0.1), n=n), 0.7)


# ---------------------------------------------------------------- mechanical
def metal_ping(f, dur=0.05, vol=1.0):
    n = int(dur * SR)
    return (osc(f, "sine", n) + 0.5 * osc(f * 2.76, "sine", n)) * env(n, 0.0002, dur / 4) * vol


def click(f=2800, vol=1.0, dur=0.012):
    n = int(dur * SR)
    return filt(noise(dur), "bp", f, 1.8) * env(n, 0.0001, dur / 4) * vol


def sfx_reload_magout():
    n = int(0.45 * SR)
    rel = mix(click(3200, 0.6), metal_ping(1800, 0.04, 0.2))
    slide = hiss(0.12, 0.2, "bp", 1500, 1, a=0.01, tau=0.05)
    thud = osc(sweep(220, 90, 0.08)[:int(0.08 * SR)], "sine") * env(int(0.08 * SR), 0.001, 0.02)
    return peak(mix(at(rel, 0, n), at(slide, 0.02, n), at(thud, 0.14, n) * 0.5, at(click(2200, 0.4), 0.18, n), n=n), 0.7)


def sfx_reload_magin():
    n = int(0.45 * SR)
    ins = hiss(0.1, 0.3, "bp", 1200, 1, a=0.02, tau=0.05)
    clk = mix(click(2400, 0.9), metal_ping(1500, 0.05, 0.3))
    th = osc(sweep(200, 80, 0.1)[:int(0.1 * SR)], "sine") * env(int(0.1 * SR), 0.001, 0.03)
    return peak(mix(at(ins, 0, n), at(clk, 0.1, n), at(th, 0.1, n) * 0.7, at(click(3500, 0.4), 0.16, n), n=n), 0.7)


def sfx_reload_rack():
    n = int(0.55 * SR)
    back = mix(click(1800, 0.8, 0.02), hiss(0.1, 0.35, "bp", 2000, 1.2, a=0.005, tau=0.04))
    fwd = mix(click(2600, 1.0, 0.02), metal_ping(2100, 0.06, 0.35), osc(sweep(260, 100, 0.07)[:int(0.07 * SR)], "sine") * env(int(0.07 * SR), 0.0005, 0.02) * 0.8)
    return peak(mix(at(back, 0, n), at(fwd, 0.22, n), n=n), 0.75)


def sfx_reload_shell():
    n = int(0.25 * SR)
    return peak(mix(click(2200, 0.7), metal_ping(1300, 0.06, 0.4), at(click(3000, 0.4), 0.05, n),
                    osc(sweep(300, 120, 0.05)[:int(0.05 * SR)], "sine") * env(int(0.05 * SR), 0.0005, 0.015) * 0.6, n=n), 0.65)


def sfx_dry_fire():
    n = int(0.15 * SR)
    return peak(mix(click(3000, 1.0, 0.01), metal_ping(2400, 0.03, 0.4),
                    at(osc(sweep(200, 120, 0.04)[:int(0.04 * SR)], "sine") * env(int(0.04 * SR), 0.0005, 0.01), 0.002, n) * 0.4, n=n), 0.6)


def _swish(f0, f1, dur, q, vol):
    n = int(dur * SR)
    x = noise(dur)
    # time-varying bandpass: do it in blocks
    out = np.zeros(n)
    blk = 256
    for i in range(0, n, blk):
        f = f0 * (f1 / f0) ** (i / n)
        out[i:i + blk] = filt(x[max(0, i - 64):i + blk], "bp", f, q)[-len(out[i:i + blk]):]
    return out * np.sin(np.pi * np.arange(n) / n) ** 1.3 * vol


def sfx_melee_swish():
    return peak(_swish(900, 3200, 0.22, 2.2, 1.0), 0.6)


def sfx_melee_swish_heavy():
    return peak(mix(_swish(300, 1400, 0.4, 1.5, 1.0), _swish(700, 2000, 0.35, 2, 0.4), n=int(0.4 * SR)), 0.7)


def sfx_melee_hit():
    n = int(0.4 * SR)
    th = osc(sweep(200, 60, 0.18)[:int(0.18 * SR)], "sine") * env(int(0.18 * SR), 0.001, 0.05)
    slap = filt(noise(0.08), "bp", 1400, 0.8) * env(int(0.08 * SR), 0.0005, 0.015)
    wet = filt(noise(0.12), "lp", 600) * env(int(0.12 * SR), 0.002, 0.03)
    return peak(mix(th * 1.0, slap * 0.8, wet * 0.6, n=n), 0.85)


def sfx_melee_hit_heavy():
    n = int(0.9 * SR)
    th = osc(sweep(140, 35, 0.5)[:int(0.5 * SR)], "sine") * env(int(0.5 * SR), 0.001, 0.14)
    cr = filt(noise(0.06), "bp", 1200, 0.6) * env(int(0.06 * SR), 0.0004, 0.012)
    sl = filt(noise(0.2), "lp", 800) * env(int(0.2 * SR), 0.001, 0.05)
    return peak(reverb(drive(mix(th * 1.1, cr * 0.9, sl * 0.8, n=n), 1.5), 0.5, 2000, 0.15)[:n], 0.9)


def sfx_melee_hit_metal():
    n = int(0.6 * SR)
    ring = mix(metal_ping(1750, 0.5, 0.6), metal_ping(2430, 0.4, 0.3), metal_ping(3900, 0.25, 0.15))
    return peak(mix(click(3500, 1.0, 0.01), ring, n=n), 0.8)


# ---------------------------------------------------------------- creatures
def voice(f0, dur, fm, qs=None, gains=None, vib=(5, 0.02), breath=0.3, dist=2.0, a=0.03, tau=None, glide=1.0,
          rough=0.0, kind="saw"):
    """Formant voice: pitched glottal source (saw) through bandpass formants, plus breath noise, then overdriven.
    rough: amplitude-modulation depth at ~35 Hz (growl).  glide: end/start pitch."""
    n = int(dur * SR)
    f = sweep(f0, f0 * glide, dur)[:n] if glide != 1 else np.full(n, f0)
    f = vibrato(f, vib[0], vib[1], n)
    src = osc(f, kind, n)
    if rough:
        t = np.arange(n) / SR
        src *= 1 - rough * (0.5 + 0.5 * np.sin(2 * np.pi * 34 * t))
    sig = formants(src + breath * noise(dur), fm, qs, gains)
    e = env(n, a, tau or dur / 3.0, hold=dur * 0.05)
    return drive(sig / (np.abs(sig).max() + 1e-9) * e, dist)


def sfx_zouave_growl():
    # browser: saw 85 Hz gliding to 0.7x, square 128; here as a rasping throat with formants
    a = voice(85, 0.7, [450, 1100, 2400], [5, 7, 8], [1, .6, .2], rough=0.5, glide=0.7, breath=0.35, dist=3)
    b = osc(sweep(128, 90, 0.5)[:int(0.5 * SR)], "square") * env(int(0.5 * SR), 0.03, 0.15) * 0.15
    return peak(reverb(mix(a, filt(b, "lp", 700), n=int(0.8 * SR)), 0.5, 2500, 0.1)[:int(0.8 * SR)], 0.85)


def sfx_zouave_groan():
    a = voice(105, 1.5, [380, 820, 2200], [4, 6, 8], [1, .7, .15], vib=(4.2, 0.035), rough=0.25, glide=0.82, breath=0.5, dist=2.2, a=0.15, tau=0.7)
    return peak(reverb(a, 0.8, 2500, 0.12)[:int(1.6 * SR)], 0.85)


def sfx_zouave_death():
    a = voice(120, 1.9, [360, 700, 2000], [4, 6, 8], [1, .7, .2], vib=(4.5, 0.04), rough=0.35, glide=0.45, breath=0.5, dist=2.4, a=0.03, tau=0.9)
    rattle = hiss(1.5, 0.25, "bp", 900, 1.2, a=0.3, tau=0.5)
    thud = at(osc(sweep(120, 40, 0.3)[:int(0.3 * SR)], "sine") * env(int(0.3 * SR), 0.001, 0.08), 1.5, int(2.0 * SR))
    n = int(2.0 * SR)
    return peak(reverb(mix(a, rattle * 0.5, thud * 1.0, n=n), 0.8, 2500, 0.12)[:n], 0.85)


def sfx_zouave_hurt():
    a = voice(150, 0.45, [500, 1000, 2400], [4, 6, 8], [1, .6, .2], vib=(7, 0.03), rough=0.2, glide=0.7, breath=0.4, dist=2.5, a=0.01, tau=0.12)
    return peak(a, 0.8)


def sfx_zouave_alert():
    a = voice(95, 1.1, [480, 1200, 2600], [5, 7, 8], [1, .6, .3], rough=0.6, glide=1.15, breath=0.45, dist=3, a=0.08, tau=0.45)
    return peak(a, 0.85)


def sfx_wolf_growl():
    a = voice(70, 1.2, [300, 750, 1700], [4, 5, 6], [1, .7, .3], rough=0.7, vib=(6, 0.02), glide=0.9, breath=0.55, dist=3.5, a=0.1, tau=0.6)
    return peak(a, 0.85)


def sfx_wolf_snarl():
    a = voice(90, 0.5, [420, 1000, 2200], [4, 5, 7], [1, .7, .4], rough=0.8, glide=1.3, breath=0.7, dist=4, a=0.01, tau=0.18)
    bite = at(click(1500, 0.5, 0.03), 0.38, int(0.5 * SR))
    return peak(mix(a, bite, n=int(0.5 * SR)), 0.85)


def sfx_wolf_howl():
    dur = 3.2
    n = int(dur * SR)
    t = T(dur)
    f = 330 + 260 * np.sin(np.pi * np.minimum(1, t / dur) ** 0.8) - 90 * (t / dur) ** 3
    f = vibrato(f, 5.5, 0.012, n)
    src = osc(f, "saw", n) * 0.4 + osc(f, "sine", n)
    sig = formants(src + 0.04 * noise(dur), [650, 1150], [6, 8], [1, 0.4])
    e = np.minimum(1, t / 0.5) * np.exp(-np.maximum(t - 2.0, 0) / 0.5)
    return peak(reverb(sig * e, 1.5, 3000, 0.3)[:n], 0.8)


def sfx_wolf_hurt():
    a = voice(420, 0.35, [700, 1500, 3000], [5, 7, 8], [1, .6, .2], vib=(12, 0.02), glide=0.5, breath=0.2, dist=2, a=0.005, tau=0.1)
    return peak(a, 0.8)


def sfx_wolf_death():
    a = voice(380, 0.9, [650, 1400, 2800], [5, 7, 8], [1, .6, .2], vib=(9, 0.03), glide=0.3, breath=0.3, dist=2, a=0.005, tau=0.4)
    return peak(a, 0.8)


def sfx_wolf_bark():
    a = voice(210, 0.28, [600, 1300, 2800], [5, 6, 8], [1, .7, .3], rough=0.3, glide=0.6, breath=0.5, dist=3, a=0.004, tau=0.07)
    return peak(a, 0.85)


def sfx_craftsman_lash():
    """The tape: a ratcheting pay-out, a whisper, the snap. (browser lashSnd 'wind' + 'snap')"""
    n = int(1.1 * SR)
    wind = np.zeros(n)
    for i in range(14):
        u = i / 14
        ti = 0.46 * u ** (1 / 1.6)
        wind += at(osc(3100 * R.uniform(0.9, 1.1), "square", int(0.016 * SR)) * env(int(0.016 * SR), 0.0003, 0.005) * 0.25, ti, n)
    whisper = _swish(1500, 2550, 0.55, 1.4, 0.6)
    snap = mix(hiss(0.09, 1.0, "hp", 2600, tau=0.02), tone(1500, 0.13, 0.4, "tri", glide=0.14) * 0.7)
    crack = filt(noise(0.01), "hp", 4000) * env(int(0.01 * SR), 0.0001, 0.002)
    return peak(mix(filt(wind, "hp", 1500), at(whisper, 0, n) * 0.5, at(snap, 0.55, n), at(crack, 0.55, n) * 1.4, n=n), 0.85)


def sfx_craftsman_wrap():
    n = int(0.5 * SR)
    return peak(mix(hiss(0.26, 1.0, "bp", 1100, 1.2), np.sum([at(osc(2400, "square", int(0.016 * SR)) * env(int(0.016 * SR), 0.0003, 0.005) * 0.2, i * 0.025, n) for i in range(8)], axis=0),
                    at(tone(110, 0.18, 0.6, glide=0.6), 0, n), n=n), 0.8)


def sfx_craftsman_groan():
    # thin, dry, rasping: higher formants, metallic tape-measure ring beneath
    a = voice(130, 1.2, [700, 1500, 2700], [5, 7, 8], [1, .7, .3], vib=(5.5, 0.05), rough=0.4, glide=0.75, breath=0.6, dist=2.5, a=0.1, tau=0.5)
    ring = metal_ping(1200, 0.4, 0.15)
    return peak(mix(a, at(ring, 0.2, int(1.3 * SR)), n=int(1.3 * SR)), 0.85)


def sfx_craftsman_hurt():
    return peak(voice(170, 0.35, [750, 1500, 2800], [5, 7, 8], [1, .7, .3], vib=(9, 0.04), glide=0.65, breath=0.5, dist=2.5, a=0.005, tau=0.1), 0.8)


def sfx_craftsman_death():
    a = voice(140, 1.5, [650, 1300, 2600], [5, 7, 8], [1, .7, .3], vib=(5, 0.05), rough=0.3, glide=0.35, breath=0.6, dist=2.5, a=0.02, tau=0.7)
    n = int(2.0 * SR)
    retract = np.zeros(n)
    for i in range(22):
        retract += at(osc(3300, "square", int(0.016 * SR)) * env(int(0.016 * SR), 0.0003, 0.005) * 0.1, 0.9 + 0.3 * (i / 22), n)
    return peak(mix(a, filt(retract, "hp", 1500), at(tone(320, 0.06, 0.15, "tri", glide=0.5), 1.25, n), n=n), 0.8)


def sfx_ruffian_roar():
    a = voice(55, 1.6, [260, 700, 1500], [3, 4, 6], [1, .9, .4], vib=(4, 0.025), rough=0.75, glide=1.2, breath=0.6, dist=5, a=0.1, tau=0.8)
    sub = osc(sweep(45, 35, 1.6)[:int(1.6 * SR)], "sine") * env(int(1.6 * SR), 0.1, 0.8) * 0.5
    return peak(reverb(mix(a, sub, n=int(1.6 * SR)), 0.9, 2000, 0.15)[:int(1.8 * SR)], 0.9)


def sfx_ruffian_hurt():
    return peak(voice(75, 0.5, [300, 800, 1600], [3, 4, 6], [1, .8, .4], vib=(8, 0.03), rough=0.5, glide=0.6, breath=0.5, dist=4, a=0.01, tau=0.18), 0.85)


def sfx_ruffian_death():
    a = voice(70, 2.2, [280, 700, 1500], [3, 4, 6], [1, .8, .4], vib=(4, 0.03), rough=0.6, glide=0.4, breath=0.6, dist=4, a=0.03, tau=1.0)
    n = int(2.8 * SR)
    th = at(mix(osc(sweep(90, 30, 0.6)[:int(0.6 * SR)], "sine") * env(int(0.6 * SR), 0.001, 0.15) * 1.2, filt(noise(0.2), "lp", 500) * env(int(0.2 * SR), 0.001, 0.05)), 2.0, n)
    return peak(reverb(mix(a, th, n=n), 1.0, 2000, 0.2)[:n], 0.9)


def sfx_ruffian_slam():
    """The maul's ground-crack: huge low impact, a stone crack, debris."""
    n = int(2.2 * SR)
    th = osc(sweep(110, 28, 1.0)[:int(1.0 * SR)], "sine") * env(int(1.0 * SR), 0.001, 0.25) * 1.3
    cr = filt(noise(0.12), "bp", 1000, 0.5) * env(int(0.12 * SR), 0.0004, 0.025)
    rum = filt(brown(1.8), "lp", 300) * env(int(1.8 * SR), 0.002, 0.4)
    deb = np.zeros(n)
    for _ in range(30):
        tt = 0.1 + R.exponential(0.4)
        deb += at(filt(noise(0.02), "bp", R.uniform(600, 3000), 1.2) * env(int(0.02 * SR), 0.0004, 0.006) * R.uniform(0.1, 0.4), tt, n)
    d = drive(mix(th, cr * 0.9, rum * 0.9, deb, n=n), 1.7)
    return peak(reverb(d, 1.4, 1800, 0.2)[:n], 0.92)


def sfx_bee_buzz():
    """Looping swarm: browser used saw 205 Hz with a 29 Hz LFO through a 460 Hz bandpass."""
    dur = 1.0
    n = int(dur * SR)
    t = T(dur)
    f = 205 + 24 * np.sin(2 * np.pi * 29 * t)
    x = osc(f, "saw", n) * 0.8 + osc(f * 1.01, "saw", n) * 0.5 + osc(f * 0.5, "tri", n) * 0.3
    x = filt(x, "bp", 460, 1.1) * (0.75 + 0.25 * np.sin(2 * np.pi * 3 * t)) + 0.05 * filt(noise(dur), "bp", 1500, 1)
    return peak(x, 0.7)


def sfx_enemy_rise():
    """Dead rising out of the ground: earth crumble, a grave-dirt rattle, a gasping breath."""
    n = int(2.2 * SR)
    crumble = filt(brown(2.0), "lp", 900) * env(int(2.0 * SR), 0.2, 0.6) * 1.4
    grit = np.zeros(n)
    for _ in range(60):
        tt = R.uniform(0, 1.8)
        grit += at(filt(noise(0.02), "bp", R.uniform(1000, 4000), 1.2) * env(int(0.02 * SR), 0.0004, 0.006) * R.uniform(0.1, 0.5), tt, n)
    gasp = at(voice(110, 0.7, [500, 1000, 2400], breath=1.2, dist=1.5, a=0.2, tau=0.3, rough=0.2), 1.3, n) * 0.6
    return peak(mix(crumble, grit * 0.5, gasp, n=n), 0.8)


# ---------------------------------------------------------------- bells and rewards
def bell(freq, vol=1.0, dur_scale=1.0):
    """Browser bell(): partials [mult, gain, dur] sine tones; plus a struck-metal transient."""
    parts = [(1, 1, 4.6), (2, 0.5, 3.2), (2.76, 0.3, 2.4), (5.4, 0.15, 1.4), (8.93, 0.06, 0.8), (0.5, 0.3, 5)]
    n = int(5.2 * dur_scale * SR)
    out = np.zeros(n)
    for m, g, d in parts:
        x = tone(freq * m, d * dur_scale, g * 0.3, a=0.004, tau=d * dur_scale / 4.5)
        # tiny beating from a detuned twin gives the bell its shimmer
        x = x + 0.5 * tone(freq * m * 1.003, d * dur_scale, g * 0.3, a=0.004, tau=d * dur_scale / 4.5)
        out[:len(x)] += x
    strike = filt(noise(0.05), "bp", min(freq * 6, 8000), 1.2) * env(int(0.05 * SR), 0.0003, 0.01) * 0.25
    return (out + at(strike, 0, n)) * vol


def sfx_bell_toll():
    b = bell(98 * 2, 1.0)  # 196 Hz: the wave bell
    n = len(b)
    return peak(reverb(b, 2.5, 3500, 0.3)[:n + int(1.5 * SR)], 0.85)


def sfx_bell_muster():
    """Muster bell: three strikes of G (392 Hz) 0.42 s apart."""
    n = int(6.5 * SR)
    out = np.zeros(n)
    for i in range(3):
        out += at(bell(392, 1.0, 0.7), i * 0.42, n)
    return peak(reverb(out, 2.0, 4000, 0.25)[:n], 0.85)


def sfx_bell_deep():
    """The Rig / gavel bell (98 Hz)."""
    b = bell(98, 1.0)
    return peak(reverb(b, 3.0, 2500, 0.3)[:len(b) + int(1.5 * SR)], 0.9)


def sfx_chime_up():
    """Small arpeggio: browser [392, 523.3, 659.3] 0.12 apart, vol 0.3 - used for numbers/takes/achievements."""
    n = int(3.0 * SR)
    out = np.zeros(n)
    for i, f in enumerate([392, 523.3, 659.3, 784]):
        out += at(bell(f, 0.6, 0.4), i * 0.1, n)
    return peak(reverb(out, 1.2, 5000, 0.2)[:n], 0.8)


def sfx_chime_win():
    n = int(5.0 * SR)
    out = np.zeros(n)
    for i, f in enumerate([196, 293.7, 392, 587.3, 784]):
        out += at(bell(f, 0.7, 0.6), i * 0.12, n)
    return peak(reverb(out, 2.0, 5000, 0.25)[:n], 0.85)


def sfx_door_open():
    n = int(1.4 * SR)
    t = T(1.4)
    latch = mix(click(2000, 0.9, 0.015), metal_ping(900, 0.08, 0.3))
    # creak: saw whose pitch wobbles, through narrow resonances
    f = 140 + 60 * np.sin(2 * np.pi * 1.4 * t) + 80 * (t / 1.4)
    creak = formants(osc(f, "saw", n), [620, 1250], [14, 14]) * np.sin(np.pi * np.clip((t - 0.1) / 1.0, 0, 1)) * 0.6
    creak *= 0.6 + 0.4 * np.sign(np.sin(2 * np.pi * 9 * t + 2 * np.sin(2 * np.pi * 1.1 * t)))
    thud = at(osc(sweep(110, 50, 0.15)[:int(0.15 * SR)], "sine") * env(int(0.15 * SR), 0.001, 0.04) * 0.5, 1.15, n)
    return peak(mix(at(latch, 0, n), creak, thud, n=n), 0.85)


def sfx_door_close():
    n = int(1.0 * SR)
    t = T(0.6)
    f = 200 - 80 * (t / 0.6)
    creak = formants(osc(f, "saw", int(0.6 * SR)), [560, 1150], [14, 14]) * np.sin(np.pi * t / 0.6) * 0.4
    slam = mix(osc(sweep(130, 45, 0.25)[:int(0.25 * SR)], "sine") * env(int(0.25 * SR), 0.001, 0.07), filt(noise(0.1), "lp", 900) * env(int(0.1 * SR), 0.001, 0.02) * 0.6)
    cl = mix(click(1800, 0.8, 0.02), metal_ping(850, 0.07, 0.2))
    return peak(mix(creak, at(slam, 0.5, n), at(cl, 0.52, n), n=n), 0.85)


def sfx_purchase():
    """Cha-ching: drawer thunk and bell, then coins dropping."""
    n = int(1.6 * SR)
    drawer = mix(click(1500, 1.0, 0.03), osc(sweep(180, 70, 0.1)[:int(0.1 * SR)], "sine") * env(int(0.1 * SR), 0.001, 0.03) * 0.6)
    cha = (osc(2637, "sine", int(0.9 * SR)) + 0.5 * osc(5300, "sine", int(0.9 * SR)) + 0.3 * osc(7100, "sine", int(0.9 * SR))) * env(int(0.9 * SR), 0.0005, 0.25) * 0.55
    ching = (osc(3520, "sine", int(1.2 * SR)) + 0.5 * osc(7040, "sine", int(1.2 * SR)) + 0.35 * osc(9100, "sine", int(1.2 * SR))) * env(int(1.2 * SR), 0.0005, 0.35) * 0.55
    coins = np.zeros(n)
    for i, tt in enumerate([0.22, 0.29, 0.35, 0.4, 0.44, 0.47]):
        f = R.uniform(3800, 6500)
        coins += at((osc(f, "sine", int(0.15 * SR)) + 0.5 * osc(f * 1.52, "sine", int(0.15 * SR))) * env(int(0.15 * SR), 0.0003, 0.04) * 0.25, tt, n)
    return peak(reverb(mix(at(drawer, 0, n), at(cha, 0.03, n), at(ching, 0.15, n), coins, n=n), 0.6, 7000, 0.12)[:n], 0.85)


def sfx_deny():
    n = int(0.3 * SR)
    x = (osc(110, "square", n) + osc(116, "square", n)) * env(n, 0.003, 0.08) * 0.5
    return peak(filt(x, "lp", 900), 0.6)


def sfx_perk_drink():
    """Cork pop, gulps, glass clink, rising bottle-chime: browser [330,440,550,660] 0.08 apart."""
    n = int(3.2 * SR)
    pop = mix(osc(sweep(900, 250, 0.05)[:int(0.05 * SR)], "sine") * env(int(0.05 * SR), 0.0004, 0.01), click(1800, 0.5))
    gulps = np.zeros(n)
    for i in range(3):
        tt = 0.35 + i * 0.3
        d = int(0.17 * SR)
        gulps += at(osc(sweep(160, 330, 0.17)[:d], "sine") * np.sin(np.pi * np.arange(d) / d) * 0.6, tt, n)
        gulps += at(filt(noise(0.17), "bp", 600, 1.5) * np.sin(np.pi * np.arange(d) / d) * 0.3, tt, n)
    clink = (osc(3000, "sine", int(0.5 * SR)) + 0.6 * osc(4650, "sine", int(0.5 * SR))) * env(int(0.5 * SR), 0.0003, 0.12) * 0.4
    chimes = np.zeros(n)
    for i, f in enumerate([330, 440, 550, 660]):
        chimes += at(bell(f, 0.35, 0.35), 1.5 + i * 0.08, n)
    return peak(reverb(mix(at(pop, 0, n), gulps, at(clink, 1.35, n), chimes, n=n), 1.2, 6000, 0.15)[:n], 0.85)


def sfx_mystery_box():
    """The serpent's egg: a low crackling hiss, a rising shimmer, then the bell (browser bell(523.3))."""
    n = int(3.5 * SR)
    t = T(3.5)
    hs = hiss(1.2, 0.5, "bp", 3500, 0.8, a=0.2, tau=0.5)
    rise = np.zeros(n)
    for k, f in enumerate([523.3, 659.3, 784, 1046.5, 1318.5]):
        d = int(1.6 * SR)
        rise += at(osc(f, "sine", d) * np.sin(np.pi * np.arange(d) / d) ** 2 * 0.25, 0.1 + k * 0.18, n)
    wob = osc(70 + 30 * np.sin(2 * np.pi * 0.7 * t), "saw", n) * env(n, 0.3, 0.9) * 0.3
    wob = filt(wob, "lp", 400)
    ring = at(bell(523.3, 0.8, 0.6), 1.0, n)
    sparkle = np.zeros(n)
    for _ in range(25):
        tt = R.uniform(1.0, 3.0)
        f = R.uniform(2500, 6000)
        d = int(0.1 * SR)
        sparkle += at(osc(f, "sine", d) * env(d, 0.0005, 0.03) * 0.12 * np.exp(-(tt - 1) / 1.2), tt, n)
    return peak(reverb(mix(at(hs, 0, n) * 0.6, rise, wob, ring, sparkle, n=n), 1.5, 5000, 0.2)[:n], 0.85)


def sfx_ui_click():
    n = int(0.12 * SR)
    return peak(mix(tone(520, 0.12, 0.6, "tri", glide=1.5, tau=0.03), click(2500, 0.2), n=n), 0.5)


def sfx_ui_wave():
    """Wave start stamp: low bell and a drum hit."""
    b = bell(196, 0.9)
    n = len(b)
    dr = osc(sweep(120, 45, 0.4)[:int(0.4 * SR)], "sine") * env(int(0.4 * SR), 0.001, 0.12) * 1.2
    return peak(reverb(mix(b, at(dr, 0, n), n=n), 1.5, 3000, 0.25)[:n], 0.85)


# ---------------------------------------------------------------- feedback
def sfx_hit_marker():
    n = int(0.12 * SR)
    return peak(mix(click(4000, 0.9, 0.008), tone(1900, 0.08, 0.5, "sine", glide=0.9, tau=0.02), tone(2850, 0.06, 0.3, "sine", tau=0.015), n=n), 0.65)


def sfx_headshot():
    n = int(0.35 * SR)
    return peak(mix(click(4500, 1.0, 0.01), tone(3100, 0.25, 0.5, tau=0.07), tone(4650, 0.2, 0.25, tau=0.05),
                    osc(sweep(260, 110, 0.12)[:int(0.12 * SR)], "sine") * env(int(0.12 * SR), 0.001, 0.03) * 0.6, n=n), 0.8)


def sfx_kill_confirm():
    n = int(0.5 * SR)
    th = osc(sweep(200, 70, 0.2)[:int(0.2 * SR)], "sine") * env(int(0.2 * SR), 0.001, 0.05)
    return peak(mix(th * 0.8, at(tone(1320, 0.3, 0.45, tau=0.09), 0.02, n), at(tone(1760, 0.3, 0.35, tau=0.09), 0.09, n), click(3000, 0.6, 0.01), n=n), 0.75)


def sfx_player_hurt():
    n = int(0.7 * SR)
    grunt = voice(140, 0.4, [500, 1000, 2400], [4, 6, 8], [1, .6, .2], vib=(7, 0.03), glide=0.6, breath=0.6, dist=2, a=0.005, tau=0.1)
    th = osc(sweep(150, 50, 0.25)[:int(0.25 * SR)], "sine") * env(int(0.25 * SR), 0.001, 0.07)
    sl = filt(noise(0.1), "bp", 1000, 0.8) * env(int(0.1 * SR), 0.0005, 0.02)
    return peak(mix(grunt * 0.7, th * 1.0, sl * 0.7, n=n), 0.85)


def sfx_player_hurt_low():
    """Low-health heartbeat + muffled whine, 1.2 s."""
    n = int(1.2 * SR)
    def beat(t0):
        return at(osc(sweep(80, 40, 0.2)[:int(0.2 * SR)], "sine") * env(int(0.2 * SR), 0.003, 0.05), t0, n)
    hb = beat(0) + beat(0.28) * 0.7
    whine = tone(4000, 1.2, 0.04, tau=0.6)
    return peak(mix(hb, whine, n=n), 0.75)


def sfx_player_death():
    n = int(2.2 * SR)
    g = voice(120, 1.0, [450, 900, 2200], [4, 6, 8], [1, .6, .2], vib=(5, 0.05), glide=0.4, breath=0.7, dist=2, a=0.02, tau=0.5)
    th = at(osc(sweep(100, 30, 0.5)[:int(0.5 * SR)], "sine") * env(int(0.5 * SR), 0.001, 0.15) * 1.2, 0.5, n)
    return peak(mix(g, th, n=n), 0.85)


def _step(kind, v):
    g = np.random.default_rng(1000 + v * 17 + (0 if kind == "dirt" else 50))
    n = int(0.3 * SR)
    f_lo = 170 + g.uniform(-30, 30)
    if kind == "dirt":
        # browser footstep(): lowpass 170 Hz weight + bandpass 2400..4000 grass/leaves
        w = filt(g.uniform(-1, 1, n), "lp", f_lo, order=2) * env(n, 0.003, 0.05) * 3.0
        th = osc(sweep(110, 55, 0.1)[:int(0.1 * SR)], "sine") * env(int(0.1 * SR), 0.001, 0.03) * 0.7
        grit = filt(g.uniform(-1, 1, n), "bp", g.uniform(2400, 4000), 0.7) * env(n, 0.012, 0.035) * 0.35
        grit2 = filt(g.uniform(-1, 1, n), "bp", g.uniform(900, 1600), 1.0) * env(n, 0.006, 0.02) * 0.4
        x = mix(w, th, grit, grit2, n=n)
    else:  # wood plank
        f1 = g.uniform(150, 210)
        k1 = (osc(f1, "sine", n) + 0.5 * osc(f1 * 1.9, "sine", n) + 0.25 * osc(f1 * 3.1, "sine", n)) * env(n, 0.001, 0.045)
        th = osc(sweep(140, 70, 0.08)[:int(0.08 * SR)], "sine") * env(int(0.08 * SR), 0.0008, 0.025)
        knock = filt(g.uniform(-1, 1, n), "bp", g.uniform(700, 1100), 1.2) * env(n, 0.001, 0.015) * 0.9
        creak = filt(osc(sweep(300, 180, 0.12)[:n] if False else np.full(n, 240.0), "saw", n), "bp", 900, 8) * env(n, 0.02, 0.05) * (0.15 if v == 2 else 0.04)
        x = mix(k1 * 0.8, at(th, 0, n) * 0.8, knock, creak, n=n)
    return peak(fade_edges(x, 3), 0.55)


def sfx_step_dirt_1(): return _step("dirt", 1)
def sfx_step_dirt_2(): return _step("dirt", 2)
def sfx_step_dirt_3(): return _step("dirt", 3)
def sfx_step_wood_1(): return _step("wood", 1)
def sfx_step_wood_2(): return _step("wood", 2)
def sfx_step_wood_3(): return _step("wood", 3)


# ---------------------------------------------------------------- ambience (stereo loops)
def _bird(dur_total, n, t0, f, count=3, fm=0.12):
    out = np.zeros(n)
    for i in range(count):
        d = 0.09
        sw = f * (1 + fm * np.sin(i * 2.1)) * (1.25 if R.random() < .5 else .8)
        fr = sweep(f * (1 + fm * np.sin(i * 2.1)), sw, d)
        out += at(osc(fr, "sine") * env(len(fr), 0.005, 0.03) * 0.12, t0 + i * 0.13, n)
    return out


def _cricket(n, t0, f, count=3):
    out = np.zeros(n)
    for i in range(count):
        d = int(0.026 * SR)
        out += at(osc(f * (0.99 + R.random() * 0.02), "sine", d) * env(d, 0.002, 0.008) * 0.05, t0 + i * 0.034, n)
    return out


def _wind(dur, gust_rate, lp):
    n = int(dur * SR)
    b = brown(dur)
    t = T(dur)
    g = 0.55 + 0.45 * np.sin(2 * np.pi * gust_rate * t + 1.3) * np.sin(2 * np.pi * gust_rate * 0.41 * t)
    out = np.zeros(n)
    blk = 2048
    for i in range(0, n, blk):
        pass
    low = filt(b, "lp", lp)
    return low * (0.4 + 0.6 * g) * 2.5


def sfx_amb_woods():
    """Bentley Branch: gusting wind in the pines, leaf rustle, a creek far off, birds by day, a rare owl. 30 s loop."""
    dur = 30.0
    xf = 2.0
    L = dur + xf
    n = int(L * SR)
    wind = _wind(L, 1 / 9.0, 330)
    wind_l, wind_r = wind, np.roll(wind, int(0.02 * SR)) * 0.95
    rustle = filt(noise(L), "bp", 3200, 0.5) * (0.5 + 0.5 * np.sin(2 * np.pi * (1 / 7.0) * T(L) + 0.5)) ** 3 * 0.18
    creek = filt(noise(L), "bp", 420, 0.43) * 0.04 + filt(noise(L), "bp", 2100, 0.43) * 0.012
    bl, br = np.zeros(n), np.zeros(n)
    t = 1.0
    while t < L - 1.5:
        b = _bird(L, n, t, R.uniform(2200, 4000), int(R.integers(2, 6)))
        pan = R.uniform(0.15, 0.85)
        bl += b * (1 - pan) * 1.2
        br += b * pan * 1.2
        t += 1.5 + R.exponential(4.5)
    # a couple of far crows/woodpecker taps
    for _ in range(3):
        t0 = R.uniform(2, L - 3)
        for i in range(int(R.integers(5, 11))):
            tap = filt(noise(0.012), "bp", 1800, 2) * env(int(0.012 * SR), 0.0004, 0.004) * 0.1
            bl += at(tap, t0 + i * 0.075, n) * 0.7
            br += at(tap, t0 + i * 0.075, n) * 0.2
    # owl
    for tt in [12.0]:
        for d0, ln in [(0, 0.32), (0.5, 0.2), (0.78, 0.2), (1.12, 0.55)]:
            o = tone(372, ln, 0.07, "sine", glide=0.94) * 0.6
            bl += at(o, tt + d0, n) * 0.3
            br += at(o, tt + d0, n) * 0.6
    l = wind_l * 0.9 + rustle + creek + bl
    r = wind_r * 0.9 + np.roll(rustle, 900) + np.roll(creek, 400) + br
    st = np.stack([l, r], axis=1)
    st = loopable(st, xf)
    return peak(st, 0.55)


def sfx_amb_town():
    """Chapmanville: a lighter breeze over open ground, a creaking sign, distant hammering, dogs, flies, crickets, the creek. 30 s loop."""
    dur = 30.0
    xf = 2.0
    L = dur + xf
    n = int(L * SR)
    wind = _wind(L, 1 / 11.0, 520) * 0.5
    l, r = wind.copy(), np.roll(wind, int(0.015 * SR))
    creek = filt(noise(L), "bp", 420, 0.43) * 0.05 + filt(noise(L), "bp", 2100, 0.43) * 0.016
    l += creek * 0.9
    r += creek * 1.1
    # sign creak every so often
    for tt in [4.0, 13.5, 22.0]:
        d = int(0.7 * SR)
        f = 330 + 80 * np.sin(2 * np.pi * 3 * T(0.7))
        cr = formants(osc(f, "saw", d), [900, 1700], [15, 15]) * np.sin(np.pi * np.arange(d) / d) * 0.05
        l += at(cr, tt, n) * 0.3
        r += at(cr, tt, n)
    # distant hammer
    for t0 in [8.0, 19.0]:
        for i in range(int(R.integers(3, 7))):
            tk = mix(filt(noise(0.03), "bp", 1500, 1.5), metal_ping(2100, 0.1, 1.0) * 0.5, n=int(0.1 * SR)) * env(int(0.1 * SR), 0.0003, 0.02)
            tk = reverb(tk * 0.12, 0.8, 2500, 0.6)
            l += at(tk, t0 + i * 0.5, n) * 0.8
            r += at(tk, t0 + i * 0.5, n) * 0.4
    # a far dog and a hen
    d = voice(300, 0.3, [600, 1300, 2800], [5, 6, 8], dist=2, a=0.004, tau=0.07, glide=0.6, breath=0.4)
    d = reverb(d * 0.1, 1.0, 1800, 0.8)
    for tt in [10.0, 10.5, 11.1]:
        l += at(d, tt, n) * 0.3
        r += at(d, tt, n) * 0.8
    for _ in range(14):
        t0 = R.uniform(1, L - 1)
        b = _bird(L, n, t0, R.uniform(2200, 3800), int(R.integers(2, 5)))
        pan = R.uniform(0.2, 0.8)
        l += b * (1 - pan)
        r += b * pan
    for f, gp, rt in [(4300, 0.62, 0), (4850, 0.94, 1)]:
        tt = 0.5
        while tt < L - 1:
            cr = _cricket(n, tt, f, 3 + rt)
            l += cr * (1 - 0.4 * rt)
            r += cr * (0.6 + 0.4 * rt)
            tt += gp * (0.85 + R.random() * 0.4)
    st = loopable(np.stack([l, r], axis=1), xf)
    return peak(st, 0.55)


def sfx_amb_fire():
    dur = 8.0
    n = int(dur * SR)
    x = filt(brown(dur), "lp", 400) * 0.6
    for _ in range(int(dur * 24)):
        tt = R.uniform(0, dur)
        x += at(filt(noise(0.02), "hp", 1200) * env(int(0.02 * SR), 0.0003, R.uniform(0.002, 0.01)) * R.uniform(0.2, 0.7), tt, n) * 0.5
    x = loopable(np.concatenate([x, x[:int(0.5 * SR)]]), 0.5)
    return peak(x, 0.6)


# ---------------------------------------------------------------- P5c: weather, digging, fort, portal, relics, forge, music
def _thunder(variant):
    """A crack that fades into a long low rolling rumble, 4.5-6 s. Variants differ in distance and roll."""
    dur = (5.2, 4.6, 5.8)[variant]
    n = int(dur * SR)
    t = T(dur)
    rumble = filt(brown(dur), "lp", (190, 140, 230)[variant], order=3)
    # irregular rolling: several slow, overlapping swells
    roll = np.zeros(n)
    for k in range(5):
        c0 = R.uniform(0.05, dur * 0.7)
        w = R.uniform(0.35, 1.0)
        roll += np.exp(-((t - c0) / w) ** 2) * R.uniform(0.3, 1.0)
    body = rumble * (0.25 + roll) * np.exp(-t / (dur * 0.42))
    sub = osc(sweep(52, 30, dur), "sine", n) * np.exp(-t / 1.6) * 0.5
    crack_d = (0.35, 0.18, 0.5)[variant]
    crack = filt(noise(crack_d), "bp", (900, 500, 700)[variant], 0.7) * env(int(crack_d * SR), 0.004, crack_d / 4) * (0.9, 0.35, 0.6)[variant]
    x = body * 1.6 + sub + at(crack, 0, n)
    x = x * np.minimum(1, t / 0.01) * np.minimum(1, (dur - t) / 0.8)
    return peak(drive(x, 1.4), 0.86)


def sfx_thunder(): return _thunder(0)
def sfx_thunder_2(): return _thunder(1)
def sfx_thunder_3(): return _thunder(2)


def _rain(heavy):
    """Seamless stereo rain bed. Light: soft hiss with sparse patter. Heavy: dense roar, deeper body, gusting."""
    dur, xf = 14.0, 2.0
    L = dur + xf
    n = int(L * SR)
    t = T(L)
    chans = []
    for side in range(2):
        hi = filt(noise(L), "bp", 5200 if not heavy else 4200, 0.55) * (0.10 if not heavy else 0.2)
        mid = filt(noise(L), "bp", 2300, 0.5) * (0.07 if not heavy else 0.17)
        lo = filt(brown(L), "lp", 420) * (0.10 if not heavy else 0.34)
        gust = 0.8 + 0.2 * np.sin(2 * np.pi * (1 / 6.5) * t + 1.7 * side)
        x = (hi + mid + lo) * (gust if heavy else 1.0)
        # drops on leaves and ground: tiny filtered ticks
        rate = 70 if not heavy else 260
        for _ in range(int(L * rate)):
            tt = R.uniform(0, L - 0.05)
            f = R.uniform(1800, 6500)
            d = int(0.012 * SR)
            x += at(filt(noise(0.012), "bp", f, 2) * env(d, 0.0003, R.uniform(0.002, 0.005)) * R.uniform(0.04, 0.2 if not heavy else 0.14), tt, n)
        chans.append(x)
    st = loopable(np.stack(chans, axis=1), xf)
    return peak(st, 0.55 if not heavy else 0.62)


def sfx_rain_light(): return _rain(False)
def sfx_rain_heavy(): return _rain(True)


def sfx_amb_night():
    """Night bed: dense cricket and cicada chorus in two bands, a distant owl, a frog or two, and a faint breeze. 24 s loop."""
    dur, xf = 24.0, 2.0
    L = dur + xf
    n = int(L * SR)
    l, r = np.zeros(n), np.zeros(n)
    for f, gp, pan0 in [(4300, 0.5, 0.35), (4800, 0.43, 0.65), (3600, 0.8, 0.5), (5300, 0.37, 0.25)]:
        tt = R.uniform(0, 0.4)
        while tt < L - 0.5:
            cr = _cricket(n, tt, f * R.uniform(0.985, 1.015), 3 + int(R.integers(0, 3)))
            l += cr * (1 - pan0)
            r += cr * pan0
            tt += gp * R.uniform(0.85, 1.25)
    # a steady cicada-ish shimmer
    sh = filt(noise(L), "bp", 6200, 3) * (0.5 + 0.5 * np.sin(2 * np.pi * 38 * T(L))) * 0.012
    l += sh
    r += np.roll(sh, 300)
    for tt in [7.0, 19.0]:
        for d0, ln in [(0, 0.3), (0.5, 0.2), (0.8, 0.2), (1.15, 0.5)]:
            o = tone(360, ln, 0.07, "sine", glide=0.94) * 0.6
            l += at(o, tt + d0, n) * 0.5
            r += at(o, tt + d0, n) * 0.25
    for tt in [3.3, 10.6, 15.1, 21.0]:
        for i in range(int(R.integers(2, 4))):
            d = int(0.05 * SR)
            fr = sweep(420, 300, 0.05)
            c = osc(fr, "square", d) * env(d, 0.003, 0.02) * 0.012
            c = filt(c, "bp", 700, 2)
            l += at(c, tt + i * 0.09, n) * 0.4
            r += at(c, tt + i * 0.09, n) * 0.9
    wind = _wind(L, 1 / 12.0, 280) * 0.25
    l += wind
    r += np.roll(wind, 700)
    return peak(loopable(np.stack([l, r], axis=1), xf), 0.5)


def sfx_amb_storm():
    """Storm wind: a broad howl with strong gusts, tree thrash and creaking. 20 s loop."""
    dur, xf = 20.0, 2.0
    L = dur + xf
    n = int(L * SR)
    t = T(L)
    chans = []
    for side in range(2):
        g = 0.45 + 0.55 * np.abs(np.sin(2 * np.pi * (1 / 7.3) * t + 0.9 * side) * np.sin(2 * np.pi * (1 / 3.1) * t + 0.3))
        low = filt(brown(L), "lp", 260) * 2.2
        howl = filt(noise(L), "bp", 620, 4) * (0.08 + 0.1 * g) + filt(noise(L), "bp", 1250, 5) * 0.05 * g ** 2
        thrash = filt(noise(L), "bp", 3000, 0.5) * g ** 3 * 0.13
        chans.append(low * (0.35 + 0.65 * g) + howl + thrash)
    for tt in [3.0, 9.5, 15.8]:
        d = int(0.9 * SR)
        f = 240 + 70 * np.sin(2 * np.pi * 2.2 * T(0.9))
        cr = formants(osc(f, "saw", d), [800, 1500], [14, 14]) * np.sin(np.pi * np.arange(d) / d) * 0.05
        chans[0] += at(cr, tt, n) * 0.5
        chans[1] += at(cr, tt, n)
    return peak(loopable(np.stack(chans, axis=1), xf), 0.55)


def sfx_dig():
    """Shovel into earth: blade bite, gritty scrape, a heavy soil thud, a loose-dirt fall. ~0.9 s."""
    n = int(0.9 * SR)
    bite = filt(noise(0.09), "bp", 2400, 1.2) * env(int(0.09 * SR), 0.001, 0.03) * 0.35
    scrape = filt(noise(0.28), "bp", 1500, 0.7) * env(int(0.28 * SR), 0.03, 0.09) * 0.55
    scrape *= 0.6 + 0.4 * np.sin(2 * np.pi * 55 * T(0.28))
    thud = osc(sweep(140, 60, 0.3), "sine", int(0.3 * SR)) * env(int(0.3 * SR), 0.003, 0.07) * 0.8
    thud = mix(thud, filt(noise(0.2), "lp", 400) * env(int(0.2 * SR), 0.002, 0.05) * 0.7)
    fall = np.zeros(n)
    for _ in range(40):
        fall += at(filt(noise(0.02), "bp", R.uniform(900, 3500), 1.4) * env(int(0.02 * SR), 0.0004, 0.006) * R.uniform(0.05, 0.25), R.uniform(0.38, 0.85), n)
    x = mix(at(bite, 0.0, n), at(scrape, 0.04, n), at(thud, 0.3, n), fall * 0.6, n=n)
    return peak(x, 0.8)


def sfx_plank_tear():
    """A board ripped off its nails: wood groan, nail squeal, splintering crack, clatter."""
    n = int(1.1 * SR)
    t = T(1.1)
    gr = formants(osc(sweep(110, 190, 0.35), "saw", int(0.35 * SR)), [420, 900], [10, 12]) * np.sin(np.pi * np.arange(int(0.35 * SR)) / (0.35 * SR)) * 0.25
    squeal = tone(2300, 0.22, 0.12, "saw", glide=1.5, a=0.01) * 0.8
    squeal = filt(squeal, "bp", 2400, 2)
    crack = filt(noise(0.12), "bp", 1700, 0.9) * env(int(0.12 * SR), 0.0006, 0.025) * 1.0
    split = filt(noise(0.35), "hp", 900) * env(int(0.35 * SR), 0.002, 0.07) * 0.5
    thump = tone(95, 0.25, 0.7, a=0.002, tau=0.07)
    clat = np.zeros(n)
    for i in range(7):
        f = R.uniform(500, 1400)
        clat += at(filt(noise(0.07), "bp", f, 3) * env(int(0.07 * SR), 0.0004, 0.02) * R.uniform(0.2, 0.6), 0.5 + i * R.uniform(0.04, 0.1), n)
    x = mix(at(gr, 0, n), at(squeal, 0.12, n) * 0.5, at(crack, 0.33, n), at(split, 0.33, n), at(thump, 0.34, n), clat, n=n)
    return peak(reverb(x, 0.5, 3000, 0.15)[:n], 0.85)


def sfx_plank_board():
    """Nailing a board across the gap: slap into place, then three hammer blows."""
    n = int(1.0 * SR)

    def blow(vol):
        c = filt(noise(0.03), "bp", 2500, 1.5) * env(int(0.03 * SR), 0.0003, 0.008) * 0.6
        body = tone(165, 0.12, 0.8 * vol, a=0.001, tau=0.03)
        ring = metal_ping(3100, 0.08, 0.25)
        return mix(c, body, ring) * vol
    slap = mix(filt(noise(0.12), "bp", 700, 0.8) * env(int(0.12 * SR), 0.002, 0.03) * 0.8, tone(110, 0.15, 0.7, tau=0.04))
    x = mix(at(slap, 0, n), at(blow(1.0), 0.28, n), at(blow(0.9), 0.46, n), at(blow(1.0), 0.66, n), n=n)
    return peak(reverb(x, 0.4, 3500, 0.12)[:n], 0.85)


def sfx_portal_hum():
    """Pillar portal: a low detuned drone with a slow beating shimmer and a breathy sweep. 6 s loop."""
    dur, xf = 6.0, 1.0
    L = dur + xf
    n = int(L * SR)
    t = T(L)
    x = np.zeros(n)
    for f, g in [(55, 0.5), (110.4, 0.35), (164.7, 0.18), (220.9, 0.1), (331.2, 0.05)]:
        x += osc(f, "sine", n) * g * (0.8 + 0.2 * np.sin(2 * np.pi * 0.5 * t + f))
        x += osc(f * 1.007, "sine", n) * g * 0.7
    air = filt(noise(L), "bp", 900 + 0, 1.5) * (0.5 + 0.5 * np.sin(2 * np.pi * (1 / 3.0) * t)) * 0.08
    shim = osc(sweep(1200, 1800, L), "sine", n) * 0.01 * (0.5 + 0.5 * np.sin(2 * np.pi * 3.1 * t))
    x = x + air + shim
    return peak(loopable(widen(x, 9), xf), 0.5)


def sfx_portal_whoosh():
    """Stepping through: a rising airy sweep, a low thump, a falling shimmer. 1.4 s."""
    n = int(1.4 * SR)
    t = T(1.4)
    up = filt(noise(1.4), "bp", 800, 1.0)
    # moving band: crude by blending several fixed bands
    sw = np.zeros(n)
    for i, f in enumerate([400, 700, 1200, 2000, 3200]):
        c = 0.25 + i * 0.28
        sw += filt(noise(1.4), "bp", f, 1.5) * np.exp(-((t - c) / 0.25) ** 2) * 0.35
    thump = tone(70, 0.5, 0.9, a=0.004, tau=0.12)
    shimmer = osc(sweep(2400, 600, 1.0), "sine", int(1.0 * SR)) * env(int(1.0 * SR), 0.01, 0.25) * 0.12
    x = mix(sw, at(thump, 0.55, n), at(shimmer, 0.5, n), n=n)
    return peak(reverb(x, 0.9, 3500, 0.2)[:n], 0.82)


def sfx_relic_spawn():
    """A relic appears: a soft airy swell, a rising glassy arpeggio and a low bell."""
    n = int(3.2 * SR)
    sw = filt(noise(1.2), "bp", 1800, 1.0) * env(int(1.2 * SR), 0.5, 0.3) * 0.2
    arp = np.zeros(n)
    for i, f in enumerate([523.3, 659.3, 784, 1046.5]):
        arp += at(bell(f, 0.35, 0.35), 0.35 + i * 0.12, n)
    low = at(bell(196, 0.5, 0.5), 0.3, n)
    return peak(reverb(mix(at(sw, 0, n), arp, low, n=n), 1.5, 5000, 0.25)[:n], 0.8)


def sfx_relic_take():
    """Taking a relic: a bright pickup tone pair with a warm sustained chord."""
    n = int(3.0 * SR)
    out = at(tone(659.3, 0.5, 0.35, tau=0.12), 0, n) + at(tone(987.8, 0.7, 0.3, tau=0.18), 0.07, n)
    for f in (261.6, 329.6, 392, 523.3):
        out += at(tone(f, 2.2, 0.12, "tri", a=0.02, tau=0.7), 0.12, n)
    out += at(bell(523.3, 0.4, 0.5), 0.1, n)
    return peak(reverb(out, 1.4, 5500, 0.22)[:n], 0.8)


def sfx_forge_hammer():
    """Hammer on the anvil: three ringing strikes over a coal-fire hiss. 1.6 s."""
    n = int(1.6 * SR)

    def strike(v):
        c = filt(noise(0.02), "hp", 2000) * env(int(0.02 * SR), 0.0002, 0.004) * 0.7
        ring = mix(metal_ping(1850 * v, 0.9, 0.5), metal_ping(3330 * v, 0.6, 0.3), metal_ping(5100 * v, 0.4, 0.15))
        body = tone(190, 0.1, 0.7, a=0.001, tau=0.02)
        return mix(c, ring, body, n=int(1.0 * SR))
    x = mix(at(strike(1.0), 0.0, n), at(strike(1.03), 0.5, n) * 0.9, at(strike(0.97), 1.0, n), n=n)
    hiss_ = filt(noise(1.6), "bp", 3500, 0.7) * env(n, 0.05, 0.9) * 0.05
    return peak(reverb(x + hiss_, 0.8, 4500, 0.2)[:n], 0.85)


def sfx_forge_quench():
    """Red-hot metal into water: a long hiss and a gurgle. 1.8 s."""
    n = int(1.8 * SR)
    h = filt(noise(1.8), "hp", 2500) * env(n, 0.02, 0.5) * 0.5
    h += filt(noise(1.8), "bp", 1100, 0.6) * env(n, 0.03, 0.35) * 0.3
    bub = np.zeros(n)
    for _ in range(18):
        d = int(0.04 * SR)
        bub += at(osc(sweep(300, 900, 0.04), "sine", d) * env(d, 0.002, 0.012) * 0.15, R.uniform(0.1, 1.2), n)
    return peak(h + bub, 0.8)


def _pad(chord, dur, vol=1.0, a=1.2, tau=1.5):
    n = int(dur * SR)
    out = np.zeros(n)
    for v, f in enumerate(chord):
        for det in (-5, 5):
            ff = f * 2 ** (det / 1200)
            out += osc(ff, "sine" if v < 2 else "tri", n) * (0.9 if v < 2 else 0.35)
    e = env(n, a, tau, hold=max(0, dur - a - 3 * tau)) * np.minimum(1, (dur - T(dur)) / 1.0)
    return out * e * vol * 0.12


def sfx_sting_wave_start():
    """Wave begins: the browser's drone chord (D minor-ish voices from CHORDS) swelling in under a muffled drum. 4 s."""
    n = int(4.0 * SR)
    pad = _pad([73.4, 110, 174.6, 293.7], 4.0, 1.0, a=1.0, tau=0.9)
    drum = mix(tone(58, 0.6, 0.9, a=0.004, tau=0.16), filt(noise(0.2), "lp", 300) * env(int(0.2 * SR), 0.002, 0.05) * 0.4)
    x = mix(pad, at(drum, 0.0, n), at(drum * 0.7, 0.7, n), n=n)
    return peak(reverb(x, 1.6, 3000, 0.3)[:n], 0.7)


def sfx_sting_wave_end():
    """Wave cleared: a settling major-ish resolution (open fifth with a raised sixth) with a soft bell. 4.5 s."""
    n = int(4.5 * SR)
    pad = _pad([65.4, 98, 164.8, 261.6], 4.5, 1.0, a=0.6, tau=1.3)
    b = at(bell(392, 0.45, 0.8), 0.15, n) + at(bell(587.3, 0.3, 0.8), 0.55, n)
    return peak(reverb(mix(pad, b, n=n), 1.8, 4500, 0.3)[:n], 0.7)


def sfx_music_drone():
    """Four-voice chord pad drifting through the browser's CHORDS table, seamless 28 s loop."""
    chords = [[73.4, 110, 174.6, 293.7], [58.3, 87.3, 146.8, 349.2], [87.3, 130.8, 220, 261.6], [65.4, 98, 164.8, 392]]
    seg, xf = 7.0, 1.5
    L = seg * len(chords) + xf
    n = int(L * SR)
    out = np.zeros(n)
    for i, c in enumerate(chords):
        pad = _pad(c, seg + 3.0, 1.0, a=2.0, tau=3.0)
        out += at(pad, i * seg, n)
    return peak(widen(loopable(out, xf), 13), 0.4)


SOUNDS = {k[4:]: v for k, v in list(globals().items()) if k.startswith("sfx_") and callable(v)}


# ---------------------------------------------------------------- output
def write_wav(path, x):
    x = np.asarray(x)
    x = np.clip(x, -1, 1)
    # remove DC
    x = x - x.mean(axis=0) * 0.0 if x.ndim == 1 else x
    pcm = (x * 32767).astype("<i2")
    ch = 1 if x.ndim == 1 else x.shape[1]
    with wave.open(path, "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())


def main(names):
    os.makedirs(OUT, exist_ok=True)
    todo = names or sorted(SOUNDS)
    for name in todo:
        global R
        R = np.random.default_rng(zlib.crc32(name.encode()))
        x = SOUNDS[name]()
        if x.ndim == 1:
            x = x - np.mean(x)
            x = fade_edges(x, 1) if not name.startswith(("amb_", "flame_loop", "minigun_loop", "bee_buzz", "rain_", "portal_hum", "music_")) else x
        if x.ndim == 2 and name in ("rain_light", "rain_heavy", "amb_night", "amb_storm", "portal_hum", "music_drone"):
            x = x - x.mean(axis=0)   # no DC offset on the new stereo beds (loop seams stay continuous)
        path = os.path.join(OUT, name + ".wav")
        write_wav(path, x)
        mono = x if x.ndim == 1 else x.mean(axis=1)
        print("%-24s %5.2fs peak %.2f rms %.3f" % (name, len(x) / SR, np.abs(x).max(), np.sqrt((mono ** 2).mean())))


if __name__ == "__main__":
    main(sys.argv[1:])
