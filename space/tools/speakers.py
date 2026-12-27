# Makes space/data/speakers.bin from the Berlin recording named in docs/SOURCES.md
# usage: speakers.py RECORDING.sofa OUT
# PICKS: turn of the head and loudspeaker that come closest to each place, right side with a stroke

import struct
import sys
import h5py
import numpy as np

RATE, BEFORE, BORDER, FADE, LENGTH, N, ROOM = 48000, 24, 139, 48, 14400, 1 << 17, -3
PLACES = [("L", 30, 0), ("C", 0, 0), ("Lc", 15, 0), ("Lw", 60, 0), ("Lss", 90, 0), ("Ls", 110, 0), ("Lb", 145, 0), ("Cb", 180, 0),
          ("Tfl", 40, 45), ("Tl", 90, 50), ("Tbl", 140, 45), ("Tfc", 0, 45), ("T", 0, 90), ("Tbc", 180, 45)]
PICKS = {"L": (1135, 8), "L'": (568, 0), "C": (1034, 0), "Lc": (444, 1), "Lc'": (1103, 15), "Lw": (1152, 1), "Lw'": (1045, 14), "Lss": (511, 10), "Lss'": (604, 14), "Ls": (557, 3), "Ls'": (1089, 13), "Lb": (724, 11), "Lb'": (1127, 12), "Cb": (949, 4), "Tfl": (783, 16), "Tfl'": (1154, 19), "Tl": (1178, 16), "Tl'": (713, 19), "Tbl": (1139, 17), "Tbl'": (798, 18), "Tfc": (1652, 19), "T": (945, 20), "Tbc": (300, 18)}
FREQS = np.fft.rfftfreq(N, 1 / RATE)


def first(x):
    e = np.abs(x)
    return int(np.argmax(e > 0.25 * e.max()))


def smooth(power, octaves):
    total = np.concatenate([[0], np.cumsum(power)])
    low = np.searchsorted(FREQS, FREQS * 2 ** (-octaves / 2))
    high = np.maximum(low + 1, np.searchsorted(FREQS, FREQS * 2 ** (octaves / 2), "right"))
    return (total[high] - total[low]) / (high - low)


def least(gain):
    cep = np.fft.irfft(np.log(gain))
    cep[1 : N // 2] *= 2
    cep[N // 2 + 1 :] = 0
    return np.fft.irfft(np.exp(np.fft.rfft(cep)))[:4096] * np.hanning(8192)[4096:]


def filtered(x, h):
    return np.fft.irfft(np.fft.rfft(x, N) * np.fft.rfft(h, N), N)[:, : x.shape[1]]


def start(x):
    s = min(first(x[0]), first(x[1])) - BEFORE
    return np.pad(x, ((0, 0), (0, LENGTH)))[:, s : s + LENGTH]


def power(x):
    return (np.abs(np.fft.rfft(x, N)) ** 2).sum(0)


def split(x):
    ramp = np.zeros(LENGTH)
    ramp[:BORDER] = 1
    ramp[BORDER : BORDER + FADE] = 0.5 + 0.5 * np.cos(np.pi * (np.arange(FADE) + 0.5) / FADE)
    return x * ramp, x * (1 - ramp)


def level(x, a=300, b=4000):
    p = power(x) if x.ndim == 2 else x
    return np.sqrt(p[(FREQS > a) & (FREQS < b)].mean())


def loud(x):
    p = power(x) if x.ndim == 2 else x
    shelf = 10 ** (np.interp(np.log2(np.maximum(FREQS, 1) / 1000), [-0.5, 1.5], [0, 4]) / 10)
    keep = (FREQS > 100) & (FREQS < 16000)
    return np.sqrt((p * shelf / np.maximum(FREQS, 1))[keep].sum() / (shelf / np.maximum(FREQS, 1))[keep].sum())


def difference(x):
    d = split(x)[0]
    p = [(np.abs(np.fft.rfft(e, N)) ** 2)[(FREQS > 500) & (FREQS < 8000)].mean() for e in d]
    return 10 * np.log10(p[0] / p[1])


def main():
    with h5py.File(sys.argv[1]) as f:
        heard = {n: start(f["Data.IR"][m, :, :, i].astype(np.float64)) for n, (m, i) in PICKS.items()}
    pairs = {}
    for name, azimuth, _ in PLACES:
        a = heard[name]
        b = heard.get(name + "'")
        if b is None:
            direct, rest = split(a)
            ear = int(level(direct[1:2]) > level(direct[0:1]))
            straight = np.roll(direct[ear], BEFORE - first(direct[ear]))
            pairs[name] = (np.stack([straight, straight]) + rest * (level(np.stack([straight, straight])) / level(direct)), None)
            continue
        b = b[::-1]
        best = a if abs(difference(a)) > abs(difference(b)) else b
        direct = split(best)[0]
        lefts = []
        for own in (a, b):
            rest = split(own)[1] * (level(direct) / level(split(own)[0]))
            lefts.append(direct + rest)
        pairs[name] = tuple(lefts)
    everyone = [x for p in pairs.values() for x in p if x is not None]
    everyone = [x / level(split(x)[0]) for x in everyone]
    front = [x / level(split(x)[0]) for n in ("L", "C") for x in pairs[n] if x is not None]
    mean = np.mean([power(split(x)[0]) for x in everyone], 0) * 0.35 + np.mean([power(split(x)[0]) for x in front], 0) * 0.65
    mean = smooth(mean, 0.6)
    mean /= mean[(FREQS > 500) & (FREQS < 1500)].mean()
    wish = np.clip(1 / np.sqrt(mean), 10 ** (-20 / 20), 10 ** (6 / 20))
    wish[FREQS < 200] = np.interp(FREQS[FREQS < 200], [0, 30, 60, 200], [1, 1, 10 ** (6 / 20), wish[np.searchsorted(FREQS, 200)]])
    wish[FREQS > 16000] = wish[np.searchsorted(FREQS, 16000)]
    neutral = least(np.sqrt(smooth(wish ** 2, 0.4)))
    out = []
    for name, azimuth, elevation in PLACES:
        for side, x in zip((1, -1), pairs[name]):
            if x is None:
                continue
            x = filtered(x, neutral)
            end = 4800
            x[:, -end:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(end) / end)
            d, r = split(x)
            x = d / loud(d) + r / loud(r) * 10 ** (ROOM / 20)
            if side < 0:
                x = x[::-1]
            out.append((side * azimuth if azimuth not in (0, 180) else azimuth, elevation, x))
    with open(sys.argv[2], "wb") as f:
        f.write(b"OWSP" + struct.pack("<4I", len(out), LENGTH, BORDER, FADE))
        for a, e, x in out:
            scale = np.abs(x).max() / 32767
            f.write(struct.pack("<2if", a, e, scale) + np.round(x / scale).astype("<i2").tobytes())
            d, r = split(x)
            ear = 0 if a >= 0 else 1
            tone = [10 * np.log10(smooth(power(d), 0.5)[np.searchsorted(FREQS, q)]) for q in (100, 250, 1000, 2500, 4000, 6500, 10000, 14000)]
            print(f"{a:5} {e:3}  near ear louder by {difference(x) * (1 if a >= 0 else -1):5.1f} dB, later at far ear by {(first(x[1 - ear]) - first(x[ear])) / 48:5.2f} ms, direct/rest {20 * np.log10(loud(d) / loud(r)):5.1f}, loud {20 * np.log10(loud(x)):5.1f}  " + " ".join(f"{t - tone[2]:5.1f}" for t in tone))


main()
