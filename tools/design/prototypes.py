import os
os.environ.setdefault('OPENBLAS_NUM_THREADS', '1')
import numpy as np
from concurrent.futures import ProcessPoolExecutor
from scipy.optimize import least_squares
from scipy.signal import ellipap

# Slopes between whole orders: factors whose places are smooth functions of slope and gain

L = 10 / np.log(10)

def pair(u, lw, lz):
    s = (u * np.exp(-lw)) ** 2; z = 4 * np.exp(2 * lz); a = 1 - s; p = a * a + z * s
    return L * np.log(p), L * (4 * s * a - 2 * z * s) / p, L * 2 * z * s / p

def real(u, lw):
    s = (u * np.exp(-lw)) ** 2
    return L * np.log(1 + s), -2 * L * s / (1 + s)

def share(n): return np.where(n < 1, 1 - np.clip(1 - n, 0, 1) ** 2.4, 1.0)

def goal(u, n):
    s = share(n)
    with np.errstate(divide='ignore', invalid='ignore'): v = L * s * np.logaddexp(0, 2 * n / np.maximum(s, 1e-12) * np.log(u))
    return np.where(n <= 0, 0, v)

def basis(x, d): return np.polynomial.chebyshev.chebvander(2 * x - 1, d)

def cut(N, K, D):
    f = 0.5 - 0.5 * np.cos(np.pi * (np.arange(25) + .5) / 25); B = basis(f, D)
    k, r = (1, 0) if N == 1 else (N // 2, N % 2); P = 2 * k + r + 2 * K; top = min(9.0, 140 / 6.02 / max(N, .5))
    u = np.exp2(np.linspace(-6, top, 160)); n = N + f[:, None]; T = goal(u, n); W = 1 / (1 + (T / 70) ** 2)
    def run(c, jac):
        q = B @ c.reshape(D + 1, P); m = np.zeros((25, 160)); J = np.zeros((25, 160, P)) if jac else None
        for i in range(P):
            x = q[:, i:i + 1]
            if i < k: v, a, b = pair(u, x, q[:, k + i:k + i + 1]); m += v; J is not None and (J.__setitem__((..., i), a), J.__setitem__((..., k + i), b))
            elif i >= 2 * k:
                sg = 1 if i < 2 * k + r + K else -1; v, a = real(u, x); m += sg * v
                if jac: J[..., i] = sg * a
        return m, J
    z0 = [0.1] if N == 1 else [np.log(np.cos((2 * i + 1) * np.pi / (2 * N) if N % 2 == 0 else (i + 1) * np.pi / N)) for i in range(k)]
    a0 = np.log(2) * ((np.arange(K) + .5) * min(9, top) / K)
    best = None
    for s in (0, .5, 1):
        gap = np.log(2) * min(9, top) / K; q0 = np.zeros((25, P)); q0[:, k:2 * k] = z0
        q0[:, 2 * k + r:2 * k + r + K] = a0 - s * gap * f[:, None] / 2; q0[:, 2 * k + r + K:] = a0 - s * gap * f[:, None] / 2 + gap * f[:, None]
        c0 = np.linalg.lstsq(B, q0, rcond=None)[0].ravel(); reg = 2e-3
        def fun(c): return np.concatenate([((run(c, 0)[0] - T) * W).ravel(), reg * (c - c0)])
        def jac(c):
            J = run(c, 1)[1] * W[..., None]
            return np.vstack([np.einsum('fup,fd->fudp', J, B).reshape(25 * 160, -1), reg * np.eye(len(c))])
        o = least_squares(fun, c0, jac, max_nfev=150)
        if best is None or o.cost < best.cost: best = o
    ft = np.linspace(.002, .998, 101); B2 = basis(ft, D); q = B2 @ best.x.reshape(D + 1, P); T = goal(u, N + ft[:, None]); m = np.zeros_like(T)
    for i in range(k): m += pair(u, q[:, i:i + 1], q[:, k + i:k + i + 1])[0]
    for i in range(2 * k, P): m += (1 if i < 2 * k + r + K else -1) * real(u, q[:, i:i + 1])[0]
    e = abs(m - T); return best.x.reshape(D + 1, P), e[T < 60].max(), e[T < 120].max()

def shelf(N, M, D, X):
    k, r = M // 2, M % 2; P = k + r - 1 + k
    def make(nf, ng, rnd=False):
        f = 0.5 - 0.5 * np.cos(np.pi * (np.arange(nf) + .5) / nf); x = 0.5 - 0.5 * np.cos(np.pi * (np.arange(ng) + .5) / ng)
        F, G = [v.ravel() for v in np.meshgrid(f, x, indexing='ij')]
        return F, G, np.einsum('ia,ib->iab', basis(F, D), basis(G, X)).reshape(len(F), -1)
    F, G, B = make(*((9, 9) if N == 1 else (8, 9))); u = np.exp2(np.linspace(0, 12, 41) if N == 1 else np.linspace(0, 14 / (N ** .6), 45)); mult = np.array([2] * k + [1] * r)
    def target(F, G): n = (N + F)[:, None]; a = G[:, None] * 3 * np.log(10); return L * (np.logaddexp(2 * n * np.log(u), a) - np.logaddexp(2 * n * np.log(u), -a))
    def model(q, G, jac):
        h = G * 1.5 * np.log(10); free = q[:, :k + r - 1]
        size = np.empty((len(G), k + r)); size[:, :-1] = free; size[:, -1] = (1 - free @ mult[:-1]) / mult[-1]
        lg = size * h[:, None]; m = np.zeros((len(G), len(u))); S = []; Z = []
        for i in range(k):
            a, b = lg[:, i:i + 1], q[:, k + r - 1 + i:k + r + i]; v, dw, dz = pair(u, a, b); v2, dw2, dz2 = pair(u, -a, b)
            m += v - v2 + 8 * L * a; S.append(dw + dw2 + 8 * L); Z.append(dz - dz2)
        if r: a = lg[:, -1:]; v, dw = real(u, a); v2, dw2 = real(u, -a); m += v - v2 + 4 * L * a; S.append(dw + dw2 + 4 * L)
        if not jac: return m, None
        S = [s * h[:, None] for s in S]
        return m, np.stack([S[i] - S[-1] * mult[i] / mult[-1] for i in range(k + r - 1)] + Z, -1)
    W = 1 / np.maximum(.1, G)[:, None] ** .5; T = target(F, G); best = None
    for z0 in ((.8,) if N == 1 else (.5, .9, 1.4) if N < 3 else (.9,)):
        q0 = np.concatenate([np.full(k + r - 1, 1 / M), np.log(np.linspace(z0, .35 if N < 3 else .2, k) if k > 1 else [z0])]); c0 = np.zeros((B.shape[1], P)); c0[0] = q0
        if N == 1: c0[0] = [.4, 0, 0]
        c0 = c0.ravel(); reg = 1e-4 if N == 1 else 1e-3
        def fun(c): return np.concatenate([((model(B @ c.reshape(-1, P), G, 0)[0] - T) * W).ravel(), reg * (c - c0)])
        def jac(c):
            J = model(B @ c.reshape(-1, P), G, 1)[1] * W[..., None]
            return np.vstack([np.einsum('iup,ib->iubp', J, B).reshape(len(F) * len(u), -1), reg * np.eye(len(c))])
        o = least_squares(fun, c0, jac, max_nfev=120 if N == 1 else 40)
        if best is None or o.cost < best.cost: best = o
    F, G, B = make(23, 25); m = model(B @ best.x.reshape(-1, P), G, 0)[0]; e = abs(m - target(F, G)).max(1)
    return best.x.reshape(-1, P), e[G <= .5].max(), e.max()

def rows(v): return '{ ' + ', '.join('%.8g' % x for x in np.ravel(v)) + ' }'



def main():
    extra = [5, 5, 5, 5, 3, 3, 2, 1] + [1] * 8
    with ProcessPoolExecutor(8) as pool:
        cuts = [pool.submit(cut, N, K, 7 if N < 1 else 6 if N < 2 else 4 if N < 8 else 2) for N, K in enumerate(extra)]
        shelves = [pool.submit(shelf, N, max(4, N + 2) if N < 7 else 8, *((4, 4) if N == 1 else (3, 4) if N < 4 else (2, 3))) for N in range(1, 8)]
        out = ['#pragma once', '#include <array>', '', 'namespace openwork::prototypes', '{', 'struct Cut { int pairs, reals, extra, bend; const double* terms; };', 'struct Shelf { int pairs, reals, bend, rise; const double* terms; };', '']
        a, b = [], []
        for N, v in enumerate(cuts):
            c, e, w = v.result(); print(f'cut {N} to {N + 1}: {e:.3f} dB above -60, {w:.3f} above -120'); k, r = (1, 0) if N == 1 else (N // 2, N % 2)
            out.append(f'inline constexpr double cut{N}[] {rows(c)};'); a.append(f'{{ {k}, {r}, {extra[N]}, {len(c) - 1}, cut{N} }}')
        for N, v in enumerate(shelves, 1):
            c, e, w = v.result(); print(f'shelf {N} to {N + 1}: {e:.3f} dB to 30 dB of gain, {w:.3f} to 60'); M = max(4, N + 2) if N < 7 else 8; D, X = (4, 4) if N == 1 else (3, 4) if N < 4 else (2, 3)
            out.append(f'inline constexpr double shelf{N}[] {rows(c)};'); b.append(f'{{ {M // 2}, {M % 2}, {D}, {X}, shelf{N} }}')
    z, p, _ = ellipap(13, .01, 91.5)
    z = np.sort(abs(z[z.imag > 0])); p = p[p.imag >= -1e-12]; q = p[abs(p.imag) > 1e-9]; q = q[np.argsort(abs(q))]
    out += ['', f'inline constexpr std::array<Cut, {len(a)}> cuts {{ {{ {", ".join(a)} }} }};', f'inline constexpr std::array<Shelf, {len(b)}> shelves {{ {{ {", ".join(b)} }} }};', '']
    out += [f'inline constexpr std::array<double, 6> wall{n} {rows(v)};' for n, v in (('Zero', z[::-1]), ('Pole', abs(q)), ('Damp', -2 * q.real / abs(q)))] + ['inline constexpr double wallReal = %.10g;' % -p[abs(p.imag) <= 1e-9][0].real, '}', '']
    open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../shared/dsp/Prototypes.h'), 'w').write('\n'.join(out))


if __name__ == '__main__': main()
