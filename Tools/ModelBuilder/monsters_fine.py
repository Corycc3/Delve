"""Monsters rebuilt or detailed with the finer kit (shapes.py).

full_models()  monsters rebuilt from scratch (same names, slots and pivots as before).
enrich(m)      adds detail layers to a monster built in enemies.py (claws, teeth, fur, straps,
               scales, cloth...), keyed by the model's name.
Colours come from the enemy data: BODY = its colour, ACCENT = its accent, EYE = a glow.
"""
import math
import numpy as np
from meshkit import *
from shapes import slab, lathe, sweep, wrap, bezier, ring_torus, inset, transform, raycast, drape, rock as _rock
from body import TORSO, HEAD, ARM_L, ARM_R, LEG_L, LEG_R, HAND
from items import stud, SQUARE

X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
STONE_CREASE = 32


def stone(c, r, seed=0, cuts=8, cut_depth=0.35, crack=None):
    return _rock(c, r, seed=seed, points=45 if max(r) > 15 else 30, cuts=cuts, cut_depth=cut_depth, subdiv=2 if max(r) > 45 else 1, crack=crack)


def tooth(base, height, lean, r, seed=0, n=7):
    """A curved, tapering fang from base, rising by height (negative = hanging down), leaning by (dx, dy)."""
    rr = np.random.default_rng(seed)
    tip = (base[0] + lean[0], base[1] + lean[1] + rr.uniform(-0.15, 0.15) * abs(height), base[2] + height)
    mid = (base[0] + lean[0] * 0.3, base[1] + lean[1] * 0.3, base[2] + height * 0.55)
    return sweep(bezier(base, mid, tip, n=6), lambda t: r * (1 - t) ** 1.2 + 0.04, n=n)


def claw(base, direction, length, r, curl=0.35, n=6):
    """A hooked claw from base along direction, curling downward."""
    d = np.array(direction, float); d /= np.linalg.norm(d)
    b = np.array(base, float)
    tip = b + d * length + np.array((0, 0, -length * curl))
    mid = b + d * length * 0.6 + np.array((0, 0, length * 0.08))
    return sweep(bezier(tuple(b), tuple(mid), tuple(tip), n=6), lambda t: r * (1 - t) + 0.05, n=n)


def tufts(p, role, surface, points, direction, length, r, lift=0.0, seed=0, bend=(0, 0, 0)):
    """Fur or bristle tufts: little tapered spikes standing out of a surface where rays from points
    along direction hit it, leaning along the surface normal plus bend."""
    rng = np.random.default_rng(seed)
    P, N, H = raycast(surface, points, direction)
    for q, nrm, hit in zip(P, N, H):
        if not hit:
            continue
        L = length * rng.uniform(0.7, 1.2)
        out = nrm + np.array(bend, float) + rng.normal(scale=0.15, size=3)
        out /= np.linalg.norm(out)
        base = q - nrm * 0.4 + nrm * lift
        tip = base + out * L
        mid = base + out * L * 0.5 + np.array(bend, float) * L * 0.2
        p.add_mesh(role, sweep([tuple(base), tuple(mid), tuple(tip)], lambda t: r * (1 - t) + 0.03, n=4))


def grid_points(x_range, y_range, z, nx, ny, jitter=0.0, seed=0):
    rng = np.random.default_rng(seed)
    pts = []
    for i in range(nx):
        for j in range(ny):
            x = x_range[0] + (x_range[1] - x_range[0]) * (i + 0.5) / nx + rng.uniform(-jitter, jitter)
            y = y_range[0] + (y_range[1] - y_range[0]) * (j + 0.5) / ny + rng.uniform(-jitter, jitter)
            pts.append((x, y, z))
    return pts


def piece_tris(p, roles):
    """A piece's triangles in its own space, for draping and raycasts."""
    out = []
    for r in roles:
        out += p.sections.get(r, [])
    return out


def ragged_hem(p, role, ring_fn, z_top, z_bottom, n, width_frac=0.95, seed=0, thick=0.35):
    """Hanging strips of torn cloth round a ring: ring_fn(angle) -> (x, y) at the hem."""
    rng = np.random.default_rng(seed)
    for k in range(n):
        a0 = 2 * math.pi * k / n
        a1 = a0 + 2 * math.pi / n * width_frac
        x0, y0 = ring_fn(a0)
        x1, y1 = ring_fn(a1)
        drop = z_bottom + rng.uniform(-6, 4)
        mid = (a0 + a1) / 2
        xm, ym = ring_fn(mid)
        out = np.array((xm, ym)) / max(1e-6, np.hypot(xm, ym))
        flare = rng.uniform(1.0, 3.0)
        pts = [(x0, y0, z_top), (x1, y1, z_top), (x1 + out[0] * flare, y1 + out[1] * flare, drop + rng.uniform(2, 6)),
               (xm + out[0] * flare * 1.3, ym + out[1] * flare * 1.3, drop), (x0 + out[0] * flare, y0 + out[1] * flare, drop + rng.uniform(2, 6))]
        tris = [(pts[0], pts[1], pts[2]), (pts[0], pts[2], pts[3]), (pts[0], pts[3], pts[4])]
        both = tris + [(a, c, b) for a, b, c in tris]
        p.add_mesh(role, both)


def robe_shell(p, role, rings, n=40, folds=0.0, fold_count=12, seed=0, open_ends=True):
    """A robe or cloak body through [(rx, ry, z), ...] rings with soft vertical folds."""
    rng = np.random.default_rng(seed)
    phase = rng.uniform(0, 2 * math.pi)
    pts = []
    for rx, ry, z in rings:
        ring = []
        for k in range(n):
            a = 2 * math.pi * k / n
            f = 1 + folds * math.sin(a * fold_count + phase + z * 0.04)
            ring.append((rx * f * math.cos(a), ry * f * math.sin(a), z))
        pts.append(ring)
    tris = []
    for i in range(len(pts) - 1):
        r0, r1 = pts[i], pts[i + 1]
        for k in range(n):
            j = (k + 1) % n
            for t in ((r0[k], r0[j], r1[j]), (r0[k], r1[j], r1[k])):
                A, B, C = map(np.array, t)
                nrm = np.cross(B - A, C - A)
                mid = (A + B + C) / 3
                tris.append(t if np.dot(nrm, (mid[0], mid[1], 0)) >= 0 else (t[0], t[2], t[1]))
    p.add_mesh(role, tris)
    return pts


def hood(h, role, c, r, depth_open, seed=0):
    """A deep cowl round a head centre c: a shell open at the front, with a peak behind."""
    rx, ry, rz = r
    tris = []
    n, m = 28, 14
    grid = []
    for i in range(m + 1):
        v = -0.55 * math.pi + 1.05 * math.pi * i / m
        row = []
        for k in range(n + 1):
            u = math.radians(40) + math.radians(280) * k / n
            peak = 1 + 0.35 * max(0.0, math.sin(v)) ** 3 * max(0.0, -math.cos(u)) ** 2
            row.append((c[0] + rx * math.cos(v) * math.cos(u) * peak - 6 * max(0.0, math.sin(v)) ** 4,
                        c[1] + ry * math.cos(v) * math.sin(u),
                        c[2] + rz * math.sin(v) * (1 + 0.15 * max(0.0, -math.cos(u)))))
        grid.append(row)
    for i in range(m):
        for k in range(n):
            a, b, cc, d = grid[i][k], grid[i][k + 1], grid[i + 1][k + 1], grid[i + 1][k]
            tris += [(a, b, cc), (a, cc, d)]
    both = tris + [(a, cc, b) for a, b, cc in tris]
    h.add_mesh(role, both)
    # A rolled rim round the face opening.
    rim = [grid[i][0] for i in range(m + 1)][::-1] + [grid[i][n] for i in range(m + 1)]
    h.add_mesh(role, sweep(rim, 0.9, n=6))


# ---- Full rebuilds -----------------------------------------------------------------------------------
def golem():
    """Hunched split-stone golem: heavy shoulders, sunken head, long arms, rune veins, iron shackles."""
    m = Model("Golem", 85, 170, category="enemy")
    b = m.piece("Body", (0, 0, -30))
    chest = stone((6, 0, 52), (52, 74, 64), seed=1, cuts=10, cut_depth=0.3, crack=((0.3, 1, 0.2), 2.5))
    b.add_mesh(BODY, chest, crease=STONE_CREASE)
    b.add_mesh(BODY, stone((-8, 0, -10), (40, 52, 34), seed=2, cuts=9, cut_depth=0.3), crease=STONE_CREASE)
    b.add_mesh(BODY, stone((-14, 0, 104), (40, 74, 22), seed=3, cuts=9, cut_depth=0.3), crease=STONE_CREASE)
    for s in (1, -1):
        b.add_mesh(BODY, stone((-4, s * 72, 104), (30, 28, 28), seed=4 + s, cuts=9, cut_depth=0.3, crack=((1, 0.2, 0.4), 2)), crease=STONE_CREASE)
        b.add_mesh(BODY, stone((-22, s * 50, 124), (15, 14, 22), seed=6 + s, cuts=7), crease=STONE_CREASE)
    for i, (y, z) in enumerate(((0, 128), (-24, 118), (24, 120), (-8, 84), (12, 70))):
        b.add_mesh(BODY, stone((-48, y, z), (18, 11, 14), seed=10 + i, cuts=6), crease=STONE_CREASE)
    b.add_mesh(DARK, _rock((50, 0, 56), (10, 15, 20), seed=30, points=30, cuts=0, subdiv=2, bumps=0.01))
    b.add_mesh(ACCENT, lathe([(0, 0), (4, 6.5), (13, 6.0), (19, 0)], (52, 0, 46), (0.35, 0, 1), n=6))
    for k, (y1, z1) in enumerate(((34, 86), (-30, 90), (38, 28), (-36, 24), (46, 60), (-46, 56))):
        ctrl = (0, y1 * 0.4, 56 + (z1 - 56) * 0.6 + (6 if k % 2 else -6))
        path = [(100, y, z) for _, y, z in bezier((0, 10 * np.sign(y1), 56), ctrl, (0, y1, z1), n=10)]
        vein = [q for q in drape(path, chest, (-1, 0, 0), lift=0.25) if q[0] > 10]
        if len(vein) > 3:
            b.add_mesh(ACCENT, sweep(vein, lambda t: 1.2 * (1 - 0.7 * t), n=5))
    ring = [(-6 + 44 * math.cos(a), 52 * math.sin(a), 6) for a in np.linspace(-2.4, 2.4, 25)]
    b.add_mesh(TRIM, sweep(ring, (1.4, 4.5), n=4, section=SQUARE, up=Z))
    for a in np.linspace(-2.0, 2.0, 9):
        nrm = np.array([math.cos(a) / 44, math.sin(a) / 52, 0]); nrm /= np.linalg.norm(nrm)
        stud(b, (-6 + 45.6 * math.cos(a), 53.9 * math.sin(a), 6), tuple(nrm), 1.5)
    h = m.piece("Head", (24, 0, 94))
    h.add_mesh(BODY, stone((10, 0, 4), (22, 22, 17), seed=21, cuts=9, cut_depth=0.3), crease=STONE_CREASE)
    h.add_mesh(BODY, stone((22, 0, 17), (10, 24, 7), seed=22, cuts=6), crease=STONE_CREASE)
    h.add_mesh(BODY, stone((20, 0, -8), (12, 19, 9), seed=23, cuts=6), crease=STONE_CREASE)
    h.add_mesh(DARK, _rock((28, 0, 10.5), (3, 13, 3.2), seed=24, points=24, cuts=0, subdiv=1, bumps=0.0))
    for s in (1, -1):
        h.add_mesh(ACCENT, _rock((30.2, s * 6.5, 11), (1.2, 3.6, 1.4), seed=25 + s, points=20, cuts=0, subdiv=1, bumps=0.0))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 74, 82))
        a.add_mesh(BODY, stone((0, side * 8, -18), (24, 24, 30), seed=40 + side, cuts=9, cut_depth=0.3), crease=STONE_CREASE)
        fore = stone((8, side * 10, -64), (22, 21, 30), seed=42 + side, cuts=9, cut_depth=0.3, crack=((0, 0.3, 1), 1.8))
        a.add_mesh(BODY, fore, crease=STONE_CREASE)
        a.add_mesh(BODY, stone((14, side * 10, -108), (30, 27, 26), seed=44 + side, cuts=9, cut_depth=0.3), crease=STONE_CREASE)
        for j, dy in enumerate((-13, 0, 13)):
            a.add_mesh(BODY, stone((39, side * 10 + dy, -112), (10, 9, 12), seed=46 + j * 3 + side, cuts=6), crease=STONE_CREASE)
        a.add_mesh(BODY, stone((26, side * 10 - side * 24, -98), (10, 9, 12), seed=55 + side, cuts=6), crease=STONE_CREASE)
        rune = drape([(60, side * 10 + dy, z) for dy, z in ((0, -44), (0, -60), (-4, -66), (4, -72), (0, -78))], fore, (-1, 0, 0), 0.25)
        a.add_mesh(ACCENT, sweep(rune, 0.9, n=5))
        a.add_mesh(TRIM, lathe([(0, 21.0), (0.5, 23.2), (9.5, 23.2), (10, 21.0)], (8, side * 10, -88), Z, n=24))
        for k in range(4):
            c = (-18 + k * 0.6, side * 18, -92 - k * 6.2)
            a.add_mesh(TRIM, transform(ring_torus((0, 0, 0), X if k % 2 == 0 else Y, 2.4, 0.8, n=12, m=6), s=(1, 1, 1.6), t=c))
        l = m.piece("LegL" if side < 0 else "LegR", (0, side * 34, -60))
        l.add_mesh(BODY, stone((0, 0, -28), (26, 26, 30), seed=60 + side, cuts=9, cut_depth=0.3), crease=STONE_CREASE)
        l.add_mesh(BODY, stone((14, 0, -58), (12, 12, 11), seed=62 + side, cuts=6), crease=STONE_CREASE)
        l.add_mesh(BODY, stone((6, 0, -82), (23, 22, 18), seed=64 + side, cuts=8, cut_depth=0.3), crease=STONE_CREASE)
        l.add_mesh(BODY, stone((14, 0, -98), (38, 26, 9), seed=66 + side, cuts=8, cut_depth=0.3), crease=STONE_CREASE)
        for j, dy in enumerate((-14, 0, 14)):
            l.add_mesh(BODY, stone((44, dy, -100), (9, 8, 7), seed=70 + j + side, cuts=6), crease=STONE_CREASE)
    return m


def mimic():
    m = Model("Mimic", 70, 80, category="enemy")
    b = m.piece("Body", (0, 0, -80))
    W, D, H = 130, 90, 60
    def planks(face_origin, u_axis, v_axis, length, height, n, thick=1.6, seed=0):
        r = np.random.default_rng(seed)
        hgt = height / n
        for k in range(n):
            v0, v1 = k * hgt + 0.25, (k + 1) * hgt - 0.25
            jitter = r.uniform(-0.3, 0.3)
            b.add_mesh(BODY, slab([(-length / 2, v0), (length / 2, v0), (length / 2, v1), (-length / 2, v1)], thick + r.uniform(-0.15, 0.15),
                                  origin=tuple(np.add(face_origin, np.multiply(np.cross(u_axis, v_axis), jitter))), u_axis=u_axis, v_axis=v_axis,
                                  step=7.0, edge_slope=1.4, blunt=thick * 0.7))
    planks((D / 2 - 1.6, 0, 0), (0, -1, 0), Z, W - 2, H, 4, seed=1)
    planks((-D / 2 + 1.6, 0, 0), (0, 1, 0), Z, W - 2, H, 4, seed=2)
    planks((0, W / 2 - 1.6, 0), (1, 0, 0), Z, D - 4, H, 4, seed=3)
    planks((0, -W / 2 + 1.6, 0), (-1, 0, 0), Z, D - 4, H, 4, seed=4)
    b.add_mesh(BODY, slab([(-D / 2 + 2, -W / 2 + 2), (D / 2 - 2, -W / 2 + 2), (D / 2 - 2, W / 2 - 2), (-D / 2 + 2, W / 2 - 2)], 1.5,
                          origin=(0, 0, 1.5), u_axis=X, v_axis=Y, step=10, edge_slope=2, blunt=1.4))
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = sx * (D / 2 + 0.2), sy * (W / 2 + 0.2)
            b.add_mesh(ACCENT, lathe([(0, 0), (0, 3.4), (H, 3.4), (H, 0)], (cx, cy, 0), Z, n=4, phase=math.pi / 4))
            for z in (6, 30, 54):
                stud(b, (cx + sx * 2.5, cy - sy * 3, z), (sx, 0, 0), 0.9, ACCENT)
                stud(b, (cx - sx * 3, cy + sy * 2.5, z), (0, sy, 0), 0.9, ACCENT)
    for y in (-40, 40):
        strap = [(-D / 2 - 0.9, y, H), (-D / 2 - 0.9, y, 0), (D / 2 + 0.9, y, 0), (D / 2 + 0.9, y, H)]
        for a, c in zip(strap, strap[1:]):
            b.add_mesh(ACCENT, sweep([a, c], (4.5, 0.6), n=4, section=SQUARE, up=Y))
        for z in (10, 25, 40, 52):
            for sx in (-1, 1):
                stud(b, (sx * (D / 2 + 1.5), y, z), (sx, 0, 0), 0.8, ACCENT)
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.add_mesh(BODY, lathe([(0, 3.5), (2, 5.0), (5, 4.4), (6, 0)], (sx * (D / 2 - 6), sy * (W / 2 - 6), 0.5), (0, 0, -1), n=8))
            for k in range(3):
                ang = math.atan2(sy, sx) + (k - 1) * 0.6
                p0 = (sx * (D / 2 - 6) + 3 * math.cos(ang), sy * (W / 2 - 6) + 3 * math.sin(ang), -4)
                b.add_mesh(BONE, sweep(bezier(p0, (p0[0] + 4 * math.cos(ang), p0[1] + 4 * math.sin(ang), -4.5), (p0[0] + 6 * math.cos(ang), p0[1] + 6 * math.sin(ang), -6.5), n=5),
                                       lambda t: 1.4 * (1 - t) + 0.05, n=6))
    b.add_mesh(ACCENT, slab([(-7, 40), (7, 40), (7, 55), (0, 58), (-7, 55)], 0.8, origin=(D / 2 + 0.9, 0, 0), u_axis=Y, v_axis=Z, step=1.0, edge_slope=0.6, blunt=0.4))
    b.add_mesh(DARK, slab([(-1.2, 44), (1.2, 44), (0.5, 48), (1.3, 50), (0, 51.5), (-1.3, 50), (-0.5, 48)], 0.3, origin=(D / 2 + 1.75, 0, 0), u_axis=Y, v_axis=Z, step=0.4, edge_slope=1, blunt=0.3))
    b.add_mesh(DARK, slab([(-D / 2 + 3.5, -W / 2 + 3.5), (D / 2 - 3.5, -W / 2 + 3.5), (D / 2 - 3.5, W / 2 - 3.5), (-D / 2 + 3.5, W / 2 - 3.5)], 0.5,
                          origin=(0, 0, H - 4), u_axis=X, v_axis=Y, step=10, edge_slope=1, blunt=0.5))
    for x0 in (D / 2 - 4.2, -(D / 2 - 4.2)):
        b.add_mesh(FLESH, sweep([(x0, y, H - 1.2) for y in np.linspace(-W / 2 + 5, W / 2 - 5, 16)], (2.5, 1.9), n=10))
    for sy in (-1, 1):
        b.add_mesh(FLESH, sweep([(x, sy * (W / 2 - 4.2), H - 1.2) for x in np.linspace(-D / 2 + 5, D / 2 - 5, 12)], (2.4, 1.8), n=10))
    for i, y in enumerate(np.linspace(-W / 2 + 7, W / 2 - 7, 14)):
        hgt = 7 + (i * 37 % 7) + (5 if i in (3, 10) else 0)
        b.add_mesh(BONE, tooth((D / 2 - 4.5, y, H - 1), hgt, (-1.5, 0), 2.0 + 0.6 * (i in (3, 10)), i))
    for k, (x, sy) in enumerate([(x, sy) for x in np.linspace(-D / 2 + 12, D / 2 - 12, 5) for sy in (-1, 1)]):
        b.add_mesh(BONE, tooth((x, sy * (W / 2 - 4.5), H - 1), 6 + k % 3 * 2, (0, -sy * 1.2), 1.8, 50 + k))
    for s in (1, -1):
        b.add_mesh(EYE, lathe([(0, 0), (0.5, 3.6), (2.2, 3.9), (3.6, 0)], (-28, s * 22, H - 3.6), Z, n=12))
        b.add_mesh(DARK, slab([(-0.5, -2.8), (0.5, -2.8), (0.5, 2.8), (-0.5, 2.8)], 0.2, origin=(-28, s * 22, H + 0.1), u_axis=X, v_axis=Y, step=0.4, edge_slope=1, blunt=0.2))
    tongue = bezier((8, 0, H - 2), (40, 0, H + 6), (52, 0, H - 4), (62, 0, H - 26), n=16)
    b.add_mesh(FLESH, sweep(tongue, lambda t: (6.5 * (1 - 0.45 * t), 2.2 * (1 - 0.4 * t)), n=12, up=Z))
    for s in (1, -1):
        b.add_mesh(FLESH, sweep(bezier((62, 0, H - 26), (64, s * 2.5, H - 31), (64, s * 4.5, H - 35), n=5), lambda t: (2.4 * (1 - t) + 0.1, 1.0 * (1 - t) + 0.1), n=8))
    lid = m.piece("Lid", (-45, 0, -20))
    arch = lambda x: 6 + 16 * math.sqrt(max(0.0, 1 - ((x - 45) / 45) ** 2))
    nP = 7
    for k in range(nP):
        x0, x1 = k * 90 / nP + 0.25, (k + 1) * 90 / nP - 0.25
        xm = (x0 + x1) / 2
        ang = math.atan2(arch(x1) - arch(x0), x1 - x0)
        lid.add_mesh(BODY, sweep([(xm, -W / 2 + 0.5, arch(xm) - 1.0), (xm, W / 2 - 0.5, arch(xm) - 1.0)],
                                 ((x1 - x0) / 2, 1.5), n=4, section=SQUARE, up=(-math.sin(ang), 0, math.cos(ang))))
    for sy in (-1, 1):
        prof = [(x, arch(x)) for x in np.linspace(0, 90, 15)] + [(90, 0), (0, 0)]
        lid.add_mesh(BODY, slab(prof, 1.4, origin=(0, sy * (W / 2 - 1.4), 0), u_axis=X, v_axis=Z, step=6, edge_slope=1.5, blunt=1.3))
        lid.add_mesh(ACCENT, sweep([(x, sy * (W / 2 + 0.3), arch(x) + 0.2) for x in np.linspace(0, 90, 19)], (1.2, 1.6), n=6))
    for x in (1.5, 88.5):
        lid.add_mesh(BODY, slab([(-W / 2, 0), (W / 2, 0), (W / 2, 7), (-W / 2, 7)], 1.5, origin=(x, 0, 0), u_axis=Y, v_axis=Z, step=6, edge_slope=1.5, blunt=1.3))
    for y in (-40, 40):
        band = [(-0.8, y, 0)] + [(x, y, arch(x) + 0.7) for x in np.linspace(-0.8, 90.8, 21)] + [(90.8, y, 0)]
        lid.add_mesh(ACCENT, sweep(band, (0.6, 4.5), n=4, section=SQUARE, up=Y))
        for x in np.linspace(8, 82, 6):
            stud(lid, (x, y, arch(x) + 1.3), Z, 0.9, ACCENT)
    lid.add_mesh(ACCENT, slab([(-6, -2), (6, -2), (6, 8), (0, 11), (-6, 8)], 0.8, origin=(91.6, 0, 0), u_axis=Y, v_axis=Z, step=1, edge_slope=0.6, blunt=0.4))
    for i, y in enumerate(np.linspace(-W / 2 + 7, W / 2 - 7, 13)):
        hgt = 6 + (i * 29 % 6) + (5 if i in (2, 10) else 0)
        lid.add_mesh(BONE, tooth((85.5, y, 1.0), -hgt, (-1.5, 0), 2.0 + 0.6 * (i in (2, 10)), 100 + i))
    return m


def wraith():
    """A hooded shade in layered, tattered shrouds, trailing rags and a broken chain."""
    m = Model("Wraith", 40, 92, category="enemy")
    b = m.piece("Body", (0, 0, 0))
    rings = [(26, 26, -40), (25, 27, -20), (23, 26, 0), (19, 24, 22), (15, 21, 38), (12, 16, 46)]
    robe_shell(b, BODY, rings, n=40, folds=0.05, fold_count=9, seed=1)
    ragged_hem(b, BODY, lambda a: (25.5 * math.cos(a), 25.5 * math.sin(a)), -38, -84, 16, seed=2)
    # An over-mantle of a second, shorter layer, also torn.
    robe_shell(b, ACCENT, [(21, 26, 8), (17, 23, 30), (14.5, 21.5, 40), (12.5, 17, 46)], n=40, folds=0.06, fold_count=11, seed=3)
    ragged_hem(b, ACCENT, lambda a: (21.3 * math.cos(a), 26.3 * math.sin(a)), 9, -12, 18, seed=4)
    # A broken chain hanging from the waist.
    for k in range(6):
        c = (20 - k * 0.3, 14 + k * 0.8, 2 - k * 4.4)
        b.add_mesh(TRIM, transform(ring_torus((0, 0, 0), X if k % 2 == 0 else Y, 1.6, 0.5, n=10, m=5), s=(1, 1, 1.5), t=c))
    b.add_mesh(TRIM, lathe([(-1.2, 2.4), (0, 3.0), (1.2, 2.4)], (19.5, 13, 5.5), Z, n=12, cap_ends=False))
    h = m.piece("Head", (0, 0, 46))
    hood(h, BODY, (-1, 0, 13), (15, 14, 17), 0.3, seed=5)
    h.add_mesh(DARK, _rock((6, 0, 12), (8, 10, 12), seed=6, points=30, cuts=0, subdiv=1, bumps=0.0))
    for s in (1, -1):
        h.add_mesh(EYE, _rock((13.6, s * 3.6, 14), (0.9, 1.9, 1.4), seed=7 + s, points=20, cuts=0, subdiv=1, bumps=0.0))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 22, 36))
        robe_shell(a, BODY, [(10.5, 10.5, -34), (8, 8, -14), (6, 6, 2)], n=24, folds=0.07, fold_count=5, seed=8 + side)
        ragged_hem(a, BODY, lambda q: (10.5 * math.cos(q), 10.5 * math.sin(q)), -33, -46, 7, seed=10 + side)
        # Long bony fingers reaching out of the sleeve.
        for k in range(4):
            base = (3 + k * 1.6 - 2.4, side * (k - 1.5) * 1.8, -40)
            tip = (base[0] + 5 + k * 0.6, base[1] * 1.6, -54 - (k % 2) * 3)
            a.add_mesh(ACCENT, sweep(bezier(base, (base[0] + 1, base[1], -48), tip, n=6), lambda t: 0.9 - 0.6 * t, n=5))
    return m


def cultist():
    """A robed cultist: deep hood, folded robe with a trimmed hem, rope belt, tabard, amulet and dagger."""
    m = Model("Cultist", 38, 92, category="enemy")
    t = m.piece("Body", TORSO)
    rings = [(24, 24, -89), (20, 22, -60), (17, 20.5, -20), (16, 19.5, 6), (15.5, 21, 30), (14, 21.5, 45), (9, 14, 55)]
    robe_shell(t, BODY, rings, n=44, folds=0.06, fold_count=10, seed=1)
    t.add_mesh(ACCENT, sweep([(24.3 * math.cos(a), 24.3 * math.sin(a), -87.5) for a in np.linspace(0, 2 * math.pi, 49)], (0.6, 1.8), n=6, cap_ends=False))
    # Tabard down the front, trimmed.
    def ctr(u, v):
        rx = np.interp(v, [r[2] for r in rings], [r[0] for r in rings]) * 1.06 + 0.4
        ry = np.interp(v, [r[2] for r in rings], [r[1] for r in rings]) * 1.06
        return rx * math.sqrt(max(0.0, 1 - (u / (ry + 0.01)) ** 2))
    tab = [(-5.5, -84), (5.5, -84), (6.5, 6), (4.5, 44), (-4.5, 44), (-6.5, 6)]
    t.add_mesh(ACCENT, slab(tab, 0.3, u_axis=Y, v_axis=Z, step=2.0, edge_slope=1, blunt=0.25, centre=ctr))
    t.add_mesh(ACCENT, slab([(-1.2, -50), (1.2, -50), (1.2, 20), (-1.2, 20)], 0.3, u_axis=Y, v_axis=Z, step=1.5, edge_slope=1, blunt=0.25,
                            centre=lambda u, v: ctr(u, v) + 0.35))
    t.add_mesh(ACCENT, slab([(-6, 8.5), (6, 8.5), (6, 11.0), (-6, 11.0)], 0.3, u_axis=Y, v_axis=Z, step=1.5, edge_slope=1, blunt=0.25,
                            centre=lambda u, v: ctr(u, v) + 0.35))
    # Rope belt, knotted, with hanging ends.
    t.add_mesh(GRIP, sweep([(17.6 * math.cos(a), 21.2 * math.sin(a), 7.5) for a in np.linspace(0, 2 * math.pi, 49)], 0.9, n=6, cap_ends=False))
    for dy in (-2.5, 2.5):
        t.add_mesh(GRIP, sweep(bezier((17.6, dy, 7.0), (19.5, dy * 1.4, -4), (18.5, dy * 1.2, -22), n=8), 0.75, n=6))
        t.add_mesh(GRIP, lathe([(-1.6, 0), (-1.6, 1.0), (0, 1.5), (1.4, 1.0), (1.6, 0)], (18.7, dy * 1.2, -23.2), Z, n=8))
    # Amulet on a cord, and a ritual dagger at the belt.
    t.add_mesh(GRIP, sweep([(13.5 * math.cos(a), 15.5 * math.sin(a), 52 - 12 * max(0.0, math.cos(a)) ** 2) for a in np.linspace(-1.6, 1.6, 21)], 0.3, n=4))
    t.add_mesh(TRIM, lathe([(-0.5, 0), (-0.5, 2.6), (0, 3.0), (0.5, 2.6), (0.5, 0)], (16.6, 0, 38.0), X, n=7))
    t.add_mesh(EYE, lathe([(0, 1.3), (0.6, 1.1), (0.9, 0)], (17.0, 0, 38.0), X, n=8))
    t.add_mesh(TRIM, sweep([(15.0, -15.0, 6.0), (13.6, -16.8, -12.0)], (0.7, 1.0), n=6))
    t.add_mesh(METAL, slab([(-0.9, 0), (0.9, 0), (0.0, 16)], 0.3, origin=(13.4, -17.0, -12.0), u_axis=(0.6, 0.8, 0), v_axis=(0.07, -0.1, -0.99), step=0.5, edge_slope=0.25, blunt=0.0))
    h = m.piece("Head", HEAD)
    h.add_mesh(BODY, lathe([(-8, 5.4), (3, 5.0)], (0, 0, 0), Z, n=12))
    hood(h, BODY, (-1, 0, 21), (15, 14, 17), 0.3, seed=2)
    h.add_mesh(ACCENT, sweep(bezier((10.5, -9.5, 8.0), (14.5, 0, 6.0), (10.5, 9.5, 8.0), n=10), 0.7, n=6))
    h.add_mesh(DARK, _rock((6, 0, 20), (8, 10, 12), seed=3, points=30, cuts=0, subdiv=1, bumps=0.0))
    for s in (1, -1):
        h.add_mesh(EYE, _rock((13.4, s * 3.4, 22), (0.8, 1.6, 1.2), seed=4 + s, points=20, cuts=0, subdiv=1, bumps=0.0))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add_mesh(BODY, _rock((0, 0, 0), (7, 7, 7), seed=10 + side, points=30, cuts=0, subdiv=1, bumps=0.0))
        robe_shell(a, BODY, [(10.4, 10.4, -48), (8.4, 8.4, -30), (6.2, 6.2, -2)], n=24, folds=0.06, fold_count=5, seed=12 + side)
        a.add_mesh(ACCENT, sweep([(10.6 * math.cos(q), 10.6 * math.sin(q), -47) for q in np.linspace(0, 2 * math.pi, 25)], (0.5, 1.4), n=6, cap_ends=False))
        a.add_mesh(BONE, _rock(HAND, (3.6, 3.0, 5.0), seed=14 + side, points=30, cuts=0, subdiv=1, bumps=0.0))
        for k in range(4):
            base = (HAND[0] + 1.5 - k * 1.1, side * 0.5, HAND[2] - 4)
            a.add_mesh(BONE, sweep(bezier(base, (base[0] + 0.8, base[1], base[2] - 2.5), (base[0] + 1.6, base[1], base[2] - 4.5), n=5), lambda tt: 0.75 - 0.3 * tt, n=5))
    return m


def mushroom():
    """A hulking fungus: a warty, drooping cap with gills beneath, a stem ring, root feet and a grim face."""
    m = Model("Mushroom", 60, 100, category="enemy")
    b = m.piece("Body", (0, 0, -100))
    stem = lathe([(0, 0), (0.0, 30), (3, 31.5), (20, 34), (55, 36), (85, 33), (110, 28), (115, 27), (115, 0)], (0, 0, 0), Z, n=36,
                 radius_fn=lambda th, a, r: r * (1 + 0.04 * math.sin(th * 5 + a * 0.08) + 0.03 * math.sin(th * 11)))
    b.add_mesh(ACCENT, stem)
    # Stem ring (annulus) hanging like a torn skirt.
    b.add_mesh(ACCENT, lathe([(98, 29.5), (96, 34), (90, 38.5), (86, 39.5), (88, 36), (96, 30)], (0, 0, 0), Z, n=36, cap_ends=False,
                             radius_fn=lambda th, a, r: r * (1 + 0.06 * math.sin(th * 7)) if a < 92 else r))
    # Root feet spreading at the base.
    for k in range(9):
        th = 2 * math.pi * k / 9 + 0.2
        p0 = (27 * math.cos(th), 27 * math.sin(th), 12)
        p2 = (44 * math.cos(th + 0.15), 44 * math.sin(th + 0.15), 0.5)
        b.add_mesh(ACCENT, sweep(bezier(p0, (36 * math.cos(th), 36 * math.sin(th), 8), p2, n=8), lambda t: 6 * (1 - t) + 0.8, n=8))
    # Face: hollow sunken eyes and a jagged mouth slit.
    for s in (1, -1):
        b.add_mesh(DARK, _rock((33, s * 11, 78), (3.2, 4.2, 4.8), seed=1 + s, points=24, cuts=0, subdiv=1, bumps=0.0))
        b.add_mesh(EYE, _rock((35.6, s * 11, 77.5), (0.9, 1.3, 1.3), seed=3 + s, points=16, cuts=0, subdiv=1, bumps=0.0))
        b.add_mesh(ACCENT, _rock((33.5, s * 11, 84.5), (3.0, 6.0, 1.8), seed=5 + s, points=20, cuts=3, subdiv=1))   # heavy brow
    mouth = [(35.5, y, 60 + 1.6 * math.sin(y * 1.3)) for y in np.linspace(-10, 10, 11)]
    b.add_mesh(DARK, sweep(mouth, (1.6, 1.0), n=6))
    for k, y in enumerate(np.linspace(-8, 8, 6)):
        b.add_mesh(BONE, tooth((35.2, y, 61.8 if k % 2 else 58.4), -2.4 if k % 2 else 2.4, (0.8, 0), 0.8, k, n=5))
    h = m.piece("Head", (0, 0, 8))
    cap = lathe([(z, r) for r, z in [(68, -3), (70, -1), (71.5, 4), (69.5, 12), (64, 22), (55, 34), (42, 44), (26, 50), (8, 53), (0.01, 54)]],
                (0, 0, 0), Z, n=48, cap_ends=False, radius_fn=lambda th, a, r: r * (1 + 0.025 * math.sin(th * 7) + 0.02 * math.sin(th * 13 + 1)))
    h.add_mesh(BODY, cap)
    # Underside: gills radiating from the stem to the rim.
    h.add_mesh(ACCENT, lathe([(-3.5, 68), (-6.5, 40), (-9.5, 26), (-9.6, 0)], (0, 0, 0), Z, n=48, cap_ends=False))
    for k in range(40):
        th = 2 * math.pi * k / 40
        d = (math.cos(th), math.sin(th), 0)
        h.add_mesh(BONE, sweep([(26 * d[0], 26 * d[1], -9.0), (46 * d[0], 46 * d[1], -6.6), (66 * d[0], 66 * d[1], -3.8)], (0.3, 1.3), n=4, section=SQUARE, up=Z))
    # Warts on top, varied.
    rng = np.random.default_rng(4)
    capt = h.sections[BODY]
    for i in range(16):
        a = rng.uniform(0, 2 * math.pi)
        r = rng.uniform(8, 56)
        P, N, H = raycast(capt, [(r * math.cos(a), r * math.sin(a), 120)], (0, 0, -1))
        if H[0]:
            rr = rng.uniform(3, 7)
            h.add_mesh(BONE, transform(_rock((0, 0, 0), (rr, rr, rr * 0.55), seed=20 + i, points=24, cuts=3, subdiv=1), t=tuple(P[0] + N[0] * rr * 0.2)))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 34, -30))
        a.add_mesh(ACCENT, sweep(bezier((0, 0, 4), (2, side * 6, -16), (6, side * 10, -34), n=8), lambda t: 8 - 2 * t, n=10))
        a.add_mesh(ACCENT, _rock((8, side * 12, -40), (10, 10, 10), seed=30 + side, points=30, cuts=0, subdiv=1, bumps=0.04))
        for k in range(3):
            th = (k - 1) * 0.7
            base = (12 + 4 * math.cos(th), side * 12 + 6 * math.sin(th), -46)
            a.add_mesh(ACCENT, sweep(bezier(base, (base[0] + 4, base[1] + 2 * math.sin(th), -52), (base[0] + 5, base[1] + 3 * math.sin(th), -58), n=5), lambda t: 2.6 - 1.8 * t, n=6))
        l = m.piece("LegL" if side < 0 else "LegR", (0, side * 16, -78))
        l.add_mesh(ACCENT, sweep([(0, 0, 2), (0, 0, -14)], lambda t: 11 + t, n=12))
        for k in range(5):
            th = -1.2 + k * 0.6
            p0 = (3 + 8 * math.cos(th), 8 * math.sin(th), -14)
            l.add_mesh(ACCENT, sweep(bezier(p0, (p0[0] + 6 * math.cos(th), p0[1] + 6 * math.sin(th), -18), (p0[0] + 10 * math.cos(th), p0[1] + 10 * math.sin(th), -21.5), n=6), lambda t: 3.8 - 2.6 * t, n=6))
    return m


def echo():
    """Unmade Deep: a faceless, frayed wisp; glowing seams; a smooth blank head."""
    m = Model("Echo", 40, 92, category="enemy")
    b = m.piece("Body", (0, 0, 0))
    rings = [(22, 22, -34), (21, 23, -14), (20, 24, 8), (16, 20, 28), (12, 16, 40), (8, 10, 46)]
    pts = robe_shell(b, BODY, rings, n=40, folds=0.035, fold_count=7, seed=1)
    ragged_hem(b, BODY, lambda a: (21.6 * math.cos(a), 21.6 * math.sin(a)), -32, -78, 14, seed=2)
    shell = b.sections[BODY]
    for k in range(4):
        a = 0.6 + k * 1.55
        path = [(60 * math.cos(a + 0.12 * j), 60 * math.sin(a + 0.12 * j), 36 - j * 9) for j in range(8)]
        rays = []
        for j in range(8):
            ang = a + 0.12 * j
            P, N, H = raycast(shell, [(0, 0, 36 - j * 9)], (math.cos(ang), math.sin(ang), 0))
            rays.append(tuple(P[0] + N[0] * 0.25) if H[0] else None)
        rays = [r for r in rays if r is not None]
        if len(rays) > 2:
            b.add_mesh(ACCENT, sweep(rays, lambda t: 0.8 - 0.4 * t, n=5))
    h = m.piece("Head", (0, 0, 48))
    h.add_mesh(BODY, lathe([(-2, 0), (-1, 7), (4, 10.5), (12, 11.5), (20, 9.5), (25, 5.5), (27, 0)], (1, 0, 0), Z, n=28,
                           radius_fn=lambda th, a, r: r * (1.15 if abs(math.cos(th)) > 0 else 1) * (1 + 0.15 * math.cos(th))))
    h.add_mesh(ACCENT, sweep(bezier((12.6, -7.5, 12.5), (14.8, 0, 12.0), (12.6, 7.5, 12.5), n=10), 0.6, n=5))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 20, 34))
        a.add_mesh(BODY, sweep(bezier((0, 0, 0), (2, side * 3, -18), (6, side * 6, -34), n=8), lambda t: 5 - 1.6 * t, n=10))
        a.add_mesh(BODY, sweep(bezier((6, side * 6, -34), (10, side * 6, -48), (16, side * 6, -62), n=8), lambda t: 3.4 - 1.4 * t, n=8))
        for k in range(3):
            base = (16, side * 6 + (k - 1) * 2, -62)
            a.add_mesh(ACCENT, sweep(bezier(base, (18, base[1] * 1.05, -67), (21, side * 6 + (k - 1) * 3, -74), n=5), lambda t: 0.9 - 0.7 * t, n=5))
    return m


def prism_warden():
    """Crystal Grotto: a floating crystal construct with a lit core, a crown shard, flank shards and a
    ward of crystal panels (the Ward piece). Crystals are faceted lathes with crisp edges."""
    def crystal(base, tip, r, sides=6, shoulder=0.68, twist=0.0):
        d = np.array(tip, float) - np.array(base, float)
        L = float(np.linalg.norm(d))
        return lathe([(0, 0), (L * 0.06, r * 0.82), (L * shoulder, r), (L, 0)], base, tuple(d / L), n=sides, phase=twist)
    m = Model("PrismWarden", 45, 95, category="enemy")
    b = m.piece("Body", (0, 0, 0))
    b.add_mesh(BODY, crystal((0, 0, 8), (0, 0, -88), 22, 6, 0.38, 0.3), crease=20)
    b.add_mesh(BODY, crystal((0, 0, 4), (0, 0, 46), 22, 6, 0.7, 0.3), crease=20)
    # The core: a glowing heart behind a cut facet, with a bright ring.
    b.add_mesh(EYE, lathe([(0, 0), (2, 6), (6, 7.5), (10, 6), (12, 0)], (17.5, 0, 0), (0, 0, 1), n=8))
    b.add_mesh(TRIM, ring_torus((19.8, 0, 6), X, 8.4, 0.8, n=20, m=6))
    rng = np.random.default_rng(3)
    for i in range(10):
        a = 2 * math.pi * i / 10 + 0.3
        rr = 15 + (i % 3) * 2
        c = (rr * math.cos(a), rr * math.sin(a), 16 + (i % 2) * 4)
        tip = ((rr + 10 + rng.uniform(-2, 3)) * math.cos(a), (rr + 10) * math.sin(a), 36 + (i % 3) * 7)
        b.add_mesh(ACCENT, crystal(c, tip, 3.4 + (i % 2), 5, 0.6, i), crease=20)
    for i in range(6):
        a = 2 * math.pi * i / 6
        c = (19 * math.cos(a), 19 * math.sin(a), -38 - (i % 2) * 6)
        b.add_mesh(ACCENT, crystal(c, (c[0] * 1.4, c[1] * 1.4, -60 - (i % 3) * 4), 2.8, 5, 0.6, i), crease=20)
    h = m.piece("Head", (0, 0, 62))
    h.add_mesh(BODY, crystal((0, 0, -10), (0, 0, 26), 9, 5, 0.55, 0.6), crease=20)
    h.add_mesh(BODY, crystal((0, 0, -4), (0, 0, -18), 7, 5, 0.4, 0.6), crease=20)
    for k in range(5):
        a = 2 * math.pi * k / 5 + 0.3
        h.add_mesh(ACCENT, crystal((4 * math.cos(a), 4 * math.sin(a), 2), (9 * math.cos(a), 9 * math.sin(a), 14 + (k % 2) * 4), 1.8, 5, 0.6, k), crease=20)
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (2, side * 50, 6))
        a.add_mesh(BODY, crystal((0, 0, -26), (0, side * 3, 30), 6.5, 5, 0.7, 0.2), crease=20)
        a.add_mesh(BODY, crystal((0, 0, -20), (0, side * 2, -42), 6.5, 5, 0.4, 0.2), crease=20)
        a.add_mesh(ACCENT, crystal((-4, side * 10, -4), (-6, side * 20, 18), 3.2, 5, 0.6), crease=20)
        a.add_mesh(ACCENT, crystal((5, side * 9, -14), (8, side * 18, -32), 3, 5, 0.6), crease=20)
        a.add_mesh(ACCENT, crystal((0, side * 6, 8), (2, side * 13, 22), 2.2, 5, 0.6), crease=20)
    w = m.piece("Ward", (0, 0, 0))
    for i in range(6):
        a = 2 * math.pi * i / 6
        c, t = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
        R = 62
        outline = [(-11, -40), (0, -60), (11, -40), (11, 30), (0, 52), (-11, 30)]
        w.add_mesh(ACCENT, slab(outline, 1.2, origin=(R * c[0] + 1, R * c[1], 0), u_axis=(t[0], t[1], 0), v_axis=Z, step=3, edge_slope=0.5, blunt=0.2), crease=20)
    return m


def full_models():
    return {m.name: m for m in (golem(), mimic(), wraith(), cultist(), mushroom(), echo(), prism_warden())}


# ---- Detail layers for the monsters kept from enemies.py ---------------------------------------------
def fine_wing(p, side, span, chord, skin, bone, lift=8.0):
    """A bat/imp wing reaching out to -Y or +Y: jointed finger bones and a thin membrane with a scalloped
    trailing edge, replacing the piece's old wing."""
    s = side
    tips = [(12, s * span * 0.5, lift), (0, s * span, lift * 0.8), (-chord * 0.6, s * span * 0.82, lift * 0.3), (-chord, s * span * 0.38, -lift * 0.2)]
    wrist = (6, s * span * 0.32, lift * 0.7)
    p.add_mesh(bone, sweep(bezier((0, 0, 0), (4, s * span * 0.16, lift * 0.5), wrist, n=6), lambda t: 1.6 - 0.4 * t, n=6))
    p.add_mesh(bone, lathe([(-1.4, 0), (-1.2, 1.3), (0, 1.6), (1.2, 1.3), (1.4, 0)], wrist, (0, s, 0), n=8))
    p.add_mesh(bone, claw(wrist, (1, s * 0.3, 0.6), 3.5, 0.7, 0.6))
    for tip in tips[1:]:
        p.add_mesh(bone, sweep(bezier(wrist, tuple(np.add(wrist, np.multiply(np.subtract(tip, wrist), 0.5)) + np.array((1.5, 0, 1.0))), tip, n=8),
                               lambda t: 1.0 - 0.75 * t, n=5))
    # Membrane: the outline runs body -> leading edge -> fingertips with scallops between them.
    outline = [(0, 0), (wrist[0], wrist[1])]
    for a, b in zip(tips[1:-1], tips[2:]):
        outline.append((a[0], a[1]))
        mid = ((a[0] + b[0]) / 2 + 0.22 * abs(b[1] - a[1]) + 3, (a[1] + b[1]) / 2)
        outline.append(mid)
    outline.append((tips[-1][0], tips[-1][1]))
    outline.append((tips[-1][0] * 0.5 + 2, tips[-1][1] * 0.35))
    ly = max(abs(t[1]) for t in tips)
    centre = lambda u, v: lift * (abs(v) / ly) * 0.8 - 0.4
    p.add_mesh(skin, slab(outline, 0.35, u_axis=X, v_axis=Y, step=max(2.0, span / 14), edge_slope=0.6, blunt=0.2, centre=centre))


def _clear(p):
    p.sections = {}
    p.crease = {}


def enrich(m):
    fn = ENRICH.get(m.name)
    if fn:
        fn(m, {p.slot: p for p in m.pieces})
    return m


def _zombie(m, P):
    t, h = P["Body"], P["Head"]
    # Exposed ribs through a torn side, a rope belt, stitched wounds and a hanging jaw of crooked teeth.
    for i in range(4):
        z = 22 + i * 4.2
        t.add_mesh(BONE, sweep(bezier((9, 12, z), (14.5, 14 + i * 0.3, z - 1.5), (16.5, 6, z - 3), n=8), 0.75, n=6))
    t.add_mesh(DARK, _rock((14.2, 10.5, 27), (2.5, 6, 9), seed=1, points=24, cuts=0, subdiv=1, bumps=0.0))
    t.add_mesh(GRIP, sweep([(14.4 * math.cos(a), 18.3 * math.sin(a), 7) for a in np.linspace(0, 2 * math.pi, 41)], 0.75, n=6, cap_ends=False))
    t.add_mesh(GRIP, sweep(bezier((14.6, -4, 6.5), (16, -6, -2), (15.2, -5, -12), n=6), 0.6, n=5))
    for k in range(5):
        y = -10 + k * 1.6
        t.add_mesh(DARK, sweep([(15.1, y - 0.6, 40 - k * 2.5), (15.3, y + 0.6, 38.5 - k * 2.5)], 0.25, n=4))
    ragged_hem(t, ACCENT, lambda a: (13.6 * math.cos(a), 17.6 * math.sin(a)), 6, -6, 14, seed=3, thick=0.2)
    for k, y in enumerate(np.linspace(-3.5, 3.5, 6)):
        h.add_mesh(BONE, tooth((13.0, y, 13.6), -1.6 - (k % 2) * 0.6, (0.3, 0), 0.5, k, n=5))
    for side in ("ArmL", "ArmR"):
        a = P[side]
        sgn = -1 if side == "ArmL" else 1
        for k in range(4):
            base = (HAND[0] + 1.2 - k * 1.0, sgn * 0.3, HAND[2] - 3.5)
            a.add_mesh(BODY, sweep(bezier(base, (base[0] + 0.9, base[1], base[2] - 3.0), (base[0] + 2.0, base[1], base[2] - 5.4), n=5), lambda tt: 0.8 - 0.4 * tt, n=5))
        ragged_hem(a, ACCENT, lambda q: (5.4 * math.cos(q), 5.4 * math.sin(q)), -26, -31, 7, seed=5 + sgn, thick=0.2)


def _skeleton(m, P):
    t = P["Body"]
    ragged_hem(t, ACCENT, lambda a: (9.6 * math.cos(a), 16.6 * math.sin(a)), 3, -16, 12, seed=1)
    for side in ("ArmL", "ArmR"):
        a = P[side]
        for k in range(4):
            base = (2.6 - k * 1.2, 0, -60)
            a.add_mesh(BODY, sweep(bezier(base, (base[0] + 0.8, 0, -63.5), (base[0] + 1.8, 0, -66.5), n=5), lambda tt: 0.6 - 0.25 * tt, n=5))


def _goblin(m, P):
    t, h = P["Body"], P["Head"]
    hs, hx = 1.35, 0.9
    # Leather vest with cross straps and a buckle, a belt of pouches, a knife.
    robe_shell(t, LEATHER, [(13.6, 17.0, 10), (13.8, 18.0, 24), (13.8, 18.8, 38), (11.5, 17.5, 46)], n=36, folds=0.0)
    for s in (1, -1):
        t.add_mesh(GRIP, sweep([(13.9, s * 8, 45), (14.6, 0, 26), (14.0, -s * 9, 10)], (0.3, 1.2), n=4, section=SQUARE, up=(1, 0, 0)))
    t.add_mesh(TRIM, ring_torus((14.9, 0, 26), X, 1.4, 0.35, n=12, m=5))
    for k, a in enumerate((-0.9, 0.2, 1.1)):
        c = (12.8 * math.cos(a) + 1.6, 16.0 * math.sin(a), 3.5)
        t.add_mesh(LEATHER, transform(_rock((0, 0, 0), (2.4, 3.2, 3.2), seed=10 + k, points=24, cuts=2, subdiv=1, bumps=0.0), t=c))
    t.add_mesh(TRIM, sweep([(12.0, -14.5, 6.5), (11.5, -15.5, -2.0)], (0.6, 0.9), n=6))
    t.add_mesh(METAL, slab([(-0.8, 0), (0.8, 0), (0, 11)], 0.25, origin=(11.4, -15.6, -2.0), u_axis=(0.6, 0.8, 0), v_axis=(0.05, -0.1, -0.99), step=0.5, edge_slope=0.25))
    # Ears: curved, notched leaves with earrings; warts on the nose.
    for y in (-1, 1):
        ear = [(0, 0), (6, -1.5), (17, 2.5), (11, 3.0), (8, 5.0), (5, 3.5)]
        h.add_mesh(BODY, slab(ear, 0.6, origin=(-1.0 * hs + hx, y * 8.0 * hs, 21 * hs), u_axis=(-0.5, y * 0.85, 0.15), v_axis=(0.3, 0, 0.95), step=0.9, edge_slope=0.5, blunt=0.15,
                              centre=lambda u, v: 0.06 * (v - 2) ** 2 - 0.4))
        h.add_mesh(TRIM, ring_torus((-1.5 * hs + hx, y * 9.4 * hs, 18.6 * hs), Y, 1.1, 0.22, n=10, m=4))
    for k, (dx, dy, dz) in enumerate(((13.8, 0.8, 17.4), (15.4, -0.6, 17.2), (12.6, -1.4, 18.8))):
        h.add_mesh(BODY, _rock((dx * hs + hx, dy, dz * hs), (0.8, 0.8, 0.8), seed=20 + k, points=16, cuts=0, subdiv=1, bumps=0.0))
    for k, y in enumerate((-3.0, 3.0)):
        h.add_mesh(BONE, tooth((10.6 * hs + hx, y * hs, 13.2 * hs), 3.4, (0.4, 0), 0.8, k, n=5))
    # Foot wraps.
    for side in ("LegL", "LegR"):
        l = P[side]
        l.add_mesh(GRIP, wrap([(2, 0, -84), (2, 0, -70)], 5.2, 3, band=0.45, n=5, rise=0.2))


def _knight(m, P):
    t, h = P["Body"], P["Head"]
    # A tattered cape, a tabard with a belt, mail skirt rows, rivets on the helm and visor slits.
    def cape_centre(u, v):
        return -0.003 * u * u
    cape = [(-19, 50), (19, 50), (24, -48), (16, -54), (8, -50), (0, -56), (-8, -49), (-16, -55), (-24, -48)]
    t.add_mesh(ACCENT, slab(cape, 0.35, origin=(-16.5, 0, 0), u_axis=Y, v_axis=(-0.08, 0, 1), step=3, edge_slope=1, blunt=0.3, centre=cape_centre))
    t.add_mesh(ACCENT, slab([(-8, -16), (8, -16), (9, 44), (-9, 44)], 0.3, origin=(19.0, 0, 0), u_axis=Y, v_axis=(-0.08, 0, 1), step=2, edge_slope=1, blunt=0.25,
                            centre=lambda u, v: -0.012 * u * u))
    t.add_mesh(GRIP, sweep([(18.8 * math.cos(a), 22.8 * math.sin(a), 6) for a in np.linspace(0, 2 * math.pi, 49)], (0.6, 1.8), n=4, section=SQUARE, cap_ends=False))
    for z in (-6, -10, -14):
        t.add_mesh(BODY, sweep([(19.0 * math.cos(a), 23.0 * math.sin(a), z) for a in np.linspace(0, 2 * math.pi, 49)], 0.45, n=4, cap_ends=False))
    for k in range(12):
        a = 2 * math.pi * k / 12
        stud(h, (1 + 12.6 * math.cos(a), 11.1 * math.sin(a), 16), (math.cos(a), math.sin(a), 0), 0.5, TRIM)
    h.add_mesh(TRIM, sweep([(1 + 12.4 * math.cos(a), 10.9 * math.sin(a), 24.6) for a in np.linspace(-1.2, 1.2, 15)], 0.5, n=5))
    for side in ("ArmL", "ArmR"):
        a = P[side]
        sgn = -1 if side == "ArmL" else 1
        for k in range(3):
            a.add_mesh(BODY, sweep([(10.3 * math.sin(q), sgn * (1.5 + 10.3 * math.cos(q)) * 1.0, -4 - k * 3.2) for q in np.linspace(-1.6, 1.6, 15)], (0.9, 0.3), n=4, section=SQUARE, up=Z))
        for k in range(4):
            base = (-1.6 + k * 2.2, sgn * 0.4, -63)
            a.add_mesh(BODY, sweep(bezier(base, (base[0] + 0.2, base[1], -66), (base[0] + 1.4, base[1], -68.5), n=5), lambda tt: 1.0 - 0.2 * tt, n=6))


def _ogre(m, P):
    b = P["Body"]
    # Hide loincloth with stitching, a belt with a skull, warts, wrist wraps, toenails, tusks and a nose ring.
    for x0 in (31.5,):
        b.add_mesh(LEATHER, slab([(-12, 4), (12, 4), (11, -26), (4, -30), (-3, -26), (-11, -29)], 0.5, origin=(x0, 0, 0), u_axis=Y, v_axis=Z, step=2, edge_slope=1, blunt=0.4,
                                 centre=lambda u, v: -0.01 * u * u))
        for k in range(6):
            b.add_mesh(GRIP, sweep([(x0 + 0.5, -10.5 + k * 0.2, 1 - k * 5), (x0 + 0.5, -9.5 + k * 0.2, -1 - k * 5)], 0.25, n=4))
    b.add_mesh(BONE, transform(_rock((0, 0, 0), (5, 5.5, 6), seed=3, points=30, cuts=3, subdiv=1), t=(36.5, 0, 11)))
    for s in (1, -1):
        b.add_mesh(DARK, _rock((40.6, s * 2.0, 12), (1.4, 1.6, 1.6), seed=4 + s, points=16, cuts=0, subdiv=1, bumps=0.0))
    rng = np.random.default_rng(5)
    surf = b.sections[BODY]
    pts = [(80, rng.uniform(-30, 30), rng.uniform(25, 70)) for _ in range(14)]
    Pp, Nn, Hh = raycast(surf, pts, (-1, 0, 0))
    for q, nrm, hit in zip(Pp, Nn, Hh):
        if hit:
            b.add_mesh(BODY, transform(_rock((0, 0, 0), (1.6, 1.6, 1.6), seed=int(q[1] * 7) % 97, points=16, cuts=0, subdiv=1, bumps=0.0), t=tuple(q)))
    for slot in ("Head", "Head2"):
        if slot not in P:
            continue
        h = P[slot]
        for s in (1, -1):
            h.add_mesh(BONE, sweep(bezier((18.5, s * 6.5, 4), (21.5, s * 8.5, 10), (19.5, s * 7, 17), n=8), lambda tt: 2.1 * (1 - tt) + 0.15, n=8))
        h.add_mesh(TRIM, ring_torus((21.5, 0, 8.5), Y, 1.6, 0.35, n=12, m=5))
        h.add_mesh(HAIR if False else DARK, sweep(bezier((2, 0, 20), (-2, 0, 27), (-8, 0, 25), n=8), lambda tt: 3.0 - 2.0 * tt, n=8))
    for side in ("ArmL", "ArmR"):
        a = P[side]
        sgn = -1 if side == "ArmL" else 1
        a.add_mesh(LEATHER, wrap([(10, sgn * 6, -56), (12, sgn * 6, -64)], 11.5, 2.5, band=1.0, n=6, rise=0.3))
        for k in range(4):
            a.add_mesh(BONE, claw((24, sgn * 6 + (k - 1.5) * 5, -76), (1, 0, -0.6), 3.0, 1.1, 0.4))
    for side in ("LegL", "LegR"):
        l = P[side]
        for k in range(4):
            l.add_mesh(BONE, lathe([(0, 1.6), (0.8, 1.7), (1.6, 0)], (20.5, (k - 1.5) * 4.6, -57.5), X, n=8))


def _rat(m, P):
    b, h, tl = P["Body"], P["Head"], P["Tail"]
    surf = b.sections[BODY]
    tufts(b, BODY, surf, grid_points((-34, 26), (-14, 14), 60, 12, 5, jitter=2, seed=1), (0, 0, -1), 4.5, 0.9, bend=(-0.8, 0, 0), seed=1)
    for s in (1, -1):
        for k in range(3):
            h.add_mesh(DARK, sweep([(31, s * 3.5, -2 + k), (36, s * (10 + k * 2), -3 + k * 2.5), (40, s * (16 + k * 3), -5 + k * 3.5)], 0.12, n=3))
        h.add_mesh(BONE, sweep(bezier((31, s * 1.2, -6.5), (33, s * 1.2, -9), (31.5, s * 1.2, -11), n=5), (0.9, 0.6), n=5))
    for i in range(1, 7):
        f = lambda j: np.array((-9 * j, 4 * math.sin(j * 0.9), -2 * j + 0.36 * j * j))
        a0, a1 = f(i - 1), f(i)
        tl.add_mesh(ACCENT, ring_torus(tuple((a0 + a1) / 2), tuple(a1 - a0), 3 - i * 0.35 + 0.05, 0.18, n=10, m=3))
    for leg in ("Leg0", "Leg1", "Leg2", "Leg3"):
        l = P[leg]
        for k in range(4):
            l.add_mesh(BONE, claw((7, (k - 1.5) * 1.4, -27.5), (1, (k - 1.5) * 0.25, -0.2), 2.4, 0.45, 0.5))


def _bat(m, P):
    b = P["Body"]
    surf = b.sections[BODY]
    tufts(b, BODY, surf, grid_points((-10, 14), (-10, 10), 60, 7, 5, jitter=1.5, seed=2), (0, 0, -1), 3.2, 0.7, bend=(-0.6, 0, -0.4), seed=2)
    tufts(b, BODY, surf, grid_points((20, 20), (-8, 8), 0, 1, 1), (-1, 0, 0), 3.0, 0.7, seed=3)
    for s in (1, -1):
        for k in range(3):
            b.add_mesh(BONE, claw((-3, s * 5 + (k - 1) * 0.8, -24), (0.6, (k - 1) * 0.3, -1), 2.6, 0.45, 0.6))
    for side in ("WingL", "WingR"):
        w = P[side]
        _clear(w)
        fine_wing(w, -1 if side == "WingL" else 1, 48, 34, ACCENT, BODY)


def _imp(m, P):
    h, tl = P["Head"], P["Tail"]
    for s in (1, -1):
        h.add_mesh(ACCENT, sweep(bezier((0, s * 5, 10), (-3, s * 9, 16), (-8, s * 11, 19), (-12, s * 9, 16), n=10), lambda t: 2.0 * (1 - t) + 0.1, n=8))
    for k, y in enumerate((-2.5, 2.5)):
        h.add_mesh(BONE, tooth((10.2, y, 0.6), -2.0, (0.3, 0), 0.5, k, n=5))
    for side in ("ArmL", "ArmR"):
        a = P[side]
        for k in (-1, 0, 1):
            a.add_mesh(BONE, claw((2.6, k * 1.4, -21), (0.6, k * 0.3, -1), 3.6, 0.55, 0.3))
    for side in ("WingL", "WingR"):
        w = P[side]
        _clear(w)
        fine_wing(w, -1 if side == "WingL" else 1, 34, 24, ACCENT, BODY, 6)
    # A spade-tipped tail.
    end = (-30, 0, -5 * math.sin(5 * 0.7) - 7.5)
    tl.add_mesh(ACCENT, slab([(0, 0), (-4, 3.4), (-9, 0), (-4, -3.4)], 0.6, origin=end, u_axis=X, v_axis=Y, step=0.6, edge_slope=0.6, blunt=0.15))


def _spider(m, P):
    b = P["Body"]
    surf = b.sections[BODY]
    tufts(b, BODY, surf, grid_points((-56, 26), (-26, 26), 60, 12, 8, jitter=2.5, seed=4), (0, 0, -1), 4.0, 0.6, bend=(-0.5, 0, 0), seed=4)
    for s in (1, -1):
        b.add_mesh(DARK, sweep(bezier((31, s * 4, -2), (36, s * 4.5, -8), (33, s * 2.5, -16), n=8), lambda t: 2.6 * (1 - t) + 0.15, n=7))
    for k in range(3):
        b.add_mesh(BODY, lathe([(0, 2.2), (2.5, 1.8), (4.5, 0)], (-60.5, (k - 1) * 3.0, 8), (-1, 0, -0.3), n=8))
    for i in range(8):
        l = P[f"Leg{i}"]
        tris = l.sections[BODY]
        V = np.array([v for t in tris for v in t])
        far = V[np.argmax(np.linalg.norm(V[:, :2], axis=1))]
        knee = V[np.argmax(V[:, 2])]
        for frac in (0.25, 0.5, 0.75):
            q = knee + (far - knee) * frac
            l.add_mesh(BODY, sweep([tuple(q + (0, 0, 2.0)), tuple(q + (0.6, 0, 4.4))], lambda t: 0.4 * (1 - t) + 0.05, n=3))
        l.add_mesh(BODY, ring_torus(tuple(knee + (far - knee) * 0.5), tuple(far - knee), 2.3, 0.45, n=10, m=4))


def _hound(m, P):
    b, h = P["Body"], P["Head"]
    surf = b.sections[BODY]
    tufts(b, BODY, surf, grid_points((4, 36), (-18, 18), 60, 6, 6, jitter=2, seed=5), (0, 0, -1), 6.0, 1.4, bend=(-0.7, 0, -0.2), seed=5)
    tufts(b, BODY, surf, grid_points((-40, 4), (-14, 14), 60, 8, 4, jitter=2, seed=6), (0, 0, -1), 4.0, 1.0, bend=(-0.8, 0, 0), seed=6)
    # Spiked collar.
    b.add_mesh(TRIM, sweep([(22 + 4 * math.sin(a), 21 * math.cos(a), 6 + 22 * math.sin(a) * 0.9) for a in np.linspace(0, 2 * math.pi, 37)], (0.8, 2.0), n=4, section=SQUARE, cap_ends=False))
    for a in np.linspace(0.3, 2 * math.pi - 0.3, 10):
        c = np.array((22 + 4 * math.sin(a), 21 * math.cos(a), 6 + 22 * math.sin(a) * 0.9))
        d = np.array((0, math.cos(a), math.sin(a) * 0.9)); d /= np.linalg.norm(d)
        b.add_mesh(METAL, lathe([(0, 1.0), (3.0, 0)], tuple(c + d * 0.8), tuple(d), n=4))
    for k, x in enumerate(np.linspace(14, 26, 5)):
        for s in (1, -1):
            h.add_mesh(BONE, tooth((x, s * 3.2, -3.4), -1.4 - (k == 4) * 1.2, (0.2, 0), 0.5, k, n=4))
            h.add_mesh(BONE, tooth((x, s * 3.0, -6.4), 1.0, (0.2, 0), 0.4, k + 9, n=4))
    for leg in ("Leg0", "Leg1", "Leg2", "Leg3"):
        l = P[leg]
        for k in range(4):
            l.add_mesh(BONE, claw((7.5, (k - 1.5) * 1.6, -40), (1, (k - 1.5) * 0.2, -0.3), 2.6, 0.55, 0.5))


def _serpent(m, P):
    b, h, tl = P["Body"], P["Head"], P["Tail"]
    pts = [(26, 0, 12), (14, 0, 10), (-6, 14, 9), (-26, 6, 8), (-40, -12, 7)]
    for a, c in zip(pts[:-1], pts[1:]):
        for k in range(6):
            f = (k + 0.5) / 6
            q = np.add(a, np.multiply(np.subtract(c, a), f))
            d = np.subtract(c, a)
            b.add_mesh(ACCENT, ring_torus((q[0], q[1], q[2] - 8), tuple(d), 6.2, 0.6, n=12, m=4))
            b.add_mesh(BODY, transform(_rock((0, 0, 0), (2.2, 2.2, 1.0), seed=k, points=16, cuts=2, subdiv=1, bumps=0.0), t=(q[0], q[1], q[2] + 12.6)))
    for k in range(5):
        th = -1.2 + k * 0.6
        h.add_mesh(ACCENT, sweep([(2, 15 * math.sin(th) * 0.95, 50 + 14 * math.cos(th) * 0.8), (6.5, 20 * math.sin(th), 50 + 17 * math.cos(th))], 0.45, n=4))
    for s in (1, -1):
        h.add_mesh(BONE, sweep(bezier((31, s * 3, 59), (32.5, s * 3, 56), (31, s * 3, 52.5), n=6), lambda t: 1.1 * (1 - t) + 0.08, n=6))
    h.sections[FLESH] = []
    h.add_mesh(FLESH, sweep(bezier((33, 0, 60.5), (39, 0, 61.5), (43, 0, 60), n=6), (0.9, 0.35), n=6, up=Z))
    for s in (1, -1):
        h.add_mesh(FLESH, sweep(bezier((43, 0, 60), (45, s * 1.0, 60.5), (47, s * 2.2, 61), n=4), lambda t: (0.6 - 0.45 * t, 0.3 - 0.2 * t), n=6, up=Z))


def _moth(m, P):
    b = P["Body"]
    surf = b.sections[BODY]
    tufts(b, BODY, surf, grid_points((-6, 18), (-10, 10), 60, 6, 5, jitter=1.5, seed=7), (0, 0, -1), 3.4, 0.8, bend=(-0.3, 0, 0), seed=7)
    b.sections[ACCENT] = []
    for s in (1, -1):
        stalk = bezier((20, s * 3, 11), (26, s * 8, 22), (32, s * 12, 28), n=10)
        b.add_mesh(ACCENT, sweep(stalk, lambda t: 0.7 - 0.4 * t, n=5))
        for j, q in enumerate(stalk[2:-1]):
            for side2 in (1, -1):
                b.add_mesh(ACCENT, sweep([q, (q[0] - 1.0, q[1] + side2 * s * 2.6 * (1 - j / 9), q[2] + 1.2)], 0.18, n=3))
    for side in ("WingL", "WingR"):
        w = P[side]
        s = -1 if side == "WingL" else 1
        wt = w.sections[BODY]
        for k in range(5):
            th = -0.9 + k * 0.45
            path = [(80 * 0 + 2 + r * math.sin(th) * 0.6, s * r * math.cos(th) * 1.0, 10) for r in np.linspace(3, 52, 9)]
            vein = [q for q in drape(path, wt, (0, 0, -1), 0.15)]
            vein = [q for q, hit in zip(vein, raycast(wt, path, (0, 0, -1))[2]) if hit]
            if len(vein) > 2:
                w.add_mesh(ACCENT, sweep(vein, 0.3, n=4))


def _slagback(m, P):
    for leg in ("Leg0", "Leg1", "Leg2", "Leg3"):
        l = P[leg]
        tris = l.sections.get(BODY, [])
        if not tris:
            continue
        V = np.array([v for t in tris for v in t])
        foot = V[np.argmin(V[:, 2])]
        for k in range(3):
            l.add_mesh(BONE, claw((foot[0] + 4, foot[1] + (k - 1) * 2.4, foot[2] + 2), (1, (k - 1) * 0.3, -0.4), 4.0, 0.9, 0.5))


def _rime_lurker(m, P):
    b = P["Body"]
    surf = b.sections.get(BODY, [])
    if surf:
        tufts(b, BODY, surf, grid_points((-30, 30), (-14, 14), 90, 10, 5, jitter=2, seed=8), (0, 0, -1), 4.5, 1.0, bend=(-0.6, 0, 0), seed=8)


def _gloam(m, P):
    b = P["Body"]
    surf = b.sections[BODY]
    tufts(b, DARK, surf, grid_points((-34, 26), (-12, 12), 60, 12, 4, jitter=2, seed=9), (0, 0, -1), 7.0, 1.2, bend=(-0.9, 0, -0.1), seed=9)
    tufts(b, DARK, surf, grid_points((-34, 26), (-14, 14), -60, 8, 3, jitter=2, seed=10), (0, 0, 1), 6.0, 1.0, bend=(-0.6, 0, -0.6), seed=10)


def _stonewatch(m, P):
    b = P["Body"]
    # Carved feather rows on the wings and a crisper, chiselled crease for the whole stone body.
    for slot, p in P.items():
        if BODY in p.sections:
            p.crease[BODY] = 40
    for s in (1, -1):
        for k in range(5):
            f = k / 5
            a = np.array((-16, s * 24, 54)) + (np.array((-24, s * 52, 96)) - np.array((-16, s * 24, 54))) * (0.2 + 0.7 * f)
            b.add_mesh(TRIM, sweep([tuple(a), tuple(a + (-6, s * 3, -18 - 6 * f))], lambda t: 1.4 * (1 - t) + 0.2, n=5))


def _vein_leech(m, P):
    b = P["Body"]
    rng = np.random.default_rng(11)
    surf = b.sections[BODY]
    pts = [(rng.uniform(-36, 30), rng.uniform(-14, 14), 80) for _ in range(30)]
    Pp, Nn, Hh = raycast(surf, pts, (0, 0, -1))
    for q, nrm, hit in zip(Pp, Nn, Hh):
        if hit:
            b.add_mesh(BODY, transform(_rock((0, 0, 0), (1.4, 1.4, 1.0), seed=int(abs(q[0]) * 3) % 50, points=16, cuts=0, subdiv=1, bumps=0.0), t=tuple(q)))
    for i in range(10):
        a = 2 * math.pi * (i + 0.5) / 10
        c = (37.8, 5.2 * math.cos(a), 13 + 5.2 * math.sin(a))
        b.add_mesh(BONE, sweep(bezier(c, (36.5, 3.8 * math.cos(a), 13 + 3.8 * math.sin(a)), (35.4, 2.4 * math.cos(a), 13 + 2.4 * math.sin(a)), n=4), lambda t: 0.7 * (1 - t) + 0.05, n=5))


def _slime(m, P):
    b = P["Body"]
    # A drowned helmet crowning the mound and a rusted sword hilt jutting from its side.
    b.add_mesh(TRIM, transform(lathe([(0, 9.5), (2.5, 9.3), (6, 8.0), (9, 5.4), (11, 2.2), (11.5, 0)], (0, 0, 0), Z, n=20, cap_ends=False), rot=(14, 22, -10), t=(-6, 8, 52)))
    b.add_mesh(TRIM, ring_torus((-6, 8, 52.5), (0.24, -0.2, 0.95), 9.6, 0.7, n=20, m=5))
    d = np.array((0.55, -0.55, 0.63)); d /= np.linalg.norm(d)
    side = np.cross(d, Z); side /= np.linalg.norm(side)
    root = np.array((16, -16, 22))
    b.add_mesh(TRIM, slab([(0, -2.2), (36, -2.2), (36, 2.2), (0, 2.2)], 0.45, origin=tuple(root), u_axis=tuple(d), v_axis=tuple(side), step=1.0, edge_slope=0.3))
    g = root + d * 36
    b.add_mesh(TRIM, sweep([tuple(g - side * 7), tuple(g + side * 7)], (1.0, 1.4), n=6))
    b.add_mesh(GRIP, sweep([tuple(g), tuple(g + d * 10)], 1.1, n=8))
    b.add_mesh(TRIM, lathe([(-1.6, 0), (-1.2, 1.6), (0, 2.0), (1.2, 1.6), (1.6, 0)], tuple(g + d * 11.5), tuple(d), n=10))


ENRICH = {"Zombie": _zombie, "Skeleton": _skeleton, "Goblin": _goblin, "Knight": _knight, "Ogre": _ogre, "OgreTwinHead": _ogre,
          "Rat": _rat, "Bat": _bat, "Imp": _imp, "Spider": _spider, "Hound": _hound, "Serpent": _serpent, "Moth": _moth,
          "Slagback": _slagback, "RimeLurker": _rime_lurker, "GloamStalker": _gloam, "Stonewatch": _stonewatch,
          "VeinLeech": _vein_leech, "Slime": _slime}
