#!/usr/bin/env python3
"""Synthesises every Slipstrike sound from scratch (numpy only). Output: Assets/Audio/*.wav

Loops are built from whole cycles and FFT-shaped noise, which is periodic, so they repeat without a click.
"""
import os
import sys
import wave

import numpy as np

SR = 48000
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Assets", "Audio")
rng = np.random.default_rng(20261222)
TAU = 2 * np.pi


def T(sec):
    return np.arange(int(SR * sec)) / SR


def noise(sec, *bands):
    """Periodic noise shaped by (centre Hz, width in octaves, gain) humps."""
    n = int(SR * sec)
    f = np.fft.rfftfreq(n, 1 / SR)
    f[0] = 1e-3
    mag = sum(g * np.exp(-0.5 * (np.log2(f / c) / w) ** 2) for c, w, g in bands)
    mag[0] = 0
    x = np.fft.irfft(mag * np.exp(1j * rng.uniform(0, TAU, len(f))), n)
    return x / (np.abs(x).max() + 1e-12)


def env(t, attack, decay):
    return np.clip(t / max(attack, 1e-5), 0, 1) * np.exp(-np.maximum(t - attack, 0) / decay)


def fade(x, a=0.002, b=0.02):
    n, k = max(1, int(a * SR)), max(1, int(b * SR))
    w = np.ones(len(x))
    w[:n] = np.linspace(0, 1, n)
    w[-k:] *= np.linspace(1, 0, k)
    return x * (w if x.ndim == 1 else w[:, None])


def sweep(t, f0, f1, k):
    """Sine gliding exponentially from f0 to f1 with time constant k."""
    return np.sin(TAU * np.cumsum(f1 + (f0 - f1) * np.exp(-t / k)) / SR)


def modes(t, partials):
    return sum(a * np.sin(TAU * f * t + p) * np.exp(-t / d) for f, a, d, p in partials)


def room(x, sec=1.4, mix=0.25, bright=2500):
    """Convolve with a decaying noise tail."""
    m = int(SR * sec)
    out = []
    for ch in ([x, x] if x.ndim == 1 else [x[:, 0], x[:, 1]]):
        ir = noise(sec, (bright * 0.35, 1.3, 1.0), (bright, 1.0, 0.5)) * np.exp(-T(sec) / (sec * 0.22))
        n = len(ch) + m
        wet = np.fft.irfft(np.fft.rfft(ch, n) * np.fft.rfft(ir, n), n)
        wet *= mix * np.abs(ch).max() / (np.abs(wet).max() + 1e-12)
        wet[: len(ch)] += ch
        out.append(wet)
    return np.stack(out, 1)


def soft(x, drive=1.0):
    return np.tanh(x * drive) / np.tanh(drive)


SOUNDS = {}


def sound(name, loop=False, peak=0.89):
    def deco(fn):
        SOUNDS[name] = (fn, loop, peak)
        return fn
    return deco


# --- Car ------------------------------------------------------------------------------------------
@sound("engine_loop", loop=True, peak=0.7)
def _():
    t = T(2)
    x = sum((0.9 ** k) / (1 + 0.35 * (k % 3)) * np.sin(TAU * 58 * k * t + 0.6 * k + 0.25 * np.sin(TAU * (k % 4 + 1) * t)) for k in range(1, 26))
    whine = 0.35 * np.sin(TAU * 928 * t + 0.8 * np.sin(TAU * 29 * t)) + 0.2 * np.sin(TAU * 1392 * t)
    chug = noise(2, (180, 0.8, 1), (700, 0.7, 0.4)) * (0.5 + 0.5 * np.sin(TAU * 29 * t)) ** 2
    return soft(x * 0.22 + whine * 0.4 + chug * 0.9, 1.4)


@sound("boost_loop", loop=True, peak=0.8)
def _():
    t = T(2)
    flutter = 1 + 0.22 * np.sin(TAU * 23 * t) + 0.13 * np.sin(TAU * 37 * t + 1)
    return soft((noise(2, (90, 0.7, 1.0), (240, 0.6, 0.7)) + 0.9 * noise(2, (900, 0.9, 1)) + 0.35 * noise(2, (4200, 0.8, 1))) * flutter, 1.6)


@sound("boost_start")
def _():
    t = T(0.45)
    return fade((noise(0.45, (500, 1.2, 1), (2500, 1, 0.6)) * env(t, 0.03, 0.14) + 0.7 * sweep(t, 190, 60, 0.08) * env(t, 0.004, 0.1)))


@sound("skid_loop", loop=True, peak=0.6)
def _():
    t = T(1.5)
    squeal = sum(np.sin(TAU * f * t + 5 * np.sin(TAU * r * t)) * a for f, r, a in ((1180, 6, 0.5), (1562, 10, 0.35), (2204, 14, 0.2)))
    return noise(1.5, (1500, 0.5, 1), (420, 0.8, 0.5)) + 0.35 * squeal * (0.6 + 0.4 * np.sin(TAU * 8 * t))


@sound("wind_loop", loop=True, peak=0.6)
def _():
    t = T(3)
    return noise(3, (700, 0.9, 1), (2600, 0.7, 0.4)) * (1 + 0.25 * np.sin(TAU * 2 * t) + 0.15 * np.sin(TAU * 5 * t))


@sound("jump")
def _():
    t = T(0.3)
    return fade(sweep(t, 260, 85, 0.05) * env(t, 0.002, 0.07) + 0.5 * noise(0.3, (1600, 1, 1)) * env(t, 0.004, 0.05))


@sound("double_jump")
def _():
    t = T(0.34)
    return fade(0.8 * sweep(t, 210, 560, 0.09) * env(t, 0.004, 0.08) + 0.6 * noise(0.34, (2400, 1, 1)) * env(t, 0.01, 0.07))


@sound("dodge")
def _():
    t = T(0.5)
    swell = np.exp(-(((t - 0.13) / 0.085) ** 2))
    return fade(noise(0.5, (650, 0.8, 1)) * swell + 0.7 * noise(0.5, (2300, 0.7, 1)) * np.roll(swell, int(0.05 * SR)) + 0.4 * sweep(t, 170, 70, 0.1) * env(t, 0.004, 0.12))


@sound("land", peak=0.7)
def _():
    t = T(0.28)
    return fade(sweep(t, 130, 52, 0.04) * env(t, 0.002, 0.07) + 0.35 * noise(0.28, (420, 0.9, 1)) * env(t, 0.002, 0.05))


def clank(seed, base):
    r = np.random.default_rng(seed)
    t = T(0.8)
    parts = [(base * f * r.uniform(0.97, 1.03), a, d, r.uniform(0, TAU)) for f, a, d in ((1, 1, 0.09), (1.71, 0.7, 0.12), (2.43, 0.55, 0.08), (3.62, 0.4, 0.06), (5.21, 0.3, 0.045), (7.9, 0.2, 0.03))]
    return fade(room(modes(t, parts) * 0.5 + noise(0.8, (900, 1.4, 1)) * env(t, 0.001, 0.035) + 0.9 * sweep(t, 150, 48, 0.04) * env(t, 0.001, 0.09), 0.7, 0.15)[:, 0])


for i, (seed, base) in enumerate(((3, 310), (8, 262), (21, 371)), 1):
    sound(f"crash_{i}")(lambda seed=seed, base=base: clank(seed, base))


# --- Ball -----------------------------------------------------------------------------------------
def thump(low, body, click, sec):
    t = T(sec)
    x = sweep(t, low * 2.6, low, 0.035) * env(t, 0.002, body) + 0.45 * sweep(t, low * 5, low * 2.2, 0.02) * env(t, 0.001, body * 0.45)
    return fade(room(x + click * noise(sec, (1400, 1.1, 1)) * env(t, 0.0008, 0.018), 0.9, 0.16)[:, 0])


sound("ball_soft", peak=0.55)(lambda: thump(92, 0.07, 0.15, 0.35))
sound("ball_hit", peak=0.8)(lambda: thump(68, 0.12, 0.35, 0.5))
sound("ball_slam", peak=0.95)(lambda: soft(thump(50, 0.2, 0.7, 0.8), 1.8))


# --- Boost pads and match flow ---------------------------------------------------------------------
def bell(t, f, d):
    return np.exp(-t / d) * (np.sin(TAU * f * t + 1.4 * np.exp(-t / (d * 0.4)) * np.sin(TAU * f * 2 * t)))


def notes(sec, seq, d=0.25):
    t = T(sec)
    out = np.zeros(len(t))
    for at, f, g in seq:
        k = int(at * SR)
        out[k:] += g * bell(t[: len(t) - k], f, d)
    return out


sound("pad_small", peak=0.5)(lambda: fade(notes(0.35, ((0, 1174.7, 0.8), (0.055, 1760, 1)), 0.08)))
sound("pad_big", peak=0.75)(lambda: fade(room(notes(0.9, ((0, 587.3, 1), (0.07, 880, 1), (0.14, 1174.7, 1), (0.21, 1760, 1.1)), 0.2) + 0.5 * noise(0.9, (3500, 0.8, 1)) * env(T(0.9), 0.18, 0.12), 0.8, 0.25)[:, 0], b=0.2))
sound("count", peak=0.7)(lambda: fade(notes(0.4, ((0, 523.3, 1), (0, 1046.5, 0.3)), 0.09)))
sound("go", peak=0.8)(lambda: fade(room(notes(1.0, ((0, 783.99, 1), (0, 1174.7, 0.8), (0, 1568, 0.6)), 0.3), 0.9, 0.25)[:, 0], b=0.2))


@sound("overtime")
def _():
    t = T(1.8)
    pulse = np.clip(np.sin(TAU * 2.5 * t) * 6, 0, 1)
    return fade(room(soft((np.sin(TAU * 311.1 * t) + 0.7 * np.sin(TAU * 466.2 * t) + 0.4 * np.sin(TAU * 622.3 * t)) * pulse * np.exp(-t / 1.6), 1.6), 1.2, 0.3), b=0.4)


def brass(t, f, bright=1.0):
    vib = 0.006 * np.sin(TAU * 5.2 * t) * np.clip(t * 2, 0, 1)
    return sum(np.sin(TAU * f * k * t + k * vib * 40) * np.exp(-k * 0.28 / bright) / 1.2 for k in range(1, 12))


@sound("goal", peak=0.97)
def _():
    t = T(3.4)
    blast = 1.5 * sweep(t, 120, 32, 0.18) * env(t, 0.002, 0.5) + 1.3 * noise(3.4, (160, 1.3, 1), (900, 1.2, 0.5)) * env(t, 0.002, 0.42) + 0.5 * noise(3.4, (3000, 1, 1)) * env(t, 0.001, 0.1)
    horn = np.zeros(len(t))
    for at, dur, chord in ((0.28, 0.32, (220, 277.2, 329.6)), (0.64, 0.32, (220, 293.7, 369.99)), (1.0, 1.5, (246.9, 311.1, 369.99, 493.9))):
        k, m = int(at * SR), int(dur * SR)
        s = T(dur)
        horn[k:k + m] += sum(brass(s, f, 1.2) for f in chord) * np.minimum(np.clip(s / 0.03, 0, 1), np.clip((dur - s) / 0.12, 0, 1))
    return fade(room(soft(blast + 0.16 * horn, 1.5), 1.8, 0.3), b=0.6)


# --- Crowd ----------------------------------------------------------------------------------------
def crowd(sec, voices, lo, hi, vowel, seed):
    """Many overlapping voices: pitched pulse trains through vowel-like humps, all periodic."""
    r = np.random.default_rng(seed)
    n = int(SR * sec)
    f = np.fft.rfftfreq(n, 1 / SR)
    f[0] = 1e-3
    out = np.zeros((n, 2))
    t = T(sec)
    for _ in range(voices):
        shift = r.uniform(0.85, 1.2)
        mag = sum(g * np.exp(-0.5 * (np.log2(f / (c * shift)) / w) ** 2) for c, w, g in vowel)
        x = np.fft.irfft(mag * np.exp(1j * r.uniform(0, TAU, len(f))), n)
        pitch = round(r.uniform(lo, hi) * sec) / sec
        x *= 0.45 + 0.55 * (0.5 + 0.5 * np.sin(TAU * pitch * t + 2 * np.sin(TAU * r.integers(1, 5) / sec * t))) ** 3
        x *= 0.55 + 0.45 * np.sin(TAU * r.integers(1, 9) / sec * t + r.uniform(0, TAU))
        pan = r.uniform(0.1, 0.9)
        out += np.stack([x * np.sqrt(1 - pan), x * np.sqrt(pan)], 1) / np.abs(x).max()
    return out / np.abs(out).max()


AH = ((700, 0.35, 1), (1150, 0.3, 0.7), (2600, 0.4, 0.25))
OH = ((420, 0.35, 1), (800, 0.3, 0.6), (2400, 0.4, 0.12))
sound("crowd_loop", loop=True, peak=0.5)(lambda: crowd(10, 46, 95, 240, OH + ((200, 0.8, 0.5),), 5) + 0.25 * np.stack([noise(10, (900, 1.2, 1)), noise(10, (900, 1.2, 1))], 1))


@sound("crowd_cheer", peak=0.9)
def _():
    t = T(5)
    claps = np.zeros((len(t), 2))
    burst = noise(0.03, (1500, 0.8, 1)) * np.exp(-T(0.03) / 0.007)
    for k in (rng.beta(1.4, 2.2, 1500) * (len(t) - 2000)).astype(int):
        claps[k:k + len(burst)] += burst[:, None] * rng.uniform(0.1, 0.6, 2)
    shape = np.clip(t / 0.25, 0, 1) * np.exp(-np.maximum(t - 1.5, 0) / 1.5)
    return fade((crowd(5, 60, 160, 420, AH, 9) + 0.22 * claps) * shape[:, None], b=0.8)


@sound("crowd_ooh", peak=0.75)
def _():
    t = T(2.2)
    return fade(crowd(2.2, 44, 130, 300, OH, 12) * (np.clip(t / 0.18, 0, 1) * np.exp(-np.maximum(t - 0.5, 0) / 0.5))[:, None], b=0.5)


# --- Stingers, menu clicks and music ----------------------------------------------------------------
def tune(sec, seq, wave_fn, tail=1.4):
    out = np.zeros(int(SR * sec))
    for at, dur, f, g in seq:
        k = int(at * SR)
        s = T(min(dur, sec - at))
        out[k:k + len(s)] += g * wave_fn(s, f) * np.minimum(np.clip(s / 0.015, 0, 1), np.clip((dur - s) / 0.08, 0, 1))
    return fade(room(soft(out * 0.35, 1.3), tail, 0.3), b=0.5)


sound("win")(lambda: tune(4, ((0, .22, 293.7, 1), (.24, .22, 370, 1), (.48, .22, 440, 1), (.72, .45, 587.3, 1.1), (1.2, .2, 493.9, 1), (1.44, 2.1, 587.3, 1), (1.44, 2.1, 440, .8), (1.44, 2.1, 370, .8), (1.44, 2.1, 146.8, 1)), brass))
sound("lose", peak=0.75)(lambda: tune(3.4, ((0, .5, 349.2, 1), (.52, .5, 311.1, 1), (1.04, 2, 261.6, 1), (1.04, 2, 207.7, .8), (1.04, 2, 130.8, .9)), lambda s, f: brass(s, f, 0.6)))
sound("ui_move", peak=0.35)(lambda: fade(notes(0.09, ((0, 1320, 1),), 0.02)))
sound("ui_ok", peak=0.55)(lambda: fade(notes(0.28, ((0, 880, 1), (0.05, 1318.5, 1)), 0.07)))
sound("ui_back", peak=0.5)(lambda: fade(notes(0.26, ((0, 880, 1), (0.05, 587.3, 1)), 0.07)))


@sound("music_menu", loop=True, peak=0.8)
def _():
    """An original 32-bar loop at 120 bpm in D minor: pads, bass, arpeggio, lead and drums."""
    beat, bars = 0.5, 32
    n = int(SR * beat * 4 * bars)
    mix = np.zeros((n, 2))
    hz = lambda m: 440 * 2 ** ((m - 69) / 12)

    def put(at, x, g, pan=0.5):
        k = (int(at * SR) + np.arange(len(x))) % n  # tails wrap round, so the loop is seamless
        np.add.at(mix, (k, 0), x * g * np.sqrt(1 - pan) * 1.41)
        np.add.at(mix, (k, 1), x * g * np.sqrt(pan) * 1.41)

    chords = [(50, 57, 60, 65), (46, 53, 57, 62), (53, 57, 60, 67), (48, 55, 58, 64), (50, 57, 60, 65), (55, 58, 62, 65), (46, 53, 58, 62), (45, 52, 55, 61)]
    s = T(2.5)
    pad_env = np.clip(s / 0.4, 0, 1) * np.clip((2.5 - s) / 0.5, 0, 1)
    pluck = lambda f, d: np.exp(-T(d * 4) / d) * sum(np.sin(TAU * f * k * T(d * 4)) / k ** 1.4 for k in range(1, 7))
    kt, st, ht = T(0.32), T(0.24), T(0.06)
    kick = sweep(kt, 165, 46, 0.03) * np.exp(-kt / 0.1)
    snare = noise(0.24, (1900, 0.9, 1), (320, 0.5, 0.5)) * np.exp(-st / 0.055)
    hat = noise(0.06, (9000, 0.5, 1)) * np.exp(-ht / 0.014)
    lead = {8: ((0, 74), (1.5, 72), (2, 69)), 9: ((0, 70), (1.5, 69), (3, 65)), 10: ((0, 72), (2, 76), (3, 74)), 11: ((0, 72), (2.5, 70)), 12: ((0, 74), (1.5, 77), (3, 76)), 13: ((0, 74), (2, 70), (3, 72)), 14: ((0, 74), (2, 77)), 15: ((0, 76), (2, 73))}
    for bar in range(bars):
        c, t0, full = chords[bar % 8], bar * 4 * beat, bar >= 8
        for i, m in enumerate(c):
            f = hz(m)
            x = sum(np.sin(TAU * f * d * k * s + i) / k ** 1.8 for d in (0.997, 1.003) for k in (1, 2, 3, 4)) * pad_env
            put(t0, x, 0.05, 0.25 + 0.17 * i)
        for e in range(8):
            if full or e in (0, 3, 6):
                put(t0 + e * beat / 2, pluck(hz(c[0] - 12 + (12 if e in (3, 7) else 0)), 0.11), 0.2)
        for e in range(16):
            put(t0 + e * beat / 4, pluck(hz(c[(e * 3 + bar) % 4] + 12 + 12 * ((e // 4) % 2)), 0.06), 0.05 + 0.03 * (e % 4 == 0), 0.3 + 0.4 * (e % 2))
        if full:
            for b in range(4):
                put(t0 + b * beat, kick, 0.55)
                put(t0 + (b + 0.5) * beat, hat, 0.12, 0.6)
                if b % 2:
                    put(t0 + b * beat, snare, 0.3)
            for at, m in lead.get(8 + bar % 8, ()):
                if bar >= 16:
                    put(t0 + at * beat, pluck(hz(m), 0.3), 0.12, 0.45)
                    put(t0 + (at + 0.75) * beat, pluck(hz(m), 0.3), 0.045, 0.75)
    return soft(mix * 0.9, 1.2)


def main():
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[1:])
    bad = 0
    print(f"{'sound':14s} {'sec':>6s} {'ch':>2s} {'peak':>5s} {'rms':>5s}  seam")
    for name, (fn, loop, peak) in SOUNDS.items():
        if only and name not in only:
            continue
        x = np.asarray(fn(), dtype=float)
        x = x - x.mean(0)
        x *= peak / np.abs(x).max()
        assert np.isfinite(x).all(), name
        ch = 1 if x.ndim == 1 else x.shape[1]
        seam = ""
        if loop:  # the jump from last to first sample must look like any other step in the wave
            step = np.abs(np.diff(x, axis=0)).max()
            jump = np.abs(x[0] - x[-1]).max()
            ok = jump <= step * 1.05
            bad += not ok
            seam = f"{'ok' if ok else 'CLICK'} ({jump:.3f} vs {step:.3f})"
        else:
            ends = max(np.abs(x[0]).max(), np.abs(x[-1]).max())
            bad += ends > 0.02
            seam = "" if ends <= 0.02 else f"END NOT SILENT {ends:.3f}"
        with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
            w.setnchannels(ch); w.setsampwidth(2); w.setframerate(SR)
            w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
        print(f"{name:14s} {len(x) / SR:6.2f} {ch:2d} {np.abs(x).max():5.2f} {np.sqrt((x ** 2).mean()):5.3f}  {seam}")
    print(f"{len(SOUNDS)} sounds, {bad} problems")
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
