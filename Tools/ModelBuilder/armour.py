"""Armour, jewellery and the backpack, built with shapes.py and fitted to the adventurer's frame.

Every model uses the body's slots and pivots (Torso, Head, ArmL/ArmR, LegL/LegR) so it rides the
same animation. METAL takes the item's tier colour; TRIM is blackened iron; GRIP is leather straps.
The adventurer himself will be replaced (MetaHuman/Fab), so these may need refitting then.
"""
import math
import numpy as np
from meshkit import *
from shapes import slab, lathe, sweep, wrap, bezier, ring_torus, inset, transform
from body import TORSO, HEAD, ARM_L, ARM_R, LEG_L, LEG_R, HAND, torso_rings
from items import stud, SQUARE

X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


def oval_ring(rx, ry, z, n=48, x0=0.0):
    return [(x0 + rx * math.cos(2 * math.pi * k / n), ry * math.sin(2 * math.pi * k / n), z) for k in range(n + 1)]


def torso_shell(rings, n=40, ridge=0.0):
    """A closed oval shell through [(rx, ry, z), ...] rings (bottom to top), optional medial ridge at +X."""
    out = []
    pts = []
    for rx, ry, z in rings:
        ring = []
        for k in range(n):
            a = 2 * math.pi * k / n
            r_x = rx * (1 + ridge * max(0.0, math.cos(a)) ** 12)
            ring.append((r_x * math.cos(a), ry * math.sin(a), z))
        pts.append(ring)
    for i in range(len(pts) - 1):
        r0, r1 = pts[i], pts[i + 1]
        for k in range(n):
            j = (k + 1) % n
            out += [(r0[k], r0[j], r1[j]), (r0[k], r1[j], r1[k])]
    from shapes import orient_outward
    # Open at both ends: orient by the outward radial direction instead of volume.
    fixed = []
    for a, b, c in out:
        A, B, C = map(np.array, (a, b, c))
        nrm = np.cross(B - A, C - A)
        mid = (A + B + C) / 3
        if np.dot(nrm, [mid[0], mid[1], 0]) < 0:
            fixed.append((a, c, b))
        else:
            fixed.append((a, b, c))
    return fixed


def interp_rings(rings, z_values, grow=0.0):
    zs = [r[2] for r in rings]
    out = []
    for z in z_values:
        rx = np.interp(z, zs, [r[0] for r in rings]) + grow
        ry = np.interp(z, zs, [r[1] for r in rings]) + grow
        out.append((rx, ry, z))
    return out


BODY_RINGS = [(14.2, 18.4, -24), (14.4, 18.4, -4)] + torso_rings()


# ---- Helmet ----------------------------------------------------------------------------------------
def helmet():
    """A riveted spangenhelm with a nasal, hinged cheek guards and a mail aventail."""
    m = Model("Helmet", display_scale=1.6)
    h = m.piece("Head", HEAD)
    c = (1, 0, 22)
    prof = [(0.0, 12.1), (3.0, 12.0), (6.0, 11.2), (9.0, 9.3), (11.5, 6.6), (13.2, 3.6), (14.4, 1.2), (14.9, 0.0)]
    h.add_mesh(METAL, transform(lathe(prof, (0, 0, 0), Z, n=40, cap_ends=False), s=(1.0, 0.9, 1.0), t=(c[0], c[1], 24.0)))
    for k in range(4):
        th = math.pi / 4 + k * math.pi / 2
        path = [(c[0] + (r + 0.35) * math.cos(th), (r + 0.35) * math.sin(th) * 0.9, 24 + a) for a, r in prof[:-1]]
        h.add_mesh(TRIM, sweep(path, (0.45, 1.5), n=6))
        for a, r in prof[1:6:2]:
            stud(h, (c[0] + (r + 0.9) * math.cos(th), (r + 0.9) * math.sin(th) * 0.9, 24 + a), (math.cos(th), math.sin(th) * 0.9, 0.25), 0.55)
    h.add_mesh(TRIM, lathe([(0, 2.0), (0.8, 2.2), (1.6, 1.4), (4.6, 0.0)], (c[0], 0, 37.8), Z, n=8))
    h.add_mesh(TRIM, sweep(oval_ring(12.45, 12.45 * 0.9, 24.6, 48, c[0]), (0.55, 1.7), n=6, cap_ends=False))
    for t in np.linspace(0, 2 * math.pi, 17)[:-1]:
        stud(h, (c[0] + 13.0 * math.cos(t), 13.0 * 0.9 * math.sin(t), 24.6), (math.cos(t), math.sin(t), 0), 0.5)
    h.add_mesh(TRIM, slab([(-1.1, 25.5), (1.1, 25.5), (0.8, 14.5), (1.5, 12.8), (-1.5, 12.8), (-0.8, 14.5)], 0.5,
                          origin=(13.2, 0, 0), u_axis=Y, v_axis=Z, step=0.6, edge_slope=0.6, blunt=0.3, centre=lambda u, v: -0.06 * (25 - v)))
    for s in (-1, 1):
        outl = [(-4.5, 24), (7.0, 24), (7.5, 18), (4.0, 10.5), (0.5, 9.0), (-3.5, 12.0)]
        h.add_mesh(METAL, slab(outl, 0.45, origin=(0, s * 10.9, 0), u_axis=X, v_axis=Z, step=0.8, edge_slope=0.8, blunt=0.3,
                               centre=lambda u, v, s=s: s * (-0.03 * (u - 1) ** 2)))
        for (u, v) in ((0, 21.5), (3.5, 15)):
            stud(h, (u, s * 11.5, v), (0, s, 0), 0.5)
        for u in (-2.5, 4.5):
            h.add_mesh(TRIM, sweep([(u - 1.2, s * 11.3, 24.0), (u + 1.2, s * 11.3, 24.0)], 0.6, n=8))
    for r in range(6):
        z = 23.6 - r * 1.75
        span = np.linspace(math.radians(70), math.radians(290), 34)
        for t in span:
            t2 = t + (0.5 * (span[1] - span[0]) if r % 2 else 0)
            rad = 12.6 + r * 0.55
            h.add_mesh(TRIM, ring_torus((c[0] + rad * math.cos(t2), rad * 0.9 * math.sin(t2), z), (math.cos(t2), math.sin(t2), 0.35), 0.85, 0.22, n=8, m=4))
    return m


# ---- Plate ---------------------------------------------------------------------------------------
def pauldron(a, side):
    """A domed shoulder cop over three overlapping lames, riveted, with a raised neck roll."""
    out = (0, side * 0.3, 0.95)
    a.add_mesh(METAL, lathe([(0, 11.2), (2.4, 10.9), (5.0, 9.6), (7.4, 7.2), (9.2, 4.0), (10.0, 0)], (0, side * 0.8, -1.6), out, n=32, cap_ends=False))
    for drop, r in ((-5.8, 10.0), (-9.6, 9.2), (-13.2, 8.3)):
        a.add_mesh(METAL, lathe([(drop - 3.4, r), (drop, r + 0.3), (drop + 0.4, r - 0.6)], (0, side * 0.6, 0), Z, n=28, cap_ends=False))
        for th in (-0.7, 0.0, 0.7):
            stud(a, (r * 1.03 * math.sin(th), side * (0.6 + r * 1.03 * math.cos(th)), drop - 1.6), (math.sin(th), side * math.cos(th), 0), 0.45)
    a.add_mesh(TRIM, sweep(bezier((-8.5, side * 3.0, 5.0), (0, side * 1.0, 7.4), (8.5, side * 3.0, 5.0), n=12), 0.85, n=8))


def plate_armour():
    m = Model("PlateArmour", display_scale=1.1)
    t = m.piece("Torso", TORSO)
    # Breastplate and backplate as one shell over the gambeson, with a medial ridge.
    zs = list(np.linspace(-3.5, 52, 24))
    t.add_mesh(METAL, torso_shell(interp_rings(BODY_RINGS, zs, grow=2.0), n=48, ridge=0.06))
    # Rolled edges at the neck and arm openings (neck roll + waist roll), riveted.
    t.add_mesh(TRIM, sweep(oval_ring(10.6, 15.0, 52.4, 48), 0.9, n=8, cap_ends=False))
    t.add_mesh(TRIM, sweep(oval_ring(16.2, 20.2, -3.6, 48), (0.7, 1.4), n=6, cap_ends=False))
    for k in range(10):
        a = 2 * math.pi * k / 10
        stud(t, (16.9 * math.cos(a), 20.9 * math.sin(a), -2.0), (math.cos(a), math.sin(a), 0), 0.55)
    # Fauld: three lames that flare over the hips, each overlapping the one below.
    for i in range(3):
        z0 = -4.5 - i * 5.2
        rings = [(17.0 + i * 0.85, 21.0 + i * 0.85, z0 - 5.8), (16.1 + i * 0.85, 20.1 + i * 0.85, z0)]
        t.add_mesh(METAL, torso_shell([(rx, ry, z) for rx, ry, z in rings], n=48))
        t.add_mesh(TRIM, sweep(oval_ring(rings[0][0] + 0.2, rings[0][1] + 0.2, rings[0][2] + 0.3, 48), 0.45, n=5, cap_ends=False))
        for k in (-2, -1, 1, 2):
            a = k * 0.45
            stud(t, ((rings[1][0] + 0.4) * math.cos(a), (rings[1][1] + 0.4) * math.sin(a), z0 - 1.2), (math.cos(a), math.sin(a), 0), 0.45)
    # Belt with a buckle.
    t.add_mesh(GRIP, sweep(oval_ring(16.9, 20.9, 4.2, 48), (0.6, 2.0), n=4, section=SQUARE, cap_ends=False))
    t.add_mesh(TRIM, slab([(-2.6, -2.2), (2.6, -2.2), (2.6, 2.2), (-2.6, 2.2)], 0.4, origin=(17.6, 0, 4.2), u_axis=Y, v_axis=Z, step=0.4, edge_slope=1, blunt=0.35))
    # Gorget lames round the neck.
    for i in range(2):
        t.add_mesh(METAL, torso_shell([(9.8 - i * 0.8, 13.6 - i * 1.2, 52.0 + i * 2.6), (9.0 - i * 0.8, 12.4 - i * 1.2, 55.2 + i * 2.6)], n=40))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        pauldron(a, side)
        # Rerebrace, couter with a fan, and vambrace.
        a.add_mesh(METAL, lathe([(-15, 5.6), (-15.5, 6.3), (-25, 6.0), (-25.5, 5.4)], (0, 0, 0), Z, n=24, cap_ends=False))
        a.add_mesh(METAL, lathe([(0, 0), (0.6, 4.2), (2.4, 5.6), (4.2, 5.4), (5.4, 3.2), (5.8, 0)], (-4.2, 0, -27.5), (-1, 0, 0), n=20))
        a.add_mesh(METAL, slab([(-3.6, -2.8), (0, -4.4), (3.6, -2.8), (2.4, 2.8), (-2.4, 2.8)], 0.35, origin=(-1.0, side * 5.0, -27.5),
                               u_axis=X, v_axis=Z, step=0.5, edge_slope=0.8, blunt=0.25, centre=lambda u, v, s=side: s * (0.06 * u * u)))
        a.add_mesh(METAL, lathe([(-29.5, 4.6), (-30, 5.4), (-46, 4.9), (-49, 5.6), (-50, 5.2)], (0.6, 0, 0), Z, n=24, cap_ends=False))
        for z in (-34, -44):
            a.add_mesh(GRIP, lathe([(z - 0.9, 5.45), (z - 0.6, 5.75), (z + 0.6, 5.75), (z + 0.9, 5.45)], (0.6, 0, 0), Z, n=24, cap_ends=False))
            a.add_mesh(TRIM, slab([(-0.9, -0.9), (0.9, -0.9), (0.9, 0.9), (-0.9, 0.9)], 0.3, origin=(0.6, side * 5.9, z), u_axis=X, v_axis=Z, step=0.4, edge_slope=1, blunt=0.25))
    return m


def chain_armour():
    """A mail hauberk (the rows read as rings) under a belted surcoat, with a dagged hem."""
    m = Model("ChainArmour", display_scale=1.1)
    t = m.piece("Torso", TORSO)
    zs = list(np.linspace(-22, 54, 30))
    rings = interp_rings(BODY_RINGS, zs, grow=1.2)
    t.add_mesh(METAL, torso_shell(rings, n=44))
    for i, (rx, ry, z) in enumerate(rings[1:-1]):
        t.add_mesh(METAL, sweep(oval_ring(rx + 0.15, ry + 0.15, z, 40), 0.32, n=3, cap_ends=False))
    # Dagged hem: a ring of pointed tabs.
    for k in range(28):
        a0, a1 = 2 * math.pi * k / 28, 2 * math.pi * (k + 1) / 28
        am = (a0 + a1) / 2
        rx, ry = rings[0][0] + 0.2, rings[0][1] + 0.2
        p0 = (rx * math.cos(a0), ry * math.sin(a0), -22.0)
        p1 = (rx * math.cos(a1), ry * math.sin(a1), -22.0)
        pm = ((rx + 0.6) * math.cos(am), (ry + 0.6) * math.sin(am), -25.2)
        tri = [p0, p1, pm]
        t.add_mesh(METAL, [tuple(tri), (tri[0], tri[2], tri[1])])
    # Surcoat panels front and back, with a stitched hem.
    for sx in (1, -1):
        def ctr(u, v, sx=sx):
            rx = np.interp(v, [r[2] for r in rings], [r[0] for r in rings]) + 1.0
            ry = np.interp(v, [r[2] for r in rings], [r[1] for r in rings]) + 1.0
            return sx * rx * math.sqrt(max(0.0, 1 - (u / (ry + 0.01)) ** 2))
        outline = [(-13.0, -21.0), (13.0, -21.0), (13.5, 30.0), (9.0, 46.0), (5.0, 49.0), (-5.0, 49.0), (-9.0, 46.0), (-13.5, 30.0)]
        panel = slab(outline, 0.3, origin=(0, 0, 0), u_axis=Y, v_axis=Z, step=1.6, edge_slope=1.0, blunt=0.25, centre=ctr)
        t.add_mesh(CLOTH, panel)
    t.add_mesh(GRIP, sweep(oval_ring(rings[8][0] + 1.6, rings[8][1] + 1.6, 4.5, 48), (0.5, 1.9), n=4, section=SQUARE, cap_ends=False))
    t.add_mesh(TRIM, ring_torus((rings[8][0] + 2.3, 0, 4.5), X, 1.9, 0.38, n=14, m=5))
    t.add_mesh(GRIP, sweep(bezier((rings[8][0] + 2.0, 0.8, 3.0), (rings[8][0] + 2.6, 2.0, -2.0), (rings[8][0] + 2.0, 2.6, -7.0), n=6), (0.25, 0.9), n=4, section=SQUARE, up=X))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add_mesh(METAL, lathe([(8.6, 0.0), (7.4, 5.6), (4.8, 8.7), (1.5, 9.5), (-2.5, 9.2), (-6, 7.6), (-30, 6.0), (-32, 6.4)], (0, 0, 0), Z, n=28, cap_ends=False))
        for z in np.linspace(-7, -29, 10):
            r = np.interp(z, [-30, -6], [6.1, 7.7])
            a.add_mesh(METAL, lathe([(z - 0.3, r), (z, r + 0.28), (z + 0.3, r)], (0, 0, 0), Z, n=28, cap_ends=False))
        for k in range(16):
            th0, th1 = 2 * math.pi * k / 16, 2 * math.pi * (k + 1) / 16
            thm = (th0 + th1) / 2
            p0 = (6.4 * math.cos(th0), 6.4 * math.sin(th0), -32.0)
            p1 = (6.4 * math.cos(th1), 6.4 * math.sin(th1), -32.0)
            pm = (6.8 * math.cos(thm), 6.8 * math.sin(thm), -34.4)
            a.add_mesh(METAL, [(p0, p1, pm), (p0, pm, p1)])
    return m


def plate_legs():
    m = Model("PlateLegs", display_scale=1.1)
    for side in (-1, 1):
        l = m.piece("LegL" if side < 0 else "LegR", LEG_L if side < 0 else LEG_R)
        # Cuisse (thigh), shaped to the leg, with a lame at the top.
        l.add_mesh(METAL, lathe([(-2, 8.6), (-3, 9.4), (-12, 9.0), (-24, 7.8), (-33.5, 6.9), (-34.5, 6.2)], (0.8, 0, 0), Z, n=28, cap_ends=False))
        l.add_mesh(METAL, lathe([(-0.5, 9.4), (-1.2, 10.0), (-4.5, 9.8), (-5.0, 9.3)], (0.6, 0, 0), Z, n=28, cap_ends=False))
        # Poleyn (knee): a dome with a side fan.
        l.add_mesh(METAL, transform(lathe([(0, 0), (0.6, 4.6), (1.8, 6.0), (3.0, 5.6), (3.9, 3.2), (4.2, 0)], (0, 0, 0), X, n=22), t=(4.4, 0, -38.0)))
        l.add_mesh(METAL, slab([(-4.2, -3.2), (0, -5.0), (4.2, -3.2), (3.0, 3.2), (-3.0, 3.2)], 0.35, origin=(2.4, side * 6.2, -38),
                               u_axis=X, v_axis=Z, step=0.5, edge_slope=0.8, blunt=0.25, centre=lambda u, v, s=side: s * (0.07 * u * u)))
        for z in (-34.6, -41.6):
            l.add_mesh(METAL, lathe([(z - 1.6, 7.0), (z, 7.5), (z + 0.3, 6.8)], (0.6, 0, 0), Z, n=24, cap_ends=False))
        # Greave (shin) with a front ridge, strapped.
        l.add_mesh(METAL, lathe([(-43, 6.6), (-44, 7.2), (-54, 7.0), (-66, 6.3), (-70.5, 6.6), (-71.5, 6.0)], (0.2, 0, 0), Z, n=28, cap_ends=False,
                                radius_fn=lambda th, al, rr: rr * (1 + 0.07 * max(0.0, math.cos(th)) ** 10)))
        for z in (-48, -62):
            l.add_mesh(GRIP, lathe([(z - 0.9, 7.15), (z - 0.6, 7.5), (z + 0.6, 7.5), (z + 0.9, 7.15)], (0.2, 0, 0), Z, n=24, cap_ends=False))
        for z in (-12, -24):
            l.add_mesh(GRIP, lathe([(z - 0.9, np.interp(z, [-24, -12], [7.9, 9.1])), (z, np.interp(z, [-24, -12], [8.3, 9.5])),
                                    (z + 0.9, np.interp(z, [-24, -12], [7.9, 9.1]))], (0.8, 0, 0), Z, n=24, cap_ends=False))
            stud(l, (0.8, side * np.interp(z, [-24, -12], [8.5, 9.7]), z), (0, side, 0), 0.6)
    return m


def boots():
    """Steel sabatons of overlapping lames over the foot, with a cuffed greave top."""
    m = Model("Boots", display_scale=1.4)
    for side in (-1, 1):
        l = m.piece("LegL" if side < 0 else "LegR", LEG_L if side < 0 else LEG_R)
        l.add_mesh(METAL, lathe([(-85, 6.6), (-80, 6.5), (-62, 6.3), (-52, 6.4), (-49.5, 7.2), (-48, 7.4), (-47.5, 6.8)], (0, 0, 0), Z, n=28, cap_ends=False))
        l.add_mesh(TRIM, lathe([(-51, 7.0), (-50.6, 7.6), (-48.4, 7.8), (-48, 7.2)], (0, 0, 0), Z, n=28, cap_ends=False))
        # Heel cup.
        l.add_mesh(METAL, lathe([(0, 0), (0.0, 6.4), (2.5, 6.6), (5.5, 6.2), (7.5, 0)], (-1, 0, -90.5), (0, 0, 1), n=24))
        # Lames down the foot, each a little arch overlapping the next.
        for k in range(7):
            x = 2.0 + k * 2.6
            w = 6.6 - k * 0.12
            hgt = 8.1 - k * 0.1
            arch = [(x, w * math.cos(t), -90.4 + hgt * math.sin(t)) for t in np.linspace(0.1, math.pi - 0.1, 13)]
            l.add_mesh(METAL, sweep(arch, (1.9, 0.38), n=4, section=SQUARE, up=(1, 0, 0.35)))
        l.add_mesh(METAL, transform(lathe([(0, 0), (0.6, 5.2), (2.4, 5.8), (4.4, 4.2), (5.8, 0)], (0, 0, 0), X, n=18), s=(1, 1.15, 1.0), t=(18.4, 0, -86.4)))     # toe cap
        l.add_mesh(TRIM, slab([(-7.5, -6.0), (21, -4.6), (24.5, 0), (21, 4.6), (-7.5, 6.0)], 0.9, origin=(0, 0, -91.4), u_axis=X, v_axis=Y,
                              step=1.2, edge_slope=1.2, blunt=0.7))                                                    # sole
        l.add_mesh(GRIP, lathe([(-77.5, 6.65), (-77.2, 7.0), (-75.8, 7.0), (-75.5, 6.65)], (0, 0, 0), Z, n=24, cap_ends=False))
        stud(l, (0, side * 7.1, -76.5), (0, side, 0), 0.6)
    return m


def gloves():
    """Gauntlets: a flared cuff, lames over the back of the hand, and jointed fingers."""
    m = Model("Gloves", display_scale=1.8)
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add_mesh(METAL, lathe([(-53.5, 4.0), (-52, 4.3), (-46, 5.4), (-43.6, 6.0), (-43, 5.6)], (1.0, 0, 0), Z, n=24, cap_ends=False))
        a.add_mesh(TRIM, lathe([(-44.4, 5.75), (-44.0, 6.3), (-43.0, 6.3), (-42.6, 5.8)], (1.0, 0, 0), Z, n=24, cap_ends=False))
        # Hand: leather palm, plate lames over the back (outer side), a knuckle bar.
        a.add_mesh(GRIP, transform(lathe([(0, 0), (0.3, 3.0), (2.5, 3.8), (6.0, 3.7), (8.5, 3.0), (9.2, 0)], (0, 0, 0), (0, 0, -1), n=16), s=(1.25, 0.85, 1.0), t=(1.6, 0, -53.0)))
        for k in range(4):
            z = -54.0 - k * 1.6
            a.add_mesh(METAL, sweep([(1.6 + 4.9 * math.sin(t), side * (0.6 + 2.7 * math.cos(t)), z) for t in np.linspace(-1.3, 1.3, 11)], (1.0, 0.3), n=4, section=SQUARE, up=(0, 0, 1)))
        a.add_mesh(TRIM, sweep([(1.6 + 5.0 * math.sin(t), side * (0.6 + 2.9 * math.cos(t)), -60.8) for t in np.linspace(-1.2, 1.2, 9)], 0.7, n=6))
        # Fingers: four, curling slightly forward, plated with a ridge at each joint.
        for k in range(4):
            x = -1.7 + k * 2.2
            ln = 7.2 - abs(k - 1.4) * 0.9
            f = bezier((x, side * 0.5, -61.0), (x + 0.2, side * 0.5, -61 - ln * 0.6), (x + 1.8, side * 0.5, -61 - ln), n=8)
            a.add_mesh(METAL, sweep(f, lambda t: 1.05 - 0.2 * t, n=8))
            for j in (0.33, 0.66):
                q = f[int(j * 8)]
                a.add_mesh(METAL, ring_torus(q, (0.15, 0, -1), 1.02, 0.28, n=10, m=4))
        # Thumb toward the front.
        a.add_mesh(METAL, sweep(bezier((5.2, side * 1.5, -55.0), (7.4, side * 1.0, -57.5), (7.0, side * 0.4, -61.5), n=8), lambda t: 1.15 - 0.25 * t, n=8))
    return m


# ---- Jewellery and the backpack ---------------------------------------------------------------------
def faceted_gem(c, axis, r, height, n=8):
    """A brilliant-cut stone: a crown and pavilion, pointing along axis."""
    return lathe([(-height * 0.55, 0), (0.0, r), (height * 0.18, r * 0.92), (height * 0.42, r * 0.55), (height * 0.45, 0)], c, axis, n=n)


def ring():
    m = Model("Ring", display_scale=1.0)
    r = m.piece("Main")
    # Band (round the X axis) with beaded edges, a crown-shaped bezel and four claws.
    band = [(-1.7, 6.0), (-1.75, 6.8), (-1.4, 7.6), (-0.6, 8.0), (0.6, 8.0), (1.4, 7.6), (1.75, 6.8), (1.7, 6.0), (0.0, 5.8)]
    tris = []
    n = 40
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        for i in range(len(band)):
            (x0, r0), (x1, r1) = band[i], band[(i + 1) % len(band)]
            p = lambda x, rr, a: (x, rr * math.cos(a), rr * math.sin(a))
            A, B, C, D = p(x0, r0, a0), p(x1, r1, a0), p(x1, r1, a1), p(x0, r0, a1)
            tris += [(A, B, C), (A, C, D)]
    from shapes import orient_outward
    r.add_mesh(METAL, orient_outward(tris))
    for s in (-1, 1):
        r.add_mesh(METAL, ring_torus((s * 1.75, 0, 0), X, 6.8, 0.3, n=40, m=5))
    r.add_mesh(METAL, lathe([(7.4, 1.8), (8.6, 2.6), (9.6, 3.1), (10.0, 2.9)], (0, 0, 0), Z, n=8, cap_ends=False))
    for k in range(4):
        th = math.pi / 4 + k * math.pi / 2
        r.add_mesh(METAL, sweep([(2.9 * math.cos(th), 2.9 * math.sin(th), 9.4), (3.1 * math.cos(th), 3.1 * math.sin(th), 10.8), (2.4 * math.cos(th), 2.4 * math.sin(th), 11.8)],
                                lambda t: 0.45 - 0.2 * t, n=6))
    r.add_mesh(GEM, faceted_gem((0, 0, 10.8), Z, 2.9, 3.8, n=8))
    return m


def necklace():
    m = Model("Necklace", display_scale=1.4)
    t = m.piece("Torso", TORSO)
    path = []
    for i in range(60):
        a = 2 * math.pi * i / 60
        front = max(0.0, math.cos(a))
        path.append(np.array((10.2 * math.cos(a), 12.2 * math.sin(a), 53 - 9 * front ** 2)))
    # Links: alternating flat and edge-on ovals along the cord.
    for i in range(60):
        p0, p1 = path[i], path[(i + 1) % 60]
        if np.linalg.norm(p0 - np.array((14.3, 0, 44))) < 2.5:
            continue
        d = (p1 - p0) / np.linalg.norm(p1 - p0)
        mid = (p0 + p1) / 2
        out_dir = np.array((mid[0], mid[1], 0)) / max(1e-6, np.linalg.norm((mid[0], mid[1])))
        nrm = out_dir if i % 2 == 0 else np.cross(d, out_dir)
        link = ring_torus((0, 0, 0), (0, 0, 1), 0.75, 0.2, n=10, m=4)
        # Stretch the link along d: build in a local frame.
        u = d; w = nrm / np.linalg.norm(nrm); v = np.cross(w, u)
        M = np.stack([u * 1.45, v, w], 1)
        t.add_mesh(METAL, [tuple(tuple(M @ np.array(c) + mid) for c in tri) for tri in link])
    # Pendant: a teardrop frame with a bail and a cabochon.
    drop = [(0, 3.6), (1.9, 2.6), (2.9, 0.4), (2.6, -2.4), (1.4, -4.6), (0, -6.0), (-1.4, -4.6), (-2.6, -2.4), (-2.9, 0.4), (-1.9, 2.6)]
    t.add_mesh(METAL, slab(drop, 0.55, origin=(14.0, 0, 42.6), u_axis=Y, v_axis=Z, step=0.45, edge_slope=0.8, blunt=0.4))
    t.add_mesh(METAL, ring_torus((14.2, 0, 47.2), Y, 1.0, 0.28, n=12, m=5))
    t.add_mesh(GEM, transform(lathe([(0, 2.1), (0.6, 2.0), (1.2, 1.4), (1.5, 0)], (0, 0, 0), X, n=12), s=(1, 1, 1.5), t=(14.4, 0, 41.8)))
    return m


def bracelet():
    m = Model("Bracelet", display_scale=2.2)
    a = m.piece("ArmL", ARM_L)
    c = (0.9, 0, -48)
    R = 4.75
    # Two twisted strands round the wrist, a bezel and a stone.
    for strand in range(2):
        pts = []
        for k in range(97):
            t = 2 * math.pi * k / 96
            tw = 9 * t + strand * math.pi
            rr = R + 0.42 * math.cos(tw)
            pts.append((c[0] + rr * math.cos(t), rr * math.sin(t), c[2] + 0.42 * math.sin(tw)))
        a.add_mesh(METAL, sweep(pts, 0.5, n=6, cap_ends=False))
    a.add_mesh(METAL, lathe([(-0.6, 1.9), (0.0, 2.2), (0.6, 2.2), (0.8, 1.6)], (c[0] + R + 0.4, 0, c[2]), X, n=12))
    a.add_mesh(GEM, faceted_gem((c[0] + R + 1.4, 0, c[2]), X, 1.7, 2.2, n=8))
    return m


def rounded_rect(w, h, r, n=4):
    """Unit-scale section for a rounded rectangle (half width w, half height h, corner radius r)."""
    pts = []
    for cx, cy, a0 in ((w - r, h - r, 0), (-w + r, h - r, 90), (-w + r, -h + r, 180), (w - r, -h + r, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def backpack():
    m = Model("Backpack", display_scale=1.3)
    t = m.piece("Torso", TORSO)
    # Soft pack body: a rounded box, slightly bulging, with a flap over the top.
    body = rounded_rect(15.0, 9.0, 4.0)
    t.add_mesh(METAL, sweep([(-23, 0, 13), (-23.6, 0, 30), (-23, 0, 46)], lambda tt: (1.0 + 0.05 * math.sin(math.pi * tt), 1.0 + 0.08 * math.sin(math.pi * tt)),
                            section=[(y, x) for y, x in body], up=(1, 0, 0)))
    flap = [(-15.5, 0.0), (15.5, 0.0), (15.5, 10.5), (11, 13.0), (-11, 13.0), (-15.5, 10.5)]
    t.add_mesh(TRIM, slab(flap, 0.55, origin=(-32.6, 0, 46.5), u_axis=Y, v_axis=(0.0, 0, -1), step=1.2, edge_slope=1, blunt=0.45,
                          centre=lambda u, v: -0.004 * u * u))
    t.add_mesh(TRIM, slab([(-15.6, -9.5), (15.6, -9.5), (15.6, 9.5), (-15.6, 9.5)], 0.55, origin=(-23, 0, 46.6), u_axis=Y, v_axis=(1, 0, 0), step=1.5, edge_slope=1, blunt=0.45,
                          centre=lambda u, v: 0.6 - 0.002 * u * u))
    # Two buckled straps holding the flap.
    for y in (-8, 8):
        t.add_mesh(GRIP, sweep([(-33.1, y, 46.0), (-33.6, y, 36.0), (-33.4, y, 26.0)], (0.9, 0.25), n=4, section=SQUARE, up=(1, 0, 0)))
        t.add_mesh(TRIM, ring_torus((-33.7, y, 35.0), (1, 0, 0), 1.1, 0.25, n=10, m=4))
    # Side pouch.
    t.add_mesh(METAL, sweep([(-23, 15.5, 18), (-23, 18.5, 18.5), (-23, 19.5, 26)], lambda tt: (4.5 - 0.6 * tt, 3.8), section=None, n=12))
    t.add_mesh(TRIM, slab([(-4.8, 0), (4.8, 0), (4.8, 4.5), (-4.8, 4.5)], 0.4, origin=(-23, 19.9, 22), u_axis=(1, 0, 0), v_axis=Z, step=1, edge_slope=1, blunt=0.3,
                          centre=lambda u, v: -0.01 * u * u))
    # Bedroll strapped on top, its end spiral showing.
    t.add_mesh(WOOD, sweep([(-22, -18, 52.5), (-22, 18, 52.5)], 6.0, n=20))
    for s in (-1, 1):
        spiral = [(-22 + (1.0 + 4.6 * k / 30) * math.cos(k * 0.62), s * 18.15, 52.5 + (1.0 + 4.6 * k / 30) * math.sin(k * 0.62)) for k in range(31)]
        t.add_mesh(CLOTH2, sweep(spiral, 0.32, n=4))
    for y in (-11, 11):
        t.add_mesh(GRIP, lathe([(y - 0.9, 6.15), (y - 0.6, 6.45), (y + 0.6, 6.45), (y + 0.9, 6.15)], (-22, 0, 52.5), Y, n=20, cap_ends=False))
    # A tin cup hanging from the side.
    t.add_mesh(TRIM, lathe([(0, 0), (0, 2.6), (0.4, 2.8), (4.6, 3.0), (4.6, 2.7), (0.6, 2.4)], (-28, -17.2, 22), (0, 0, 1), n=14))
    t.add_mesh(TRIM, ring_torus((-25.2, -17.2, 25.0), Y, 1.4, 0.25, n=10, m=4))
    # Shoulder straps over the front.
    for s in (-1, 1):
        strap = [(-14, s * 10, 49), (-2, s * 10.5, 56), (9, s * 10, 54), (14.5, s * 10, 40), (15.6, s * 10, 18)]
        t.add_mesh(GRIP, sweep(bezier(*strap[:4], n=10) + [strap[4]], (0.35, 1.5), n=4, section=SQUARE, up=(0, 1, 0)))
        stud(t, (15.9, s * 10, 22), X, 0.6)
    return m


def build_armour():
    return {m.name: m for m in (helmet(), plate_armour(), chain_armour(), plate_legs(), boots(), gloves(), ring(), necklace(), bracelet(), backpack())}
