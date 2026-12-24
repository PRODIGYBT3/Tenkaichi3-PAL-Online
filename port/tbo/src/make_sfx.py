#!/usr/bin/env python3
"""The online and main menus' own sounds (PAL port): synthesized here, from nothing but sine waves, noise and
envelopes (no recording, no sample of any game): port/tbo/sfx/<name>.wav, 16-bit mono 48 kHz. Short, faded in and out
(no clicks), their peaks at -6 dBFS (the beam's far lower). Prints each one's length and peak.
    python port/tbo/src/make_sfx.py"""
import math, pathlib, random, struct, wave

RATE = 48000
OUT = pathlib.Path(__file__).resolve().parent.parent / "sfx"


def env(n, attack, release):
    a, r = int(attack * RATE), int(release * RATE)
    out = []
    for i in range(n):
        g = 1.0
        if i < a:
            g = 0.5 - 0.5 * math.cos(math.pi * i / a)  # (raised cosine: no click)
        if i > n - r:
            k = (n - i) / r
            g *= 0.5 - 0.5 * math.cos(math.pi * k)
        out.append(g)
    return out


def tone(f0, f1, secs, shape="sine", attack=0.004, release=0.03, vib=0.0):
    n = int(secs * RATE)
    e = env(n, attack, release)
    ph, out = 0.0, []
    for i in range(n):
        t = i / n
        f = f0 * (f1 / f0) ** t  # (an exponential glide)
        f *= 1.0 + vib * math.sin(2 * math.pi * 7 * i / RATE)
        ph += 2 * math.pi * f / RATE
        s = math.sin(ph)
        if shape == "soft":  # a little of the third and fifth harmonic: a scouter's beep
            s = 0.8 * s + 0.15 * math.sin(3 * ph) + 0.05 * math.sin(5 * ph)
        out.append(s * e[i])
    return out


def noise(secs, lo, hi, attack, release, seed=1):
    """band-limited noise (two one-pole filters), its band gliding from lo to hi: a whoosh of air / ki"""
    rnd = random.Random(seed)
    n = int(secs * RATE)
    e = env(n, attack, release)
    a = b = 0.0
    out = []
    for i in range(n):
        t = i / n
        fc_hi = lo + (hi - lo) * t
        k1 = 1 - math.exp(-2 * math.pi * fc_hi / RATE)
        k2 = 1 - math.exp(-2 * math.pi * fc_hi * 0.35 / RATE)
        x = rnd.uniform(-1, 1)
        a += k1 * (x - a)
        b += k2 * (a - b)
        out.append((a - b) * 3.0 * e[i])
    return out


def mix(*parts):
    n = max(len(p) + int(at * RATE) for p, _, at in parts)
    out = [0.0] * n
    for p, gain, at in parts:
        o = int(at * RATE)
        for i, s in enumerate(p):
            if o + i < n:
                out[o + i] += s * gain
    return out


def pad(x, secs):
    return x + [0.0] * int(secs * RATE)


def write(name, x, peak_db=-6.0):
    peak = max(1e-9, max(abs(s) for s in x))
    g = 10 ** (peak_db / 20) / peak
    OUT.mkdir(parents=True, exist_ok=True)
    with wave.open(str(OUT / f"{name}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s * g)) * 32767)) for s in x))
    print(f"{name}.wav: {len(x) / RATE * 1000:.0f} ms, peak {peak_db:+.0f} dBFS")


# moving between options: a short soft scouter blip
write("move", tone(1850, 2100, 0.055, "soft", 0.003, 0.03), -10)
# confirming: two rising ki chimes and a breath of air
write("confirm", mix((tone(880, 1320, 0.16, "soft", 0.004, 0.08), 1.0, 0), (tone(1320, 1980, 0.14, "soft", 0.004, 0.08), 0.7, 0.05),
                     (noise(0.22, 600, 3800, 0.01, 0.15, 3), 0.25, 0)), -7)
# going back: a falling soft whoosh and a low blip
write("back", mix((noise(0.16, 2600, 500, 0.008, 0.11, 5), 0.6, 0), (tone(900, 520, 0.12, "sine", 0.004, 0.07), 0.7, 0.01)), -9)
# an error / something locked: a low, soft double hum (no buzz)
write("error", mix((tone(220, 200, 0.10, "soft", 0.006, 0.05), 1.0, 0), (tone(196, 180, 0.12, "soft", 0.006, 0.07), 1.0, 0.12)), -9)
# a page opening: a rising whoosh of ki with a faint chime at its end
write("open", mix((noise(0.26, 400, 4200, 0.03, 0.12, 7), 0.8, 0), (tone(1600, 2400, 0.12, "sine", 0.01, 0.08), 0.3, 0.14)), -10)
# a page closing: the same, falling
write("close", mix((noise(0.22, 3600, 500, 0.01, 0.14, 9), 0.8, 0), (tone(1400, 900, 0.10, "sine", 0.01, 0.07), 0.25, 0.02)), -11)
# the energy beam over a button: very faint airy shimmer
write("sweep", mix((noise(0.32, 2500, 7000, 0.08, 0.18, 11), 1.0, 0), (tone(3200, 3600, 0.3, "sine", 0.08, 0.18, 0.002), 0.15, 0)), -26)
# a rival found: a power-up rising through a chord, then a bright ring
write("found", pad(mix((noise(0.45, 300, 5000, 0.05, 0.1, 13), 0.5, 0), (tone(330, 660, 0.45, "soft", 0.02, 0.1, 0.004), 0.6, 0),
                       (tone(660, 660, 0.35, "soft", 0.005, 0.25), 0.6, 0.42), (tone(990, 990, 0.35, "soft", 0.005, 0.25), 0.45, 0.42),
                       (tone(1320, 1320, 0.35, "sine", 0.005, 0.25), 0.35, 0.42)), 0.02), -6)

# (the page before an online fight and a tournament's champion: vs_sfx.py)
