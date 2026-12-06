"""
Finer shapes for Delve models (the second-generation kit).

meshkit.py builds everything from convex hulls, which keeps faces outward but can only make convex
blocks. The shapes here are open-ended triangle meshes instead, so they can be curved, hollow,
concave and finely tessellated:

    slab()   a flat outline (any concave shape) inflated into a solid whose thickness follows a
             function of the point - blades with real bevels and fullers, axe bits, shield boards,
             armour plates, leaves, wings.
    lathe()  a profile turned round an axis - pommels, sockets, bottles, coins, rivet heads.
    sweep()  a section carried along a curve - grips, horns, tails, hafts, straps, chain links.
    rock()   a subdivided, noise-displaced, chisel-cut lump - stone, bone knobs, boulders.

Every function returns a list of outward-wound triangles in model space, ready for
Piece.add_mesh(role, tris). Units are centimetres; X forward, Y right, Z up (as meshkit).
"""
import math
import numpy as np
from scipy.spatial import Delaunay


# ---- Small vector helpers -------------------------------------------------------------------------
def _v(p):
    return np.asarray(p, float)


def _unit(v):
    v = _v(v)
    n = np.linalg.norm(v)
    return v / n if n > 1e-12 else v


def _frame(d):
    """Two unit vectors perpendicular to d (and to each other)."""
    d = _unit(d)
    helper = np.array([0, 0, 1.0]) if abs(d[2]) < 0.9 else np.array([1.0, 0, 0])
    u = _unit(np.cross(d, helper))
    return u, np.cross(d, u)


def _quad(a, b, c, d):
    """Two triangles for the quad a-b-c-d (counter-clockwise seen from outside)."""
    return [(a, b, c), (a, c, d)]


def _tup(p):
    return tuple(float(c) for c in p)


def signed_volume(tris):
    T = np.asarray(tris, float)
    return float(np.einsum("ij,ij->i", T[:, 0], np.cross(T[:, 1], T[:, 2])).sum() / 6.0)


def orient_outward(tris):
    """Flips a closed mesh whose winding came out inside-out."""
    if tris and signed_volume(tris) < 0:
        return [(a, c, b) for a, b, c in tris]
    return tris


def transform(tris, rot=(0, 0, 0), t=(0, 0, 0), s=(1, 1, 1)):
    """Same convention as meshkit.xform: scale, then pitch/yaw/roll in degrees, then translate.
    A mirroring scale (odd number of negative axes) flips the winding back to outward."""
    P = np.asarray(tris, float).reshape(-1, 3) * _v(s)
    pitch, yaw, roll = [math.radians(a) for a in rot]
    Rx = np.array([[1, 0, 0], [0, math.cos(roll), -math.sin(roll)], [0, math.sin(roll), math.cos(roll)]])
    Ry = np.array([[math.cos(pitch), 0, -math.sin(pitch)], [0, 1, 0], [math.sin(pitch), 0, math.cos(pitch)]])
    Rz = np.array([[math.cos(yaw), -math.sin(yaw), 0], [math.sin(yaw), math.cos(yaw), 0], [0, 0, 1]])
    P = P @ Rx.T @ Ry.T @ Rz.T + _v(t)
    P = P.reshape(-1, 3, 3)
    out = [tuple(_tup(c) for c in tri) for tri in P]
    if np.prod(np.sign(s)) < 0:
        out = [(a, c, b) for a, b, c in out]
    return out


def mirror(tris, axis=1):
    s = [1, 1, 1]
    s[axis] = -1
    return transform(tris, s=s)


# ---- Slab: a flat outline inflated into a solid ---------------------------------------------------
def _resample(poly, step):
    """Closed polygon resampled so no edge is longer than step."""
    out = []
    n = len(poly)
    for i in range(n):
        a, b = _v(poly[i]), _v(poly[(i + 1) % n])
        k = max(1, int(math.ceil(np.linalg.norm(b - a) / step)))
        for j in range(k):
            out.append(a + (b - a) * j / k)
    return np.array(out)


def _inside(P, poly):
    """Even-odd point-in-polygon for an array of 2D points."""
    x, y = P[:, 0], P[:, 1]
    inside = np.zeros(len(P), bool)
    n = len(poly)
    for i in range(n):
        x0, y0 = poly[i]
        x1, y1 = poly[(i + 1) % n]
        cross = ((y0 > y) != (y1 > y)) & (x < (x1 - x0) * (y - y0) / ((y1 - y0) + 1e-12) + x0)
        inside ^= cross
    return inside


def _edge_dist(P, poly):
    """Distance from each 2D point to the polygon's outline."""
    A = np.asarray(poly, float)
    B = np.roll(A, -1, axis=0)
    D = B - A
    L2 = np.maximum((D ** 2).sum(1), 1e-12)
    t = np.clip(((P[:, None, :] - A[None]) * D[None]).sum(2) / L2[None], 0, 1)
    proj = A[None] + t[..., None] * D[None]
    return np.sqrt(((P[:, None, :] - proj) ** 2).sum(2)).min(1)


def slab(outline, half_thick, origin=(0, 0, 0), u_axis=(1, 0, 0), v_axis=(0, 0, 1), step=1.5,
         edge_slope=0.35, blunt=0.0, centre=None, groove=None, split_h=None):
    """A solid from a 2D outline [(u, v), ...] (concave allowed, anticlockwise or clockwise).

    half_thick  number or f(u, v) -> half thickness well inside the outline.
    edge_slope  how fast the faces rise from the outline (thickness per cm), which makes the bevel:
                small = long sharp bevel (blades), large = blunt slab (boards).
    blunt       number or f(u, v) -> half thickness that stays at the outline (0 = knife edge).
                Where it's above 0, side walls close the slab.
    centre      optional f(u, v) -> offset along the slab's normal (dishing, curving, twisting).
    groove      optional f(u, v) -> depth subtracted from both faces (fullers, engraved lines).
    split_h     if given, returns (edge_tris, body_tris): the bevel band thinner than split_h, and
                the rest, so a honed edge can take a different role from the blackened body.
    The slab's normal is u_axis x v_axis."""
    o, U, V = _v(origin), _unit(u_axis), _unit(v_axis)
    N = _unit(np.cross(U, V))
    poly = [tuple(p) for p in outline]
    # Wind the outline anticlockwise in (u, v).
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
    if area < 0:
        poly = poly[::-1]
    border = _resample(poly, step)
    lo, hi = border.min(0), border.max(0)
    gx, gy = np.meshgrid(np.arange(lo[0] + step / 2, hi[0], step * 0.92), np.arange(lo[1] + step / 2, hi[1], step))
    grid = np.stack([gx.ravel(), gy.ravel()], 1)
    grid[:, 0] += (np.round(grid[:, 1] / step) % 2) * step * 0.46      # staggered rows: better triangles
    keep = _inside(grid, poly)
    grid = grid[keep]
    if len(grid):
        grid = grid[_edge_dist(grid, poly) > step * 0.45]
    P = np.vstack([border, grid]) if len(grid) else border
    nb = len(border)
    tri = Delaunay(P).simplices
    cen = P[tri].mean(1)
    tri = tri[_inside(cen, poly)]
    # Drop slivers that bridge across a concave notch (all three corners on the border, centre outside a margin).
    f = (lambda g: (lambda u, v: g))
    ht = half_thick if callable(half_thick) else f(half_thick)
    bl = blunt if callable(blunt) else f(blunt)
    H = np.array([ht(u, v) for u, v in P])
    Bl = np.array([bl(u, v) for u, v in P])
    # The bevel rises from the sharp part of the outline only; blunt stretches (a blade's root, a
    # socket side) keep their full thickness right up to the wall.
    pb = np.array([bl(u, v) for u, v in poly])
    sharp = [(poly[i], poly[(i + 1) % len(poly)]) for i in range(len(poly)) if pb[i] <= 1e-6 and pb[(i + 1) % len(poly)] <= 1e-6]
    if sharp and len(sharp) < len(poly):
        A = np.array([s[0] for s in sharp]); Bp = np.array([s[1] for s in sharp])
        Dd = Bp - A
        L2 = np.maximum((Dd ** 2).sum(1), 1e-12)
        tt = np.clip(((P[:, None, :] - A[None]) * Dd[None]).sum(2) / L2[None], 0, 1)
        d = np.sqrt(((P[:, None, :] - (A[None] + tt[..., None] * Dd[None])) ** 2).sum(2)).min(1)
    else:
        d = _edge_dist(P, poly)
    h = np.minimum(H, Bl + d * edge_slope)
    if groove is not None:
        h = np.maximum(h - np.array([groove(u, v) for u, v in P]), np.minimum(h, 0.15))
    h = np.maximum(h, 0.0)
    h[:nb] = Bl[:nb]
    c = np.array([centre(u, v) for u, v in P]) if centre is not None else np.zeros(len(P))
    base = o + P[:, :1] * U + P[:, 1:2] * V + c[:, None] * N
    top = base + h[:, None] * N
    bot = base - h[:, None] * N
    out, thin = [], []
    for a, b, cc in tri:
        # Delaunay gives anticlockwise triangles in (u, v) only sometimes; fix per triangle.
        pa, pb, pc = P[a], P[b], P[cc]
        if (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0]) < 0:
            b, cc = cc, b
        dst = thin if (split_h is not None and (h[a] + h[b] + h[cc]) / 3 < split_h) else out
        dst.append((_tup(top[a]), _tup(top[b]), _tup(top[cc])))
        dst.append((_tup(bot[a]), _tup(bot[cc]), _tup(bot[b])))
    if Bl[:nb].max() > 1e-6:
        for i in range(nb):
            j = (i + 1) % nb
            if Bl[i] <= 1e-6 and Bl[j] <= 1e-6:
                continue
            out += _quad(_tup(bot[i]), _tup(bot[j]), _tup(top[j]), _tup(top[i]))
    return (thin, out) if split_h is not None else out


# ---- Lathe: a profile turned round an axis --------------------------------------------------------
def inset(outline, dist):
    """The outline moved inward by dist (mitred corners; fine for smooth outlines)."""
    poly = [np.asarray(p, float) for p in outline]
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
    sgn = 1.0 if area > 0 else -1.0
    out = []
    n = len(poly)
    for i in range(n):
        a, b, c = poly[i - 1], poly[i], poly[(i + 1) % n]
        n1 = _unit(np.array([-(b - a)[1], (b - a)[0]])) * sgn
        n2 = _unit(np.array([-(c - b)[1], (c - b)[0]])) * sgn
        m = _unit(n1 + n2)
        k = dist / max(0.35, float(np.dot(m, n1)))
        out.append(tuple(b + m * k))
    return out


def lathe(profile, base=(0, 0, 0), axis=(0, 0, 1), n=16, phase=0.0, radius_fn=None, cap_ends=True):
    """profile = [(along, radius), ...] from one end to the other. radius_fn(theta, along, r) can
    reshape the ring (flanges, facets, scallops). Radius 0 at an end closes it to a point."""
    b, d = _v(base), _unit(axis)
    u, v = _frame(d)
    rings = []
    for along, r in profile:
        ring = []
        for i in range(n):
            th = phase + 2 * math.pi * i / n
            rr = radius_fn(th, along, r) if radius_fn else r
            ring.append(b + d * along + (u * math.cos(th) + v * math.sin(th)) * rr)
        rings.append(ring)
    out = []
    for k in range(len(rings) - 1):
        r0, r1 = rings[k], rings[k + 1]
        for i in range(n):
            j = (i + 1) % n
            out += _quad(_tup(r0[i]), _tup(r0[j]), _tup(r1[j]), _tup(r1[i]))
    if cap_ends:
        for ring, along, sign in ((rings[0], profile[0][0], -1), (rings[-1], profile[-1][0], 1)):
            c = _tup(b + d * along)
            for i in range(n):
                j = (i + 1) % n
                out.append((c, _tup(ring[j]), _tup(ring[i])) if sign < 0 else (c, _tup(ring[i]), _tup(ring[j])))
    # Drop degenerate triangles (rings that closed to a point).
    out = [t for t in out if np.linalg.norm(np.cross(_v(t[1]) - _v(t[0]), _v(t[2]) - _v(t[0]))) > 1e-6]
    return orient_outward(out)


# ---- Sweep: a section carried along a curve -------------------------------------------------------
def bezier(p0, p1, p2, p3=None, n=12):
    """Points along a quadratic (3 points) or cubic (4 points) Bezier."""
    P = [_v(p) for p in ((p0, p1, p2) if p3 is None else (p0, p1, p2, p3))]
    pts = []
    for i in range(n + 1):
        t = i / n
        if p3 is None:
            q = (1 - t) ** 2 * P[0] + 2 * (1 - t) * t * P[1] + t * t * P[2]
        else:
            q = (1 - t) ** 3 * P[0] + 3 * (1 - t) ** 2 * t * P[1] + 3 * (1 - t) * t * t * P[2] + t ** 3 * P[3]
        pts.append(tuple(q))
    return pts


def sweep(path, radius, n=10, section=None, up=None, twist=0.0, cap_ends=True, roundness=None):
    """A tube along path [(x, y, z), ...].

    radius   number, or f(t) -> radius (t from 0 to 1 along the path), or f(t) -> (ry, rz) for an oval.
    section  optional [(a, b), ...] unit section outline (anticlockwise) used instead of a circle;
             it is scaled by the radius.
    up       optional vector that fixes the section's second axis (flat straps, blades of horn).
    twist    turns the section along the path (degrees from start to end).
    Ends close with a flat cap; a radius of 0 at an end makes a point instead."""
    P = [_v(p) for p in path]
    m = len(P)
    T = []
    for i in range(m):
        a, b = P[max(i - 1, 0)], P[min(i + 1, m - 1)]
        T.append(_unit(b - a))
    # Parallel-transported frames (no sudden flips along gentle curves).
    if up is not None:
        frames = []
        for t in T:
            vv = _unit(_v(up) - t * np.dot(_v(up), t))
            frames.append((np.cross(vv, t), vv))
    else:
        u0, _ = _frame(T[0])
        frames = [(u0, np.cross(T[0], u0))]
        for i in range(1, m):
            uprev = frames[-1][0]
            uu = _unit(uprev - T[i] * np.dot(uprev, T[i]))
            frames.append((uu, np.cross(T[i], uu)))
    sec = section or [(math.cos(2 * math.pi * k / n), math.sin(2 * math.pi * k / n)) for k in range(n)]
    ns = len(sec)
    rings = []
    for i in range(m):
        t = i / (m - 1)
        r = radius(t) if callable(radius) else radius
        ry, rz = (r, r) if not isinstance(r, (tuple, list)) else r
        ang = math.radians(twist) * t
        ca, sa = math.cos(ang), math.sin(ang)
        uu, vv = frames[i]
        ring = []
        for a, bb in sec:
            a2, b2 = a * ca - bb * sa, a * sa + bb * ca
            ring.append(P[i] + uu * a2 * ry + vv * b2 * rz)
        rings.append(ring)
    out = []
    for k in range(m - 1):
        r0, r1 = rings[k], rings[k + 1]
        for i in range(ns):
            j = (i + 1) % ns
            out += _quad(_tup(r0[i]), _tup(r1[i]), _tup(r1[j]), _tup(r0[j]))
    if cap_ends:
        for ring, c in ((rings[0], P[0]), (rings[-1], P[-1])):
            for i in range(ns):
                j = (i + 1) % ns
                out.append((_tup(c), _tup(ring[i]), _tup(ring[j])))
    out = [t for t in out if np.linalg.norm(np.cross(_v(t[1]) - _v(t[0]), _v(t[2]) - _v(t[0]))) > 1e-6]
    return _orient_tube(out, P)


def _orient_tube(tris, path):
    """Side faces of a tube should point away from the path; flip everything if most don't."""
    if not tris:
        return tris
    Pp = np.asarray(path, float)
    score = 0.0
    for a, b, c in tris[:: max(1, len(tris) // 200)]:
        A, B, C = _v(a), _v(b), _v(c)
        n = np.cross(B - A, C - A)
        m = (A + B + C) / 3
        near = Pp[np.argmin(((Pp - m) ** 2).sum(1))]
        score += np.dot(n, m - near)
    return tris if score >= 0 else [(a, c, b) for a, b, c in tris]


def wrap(path, radius, turns, band=0.5, n=6, rise=0.25):
    """A spiral leather or cord wrap round a straight path segment (start, end)."""
    a, b = _v(path[0]), _v(path[1])
    d = b - a
    L = np.linalg.norm(d)
    u, v = _frame(d)
    steps = max(8, int(turns * 14))
    pts = []
    for i in range(steps + 1):
        t = i / steps
        th = 2 * math.pi * turns * t
        pts.append(tuple(a + d * t + (u * math.cos(th) + v * math.sin(th)) * (radius + rise)))
    return sweep(pts, band, n=n, cap_ends=True)


def ring_torus(centre, axis, R, r, n=16, m=8):
    """A torus (rings, chain links, collars)."""
    c, d = _v(centre), _unit(axis)
    u, v = _frame(d)
    path = [tuple(c + (u * math.cos(2 * math.pi * i / n) + v * math.sin(2 * math.pi * i / n)) * R) for i in range(n + 1)]
    return sweep(path, r, n=m, cap_ends=False)


# ---- Rock: subdivided, displaced, chisel-cut lump ------------------------------------------------
def _icosphere(level):
    t = (1 + 5 ** 0.5) / 2
    V = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
         (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    V = [tuple(_unit(p)) for p in V]
    F = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
         (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(level):
        cache, nf = {}, []
        def mid(i, j):
            key = (min(i, j), max(i, j))
            if key not in cache:
                cache[key] = len(V)
                V.append(tuple(_unit((_v(V[i]) + _v(V[j])) / 2)))
            return cache[key]
        for a, b, c in F:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        F = nf
    return np.array(V), F


def _noise3(P, seed, freq):
    """Cheap smooth 3D noise: a sum of random plane waves (deterministic per seed)."""
    rng = np.random.default_rng(seed)
    out = np.zeros(len(P))
    amp, f = 1.0, freq
    for octave in range(4):
        for _ in range(6):
            d = _unit(rng.normal(size=3))
            out += amp * np.sin(P @ d * f + rng.uniform(0, 2 * math.pi)) / 6
        amp *= 0.5
        f *= 2.1
    return out


def _subdivide(tris, times):
    for _ in range(times):
        out = []
        for a, b, c in tris:
            A, B, C = _v(a), _v(b), _v(c)
            ab, bc, ca = (A + B) / 2, (B + C) / 2, (C + A) / 2
            out += [(A, ab, ca), (B, bc, ab), (C, ca, bc), (ab, bc, ca)]
        tris = out
    return tris


def rock(centre, radii, seed=0, points=70, cuts=8, cut_depth=0.3, bumps=0.025, freq=0.08, subdiv=2, crack=None):
    """A stone lump with flat split faces and crisp edges. radii = (rx, ry, rz).

    A noisy ellipsoid is sliced by a few random planes (split or chiselled faces) and wrapped in its
    hull, so the faces are truly flat and meet at clean edges; it is then subdivided and given a
    faint weathering ripple. crack = (direction, depth): a groove across the stone.
    Pair with crease=30-35 on add_mesh so the edges stay sharp in game."""
    from meshkit import hull as _hull
    rng = np.random.default_rng(seed)
    R = _v(radii)
    D = rng.normal(size=(points, 3))
    D /= np.linalg.norm(D, axis=1, keepdims=True)
    P = D * R * rng.uniform(0.9, 1.0, size=(points, 1))
    for _ in range(cuts):
        n = _unit(rng.normal(size=3))
        lim = math.sqrt(((n * R) ** 2).sum()) * (1 - cut_depth * rng.uniform(0.45, 1.0))
        s = P @ n
        over = s > lim
        P[over] -= np.outer(s[over] - lim, n)
    tris = _subdivide([tuple(_v(v) for v in t) for t in _hull([tuple(p) for p in P])], subdiv)
    V = np.array([v for t in tris for v in t])
    keys, inv = np.unique(np.round(V, 4), axis=0, return_inverse=True)
    inv = inv.ravel()
    scale = float(R.mean())
    rad = keys / np.maximum(np.linalg.norm(keys / R, axis=1, keepdims=True), 1e-9)
    nrm = keys / np.maximum(np.linalg.norm(keys, axis=1, keepdims=True), 1e-9)
    disp = _noise3(keys, seed, freq * 40.0 / scale) * bumps * scale
    if crack is not None:
        cd, depth = _unit(crack[0]), crack[1]
        k = np.clip(1 - np.abs(keys @ cd) / (scale * 0.07), 0, 1) ** 2
        disp -= k * depth
    K = keys + nrm * disp[:, None] + _v(centre)
    V = K[inv].reshape(-1, 3, 3)
    return orient_outward([tuple(_tup(c) for c in t) for t in V])


def blob(points_radii, level=2, seed=0, bumps=0.05):
    """Several overlapping lumps welded into one skin-like hull? No - kept simple: returns the union
    of rock() lumps with gentle noise and no cuts (muscle, fat, fungus caps)."""
    out = []
    for i, (c, r) in enumerate(points_radii):
        rr = r if isinstance(r, (tuple, list)) else (r, r, r)
        out += rock(c, rr, seed=seed + i, subdiv=level, bumps=bumps, cuts=0)
    return out


# ---- Draping details onto a surface ---------------------------------------------------------------
def raycast(tris, origins, direction):
    """First hit of each ray (origin + t * direction) against tris; returns (points, normals, hit mask)."""
    T = np.asarray(tris, float)
    O = np.asarray(origins, float)
    D = _unit(direction)
    A, B, C = T[:, 0], T[:, 1], T[:, 2]
    E1, E2 = B - A, C - A
    Pv = np.cross(D, E2)
    det = (E1 * Pv).sum(1)
    ok = np.abs(det) > 1e-9
    inv = np.where(ok, 1.0 / np.where(ok, det, 1), 0)
    pts, nrm, hit = [], [], []
    for o in O:
        S = o - A
        u = (S * Pv).sum(1) * inv
        Q = np.cross(S, E1)
        v = (Q @ D) * inv
        t = (Q * E2).sum(1) * inv
        good = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0)
        if not good.any():
            pts.append(o); nrm.append(-D); hit.append(False)
            continue
        k = np.where(good)[0][np.argmin(t[good])]
        n = _unit(np.cross(E1[k], E2[k]))
        if np.dot(n, D) > 0:
            n = -n
        pts.append(o + D * t[k]); nrm.append(n); hit.append(True)
    return np.array(pts), np.array(nrm), np.array(hit)


def drape(path, tris, direction, lift=0.3):
    """Projects a path onto a surface along direction and lifts it off by lift (veins, runes, straps)."""
    P, N, H = raycast(tris, path, direction)
    return [tuple(p + n * lift) for p, n in zip(P, N)]
