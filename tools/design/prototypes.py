import os
import numpy as np
from scipy.optimize import least_squares
from scipy.signal import ellipap, freqs_zpk

u = np.geomspace(1e-3, 2 ** 9, 500)
dB = lambda p: 10 * np.log10(p)


def real(w): return 1 + (u / w) ** 2
def pair(w, z): return (1 - (u / w) ** 2) ** 2 + (2 * z * u / w) ** 2


def cut(n, pairs):
    N = int(n)
    target = dB(1 + u ** (2 * n))
    def unpack(q):
        k = N // 2
        return np.exp(q[:k]), np.exp(q[k:2 * k]), np.exp(q[2 * k:2 * k + N % 2]), np.exp(q[2 * k + N % 2:2 * k + N % 2 + pairs]), np.exp(q[2 * k + N % 2 + pairs:])
    def model(q):
        w, z, r, a, b = unpack(q)
        t = np.zeros_like(u)
        for x, y in zip(w, z): t += dB(pair(x, y))
        for x in r: t += dB(real(x))
        for x in a: t += dB(real(x))
        for x in b: t -= dB(real(x))
        return t
    k = N // 2
    z0 = [np.log(np.cos((2 * i + 1) * np.pi / (2 * max(N, 1)))) if N % 2 == 0 else np.log(np.cos((i + 1) * np.pi / N)) for i in range(k)]
    a0 = np.log(2.0) * (np.arange(pairs) * 9 / pairs + .5)
    q0 = np.concatenate([np.zeros(k), z0, np.zeros(N % 2), a0, a0 + np.log(2) * 4.5 / pairs])
    o = min((least_squares(lambda q: model(q) - target, q0 + np.concatenate([np.full(2 * k + N % 2, s), np.full(2 * pairs, m)])) for s in (0, .3, -.3) for m in (0, .4, .8, 1.2)), key=lambda o: o.cost)
    return unpack(o.x), np.max(abs(o.fun))


def shelf(n, order, G, start=None):
    A = 10 ** (G / 40)
    t = dB((u ** (2 * n) + A * A) / (u ** (2 * n) + 1 / A / A))
    k, r = order // 2, order % 2
    def unpack(q):
        free = q[:k + r - 1]
        z = np.exp(q[k + r - 1:])
        w = 2 * np.array([2] * k + [1] * r)
        logs = np.append(free, 0.0)
        logs[-1] = (2 * np.log(A) - np.dot(w[:-1], free)) / w[-1]
        return np.exp(logs), z
    def model(q):
        g, z = unpack(q)
        s = np.zeros_like(u)
        for i in range(k): s += dB(pair(g[i], z[i])) - dB(pair(1 / g[i], z[i])) + 40 * 2 * np.log10(g[i])
        if r: s += dB(real(g[-1])) - dB(real(1 / g[-1])) + 40 * np.log10(g[-1])
        return s
    best = None
    for z0 in (.5, .9, 1.5):
        q0 = np.concatenate([np.full(k + r - 1, 2 * np.log(A) / (2 * order)), np.log(np.linspace(z0, .35, k) if k > 1 else [z0] * k)])
        if not len(q0): return unpack(q0), np.max(abs(model(q0) - t)), q0
        o = least_squares(lambda q: model(q) - t, q0)
        if best is None or o.cost < best.cost: best = o
    if start is not None: best = least_squares(lambda q: model(q) - t, start)
    return unpack(best.x), np.max(abs(best.fun)), best.x


def text(v): return '{ ' + ', '.join('%.10g' % x for x in v) + ' }'


def main():
    out = ['#pragma once', '#include <array>', '', 'namespace openwork::prototypes', '{', 'struct HalfCut { int pairs, reals; std::array<double, 1> w, z, real; std::array<double, 5> pole, zero; };', 'inline constexpr std::array<HalfCut, 4> halfCuts { {']
    for n in (.5, 1.5, 2.5, 3.5):
        (w, z, r, a, b), e = cut(n, 5)
        print('cut', n, 'worst %.3f dB' % e)
        a, b = np.sort(a), np.sort(b)
        pad = lambda v: v if len(v) else [1]
        out.append('    { %d, %d, %s, %s, %s, %s, %s },' % (len(w), len(r), text(pad(w)), text(pad(z)), text(pad(r)), text(a), text(b)))
    out += ['} };', '', 'inline constexpr int shelfTerms = 11;', 'struct HalfShelf { int pairs, reals; std::array<std::array<double, shelfTerms>, 4> terms; };', 'inline constexpr std::array<HalfShelf, 3> halfShelves { {']
    G = np.linspace(.5, 60, 80)
    for n in (1.5, 2.5, 3.5):
        order = int(n) + (3 if n < 2 else 2); k, r = order // 2, order % 2; rows = []; last = None; before = None; worst = 0
        for g in G[::-1]:
            start = None if last is None else np.concatenate([last[:k + r - 1] * g / before, last[k + r - 1:]])
            (w, z), e, last = shelf(n, order, g, start)
            before = g; worst = max(worst, e)
            rows.append(np.concatenate([np.log(w[:k]), np.log(z)]))
        rows = np.array(rows)[::-1]
        print('shelf', n, 'worst %.3f dB' % worst); x = G / 60
        logs = [np.linalg.lstsq(np.vander(x, 11, increasing=True) * x[:, None], rows[:, i], rcond=None)[0] for i in range(k)] + [np.linalg.lstsq(np.vander(x, 11, increasing=True), rows[:, i], rcond=None)[0] for i in range(k, 2 * k)]
        logs += [np.zeros(11)] * (4 - len(logs))
        out.append('    { %d, %d, { { %s } } },' % (k, r, ', '.join(text(v) for v in logs)))
    z, p, _ = ellipap(13, .01, 91.5)
    z = np.sort(abs(z[z.imag > 0])); p = p[p.imag >= -1e-12]; q = p[abs(p.imag) > 1e-9]; q = q[np.argsort(abs(q))]
    out += ['} };', '', 'inline constexpr std::array<double, 6> wallZero ' + text(z[::-1]) + ';', 'inline constexpr std::array<double, 6> wallPole ' + text(abs(q)) + ';', 'inline constexpr std::array<double, 6> wallDamp ' + text(-2 * q.real / abs(q)) + ';', 'inline constexpr double wallReal = %.10g;' % -p[abs(p.imag) <= 1e-9][0].real, '}', '']
    open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../shared/dsp/Prototypes.h'), 'w').write('\n'.join(out))


if __name__ == '__main__': main()
