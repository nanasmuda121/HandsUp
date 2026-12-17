#!/usr/bin/env python3
"""Generate crisp 22050 Hz PCM sound effects and ambient loops for HANDS UP -> handsup_audio.huau."""
import math
import os
import struct
import numpy as np

RATE = 22050


def norm_clip(x, peak=0.88):
    m = float(np.max(np.abs(x))) if len(x) else 1.0
    if m > 1e-6:
        x = x * (peak / m)
    return np.clip(x * 32767.0, -32767, 32767).astype(np.int16)


def make_gunshot(dur, f_lo, f_hi, tail_decay, punch_ms=18):
    n = int(RATE * dur)
    t = np.arange(n, dtype=np.float64) / RATE
    rng = np.random.default_rng(int(f_lo * 10 + f_hi))
    noise = rng.normal(0.0, 1.0, n)
    # Band-shape crack + low thump + alley echo tail
    env_crack = np.exp(-t * tail_decay)
    env_body = np.exp(-t / (punch_ms * 0.001))
    freq = f_hi * np.exp(-t * 35.0) + f_lo
    phase = 2.0 * math.pi * np.cumsum(freq) / RATE
    body = np.sin(phase) * env_body
    # Simple 1-pole lowpass + alley slapback echo at 55ms and 110ms
    sig = 0.65 * noise * env_crack + 0.75 * body
    d1 = int(0.055 * RATE)
    d2 = int(0.115 * RATE)
    out = sig.copy()
    if d1 < n:
        out[d1:] += 0.30 * sig[: n - d1]
    if d2 < n:
        out[d2:] += 0.16 * sig[: n - d2]
    return norm_clip(out, 0.92)


def make_siren_loop(dur=2.4):
    n = int(RATE * dur)
    t = np.arange(n, dtype=np.float64) / RATE
    # Classic 2004 US patrol cruiser wail/yelp hybrid
    mod = 0.5 - 0.5 * np.cos(2.0 * math.pi * t / (dur * 0.5))
    f = 620.0 + 780.0 * mod
    ph = 2.0 * math.pi * np.cumsum(f) / RATE
    sig = 0.65 * np.sin(ph) + 0.25 * np.sin(2.0 * ph) + 0.10 * np.sin(3.0 * ph)
    # Gentle seamless loop fade at edges
    fade = np.minimum(1.0, np.minimum(t / 0.04, (dur - t) / 0.04))
    return norm_clip(sig * fade, 0.72)


def make_radio_chirp():
    dur = 0.55
    n = int(RATE * dur)
    t = np.arange(n, dtype=np.float64) / RATE
    rng = np.random.default_rng(42)
    static = rng.normal(0.0, 0.18, n)
    # Motorola MDC-style squelch pre-tone + squelch tail
    beep1 = np.where((t >= 0.02) & (t < 0.07), np.sin(2 * math.pi * 1850.0 * t), 0.0)
    beep2 = np.where((t >= 0.08) & (t < 0.12), np.sin(2 * math.pi * 2400.0 * t), 0.0)
    tail = np.where((t >= 0.42) & (t < 0.52), rng.normal(0.0, 0.35, n) * np.exp(-(t - 0.42) * 18.0), 0.0)
    sig = 0.6 * beep1 + 0.55 * beep2 + static * 0.35 + tail
    return norm_clip(sig, 0.75)


def make_engine_loop(dur=1.2, base_hz=58.0):
    n = int(RATE * dur)
    t = np.arange(n, dtype=np.float64) / RATE
    # Smooth periodic V8 rumble (integer cycles so loop is click-free!)
    c1 = round(base_hz * dur) / dur
    ph = 2.0 * math.pi * c1 * t
    sig = 0.55 * np.sin(ph) + 0.35 * np.sin(2.0 * ph + 0.4) + 0.22 * np.sin(3.0 * ph) + 0.14 * np.sin(4.0 * ph)
    rng = np.random.default_rng(7)
    sig += 0.05 * rng.normal(0.0, 1.0, n)
    return norm_clip(sig, 0.65)


def make_city_ambience(dur=4.0):
    n = int(RATE * dur)
    t = np.arange(n, dtype=np.float64) / RATE
    rng = np.random.default_rng(2004)
    # Brown-ish distant city traffic hum + dark G-funk / 2004 crime bass pad
    w = rng.normal(0.0, 1.0, n)
    lp = np.zeros(n)
    acc = 0.0
    for i in range(n):
        acc = 0.96 * acc + 0.04 * w[i]
        lp[i] = acc
    c_bass = round(55.0 * dur) / dur
    pad = 0.18 * np.sin(2.0 * math.pi * c_bass * t) + 0.08 * np.sin(2.0 * math.pi * (c_bass * 1.5) * t)
    sig = lp * 1.8 + pad * (0.65 + 0.35 * np.sin(2.0 * math.pi * t / dur))
    return norm_clip(sig, 0.36)


def make_simple(kind):
    if kind == "punch":
        n = int(RATE * 0.22); t = np.arange(n) / RATE
        rng = np.random.default_rng(11)
        f = 190.0 * np.exp(-t * 28.0) + 48.0
        s = np.sin(2 * math.pi * np.cumsum(f) / RATE) * np.exp(-t * 18.0) + 0.45 * rng.normal(0, 1, n) * np.exp(-t * 42.0)
        return norm_clip(s, 0.88)
    if kind == "footstep":
        n = int(RATE * 0.11); t = np.arange(n) / RATE
        rng = np.random.default_rng(12)
        s = (np.sin(2 * math.pi * 115.0 * t) * 0.5 + rng.normal(0, 0.5, n)) * np.exp(-t * 38.0)
        return norm_clip(s, 0.45)
    if kind == "door_slam":
        n = int(RATE * 0.30); t = np.arange(n) / RATE
        rng = np.random.default_rng(13)
        s = (np.sin(2 * math.pi * 92.0 * t) + 0.5 * rng.normal(0, 1, n)) * np.exp(-t * 22.0)
        return norm_clip(s, 0.82)
    if kind == "horn":
        n = int(RATE * 0.42); t = np.arange(n) / RATE
        env = np.minimum(1.0, np.minimum(t / 0.02, (0.42 - t) / 0.04))
        s = (np.sin(2 * math.pi * 349.2 * t) + 0.85 * np.sin(2 * math.pi * 440.0 * t) + 0.3 * np.sin(2 * math.pi * 698.4 * t)) * env
        return norm_clip(s, 0.72)
    if kind == "crash":
        n = int(RATE * 0.65); t = np.arange(n) / RATE
        rng = np.random.default_rng(14)
        s = (rng.normal(0, 1, n) + 0.7 * np.sin(2 * math.pi * 65.0 * t)) * np.exp(-t * 7.5)
        return norm_clip(s, 0.90)
    if kind == "cash":
        n = int(RATE * 0.45); t = np.arange(n) / RATE
        b1 = np.where(t < 0.14, np.sin(2 * math.pi * 1318.5 * t) * np.exp(-t * 16.0), 0.0)
        b2 = np.where(t >= 0.09, np.sin(2 * math.pi * 1760.0 * t) * np.exp(-(t - 0.09) * 10.0), 0.0)
        return norm_clip(b1 + b2, 0.78)
    if kind == "wanted_up":
        n = int(RATE * 0.55); t = np.arange(n) / RATE
        b1 = np.where(t < 0.18, np.sin(2 * math.pi * 520.0 * t), 0.0)
        b2 = np.where(t >= 0.18, np.sin(2 * math.pi * 780.0 * t) * np.exp(-(t - 0.18) * 5.0), 0.0)
        return norm_clip(b1 + b2, 0.78)
    if kind == "cuff_arrest":
        n = int(RATE * 0.50); t = np.arange(n) / RATE
        rng = np.random.default_rng(15)
        c1 = np.where((t >= 0.02) & (t < 0.07), rng.normal(0, 1, n) * np.exp(-(t - 0.02) * 80.0) + np.sin(2 * math.pi * 2900.0 * t), 0.0)
        c2 = np.where((t >= 0.14) & (t < 0.22), rng.normal(0, 1, n) * np.exp(-(t - 0.14) * 70.0) + np.sin(2 * math.pi * 3200.0 * t), 0.0)
        sting = np.sin(2 * math.pi * 110.0 * t) * np.exp(-t * 4.5)
        return norm_clip(c1 + c2 + 0.6 * sting, 0.85)
    if kind == "mission_pass":
        n = int(RATE * 1.1); t = np.arange(n) / RATE
        notes = [(0.0, 261.63), (0.16, 329.63), (0.32, 392.00), (0.50, 523.25)]
        s = np.zeros(n)
        for t0, f in notes:
            m = t >= t0
            s[m] += np.sin(2 * math.pi * f * (t[m] - t0)) * np.exp(-(t[m] - t0) * 4.5)
        return norm_clip(s, 0.82)
    raise ValueError(kind)


def main():
    clips = {
        "pistol": make_gunshot(0.32, 110.0, 950.0, 18.0, 16),
        "revolver": make_gunshot(0.42, 90.0, 820.0, 13.0, 22),
        "smg": make_gunshot(0.24, 130.0, 1150.0, 24.0, 12),
        "shotgun": make_gunshot(0.55, 65.0, 650.0, 9.5, 32),
        "carbine": make_gunshot(0.38, 95.0, 1050.0, 15.0, 18),
        "siren": make_siren_loop(2.4),
        "radio": make_radio_chirp(),
        "engine": make_engine_loop(1.2, 58.0),
        "ambience": make_city_ambience(4.0),
        "punch": make_simple("punch"),
        "footstep": make_simple("footstep"),
        "door_slam": make_simple("door_slam"),
        "horn": make_simple("horn"),
        "crash": make_simple("crash"),
        "cash": make_simple("cash"),
        "wanted_up": make_simple("wanted_up"),
        "cuff_arrest": make_simple("cuff_arrest"),
        "mission_pass": make_simple("mission_pass"),
    }
    out = "/root/HandsUp/android/app/src/main/assets/handsup_audio.huau"
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"HUAU")
        f.write(struct.pack("<II", RATE, len(clips)))
        for name, pcm in clips.items():
            nb = name.encode("utf-8")
            f.write(struct.pack("<HI", len(nb), len(pcm)))
            f.write(nb)
            f.write(pcm.tobytes())
    print(f"Wrote {len(clips)} audio clips -> {out} ({os.path.getsize(out)/1024:.1f} KB)")


if __name__ == "__main__":
    main()
