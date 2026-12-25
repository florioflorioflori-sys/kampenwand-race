#!/usr/bin/env python3
"""Erzeugt Content/KampenwandData/meshes.bin: Fahrer, Zuschauer, Baeume als Dreiecksnetze mit Vertexfarben.

Koerper entstehen als weich verschmolzene Distanzfelder (Marching Cubes, danach vereinfacht), Baeume direkt.
Masse in cm, UE-Achsen: X = vorn, Y = rechts, Z = oben. Farben linear; Alpha 1 = wird mit der Farbe der
Instanz multipliziert (Trikot, Haare ...), Alpha 0 = feste Farbe.
Format: 'KWM1', uint32 Anzahl; je Netz: uint32 Namenslaenge, Name, uint32 nv, uint32 nt,
float32 pos[nv*3], float32 nrm[nv*3], uint8 rgba[nv*4] (rgb als sqrt kodiert), uint32 idx[nt*3] (UE-Reihenfolge).
Braucht numpy, scikit-image, fast_simplification.
"""
import os
import struct
import numpy as np
from skimage.measure import marching_cubes
import fast_simplification

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "KampenwandRace", "Content", "KampenwandData", "meshes.bin")
SKIN = (.62, .37, .25); SKIN2 = (.58, .33, .22); WHITE = (.85, .85, .83); BLACK = (.025, .025, .03)
MESHES = {}
V = lambda *a: np.array(a, float)


# ---------------------------------------------------------------- Distanzfelder
def cap(a, b, ra, rb=None, sx=1., sy=1.):
    """Kegelstumpf-Kapsel von a nach b; sx/sy > 1 streckt den Querschnitt in X bzw. Y."""
    a, b = V(*a), V(*b); rb = ra if rb is None else rb; s = V(1 / sx, 1 / sy, 1)
    def f(p):
        q = (p - a) * s; d = (b - a) * s; t = np.clip(q @ d / (d @ d), 0, 1)
        return (np.linalg.norm(q - t[:, None] * d, axis=1) - (ra + (rb - ra) * t)) * min(sx, sy, 1)
    return f

def ell(c, r):
    c, r = V(*c), V(*r)
    def f(p):
        q = (p - c) / r; k = np.linalg.norm(q, axis=1); k2 = np.linalg.norm(q / r, axis=1)
        return k * (k - 1) / np.maximum(k2, 1e-6)
    return f

def box(c, h, r=1.):
    c, h = V(*c), V(*h)
    def f(p):
        q = np.abs(p - c) - h + r
        return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0) - r
    return f

def smin(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1); return b + (a - b) * h - k * h * (1 - h)

def U(k, *fs):
    def f(p):
        d = fs[0](p)
        for g in fs[1:]: d = smin(d, g(p), k)
        return d
    return f

def cut(f, g, k=.6):
    return lambda p: -smin(-f(p), g(p), k)

def mesh_sdf(f, lo, hi, h, tris, color, fine=.55):
    """Netz aus einem Distanzfeld. color(p, n) -> rgba je Punkt."""
    lo, hi = V(*lo), V(*hi); n = np.ceil((hi - lo) / h).astype(int) + 1
    ax = [lo[i] + h * np.arange(n[i]) for i in range(3)]
    G = np.stack(np.meshgrid(*ax, indexing="ij"), -1).reshape(-1, 3)
    v, t, _, _ = marching_cubes(f(G).reshape(n), 0., spacing=(h, h, h)); v = v + lo
    if len(t) > tris:
        v, t = fast_simplification.simplify(v.astype(np.float32), t.astype(np.int32), 1 - tris / len(t)); v = v.astype(float)
    v, t = refine(f, v, t, color, h * fine)
    e = .25; N = np.stack([f(v + e * np.eye(3)[i]) - f(v - e * np.eye(3)[i]) for i in range(3)], 1)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    return v, N, color(v, N), orient(v, N, t)

def refine(f, v, t, color, hmin):
    """Teilt Kanten, ueber die eine Farbgrenze laeuft, damit Muster scharf bleiben (sonst grobe Dreiecke)."""
    grad = lambda q: np.stack([f(q + .25 * np.eye(3)[i]) - f(q - .25 * np.eye(3)[i]) for i in range(3)], 1)
    for _ in range(4):
        g = grad(v); g /= np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-9); c = color(v, g)
        e = np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1); ue, inv = np.unique(e, axis=0, return_inverse=True); inv = inv.reshape(3, -1).T
        a, b = v[ue[:, 0]], v[ue[:, 1]]; mark = (np.abs(c[ue[:, 0]] - c[ue[:, 1]]).max(1) > .14) & (np.linalg.norm(a - b, axis=1) > hmin * 1.6)
        if not mark.any(): break
        mid = (a[mark] + b[mark]) / 2; gm = grad(mid) / .5; mid = mid - (f(mid)[:, None] * gm / np.maximum((gm ** 2).sum(1, keepdims=True), .2)).clip(-.6, .6)
        idx = np.full(len(ue), -1); idx[mark] = len(v) + np.arange(mark.sum()); v = np.concatenate([v, mid]); m = idx[inv]; out = []
        for tri, (x, y, z) in zip(t, m):
            A, B, C = tri
            for _r in range(3):                      # so drehen, dass Kante AB geteilt ist, wenn ueberhaupt eine geteilt ist
                if x >= 0 and not (z >= 0 and y < 0): break
                A, B, C, x, y, z = B, C, A, y, z, x
            if x < 0: out.append((A, B, C))
            elif y < 0: out += [(A, x, C), (x, B, C)]
            elif z < 0: out += [(x, B, y), (A, x, y), (A, y, C)]
            else: out += [(A, x, z), (x, B, y), (z, y, C), (x, y, z)]
        t = np.array(out)
    return v, t

def orient(v, N, t):
    t = np.asarray(t); a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    bad = (np.cross(b - a, c - a) * (N[t].sum(1))).sum(1) < 0
    t = t.copy(); t[bad] = t[bad][:, ::-1]; return t

def flat(c, a=0.):
    return lambda p, n: np.tile(np.array([*c, a], float), (len(p), 1))

def paint(base, *rules):
    """rules: (maske(p, n), farbe, alpha) werden nacheinander uebermalt."""
    def f(p, n):
        out = np.tile(np.array([*base[0], base[1]], float), (len(p), 1))
        for m, c, a in rules: out[m(p, n)] = [*c, a]
        return out
    return f

def ball(c, r, color, a=0., seg=10, ring=7):
    th = np.linspace(0, np.pi, ring + 1); ph = np.arange(seg) * 2 * np.pi / seg
    n = np.array([[np.sin(t) * np.cos(q), np.sin(t) * np.sin(q), np.cos(t)] for t in th for q in ph])
    r = np.broadcast_to(np.array(r, float), 3); v = V(*c) + n * r; N = n / r; N /= np.linalg.norm(N, axis=1, keepdims=True)
    t = [tri for i in range(ring) for j in range(seg) for tri in
         ((i * seg + j, (i + 1) * seg + j, i * seg + (j + 1) % seg), (i * seg + (j + 1) % seg, (i + 1) * seg + j, (i + 1) * seg + (j + 1) % seg))]
    return v, N, flat(color, a)(v, N), orient(v, N, np.array(t))

def join(*parts):
    vs, ns, cs, ts, o = [], [], [], [], 0
    for v, n, c, t in parts: vs.append(v); ns.append(n); cs.append(c); ts.append(np.asarray(t) + o); o += len(v)
    return np.concatenate(vs), np.concatenate(ns), np.concatenate(cs), np.concatenate(ts)

def put(name, m):
    v, n, c, t = m
    a, b, d = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    t = t[np.linalg.norm(np.cross(b - a, d - a), axis=1) > 1e-5]
    assert np.isfinite(v).all() and np.isfinite(n).all() and t.max() < len(v)
    MESHES[name] = (v, n, np.clip(c, 0, 1), t[:, ::-1])          # UE: Vorderseite andersherum
    print("%-16s %6d Dreiecke" % (name, len(t)))


# ---------------------------------------------------------------- Koepfe (Ursprung = Kopfmitte, Halsansatz bei z -17)
def head(female, hair, beard=False, hat=False):
    j = .88 if female else 1.
    skull = U(3., ell((-1, 0, 2.5), (9.2, 7.5, 9.)), ell((2.2, 0, -4), (6.6, 5.9 * j, 7.2)), ell((5.2, 0, -9.0), (2.7, 2.6 * j, 2.0)))
    face = U(1.6, skull, cap((8.0, 0, 1.2), (9.9, 0, -2.7), .65, 1.15 * j), cap((8.7, -1.3 * j, -3.0), (8.7, 1.3 * j, -3.0), .7),
             ell((5.4, 3.6, -2.4), (2.4, 2.5, 2.6)), ell((5.4, -3.6, -2.4), (2.4, 2.5, 2.6)),
             cap((7.6, -4.6, 2.6), (7.6, 4.6, 2.6), .75 * j), cap((8.0, -1.6, -5.9), (8.0, 1.6, -5.9), .85))
    for s in (-1, 1): face = cut(face, ell((9.4, 3.1 * s, .5), (1.9, 1.9, 1.25)), .9)
    ears = [ell((-.6, 7.5 * s, -.8), (1.7, .8, 2.9)) for s in (-1, 1)]
    neck = cap((-1.5, 0, -7), (-2.2, 0, -19), 4.7 * j ** 1.6, 5.2 * j ** 1.6)
    f = U(1.2, U(2., face, neck), *ears)
    def col(p, n):
        c = np.tile([*SKIN, 0.], (len(p), 1)); w = np.exp(-(((np.abs(p[:, 1]) - 4.3) / 2) ** 2 + ((p[:, 2] + 2.6) / 1.8) ** 2)) * (p[:, 0] > 4)
        c[:, :3] = c[:, :3] * (1 - .35 * w[:, None]) + np.array([.66, .24, .18]) * .35 * w[:, None]
        if beard: c[(p[:, 2] < -4.4) & (p[:, 2] > -12.5) & (p[:, 0] > .5)] = [.42, .34, .3, 1.]
        return c
    parts = [mesh_sdf(f, (-12, -10, -20), (13, 10, 13), .62, 1500, col)]
    for s in (-1, 1):
        parts += [ball((6.95, 3.15 * s, .45), 1.38, WHITE, 0, 8, 6), ball((8.02, 3.05 * s, .4), (.42, .74, .74), (.09, .16, .2) if female else (.1, .06, .03), 0, 8, 4),
                  ball((8.32, 3.03 * s, .4), (.22, .36, .36), BLACK, 0, 6, 4)]
        lid = cap((8.0, 1.75 * s, 1.15), (7.25, 4.6 * s, 1.0), .42)
        parts.append(mesh_sdf(lid, (6, min(1 * s, 5.4 * s), .5), (9, max(1 * s, 5.4 * s), 2.2), .22, 60, flat(BLACK if female else SKIN2)))
        bw = .28 if female else .45
        brow = U(.3, cap((8.6, 1.6 * s, 3.2), (8.2, 3.3 * s, 3.75), bw), cap((8.2, 3.3 * s, 3.75), (7.3, 5.0 * s, 3.2), bw, .2))
        parts.append(mesh_sdf(brow, (6.5, min(.6 * s, 5.8 * s), 2), (9.8, max(.6 * s, 5.8 * s), 4.8), .22, 80, flat((.3, .27, .25), 1.)))
    lip = (.55, .07, .08) if female else (.45, .19, .15)
    # Laecheln: Mundwinkel hoch, Zaehne zwischen Ober- und Unterlippe
    def on(y, z, out=0.):                                                   # Punkt auf der Gesichtsoberflaeche
        xs = np.linspace(13, 3, 400); d = f(np.stack([xs, np.full(400, y), np.full(400, z)], 1)); return (xs[np.argmax(d < 0)] + out, y, z)
    def line(pts, r): return [cap(on(*a), on(*b), r) for a, b in zip(pts[:-1], pts[1:])]
    lips = []
    for s in (-1, 1): lips += line([(2.9 * s, -4.75), (2.0 * s, -5.0), (1.0 * s, -5.15), (0, -5.25)], .3) + line([(2.9 * s, -4.75), (2.2 * s, -5.6), (1.2 * s, -6.3), (0, -6.55)], .34)
    parts.append(mesh_sdf(U(.15, *lips), (4.5, -3.8, -7.8), (11, 3.8, -4), .2, 260, flat(lip)))
    teeth = U(.1, *line([(-1.9 , -5.4), (-.9, -5.7), (0, -5.8), (.9, -5.7), (1.9, -5.4)], .42))
    parts.append(mesh_sdf(teeth, (4.5, -2.8, -7), (11, 2.8, -4.5), .2, 80, flat((.8, .78, .72))))
    # Haare als eigene Schale
    shell = lambda g: (lambda p: ell((-1.3, 0, 2.9), (10.3, 8.7, 10.1))(p) + .35 * np.sin(p[:, 1] * 2.1 + p[:, 0] * .5) * (p[:, 2] < 11) * g)
    front = box((14, 0, -9), (9.5, 20, 13.2), 2.)
    if hair == "kurz":
        h = cut(cut(shell(.5), front, 1.), box((0, 0, -16), (30, 30, 14), 1.), 1.)
        lo, hi = (-13, -11, -4), (11, 11, 15)
    else:
        h = U(2., shell(1.), cap((-6, 0, -2), (-7, 0, -12), 7., 5.5 if hair == "lang" else 4., .8, 1.25))
        if hair == "lang":
            for s in (-1, 1): h = U(2., h, cap((-3, 7.2 * s, 0), (-1.5, 8.2 * s, -20), 2.6, 2.0), cap((-6.5, 4. * s, -8), (-8, 4.2 * s, -25), 4., 3.6))
        else:
            h = U(1.6, h, ell((-12, 0, 4), (2.4, 2.4, 2.4)), cap((-13.5, 0, 3), (-15.5, 0, -16), 2.9, 1.3))
        h = cut(h, front, 1.2)
        if hair == "zopf": h = cut(h, box((3, 0, -14), (11, 30, 10), 2.), 1.)
        lo, hi = (-20, -13, -31), (12, 13, 15)
    if hat: h = cut(h, box((0, 0, 20), (30, 30, 13), .5), .5)
    strands = lambda p, n: np.concatenate([np.repeat((.92 + .06 * np.sin(p[:, 1] * 3.3 + p[:, 0] * 2.2 + p[:, 2] * .4))[:, None], 3, 1), np.ones((len(p), 1))], 1)
    parts.append(mesh_sdf(h, lo, hi, .75, 800, strands))
    if hat:
        H = U(1., cap((-1.5, 0, 6.6), (-1.5, 0, 14), 9.6, 7.0, 1.06, .94), ell((-1.5, 0, 6.4), (16.5, 14.5, 1.3)))
        H = cut(H, ell((-1.5, 0, 22.5), (9, 2.6, 4)), 2.)
        parts.append(mesh_sdf(H, (-20, -17, 1), (17, 17, 24), .9, 700,
                     paint(((.055, .1, .05), 0), (lambda p, n: (p[:, 2] > 7.6) & (p[:, 2] < 10.2) & (np.hypot(p[:, 0] + 1.5, p[:, 1]) < 11.5), (.25, .19, .08), 0))))
        parts.append(mesh_sdf(cap((-6, 9.4, 9), (-9, 10.5, 24), .6, 2.6), (-14, 5, 7), (-4, 15, 29), .7, 160, paint(((.16, .1, .06), 0), (lambda p, n: p[:, 2] > 23, (.75, .7, .6), 0))))
    return join(*parts)


# ---------------------------------------------------------------- Zuschauer: Unterkoerper (z 0..96), Oberkoerper (z 88..150)
def lower(kind):
    fem = kind in ("shorts", "dirndl"); w = 9.2; parts = []
    hip = ell((-1.5, 0, 89), (11, 17.5 if fem else 16, 12)); fs = [hip]
    for s in (-1, 1):
        r = (8.6, 5.2, 3.6) if fem else (8.8, 5.8, 4.4); wide = kind == "jeans"
        fs += [cap((0, w * s, 84), (.8, 8.6 * s, 49), r[0] + wide * .4, r[1] + wide * .9), cap((.8, 8.6 * s, 49), (-1, 8.6 * s, 9), r[1] + wide * .6, r[2] + wide * 1.7)]
        if not wide: fs.append(ell((-3.2, 8.6 * s, 35), (4.8, 5., 10)))
    if fem: fs += [ell((-6, 7 * s, 87), (9, 9, 9)) for s in (-1, 1)]
    leg = U(2.2, *fs)
    if kind == "jeans":
        c = paint(((.05, .09, .2), 0), (lambda p, n: (p[:, 2] < 72) & (p[:, 2] > 42) & (p[:, 0] > 3), (.09, .15, .29), 0), (lambda p, n: p[:, 2] > 94, (.09, .045, .02), 0))
    elif kind == "leder":
        c = paint((SKIN, 0), (lambda p, n: p[:, 2] > 50, (.17, .085, .035), 0), (lambda p, n: (p[:, 2] > 50) & (p[:, 2] < 53), (.45, .33, .14), 0),
                  (lambda p, n: (p[:, 2] > 76) & (p[:, 0] > 4) & (np.abs(np.abs(p[:, 1]) - 7) < 1.1), (.45, .33, .14), 0), (lambda p, n: (p[:, 2] < 40) & (p[:, 2] > 12), (.6, .57, .48), 0),
                  (lambda p, n: (p[:, 2] < 40) & (p[:, 2] > 36.5), (.1, .22, .08), 0))
    else:
        c = paint((SKIN, 0), (lambda p, n: p[:, 2] > 71, (.2, .32, .5), 0), (lambda p, n: (p[:, 2] > 71) & (p[:, 2] < 73), (.6, .66, .7), 0), (lambda p, n: p[:, 2] > 96, (.12, .06, .03), 0))
    parts.append(mesh_sdf(leg, (-18, -22, 4), (16, 22, 103), 1.5, 1500, c))
    for s in (-1, 1):
        y = 8.6 * s
        shoe = U(1.5, box((4.5, y, 2.8), (13.5, 4.6, 2.8), 2.5), ell((-1, y, 6.5), (6, 4.6, 5.5)))
        sc = {"jeans": (.55, .55, .56), "leder": (.1, .05, .025), "shorts": (.7, .7, .7), "dirndl": (.04, .03, .03)}[kind]
        parts.append(mesh_sdf(shoe, (-12, y - 7, -1), (21, y + 7, 14), 1.1, 260, paint((sc, 0), (lambda p, n: p[:, 2] < 1.5, (.5, .48, .43) if kind != "dirndl" else BLACK, 0))))
    if kind == "dirndl":
        def skirt(p):
            t = np.clip((99 - p[:, 2]) / 52, 0, 1); a = np.arctan2(p[:, 1], p[:, 0])
            r = 15 + 17 * t ** .75 + 1.5 * t * np.cos(12 * a); q = np.hypot(p[:, 0] * 1.12, p[:, 1])
            return np.maximum((q - r) * .8, np.maximum(47 - p[:, 2], p[:, 2] - 100))
        apron = lambda p, n: (p[:, 0] > 3) & (np.abs(p[:, 1]) < 9 + (99 - p[:, 2]) * .13) & (p[:, 2] > 53)
        parts.append(mesh_sdf(skirt, (-34, -36, 45), (34, 36, 102), 1.7, 1500, paint(((.75, .75, .75), 1), (lambda p, n: p[:, 2] < 51, (.8, .78, .7), 0), (apron, (.7, .62, .66), 0), (lambda p, n: p[:, 2] > 96.5, (.7, .62, .66), 0))))
    return join(*parts)

def upper(kind):
    fem = kind in ("top", "dirndl")
    if fem:
        fs = [cap((-1, 0, 97), (-.5, 0, 108), 11.2, 10.2, .85, 1.15), cap((-.5, 0, 108), (-1, 0, 128), 10.2, 11.6, .85, 1.2), cap((-2, -12.5, 140), (-2, 12.5, 140), 5.2), ell((-1, 0, 133), (9, 14.5, 10))]
        fs += [ell((8.2, 6.3 * s, 125.5), (6.3, 6.3, 6.4)) for s in (-1, 1)]
    else:
        fs = [cap((-.5, 0, 95), (-.5, 0, 110), 12.6, 12.8, .9, 1.2), cap((-.5, 0, 110), (-1, 0, 131), 12.8, 13.4, .9, 1.35), cap((-2, -15.5, 141), (-2, 15.5, 141), 6.4), ell((5, 6.5, 131), (7, 8, 6)), ell((5, -6.5, 131), (7, 8, 6))]
    f = U(3.2, *fs, cap((-2, 0, 140), (-1.5, 0, 152), 6. if fem else 7., 5. if fem else 5.8))
    neckline = lambda p, n: p[:, 2] > 146
    if kind == "shirt":
        c = paint(((1, 1, 1), 1), (neckline, SKIN, 0), (lambda p, n: (p[:, 2] > 143.6) & (p[:, 2] < 146.2) & (np.abs(p[:, 1]) < 10), (.7, .7, .7), 1),
                  (lambda p, n: (p[:, 0] > 5) & (np.abs(p[:, 1]) < 7) & (np.abs(p[:, 2] - 129) < 3), (.9, .9, .88), 0))
    elif kind == "leder":
        def c(p, n):
            k = ((np.floor(p[:, 1] / 5 + .5) + np.floor(p[:, 2] / 5)) % 2)[:, None]; o = np.concatenate([.45 + .55 * k.repeat(3, 1), np.ones((len(p), 1))], 1)
            o[(np.abs(np.abs(p[:, 1]) - 9) < 1.9) & (p[:, 2] < 147)] = [.17, .085, .035, 0]; o[(np.abs(p[:, 2] - 126) < 2) & (p[:, 0] > 3) & (np.abs(p[:, 1]) < 9)] = [.17, .085, .035, 0]
            o[neckline(p, n)] = [*SKIN, 0]; return o
    elif kind == "top":
        c = paint(((1, 1, 1), 1), (lambda p, n: (p[:, 2] > 131 + .35 * np.abs(p[:, 1])) & (p[:, 0] > 0) | (p[:, 2] > 139), SKIN, 0), (lambda p, n: (np.abs(np.abs(p[:, 1]) - 9.5) < 1.7) & (p[:, 2] > 128) & (p[:, 2] < 147), (1, 1, 1), 1),
                  (lambda p, n: p[:, 2] < 101, SKIN, 0))
    else:
        c = paint(((.75, .75, .75), 1), (lambda p, n: p[:, 2] > 124 + .3 * np.abs(p[:, 1]), WHITE, 0), (lambda p, n: (p[:, 2] > 131 + .5 * np.abs(p[:, 1])) & (p[:, 0] > 0) | (p[:, 2] > 144), SKIN, 0),
                  (lambda p, n: (np.abs(np.abs(p[:, 1]) - 10.5) < 2) & (p[:, 2] > 122) & (p[:, 2] < 146), (.75, .75, .75), 1), (lambda p, n: (p[:, 0] > 6) & (np.abs(p[:, 1]) < 1.2) & (p[:, 2] < 123), (.6, .6, .55), 0))
    return mesh_sdf(f, (-17, -26, 84), (19, 26, 155), 1.15, 2600, c, 1.3 if kind == "leder" else .55)

def hand(z, side=0, fist=False):
    """Hand ab Handgelenk in +Z."""
    if fist: return U(1.2, box((1, 0, z + 5), (4.2, 4.4, 4.6), 2.8), cap((3.5, -4, z + 2), (5, 1, z + 5), 1.4))
    return U(1., box((0, 0, z + 5), (1.6, 4., 5), 1.5), *[cap((0, y, z + 8), (.8, y * 1.15, z + 16 - abs(y - .6) * .7), .95, .75) for y in (-3, -1, 1, 3)], cap((.6, -3.2, z + 2.5), (2.4, -6.6, z + 8.5), 1.15, .85))

def limbs():
    put("UpperArm", mesh_sdf(U(2, cap((0, 0, 0), (0, 0, 28), 5.4, 4.2), ell((1.4, 0, 14), (4.4, 4.4, 8)), cap((0, 0, -1), (0, 0, 15), 6.2, 6.3)), (-9, -9, -9), (9, 9, 35), 1.1, 420,
        paint((SKIN, 0), (lambda p, n: p[:, 2] < 18, (1, 1, 1), 1), (lambda p, n: (p[:, 2] < 18) & (p[:, 2] > 16), (.7, .7, .7), 1))))
    put("ForeArm", mesh_sdf(U(1.4, cap((0, 0, 0), (0, 0, 24), 4.3, 2.7, 1, 1.1), ell((0, 0, 7), (4.4, 4.7, 8)), hand(24)), (-7, -9, -6), (7, 9, 44), .75, 700, flat(SKIN)))


# ---------------------------------------------------------------- Fahrer (Gelenk im Ursprung, Glied entlang +Z)
def rider():
    f = U(3.5, cap((0, 0, 0), (0, 0, 20), 12.5, 12., .95, 1.2), cap((0, 0, 20), (.5, 0, 38), 12.5, 13.5, .92, 1.32), cap((-1, -16, 46), (-1, 16, 46), 6.8), cap((0, 0, 46), (3, 0, 55), 7.4, 6.2), ell((-6, 0, 34), (8, 13, 14)))
    def c(p, n):
        o = np.tile([1., 1., 1., 1.], (len(p), 1))
        chev = np.abs(p[:, 2] - 30 - .55 * np.abs(p[:, 1])); o[(chev < 2.6)] = [.85, .85, .85, 0]; o[(np.abs(chev - 4.4) < 1.0)] = [.03, .03, .035, 0]
        o[(np.abs(p[:, 1]) > 14.5) & (p[:, 2] < 38)] = [.35, .35, .35, 1]; o[p[:, 2] > 52] = [.03, .03, .035, 0]; o[p[:, 2] < 2] = [.45, .45, .45, 1]
        return o
    pack = U(2, box((-15.5, 0, 28), (5, 11, 15), 4), box((-20.5, 0, 22), (2.5, 8, 7), 2.2))
    straps = [cap((9.5, 9 * s, 26), (2, 10 * s, 51), 1.7, 1.7, .6, 1.3) for s in (-1, 1)]
    put("RiderTorso", join(mesh_sdf(f, (-18, -28, -14), (18, 28, 64), 1.3, 2400, c), mesh_sdf(pack, (-26, -14, 10), (-7, 14, 46), 1.2, 600, paint((BLACK, 0), (lambda p, n: (p[:, 0] < -19) & (np.abs(p[:, 2] - 22) < 1.2), (.75, .2, .02), 0), (lambda p, n: np.abs(p[:, 2] - 37) < 1.0, (.4, .4, .42), 0))),
        *[mesh_sdf(s, (-3, -14, 22), (13, 14, 55), .9, 200, flat(BLACK)) for s in straps]))
    put("RiderPelvis", mesh_sdf(U(3, ell((0, 0, 1), (13, 16.5, 11.5)), ell((-6, 6.5, -2), (9.5, 9, 10)), ell((-6, -6.5, -2), (9.5, 9, 10))), (-18, -20, -15), (16, 20, 16), 1.4, 700, paint(((1, 1, 1), 1), (lambda p, n: p[:, 2] > 9, BLACK, 0))))
    put("RiderUpperArm", mesh_sdf(U(2, cap((0, 0, 0), (0, 0, 29), 6.6, 5.2), ell((1, 0, 13), (6, 6, 9))), (-10, -10, -10), (10, 10, 37), 1.2, 420, paint(((1, 1, 1), 1), (lambda p, n: np.abs(p[:, 2] - 10) < 1.6, (.85, .85, .85), 0), (lambda p, n: p[:, 2] < 0, (.35, .35, .35), 1))))
    put("RiderForeArm", mesh_sdf(U(1.6, cap((0, 0, 0), (0, 0, 27), 5.3, 3.6), ell((0, 0, 8), (5.4, 5.4, 8))), (-9, -9, -8), (9, 9, 33), 1.1, 420, paint(((1, 1, 1), 1), (lambda p, n: p[:, 2] > 22, BLACK, 0), (lambda p, n: np.abs(p[:, 2] - 20.5) < 1.5, (.85, .85, .85), 0))))
    # Faust um den Griff (Griffachse = Y)
    put("RiderHand", mesh_sdf(U(1., box((-1.5, 0, 2.2), (4.2, 4.6, 2.4), 2.2), *[cap((2.6, y, 2.6), (2.8, y, -1.8), 1.35, 1.2) for y in (-3.6, -1.2, 1.2, 3.6)], *[cap((2.8, y, -1.8), (-1, y, -3), 1.2, 1.1) for y in (-3.6, -1.2, 1.2, 3.6)]), (-8, -7, -6), (7, 7, 7), .7, 520,
        paint((BLACK, 0), (lambda p, n: (p[:, 2] > 3.4) & (np.abs(p[:, 1]) < 3.2) & (p[:, 0] < 1), (.8, .8, .8), 1))))
    put("RiderThigh", mesh_sdf(U(2.5, cap((0, 0, 0), (0, 0, 43), 9.8, 7.2), ell((2, 0, 16), (8.6, 8.8, 15))), (-14, -14, -13), (14, 14, 53), 1.5, 620, paint(((1, 1, 1), 1), (lambda p, n: (np.abs(p[:, 1]) > 6.8) & (np.abs(p[:, 2] - 19) < 9), (.85, .85, .85), 0), (lambda p, n: (np.abs(p[:, 1]) > 6.8) & (np.abs(p[:, 2] - 19) < 5), (.75, .08, .04), 0))))
    pad = U(1.5, ell((4.6, 0, 1), (4.6, 6.4, 8.5)), cap((4.6, 0, 8), (4, 0, 27), 3.6, 2.4, .8, 1.35))
    put("RiderShin", join(mesh_sdf(U(2, cap((0, 0, 0), (0, 0, 41), 6.8, 4.5), ell((-3, 0, 13), (6, 6.2, 11))), (-13, -10, -9), (10, 10, 48), 1.3, 520, paint(((1, 1, 1), 1), (lambda p, n: p[:, 2] > 33, (.7, .7, .7), 0))),
        mesh_sdf(pad, (-2, -9, -10), (12, 9, 32), 1.1, 380, paint(((.05, .05, .055), 0), (lambda p, n: (np.abs(p[:, 1]) < 3.4) & (p[:, 2] < 6) & (p[:, 0] > 7), (.35, .36, .38), 0)))))
    put("RiderShoe", mesh_sdf(U(1.4, box((4, 0, -5.8), (13.5, 4.8, 2.6), 2.2), ell((-4, 0, -1), (6.4, 4.9, 6)), ell((6, 0, -3.5), (9, 4.7, 3.4))), (-13, -7, -11), (20, 7, 7), .95, 520,
        paint((BLACK, 0), (lambda p, n: p[:, 2] < -7.2, (.45, .3, .16), 0), (lambda p, n: (p[:, 2] > -5) & (p[:, 0] > 1) & (p[:, 0] < 9) & (np.sin(p[:, 0] * 2.4) > .4), (.8, .8, .8), 0))))
    # Vollvisierhelm mit Brille und Schirm, Blick nach +X
    outer = U(3., ell((-1.5, 0, 3), (14.4, 12.2, 13.6)), cap((9.5, -4.5, -9), (9.5, 4.5, -9), 4.2), cap((9, -5, -8.5), (-3, -9, -6), 4.2, 4.5), cap((9, 5, -8.5), (-3, 9, -6), 4.2, 4.5))
    shell = cut(cut(outer, box((13, 0, 1.4), (9.5, 8.8, 5.3), 2.5), 1.), box((-3, 0, -21), (15, 9, 9), 3), 1.5)
    shell = cut(shell, box((14.5, 0, -8.6), (2.6, 3.6, .9), .8), .3)                       # Lufteinlass vorn
    for s in (-1, 1): shell = cut(shell, cap((11.5, 7.4 * s, -7.6), (5, 11.5 * s, -6.2), .8), .3)
    for s in (-1, 1): shell = cut(shell, cap((4, 4.2 * s, 17.4), (-9, 4.2 * s, 15.2), 1.2), .5)
    def hc(p, n):
        o = np.tile([1., 1., 1., 1.], (len(p), 1)); d = p[:, 2] - 6 + .42 * p[:, 0]
        o[(np.abs(p[:, 1]) > 5) & (np.abs(d) < 2)] = [.03, .03, .035, 0]; o[(np.abs(p[:, 1]) > 5) & (np.abs(d - 3.4) < 1)] = [.85, .85, .85, 0]
        o[outer(p) < -.8] = [.02, .02, .025, 0]; o[np.abs(p[:, 1]) < 1.5] = [.85, .85, .85, 0]; o[(outer(p) < -.8) & (np.abs(p[:, 1]) < 1.5)] = [.02, .02, .025, 0]
        return o
    lens = mesh_sdf(cut(ell((2.2, 0, 1.6), (10.2, 9.2, 5.2)), box((-6, 0, 1), (9, 30, 30), .5), .4), (1, -11, -5), (14, 11, 8), .8, 300, paint(((.9, .33, .02), 0), (lambda p, n: p[:, 2] > 3.6, (1., .62, .16), 0), (lambda p, n: (np.abs(p[:, 2] - 1.6) > 4.1) | (np.abs(p[:, 1]) > 7.9), BLACK, 0)))
    face = mesh_sdf(U(1, ell((0, 0, 0), (8.6, 7.6, 9)), cap((7.5, 0, -.5), (9.6, 0, -3.2), .8, 1.2)), (-9, -9, -10), (12, 9, 10), 1., 300, flat(SKIN))
    def peak(p):
        q = p.copy(); q[:, 2] -= 13.6 - .018 * q[:, 1] ** 2 * 1.4 + .30 * (q[:, 0] - 6); return box((13.5, 0, 0), (9, 9.8, .75), .7)(q) * .9
    strap = lambda p: np.maximum(np.abs(outer(p) - .25) - .45, np.maximum(np.abs(p[:, 2] - 1.8) - 1.8, p[:, 0] - 6))
    put("RiderHelmet", join(mesh_sdf(shell, (-18, -16, -16), (17, 16, 19), .85, 3000, hc), lens, face, mesh_sdf(peak, (3, -12, 7), (24, 12, 22), .7, 420, paint(((.9, .9, .9), 1), (lambda p, n: np.abs(p[:, 1]) < 1.5, (.85, .85, .85), 0), (lambda p, n: n[:, 2] < -.3, BLACK, 0))),
        mesh_sdf(strap, (-18, -15, -1), (7, 15, 5), .8, 700, flat(BLACK))))
    # Reifen mit Stollen, Felge (Achse = Y)
    vs, ts, cs, ns = [], [], [], []; S, R = 72, 12
    for i in range(S):
        for k in range(R):
            a, b = 2 * np.pi * i / S, 2 * np.pi * k / R; knob = 1 + (.13 if (i % 2 == (k % 2)) and np.cos(b) > .3 else 0)
            r = 34 + 3.05 * knob * np.cos(b); vs.append((r * np.cos(a), 3.0 * knob * np.sin(b), r * np.sin(a))); ns.append((np.cos(b) * np.cos(a), np.sin(b), np.cos(b) * np.sin(a)))
            cs.append((*(np.array((.03, .03, .032)) * (1.7 if knob > 1 else 1)), 0.)); n = ((i + 1) % S) * R; m = i * R; k2 = (k + 1) % R; ts += [(m + k, n + k, m + k2), (m + k2, n + k, n + k2)]
    v, n = np.array(vs), np.array(ns); tire = (v, n, np.array(cs), orient(v, n, ts)); vs, ts, ns = [], [], []; R = 4
    for i in range(40):
        for k in range(R):
            a, b = 2 * np.pi * i / 40, 2 * np.pi * (k + .5) / R; r = 30 + 1.9 * np.cos(b); vs.append((r * np.cos(a), 2.1 * np.sin(b), r * np.sin(a))); ns.append((np.cos(b) * np.cos(a), np.sin(b), np.cos(b) * np.sin(a)))
            nx = ((i + 1) % 40) * R; m = i * R; k2 = (k + 1) % R; ts += [(m + k, nx + k, m + k2), (m + k2, nx + k, nx + k2)]
    v, n = np.array(vs), np.array(ns); put("Wheel", join(tire, (v, n, flat((.09, .09, .1))(v, n), orient(v, n, ts))))


# ---------------------------------------------------------------- Zubehoer
def gear():
    put("Poncho", mesh_sdf(cut(U(2.5, cap((0, 0, 142), (0, 0, 62), 16, 31, .9, 1.2), cap((-1, -14, 142), (-1, 14, 142), 8), cap((-3, 0, 148), (-5, 0, 156), 9.5, 8)), box((0, 0, 40), (60, 60, 26), 1), .5), (-36, -44, 62), (36, 44, 168), 2.2, 1200,
        lambda p, n: np.concatenate([np.repeat((.93 + .06 * np.sin(np.arctan2(p[:, 1], p[:, 0]) * 11))[:, None], 3, 1), np.ones((len(p), 1))], 1)))
    vs, ts, cs = [], [], []; S = 32; rings = 7
    for i in range(rings):
        for k in range(S):
            a = 2 * np.pi * k / S; t = i / (rings - 1); sc = 1 - .07 * (1 - abs(np.cos(4 * a))) * t; r = 64 * t * sc; vs.append((r * np.cos(a), r * np.sin(a), 24 * (1 - t ** 2) - 2 * t * (1 - abs(np.cos(4 * a))))); cs.append((*((1, 1, 1) if (k // 4) % 2 else (.8, .8, .8)), 1.))
    for i in range(rings - 1):
        for k in range(S): a, b, c, d = i * S + k, i * S + (k + 1) % S, (i + 1) * S + k, (i + 1) * S + (k + 1) % S; ts += [(a, c, b), (b, c, d)]
    v = np.array(vs); n = np.stack([v[:, 0] / 64, v[:, 1] / 64, np.full(len(v), .75)], 1); n /= np.linalg.norm(n, axis=1, keepdims=True); c = np.array(cs); t = orient(v, n, ts)
    c2 = c.copy(); c2[:, :3] *= .45; put("Umbrella", join((v, n, c, t), (v - [0, 0, .4], -n, c2, t[:, ::-1])))


# ---------------------------------------------------------------- Baeume (Fuss im Ursprung)
def trunk(H, r0, r1, col, seg, rings, rng, lean=0.):
    vs, ns, cs, ts = [], [], [], []
    for i in range(rings + 1):
        t = i / rings
        for k in range(seg):
            a = 2 * np.pi * k / seg; r = r0 + (r1 - r0) * t + r0 * .7 * np.exp(-t * 22) * (1 + .3 * np.cos(3 * a)); vs.append((r * np.cos(a) + lean * t * t, r * np.sin(a), H * t - 25 * (i == 0))); ns.append((np.cos(a), np.sin(a), .05)); cs.append((*(np.array(col) * rng.uniform(.65, 1.25)), 0.))
    for i in range(rings):
        for k in range(seg): a, b, c, d = i * seg + k, i * seg + (k + 1) % seg, (i + 1) * seg + k, (i + 1) * seg + (k + 1) % seg; ts += [(a, b, c), (b, d, c)]
    v, n = np.array(vs), np.array(ns); n /= np.linalg.norm(n, axis=1, keepdims=True); return v, n, np.array(cs), orient(v, n, ts)

def spruce(seed, H=2400.):
    rng = np.random.default_rng(seed); vs, ns, cs, ts = [], [], [], []
    def tri(p, n, c): o = len(vs); vs.extend(p); ns.extend([n] * 3 if np.ndim(n) == 1 else n); cs.extend(c); ts.append((o, o + 1, o + 2))
    z = .1 * H
    while z < .985 * H:
        f = (z / H - .1) / .9; L = (345 * (1 - f) ** .72 + 14) * rng.uniform(.9, 1.08); cnt = int(round(13 - 5 * f)); a0 = rng.uniform(0, 6.3)
        for k in range(cnt):
            a = a0 + 2 * np.pi * k / cnt + rng.uniform(-.14, .14); l = L * rng.uniform(.78, 1.12); d = V(np.cos(a), np.sin(a), 0); s = V(-np.sin(a), np.cos(a), 0); droop = rng.uniform(.28, .5) * (1 - .55 * f)
            tone = rng.uniform(.8, 1.2); dark, tip = np.array((.012, .040, .017)) * tone, np.array((.052, .135, .048)) * tone; segs = 4 if f < .75 else 3
            P = lambda t: V(0, 0, z) + d * l * t + V(0, 0, 1) * (-droop * l * t ** 1.25 + .16 * l * max(0, t - .7))
            W = lambda t: l * (.36 + .22 * f) * np.sin(np.pi * min(1., t * .82 + .16)) ** .8
            for i in range(segs):
                t0, t1 = i / segs, (i + 1) / segs; col = lambda t: (*(dark + (tip - dark) * t), 0.)
                for sd in (-1, 1):
                    # gezackte Zweige: jede Nadelgruppe steht spitz nach aussen und haengt leicht
                    q = P(t1 + .05) + s * sd * W((t0 + t1) / 2) * rng.uniform(.85, 1.2) - V(0, 0, 1) * l * .07; n = V(0, 0, 1) * .8 + d * .5 + s * sd * .35; n /= np.linalg.norm(n)
                    c3 = [col(t0), col(t1), (*(tip * 1.15), 0.)]; tri([P(t0), P(t1), q], n, c3); tri([P(t0), q, P(t1)], n * [1, 1, .15], [(*(np.array(c[:3]) * .7), 0.) for c in (c3[0], c3[2], c3[1])])
        z += (H * .030) * (1.15 - .62 * f)
    v, n, c = np.array(vs), np.array(ns), np.array(cs); n /= np.linalg.norm(n, axis=1, keepdims=True); t = np.array(ts)
    # Dreiecke kommen paarweise: Oberseite, dann deckungsgleiche Unterseite andersherum
    ref = np.repeat(n.reshape(-1, 6, 3)[:, :1], 6, 1).reshape(-1, 3); t[::2] = orient(v, ref, t[::2]); t[1::2] = orient(v, -ref, t[1::2])
    core = trunk(H * .97, 24, 2, (.085, .055, .035), 8, 8, rng); m = 9; h2 = []
    for i in range(6):
        z0 = H * (.13 + .14 * i); z1 = z0 + H * .2; r = 130 * (1 - i / 6.6)
        cv = np.array([(0, 0, z1)] + [(r * np.cos(x), r * np.sin(x), z0) for x in np.arange(m) * 2 * np.pi / m]); cn = cv * [1, 1, 0] / r + [0, 0, .3]; cn /= np.linalg.norm(cn, axis=1, keepdims=True)
        h2.append((cv, cn, flat((.008, .026, .012))(cv, cn), orient(cv, cn, [(0, k + 1, (k + 1) % m + 1) for k in range(m)])))
    return join(core, (v, n, c, t), *h2)

def spruce_far(H=2400.):
    parts = [trunk(H * .2, 24, 18, (.085, .055, .035), 5, 1, np.random.default_rng(1))]; m = 14
    for i in range(6):
        z0 = H * (.09 + .145 * i); z1 = min(H, z0 + H * (.30 - .015 * i)); r = 320 * (1 - i / 6.4) ** .9
        a = np.arange(m) * 2 * np.pi / m + i; rr = np.where(np.arange(m) % 2, r, r * .66); zz = np.where(np.arange(m) % 2, z0 - r * .12, z0 + r * .1)
        v = np.concatenate([[(0, 0, z1)], np.stack([rr * np.cos(a), rr * np.sin(a), zz], 1)]); n = np.concatenate([[(0, 0, 1)], np.stack([np.cos(a), np.sin(a), np.full(m, .6)], 1)]); n /= np.linalg.norm(n, axis=1, keepdims=True)
        c = np.concatenate([[(.016, .05, .02, 0)], np.stack([np.where(np.arange(m) % 2, x, y) for x, y in ((.045, .016), (.12, .05), (.043, .02), (0, 0))], 1)]); parts.append((v, n, c, orient(v, n, [(0, k + 1, (k + 1) % m + 1) for k in range(m)])))
    return join(*parts)

BLOBS = [((0, 0, 1250), 420), ((280, 90, 1130), 300), ((-260, 160, 1180), 310), ((60, -290, 1160), 300), ((-120, -170, 1530), 310), ((170, 130, 1580), 300), ((0, 10, 1810), 215), ((-60, 290, 1330), 270), ((290, -130, 1390), 270)]
def beech(seed, H=2000.):
    rng = np.random.default_rng(seed); parts = [trunk(H * .72, 36, 9, (.2, .19, .165), 9, 7, rng, 25)]; blobs = [(V(*c) + rng.normal(0, 25, 3), r * rng.uniform(.9, 1.08)) for c, r in BLOBS]
    for c, r in blobs[:9]:
        a = V(8, 0, max(520., c[2] - r * 1.5)); b = c; d = b - a; d /= np.linalg.norm(d); s = np.cross(d, V(.3, .8, .1)); s /= np.linalg.norm(s); u = np.cross(d, s); ang = np.arange(5) * 2 * np.pi / 5; rn = np.cos(ang)[:, None] * s + np.sin(ang)[:, None] * u
        v = np.concatenate([a + rn * 11, b + rn * 3]); n = np.concatenate([rn, rn]); parts.append((v, n, flat((.17, .16, .14))(v, n), orient(v, n, [t for k in range(5) for t in ((k, (k + 1) % 5, k + 5), ((k + 1) % 5, (k + 1) % 5 + 5, k + 5))])))
    vs, ns, cs, ts = [], [], [], []; cen = V(0, 0, 1300)
    for c, r in blobs:
        for _ in range(int(270 * (r / 300) ** 2)):
            d = rng.normal(size=3); d /= np.linalg.norm(d); p = c + d * r * rng.uniform(.72, 1.06) * [1, 1, .85]; n = d * .75 + (p - cen) / 900 + V(0, 0, .25); n /= np.linalg.norm(n)
            ax = np.cross(n + rng.normal(0, .45, 3), rng.normal(size=3)); ax /= np.linalg.norm(ax); ay = np.cross(n, ax); ay /= np.linalg.norm(ay); sz = rng.uniform(34, 62)
            lum = np.clip(.68 + .32 * d[2] + (p[2] - 1300) / 2000, .4, 1.15) * rng.uniform(.75, 1.2); col = np.array((.085, .185, .028)) * lum + np.array((.01, .02, .004)); col[0] *= rng.uniform(.8, 1.35)
            q = [p + ax * sz, p + ay * sz * .62, p - ax * sz * .95, p - ay * sz * .62]; q[0] = q[0] - n * sz * .3; q[2] = q[2] - n * sz * .3; o = len(vs); vs += q; ns += [n] * 4; cs += [(*col, 0.)] * 4; ts += [(o, o + 1, o + 2), (o, o + 2, o + 3)]
            o = len(vs); vs += q; ns += [n * .6 + V(0, 0, -.4)] * 4; cs += [(*(col * .6), 0.)] * 4; ts += [(o, o + 2, o + 1), (o, o + 3, o + 2)]
    v, n, c = np.array(vs), np.array(ns), np.array(cs); n /= np.linalg.norm(n, axis=1, keepdims=True); t = np.array(ts).reshape(-1, 4, 3)
    f = orient(v, n, t[:, :2].reshape(-1, 3)); back = orient(v, -np.repeat(n.reshape(-1, 8, 3)[:, :1], 8, 1).reshape(-1, 3), t[:, 2:].reshape(-1, 3))
    return join(*parts, (v, n, c, np.concatenate([f, back])))

def beech_far(H=2000.):
    rng = np.random.default_rng(5); parts = [trunk(H * .5, 36, 14, (.2, .19, .165), 5, 1, rng)]
    for c, r in (((0, 0, 1230), 470), ((190, -120, 1500), 370), ((-190, 130, 1450), 370), ((0, 0, 1760), 260)):
        v, n, _, t = ball((0, 0, 0), 1., (0, 0, 0), 0, 8, 5); v = v * (1 + .16 * np.sin(v[:, :1] * 7 + v[:, 1:2] * 5 + v[:, 2:] * 6 + r)) * r * [1, 1, .85] + V(*c)
        lum = np.clip(.62 + .32 * n[:, 2] + (v[:, 2] - 1300) / 2000, .36, 1.1); parts.append((v, n, np.concatenate([np.outer(lum, (.085, .185, .028)) + [.01, .02, .004], np.zeros((len(v), 1))], 1), t))
    return join(*parts)


def main():
    for nm, a in {"HeadM": (0, "kurz"), "HeadHat": (0, "kurz", True, True), "HeadLong": (1, "lang"), "HeadPony": (1, "zopf")}.items(): put(nm, head(*a))
    for k in ("jeans", "leder", "shorts", "dirndl"): put("Lower_" + k, lower(k))
    for k in ("shirt", "leder", "top", "dirndl"): put("Upper_" + k, upper(k))
    limbs(); rider(); gear()
    put("Spruce0", spruce(1)); put("Spruce1", spruce(2)); put("SpruceFar", spruce_far()); put("Beech0", beech(3)); put("Beech1", beech(4)); put("BeechFar", beech_far())
    with open(OUT, "wb") as f:
        f.write(b"KWM1" + struct.pack("<I", len(MESHES)))
        for nm, (v, n, c, t) in MESHES.items():
            c = c.copy(); c[:, :3] = np.sqrt(c[:, :3])
            f.write(struct.pack("<I", len(nm)) + nm.encode() + struct.pack("<II", len(v), len(t)) + v.astype("<f4").tobytes() + n.astype("<f4").tobytes() + np.round(c * 255).astype(np.uint8).tobytes() + t.astype("<u4").tobytes())
    print("meshes.bin: %.1f MB" % (os.path.getsize(OUT) / 1e6))


if __name__ == "__main__":
    main()
