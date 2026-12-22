#!/usr/bin/env python3
"""Checks the recordings made by "Tools/ue.sh test sound" against the sounds the game ships with.

  Tools/check_sound.py <folder with the recordings>

The one-shots in each recording are named by matched filter: those of the event must be there, and nothing else. Loops are found by searching for pieces of the recording in the loop, and the engine by how
its pitch moves.
"""
import glob
import os
import sys
import wave
from concurrent.futures import ProcessPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCES = os.path.join(HERE, "..", "Assets", "Audio")
SR = 16000  # plenty to tell the sounds apart, and quick


def load(path, rate=SR):
    with wave.open(path) as w:
        x = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, w.getnchannels()).astype(np.float64) / 32768
        sr = w.getframerate()
    return resample(x.mean(1), rate / sr) if rate else (x, sr)


def resample(x, factor):
    """Band-limited resampling through the spectrum."""
    n = max(8, int(round(len(x) * factor)))
    spec = np.fft.rfft(x)
    out = np.zeros(n // 2 + 1, complex)
    k = min(len(spec), len(out))
    out[:k] = spec[:k]
    return np.fft.irfft(out, n) * (n / len(x))


def match(x, t):
    """Best normalised correlation of template t anywhere in x, and where. Stretches 30 dB below the loudest do not count."""
    n = len(x) + len(t)
    size = 1 << int(np.ceil(np.log2(n)))
    c = np.fft.irfft(np.fft.rfft(x, size) * np.conj(np.fft.rfft(t, size)), size)[: max(1, len(x) - len(t) // 2)]
    power = np.concatenate([[0], np.cumsum(x ** 2)])
    end = np.minimum(np.arange(len(c)) + len(t), len(x))
    local = np.maximum(power[end] - power[: len(c)], 0)
    r = np.abs(c) / (np.sqrt(np.maximum(local, 1e-3 * local.max() + 1e-12)) * np.linalg.norm(t) + 1e-12)
    i = int(np.argmax(r))
    return float(r[i]), i / SR


def shifted(t, by):
    """t delayed by a fraction of a sample."""
    n = len(t) + 8
    return np.fft.irfft(np.fft.rfft(t, n) * np.exp(-2j * np.pi * np.fft.rfftfreq(n) * by), n)[: len(t)]


def peel(x, forms, most=6):
    """Names the one-shots in x: finds the best match, subtracts it and looks again."""
    out = []
    x = x.copy()
    whole = np.sum(x ** 2)
    for _ in range(most):
        r, at, name, t = max(((*match(x, t[: int(SR * .5)]), n, t) for n, ts in forms.items() for t in ts), key=lambda v: v[0])
        if r < .25:
            break
        # A repeating note fits at several places; the whole sound only at one.
        i = int(round(at * SR))
        near = range(max(0, i - SR // 16), min(len(x) - 64, i + SR // 16))
        size = 1 << int(np.ceil(np.log2(len(x) + len(t))))
        c = np.abs(np.fft.irfft(np.fft.rfft(x, size) * np.conj(np.fft.rfft(t, size)), size))
        i = near[int(np.argmax(c[near.start:near.stop]))]
        at = i / SR
        size = min(len(t), len(x) - i)
        t = t[:size]
        cut = max(((np.dot(x[i:i + size], v), v) for v in (shifted(t, k / 8) for k in range(-4, 5))), key=lambda v: abs(v[0]))
        gain = cut[0] / (np.dot(cut[1], cut[1]) + 1e-12)
        x[i:i + size] -= gain * cut[1]
        if not any(n == name and abs(at - b) < .1 for n, _, b, _ in out):
            out.append((name, r, at, float(gain ** 2 * np.dot(cut[1], cut[1]) / whole)))  # last: share of all the energy
        if np.sum(x ** 2) < .02 * whole:
            break
    return out


def one(job):
    path, forms = job
    return peel(load(path), forms)


def seam(path, loop):
    """Compares the 40 ms around the point where a loop starts over with the rest of the recording."""
    x, sr = load(path, None)
    t, _ = load(loop, None)
    x, t = x.mean(1), t.mean(1)
    two = np.concatenate([t, t])
    size = 1 << int(np.ceil(np.log2(len(two) + len(x))))
    c = np.fft.irfft(np.fft.rfft(two, size) * np.conj(np.fft.rfft(x, size)), size)[: len(t)]
    lag = int(np.argmax(c))
    y = np.concatenate([two, t])[lag: lag + len(x)]
    y = y * (np.dot(x, y) / np.dot(y, y))
    n = sr // 50
    err = np.sqrt([np.mean((x[i:i + n] - y[i:i + n]) ** 2) for i in range(0, len(x) - n, n)])
    at = ((len(t) - lag) % len(t)) // n
    level = np.sqrt(np.mean(y ** 2))
    usual = np.median(err[5:-5])
    return err[max(0, at - 1): at + 2].max() / level, usual / level, np.dot(x, y) / (np.linalg.norm(x) * np.linalg.norm(y)), at * n / sr


def share(x, loop, speeds=(1.0,), piece=.8):
    """How much of x is this loop: pieces of the recording are searched for in the endlessly repeated loop."""
    n = int(SR * piece)
    best = []
    tiles = [np.concatenate([v, v[:n]]) for v in (resample(loop, 1 / p) for p in speeds)]
    for i in range(0, len(x) - n + 1, n):
        t = x[i:i + n]
        if np.linalg.norm(t) < .03 * np.sqrt(n) * np.abs(x).max():
            continue
        best.append(max(match(v, t)[0] for v in tiles))
    return float(np.mean(best)) if best else 0.0


def spectrum(x, width=4096):
    """Mean magnitude on a logarithmic frequency axis (48 steps an octave, 40 Hz to 7.6 kHz)."""
    w = np.hanning(width)
    frames = [np.abs(np.fft.rfft(x[i:i + width] * w)) for i in range(0, max(1, len(x) - width + 1), width // 2) if len(x[i:i + width]) == width]
    mag = np.mean(frames, 0) if frames else np.abs(np.fft.rfft(np.pad(x, (0, max(0, width - len(x))))[:width] * w))
    f = 40 * 2 ** (np.arange(0, 364) / 48)
    return np.interp(f, np.fft.rfftfreq(width, 1 / SR), mag)


def shape(s):
    s = np.log(s + 1e-4 * s.max() + 1e-12)
    return (s - s.mean()) / (s.std() + 1e-12)


PITCH = ["ball_soft", "ball_hit", "ball_slam", "crash_1", "crash_2", "crash_3", "pad_small", "pad_big", "land", "jump", "double_jump", "dodge", "boost_start"]
ONE_SHOTS = {  # recording: sounds that must be in it (one of a group is enough), sounds that may be
    # A match is heard softly behind the menu.
    "menu_ok": (["ui_ok"], PITCH), "menu_back": (["ui_back"], PITCH), "menu_move": (["ui_move"], PITCH),
    "countdown": (["count", "go"], ["land"]), "boost": (["boost_start"], ["pad_small"]), "jump_double_land": (["jump", "double_jump", "land"], []), "dodge": (["dodge"], []),
    "ball_soft": (["ball_soft"], []), "ball_hit": (["ball_hit"], []), "ball_slam": (["ball_slam"], []),
    "crash": ([("crash_1", "crash_2", "crash_3")], ["crash_1", "crash_2", "crash_3", "land"]), "pad_small": (["pad_small"], []), "pad_big": (["pad_big"], []),
    "goal": (["goal", "crowd_cheer"], ["ball_hit", "ball_slam", "ball_soft"]), "near_miss": (["crowd_ooh"], ["ball_hit", "ball_slam", "ball_soft"]),
    "overtime": (["overtime"], ["count", "land"]), "win": (["win", "crowd_cheer"], []), "lose": (["lose", "crowd_cheer"], []),
}
LOOPS = {"menu_music": "music_menu", "boost": "boost_loop", "skid": "skid_loop", "wind": "wind_loop", "crowd": "crowd_loop"}
VARIES = ("ball_", )  # played at a slightly random speed


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = sys.argv[1]
    src = {os.path.basename(p)[:-4]: load(p) for p in sorted(glob.glob(os.path.join(SOURCES, "*.wav")))}
    rec = {os.path.basename(p)[:-4]: p for p in sorted(glob.glob(os.path.join(folder, "*.wav")))}
    bad = 0

    def say(ok, text):
        nonlocal bad
        bad += not ok
        print(("PASS " if ok else "FAIL ") + text)

    shots = [n for n in src if not n.endswith("_loop") and n != "music_menu"]
    speeds = {n: np.arange(.94, 1.071, .005) if n.startswith(VARIES) else [1.0] for n in shots}
    forms = {n: [resample(src[n], 1 / p) for p in speeds[n]] for n in shots}
    jobs = [n for n in ONE_SHOTS if n in rec]
    with ProcessPoolExecutor(10) as pool:
        heard = dict(zip(jobs, pool.map(one, [(rec[n], forms) for n in jobs])))
    for name, (wanted, maybe) in ONE_SHOTS.items():
        if name not in rec:
            say(False, f"{name}: no recording")
            continue
        got = heard[name]
        there = {n for n, *_ in got}
        groups = [w if isinstance(w, tuple) else (w,) for w in wanted]
        missing = [" or ".join(g) for g in groups if not there & set(g)]
        extra = sorted({n for n, r, _, energy in got if r > .5 and energy > .02} - {n for g in groups for n in g} - set(maybe))
        text = ", ".join(f"{n} at {at:.2f} s ({r:.2f})" for n, r, at, _ in sorted(got, key=lambda v: v[2]) if r > .5 or any(n in g for g in groups))
        say(not missing and not extra, f"{name}: {text or 'nothing recognised'}" + (f"; MISSING {', '.join(missing)}" if missing else "") + (f"; UNEXPECTED {', '.join(extra)}" if extra else ""))

    engine = spectrum(src["engine_loop"])

    def pitch(x):
        """Playback speed at which the engine loop fits this piece of sound best."""
        s = shape(spectrum(x))[60:300]
        steps = np.arange(-60, 61)
        fit = [float(np.mean(s * shape(np.interp(np.arange(364) - k, np.arange(364), engine))[60:300])) for k in steps]
        i = int(np.argmax(fit))
        return 2 ** (steps[i] / 48), fit[i]

    for name, wanted in LOOPS.items():
        if name not in rec:
            say(False, f"{name}: no recording")
            continue
        x = load(rec[name])
        x = x[len(x) // 5:]
        got = {n: share(x, src[n], np.arange(.92, 1.13, .005) if n == "boost_loop" else (1.0,), .12 if n == "boost_loop" else .8) for n in set(LOOPS.values())}
        other = max((v, n) for n, v in got.items() if n != wanted)
        say(got[wanted] > .3 and got[wanted] > 1.3 * other[0], f"{name}: {wanted} is playing (match {got[wanted]:.2f}; next {other[1]} {other[0]:.2f})")

    track = {}
    for name in ("engine_idle", "engine_accelerate", "engine_coast"):
        x = load(rec[name])
        q = len(x) // 4
        track[name] = [pitch(x[i * q: (i + 1) * q]) for i in range(4)]
    show = {k: " ".join(f"{p:.2f}" for p, _ in v) for k, v in track.items()}
    idle, up, down = (np.array([p for p, _ in track[k]]) for k in ("engine_idle", "engine_accelerate", "engine_coast"))
    idle = idle[1:]  # the revs are still falling at the start
    say(idle.std() < .05 and idle.mean() < .75, f"engine idles low and steady (speed {show['engine_idle']})")
    say(up[-1] > 1.5 * idle.mean() and up[-1] > up[0], f"engine revs up under throttle ({show['engine_accelerate']})")
    say(down[-1] < .9 * up[-1], f"engine falls off the throttle ({show['engine_coast']})")

    for n in src:
        if (n.endswith("_loop") or n == "music_menu") and "seam_" + n in rec:
            at_seam, usual, fit, at = seam(rec["seam_" + n], os.path.join(SOURCES, n + ".wav"))
            say(fit > .97 and at_seam < max(3 * usual, .03), f"{n} starts over at {at:.2f} s without a click (error there {at_seam * 100:.1f}%, elsewhere {usual * 100:.1f}%, match {fit:.3f})")

    print("\nLevels (dBFS)            length   peak    loudness")
    for name, path in rec.items():
        x, sr = load(path, None)
        peak = np.abs(x).max()
        block = sr // 10
        rms = np.sqrt([np.mean(x[i:i + block] ** 2) for i in range(0, max(1, len(x) - block), block)])
        loud = np.sqrt(np.mean(np.sort(rms ** 2)[len(rms) // 2:])) if len(rms) else 0
        clip = np.mean(np.abs(x) > .999)
        note = f"  CLIPS {clip * 100:.2f}% of the time" if clip > 1e-4 else ""
        print(f"  {name:22s} {len(x) / sr:6.2f} s {20 * np.log10(peak + 1e-9):6.1f} {20 * np.log10(loud + 1e-9):8.1f}{note}")
        if name != "match_mix" and peak < 10 ** (-40 / 20):
            say(False, f"{name}: nearly silent")
        if clip > 1e-4:
            bad += 1
    print(f"\n{'all sounds are where they belong' if not bad else str(bad) + ' problems'}")
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
