# Makes monitor/data/rooms.bin from the published recordings named in docs/SOURCES.md
# usage: rooms.py FOLDER OUT

import struct
import sys
import h5py
import numpy as np

RATE, BORDER, FADE = 48000, 115, 48
SEATS = [
    (1, 0, "Audiolab", "P1", 342, 13),
    (2, 0, "Classroom", "P1", 0, 3),
    (2, 1, "Classroom", "P2", 336, 292),
    (3, 0, "Audimax", "P2", 286, 279),
    (3, 1, "Audimax", "P1", 264, 10),
]

LEFT, RIGHT = (1131, 8), (883, 15)


def first(x):
    e = np.abs(x)
    return int(np.argmax(e > 0.25 * e.max()))


def length(x):
    e = np.cumsum((x ** 2).sum(0)[::-1])[::-1]
    late = 10 * np.log10(e / e[0] + 1e-30)
    return int(np.argmax(late < -52)) if (late < -52).any() else x.shape[1]


def smooth(power, freqs, octaves):
    total = np.concatenate([[0], np.cumsum(power)])
    low = np.searchsorted(freqs, freqs * 2 ** (-octaves / 2))
    high = np.maximum(low + 1, np.searchsorted(freqs, freqs * 2 ** (octaves / 2), "right"))
    return (total[high] - total[low]) / (high - low)


def least(gain):
    n = 2 * (len(gain) - 1)
    cep = np.fft.irfft(np.log(gain))
    cep[1 : n // 2] *= 2
    cep[n // 2 + 1 :] = 0
    return np.fft.irfft(np.exp(np.fft.rfft(cep)))


def wanted(freqs):
    return 10 ** (np.interp(np.log2(np.maximum(freqs, 1) / 1000), [0, 1, 2, 3, 4], [0, -1, -1.5, -4, -7]) / 20)


def matched(left, right, tone):
    n = 1 << 17
    freqs = np.fft.rfftfreq(n, 1 / RATE)
    power = [smooth((np.abs(np.fft.rfft(x, n)) ** 2).mean(0), freqs, 1) for x in (left, right)]
    middle = np.sqrt(power[0] * power[1])
    if tone:
        level = middle[(freqs > 300) & (freqs < 1500)].mean()
        wish = np.where((freqs > 30) & (freqs < 18000), wanted(freqs) * level ** 0.5 / middle ** 0.5, 1)
        wish = np.clip(wish, 10 ** (-10 / 20), 10 ** (np.where(freqs < 200, 6, 4) / 20))
        middle = middle * np.sqrt(smooth(wish ** 2, freqs, 0.5)) ** 2
    out = []
    for x, p in zip((left, right), power):
        g = np.clip(np.sqrt(middle / p), 10 ** (-8 / 20), 10 ** (8 / 20))
        h = least(g)[:4096] * np.hanning(8192)[4096:]
        out.append(np.stack([np.convolve(e, h)[: x.shape[1]] for e in x]))
    return out


def seat(left, right, tone=False):
    pair = []
    for x in (left, right):
        start = min(first(x[0]), first(x[1])) - 24
        pair.append(np.pad(x, ((0, 0), (max(0, -start), 0)))[:, max(0, start):])
    n = max(length(x) for x in pair)
    left, right = (np.pad(x, ((0, 0), (0, max(0, n - x.shape[1]))))[:, :n] for x in pair)
    left, right = matched(left, right, tone)
    paths = np.stack([left[0], left[1], right[0], right[1]])
    end = min(n // 4, 4800)
    paths[:, -end:] *= 0.5 + 0.5 * np.cos(np.pi * np.arange(end) / end)
    spectrum = (np.abs(np.fft.rfft(paths, 1 << 17)) ** 2).sum(0) / 2
    freqs = np.fft.rfftfreq(1 << 17, 1 / RATE)
    paths /= np.sqrt(spectrum[(freqs > 300) & (freqs < 3000)].mean())
    return paths


def cologne(folder, room, place, l, r):
    out = []
    for side, i in (("L", l), ("R", r)):
        with h5py.File(f"{folder}/BRIR_{room}_LS{side}_KU100_{place}_circ360.sofa") as f:
            out.append(f["Data.IR"][i, :, 0, :])
    return seat(*out)


def berlin(folder):
    with h5py.File(f"{folder}/FABIAN_MOBRIR_TUStudioSmall_measured.sofa") as f:
        d = f["Data.IR"]
        return seat(d[LEFT[0], :, :, LEFT[1]], d[RIGHT[0], :, :, RIGHT[1]], True)


def main():
    folder, target = sys.argv[1:3]
    seats = [(a, b, cologne(folder, *rest)) for a, b, *rest in SEATS]
    seats.insert(0, (0, 0, berlin(folder)))
    with open(target, "wb") as f:
        f.write(b"OWRM" + struct.pack("<I", len(seats)))
        for room, place, paths in seats:
            scale = np.abs(paths).max() / 32767
            f.write(struct.pack("<5If", room, place, paths.shape[1], BORDER, FADE, scale))
            f.write(np.round(paths / scale).astype("<i2").tobytes())
            print(room, place, paths.shape[1], "samples", round(paths.shape[1] / RATE, 2), "s")


main()
