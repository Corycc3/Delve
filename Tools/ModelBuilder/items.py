"""Weapons, shields and pickups, built with the finer shapes in shapes.py.

Weapons run along +X from the grip at the origin, with the blade's flat facing Y (edges up and down
in Z). Shields face +X and are held on the left arm. METAL takes the item's tier colour; TRIM is
blackened iron; WOOD, GRIP (leather) and the rest are fixed.
"""
import math
import numpy as np
from meshkit import *
from shapes import slab, lathe, sweep, wrap, bezier, ring_torus, inset, transform, mirror

X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
SQUARE = [(1, 1), (-1, 1), (-1, -1), (1, -1)]


# ---- Shared parts -----------------------------------------------------------------------------------
def stud(p, c, axis, r=0.8, role=TRIM, n=7):
    """A domed rivet head sitting on a surface whose outward normal is axis."""
    p.add_mesh(role, lathe([(0, r), (r * 0.4, r * 0.85), (r * 0.7, r * 0.45), (r * 0.8, 0.0)], c, axis, n=n))


def haft(p, x0, x1, r0, r1, oval=1.12, role=WOOD, n=12):
    """A slightly oval wooden haft (deeper in Z, the swing direction)."""
    pts = [(x0 + (x1 - x0) * i / 12, 0, 0) for i in range(13)]
    p.add_mesh(role, sweep(pts, lambda t: (r0 + (r1 - r0) * t, (r0 + (r1 - r0) * t) * oval), n=n, up=Z))


def leather_grip(p, x0, x1, r, turns, band=0.5, swell=0.0):
    """A leather-covered grip with a raised spiral wrap."""
    p.add_mesh(GRIP, sweep([(x0 + (x1 - x0) * i / 10, 0, 0) for i in range(11)], lambda t: r + swell * math.sin(math.pi * t), n=12))
    p.add_mesh(GRIP, wrap([(x0 + 0.5, 0, 0), (x1 - 0.5, 0, 0)], r + swell * 0.6, turns, band=band, n=6, rise=0.05))


def collar(p, x0, x1, r, role=TRIM, n=14, lip=0.4):
    """A moulded metal ring round a grip or haft."""
    p.add_mesh(role, lathe([(x0, r - lip), (x0 + 0.25, r), (x1 - 0.25, r), (x1, r - lip)], axis=X, n=n))


def langets(p, x_top, length, r, width=1.1, rivets=2, role=TRIM):
    """Iron straps running down a haft from the head, riveted through."""
    for s in (1, -1):
        p.add_mesh(role, sweep([(x_top, s * (r + 0.15), 0), (x_top - length * 0.6, s * (r + 0.15), 0), (x_top - length, s * r, 0)],
                               lambda t: (0.32, width * (1 - 0.35 * t)), n=4, section=SQUARE, up=Z))
        for k in range(rivets):
            stud(p, (x_top - length * (0.25 + 0.55 * k / max(1, rivets - 1)), s * (r + 0.45), 0), (0, s, 0), 0.55, role)


def socket(p, x0, x1, r, role=TRIM):
    p.add_mesh(role, lathe([(x0, r - 1.0), (x0, r + 0.4), (x0 + 1.2, r + 0.7), (x0 + 2.4, r), (x1 - 2.4, r - 0.1),
                            (x1 - 1.1, r + 0.4), (x1, r + 0.2), (x1 + 0.4, r - 1.0)], axis=X, n=16))


def butt_spike(p, x, r, length=7.0):
    p.add_mesh(METAL, lathe([(x, r * 0.95), (x - 1.0, r * 1.2), (x - 4.0, r * 1.2), (x - 5.0, r * 0.9), (x - 5.0, 0.0)], axis=X, n=14))
    p.add_mesh(METAL, lathe([(x - 5.0, r * 0.75), (x - 5.0 - length, 0.0)], axis=X, n=4, phase=math.pi / 4))


def point(p, x0, length, r, role=METAL):
    """A four-sided spike along +X."""
    p.add_mesh(role, lathe([(x0, r), (x0 + length * 0.18, r * 1.1), (x0 + length * 0.32, r * 0.85), (x0 + length, 0.0)], axis=X, n=4, phase=math.pi / 4))


def blade(p, x0, length, half_width, half_thick, tip_len, taper=0.78, fuller=None, role=METAL, step=0.8, slope=0.13, ricasso=0.0):
    """A straight double-edged blade from x0 along +X with a curved point.
    fuller = (start, end, half_width, depth) in cm along the blade (None for a diamond section).
    ricasso = length of a blunt, unsharpened base."""
    x_shoulder = x0 + length - tip_len
    w1 = half_width * taper
    right = [(x0, -half_width), (x_shoulder, -w1)] + [tuple(q) for q in bezier((x_shoulder, -w1), (x0 + length - tip_len * 0.35, -w1 * 0.8), (x0 + length, 0), n=8)][1:]
    left = [(x, -z) for x, z in right[::-1]][1:]
    outline = right + left[:-1] + [(x0, half_width)]
    ht = lambda u, v: half_thick * (1 - 0.35 * (u - x0) / length)
    def groove(u, v):
        if fuller is None:
            return 0.0
        a, b, w, d = fuller
        if u < x0 + a or u > x0 + b:
            return 0.0
        k = (u - x0 - a) / max(1e-6, b - a)
        ww = w * (1 - 0.35 * k)
        fade = min(1.0, (x0 + b - u) / 5.0, (u - x0 - a) / 1.5)
        return max(0.0, d * (1 - (v / ww) ** 2)) * fade
    blunt = lambda u, v: half_thick * 0.9 if u < x0 + 0.4 + ricasso else 0.0
    p.add_mesh(role, slab(outline, ht, u_axis=X, v_axis=Z, step=step, edge_slope=slope, blunt=blunt, groove=groove))


def crossguard(p, x, span, droop, r, role=TRIM, finial=True):
    bar = bezier((x + droop, 0, -span), (x, 0, -span * 0.3), (x, 0, span * 0.3), (x + droop, 0, span), n=18)
    p.add_mesh(role, sweep(bar, lambda t: (r * 0.85, r * (1.05 - 0.25 * abs(t - 0.5) * 2)), n=10))
    p.add_mesh(role, lathe([(x - 2.0, r * 1.6), (x - 1.0, r * 2.9), (x + 1.0, r * 2.9), (x + 2.6, r * 2.0)], axis=X, n=4, phase=math.pi / 4,
                           radius_fn=lambda th, a, rr: rr * (1.0 if abs(math.cos(th)) > 0.5 else 0.5)))
    if finial:
        for s in (1, -1):
            d = (0.15, 0, s)
            p.add_mesh(role, lathe([(0, r * 0.6), (r * 0.7, r * 1.3), (r * 1.7, r * 1.45), (r * 2.5, r * 0.9), (r * 2.8, 0)], (x + droop, 0, s * (span - 0.4)), d, n=10))


def wheel_pommel(p, x, r, thick, role=TRIM):
    p.add_mesh(role, lathe([(-thick / 2, 0), (-thick / 2, r * 0.6), (-thick * 0.4, r * 0.88), (-thick * 0.2, r), (thick * 0.2, r),
                            (thick * 0.4, r * 0.88), (thick / 2, r * 0.6), (thick / 2, 0)], (x - r, 0, 0), Y, n=22))
    for s in (1, -1):
        p.add_mesh(METAL, lathe([(0, r * 0.48), (thick * 0.12, r * 0.44), (thick * 0.2, r * 0.25), (thick * 0.22, 0)], (x - r, s * thick / 2, 0), (0, s, 0), n=12))
    p.add_mesh(role, lathe([(x - 2 * r, r * 0.25), (x - 2 * r - 0.9, r * 0.2), (x - 2 * r - 1.2, 0)], axis=X, n=8))   # peen


def pear_pommel(p, x, r, role=TRIM):
    p.add_mesh(role, lathe([(x, r * 0.45), (x - r * 0.4, r * 0.8), (x - r * 1.1, r), (x - r * 1.8, r * 0.8), (x - r * 2.2, r * 0.35), (x - r * 2.4, 0)], axis=X, n=16))
    p.add_mesh(role, lathe([(x - r * 2.35, r * 0.3), (x - r * 2.7, r * 0.25), (x - r * 2.9, 0)], axis=X, n=8))


# ---- Weapons ---------------------------------------------------------------------------------------
def short_sword():
    m = Model("ShortSword"); p = m.piece("Main")
    blade(p, 3, 66, 3.75, 0.85, 14, taper=0.82, fuller=(2, 30, 0.7, 0.3))
    # Straight guard with flared, down-turned tips.
    bar = [(1.5 + 0.9 * abs(t) ** 3, 0, 9.4 * t) for t in np.linspace(-1, 1, 15)]
    p.add_mesh(TRIM, sweep(bar, lambda t: (1.4, 1.0 + 0.7 * abs(t - 0.5) * 2), n=8))
    p.add_mesh(TRIM, lathe([(-0.4, 2.0), (0.2, 2.6), (2.6, 2.6), (3.3, 1.6)], axis=X, n=4, phase=math.pi / 4,
                           radius_fn=lambda th, a, rr: rr * (1.0 if abs(math.cos(th)) > 0.5 else 0.6)))
    leather_grip(p, -11.5, -0.4, 1.7, 4, band=0.42, swell=0.25)
    collar(p, -12.4, -11.4, 2.0)
    # Disc pommel.
    wheel_pommel(p, -12.4, 2.7, 2.4)
    return m


def longsword():
    m = Model("Longsword"); p = m.piece("Main")
    blade(p, 3, 100, 4.3, 0.95, 23, taper=0.75, fuller=(1, 69, 1.0, 0.42))
    crossguard(p, 0.0, 13.5, 2.2, 1.5)
    p.add_mesh(GRIP, sweep([(-18 + 18 * i / 10, 0, 0) for i in range(11)], lambda t: (1.75 + 0.35 * math.sin(math.pi * t), 2.0 + 0.4 * math.sin(math.pi * t)), n=12))
    p.add_mesh(GRIP, wrap([(-17.5, 0, 0), (-1.0, 0, 0)], 2.05, 6, band=0.42, n=6, rise=0.08))
    collar(p, -19.0, -17.4, 2.4)
    collar(p, -1.6, -0.2, 2.4)
    wheel_pommel(p, -19.2, 4.1, 3.8)
    return m


def two_handed_sword():
    m = Model("TwoHandedSword"); p = m.piece("Main")
    blade(p, 4, 154, 5.6, 1.15, 26, taper=0.72, fuller=(20, 95, 1.2, 0.45), ricasso=15)
    # Leather-wrapped ricasso and parrying lugs.
    p.add_mesh(GRIP, sweep([(5.5, 0, 0), (17.5, 0, 0)], (1.6, 4.4), n=10))
    p.add_mesh(GRIP, wrap([(6, 0, 0), (17, 0, 0)], 2.4, 4, band=0.4, n=5, rise=1.2))
    for s in (1, -1):
        p.add_mesh(METAL, slab([(18, s * 5.4), (21, s * 5.4), (19.5, s * 9.6), (17.2, s * 8.2)], 0.9, u_axis=X, v_axis=Z, step=0.6, edge_slope=0.5, blunt=0.6))
    # Big swept guard with side rings.
    crossguard(p, 1.0, 21, 4.5, 1.9)
    for s in (1, -1):
        p.add_mesh(TRIM, ring_torus((4.6, s * 4.4, 0), Z, 4.0, 0.62, n=18, m=6))
    # Long grip: a leather centre with wire-wound ends, and a pear pommel.
    p.add_mesh(GRIP, sweep([(-32 + 32 * i / 12, 0, 0) for i in range(13)], lambda t: (2.0 + 0.3 * math.sin(math.pi * t), 2.3 + 0.35 * math.sin(math.pi * t)), n=12))
    for x0, x1 in ((-31.2, -24.0), (-8.0, -1.2)):
        p.add_mesh(TRIM, wrap([(x0, 0, 0), (x1, 0, 0)], 2.15, 11, band=0.28, n=5, rise=0.05))
    collar(p, -24.6, -23.2, 2.7)
    collar(p, -8.8, -7.4, 2.7)
    collar(p, -33.0, -31.2, 2.6)
    pear_pommel(p, -33.0, 3.4)
    return m


def battle_axe():
    m = Model("BattleAxe"); p = m.piece("Main")
    haft(p, -17, 128, 2.3, 2.55)
    leather_grip(p, -15, 22, 2.55, 7, band=0.55)
    collar(p, -17.5, -15, 3.05)
    collar(p, 22, 24, 3.05)
    butt_spike(p, -17, 2.7)
    langets(p, 104, 24, 2.6, rivets=2)
    socket(p, 103, 127, 3.5)
    # Bearded bit: bright steel (tier colour) with a blackened iron cheek forged over it.
    edge = bezier((138.5, 28.5), (121, 47), (92, 34), (89.5, 14.5), n=18)
    outline = [(104, 3.0), (124.5, 3.0), (126, 9), (131, 19)] + [tuple(q) for q in edge] + [(93, 10), (98, 6.5), (102.5, 4.5)]
    ht = lambda u, v: 1.85 - 0.9 * min(1, max(0, (v - 6) / 18))
    blunt = lambda u, v: 1.8 if v < 3.6 else 0.0
    p.add_mesh(METAL, slab(outline, ht, u_axis=X, v_axis=Z, step=1.1, edge_slope=0.16, blunt=blunt))
    p.add_mesh(TRIM, slab(inset(outline, 3.6), lambda u, v: ht(u, v) + 0.07, u_axis=X, v_axis=Z, step=1.1, edge_slope=0.5,
                          blunt=lambda u, v: (1.87 if v < 4.5 else min(ht(u, v), 0.16 * 3.6) + 0.07)))
    for x, z in ((110, 8.5), (119, 8.5)):
        for s in (1, -1):
            stud(p, (x, s * 1.75, z), (0, s, 0), 0.8, METAL)
    spike = [(107, -3.0), (123, -3.0)] + [tuple(q) for q in bezier((120, -6), (119, -15), (110.5, -22.5), n=8)] + \
            [tuple(q) for q in bezier((109.5, -21.5), (111, -12), (108, -5), n=6)]
    p.add_mesh(TRIM, slab(spike, 1.6, u_axis=X, v_axis=Z, step=0.8, edge_slope=0.35, blunt=lambda u, v: 1.5 if v > -3.6 else 0.25))
    point(p, 126.8, 13, 2.9)
    return m


def halberd():
    m = Model("Halberd"); p = m.piece("Main")
    haft(p, -28, 204, 2.2, 2.4, n=10)
    butt_spike(p, -28, 2.5, 6)
    leather_grip(p, 40, 62, 2.45, 5, band=0.5)
    for x in (39, 62):
        collar(p, x - 1, x + 1, 2.8)
    langets(p, 180, 34, 2.45, rivets=3)
    socket(p, 179, 204, 3.2)
    # Axe blade: a broad, slightly concave cleaver with a curved edge.
    edge = bezier((206, 25), (196, 31), (184, 29), (176, 22), n=12)
    outline = [(181, 2.8), (203, 2.8), (206, 8)] + [tuple(q) for q in edge] + [(178, 12), (181.5, 6)]
    ht = lambda u, v: 1.35 - 0.55 * min(1, max(0, (v - 5) / 18))
    p.add_mesh(METAL, slab(outline, ht, u_axis=X, v_axis=Z, step=1.0, edge_slope=0.17, blunt=lambda u, v: 1.3 if v < 3.4 else 0.0))
    p.add_mesh(TRIM, slab(inset(outline, 3.4), lambda u, v: ht(u, v) + 0.06, u_axis=X, v_axis=Z, step=1.0, edge_slope=0.5,
                          blunt=lambda u, v: (1.41 if v < 4.4 else min(ht(u, v), 0.17 * 3.4) + 0.06)))
    for x, z in ((186, 7.5), (197, 7.5)):
        for s in (1, -1):
            stud(p, (x, s * 1.4, z), (0, s, 0), 0.7, METAL)
    # Rear hook curving up toward the point.
    hook = [(184, -2.8), (198, -2.8)] + [tuple(q) for q in bezier((196, -5), (192, -12), (200, -19), n=8)] + \
           [tuple(q) for q in bezier((198, -19.5), (188, -14), (184.5, -5), n=7)]
    p.add_mesh(TRIM, slab(hook, 1.25, u_axis=X, v_axis=Z, step=0.8, edge_slope=0.3, blunt=lambda u, v: 1.2 if v > -3.4 else 0.2))
    # Top spike: a long diamond blade.
    blade(p, 203, 45, 3.0, 1.0, 16, taper=0.75, step=0.8)
    collar(p, 203.2, 205.4, 3.0)
    return m


def mace():
    m = Model("Mace"); p = m.piece("Main")
    leather_grip(p, -15, 18, 2.15, 6, band=0.5, swell=0.2)
    p.add_mesh(WOOD, sweep([(18, 0, 0), (50, 0, 0)], lambda t: 2.15 + 0.25 * t, n=12))
    for x in range(22, 50, 7):
        collar(p, x, x + 1.4, 2.65, role=TRIM)
    collar(p, -16, -14.6, 2.6)
    p.add_mesh(TRIM, lathe([(-16, 2.2), (-17, 3.1), (-19.2, 3.2), (-20.4, 2.4), (-20.6, 0)], axis=X, n=14))   # pommel
    p.add_mesh(TRIM, ring_torus((-20.4, 0, 0), (0, 1, 0), 1.5, 0.35, n=12, m=5))                              # lanyard ring
    # Flanged head: seven gothic flanges round a core.
    p.add_mesh(METAL, lathe([(49, 2.6), (51, 3.6), (56, 3.4), (66, 3.6), (70, 3.1), (72, 0)], axis=X, n=14))
    for k in range(7):
        th = 2 * math.pi * k / 7
        u_axis = (1, 0, 0)
        v_axis = (0, math.cos(th), math.sin(th))
        fl = [(51, 2.8), (55, 6.2), (59, 9.0), (63, 9.2), (66.5, 7.2), (68.5, 4.5), (70, 2.8)]
        p.add_mesh(METAL, slab(fl, 0.75, u_axis=u_axis, v_axis=v_axis, step=0.7, edge_slope=0.22, blunt=lambda u, v: 0.7 if v < 3.0 else 0.08))
    collar(p, 48, 50.5, 3.3)
    p.add_mesh(METAL, lathe([(71.5, 2.2), (73, 2.6), (74, 2.0), (78, 0)], axis=X, n=8))
    return m


def warhammer():
    m = Model("Warhammer"); p = m.piece("Main")
    leather_grip(p, -14, 16, 2.05, 6, band=0.48, swell=0.2)
    haft(p, 16, 80, 2.05, 2.25)
    collar(p, -15, -13.6, 2.5)
    collar(p, 15, 17, 2.5)
    p.add_mesh(TRIM, lathe([(-15, 2.1), (-16, 2.9), (-18.4, 2.9), (-19.4, 2.0), (-19.6, 0)], axis=X, n=14))
    langets(p, 70, 26, 2.25, rivets=3)
    # Head: a square-sectioned block with a crowned face up (+Z) and a curved beak down (-Z).
    p.add_mesh(TRIM, lathe([(0, 0), (0, 4.4), (1.0, 4.9), (9.0, 4.6), (10.5, 5.2), (12.4, 5.2), (12.4, 0)], (78, 0, 0), Z, n=4, phase=math.pi / 4))
    for i in (-1, 1):
        for j in (-1, 1):
            p.add_mesh(METAL, lathe([(0, 1.8), (2.2, 0)], (78 + i * 2.1, j * 2.1, 12.4), Z, n=4, phase=math.pi / 4))   # crowned face points
    p.add_mesh(TRIM, lathe([(0, 0), (0, 4.4), (-1.0, 4.9), (-3.5, 4.4)], (78, 0, 0), Z, n=4, phase=math.pi / 4))
    beak = bezier((78, 0, -3.5), (79, 0, -12), (74, 0, -18), (69, 0, -21), n=12)
    p.add_mesh(METAL, sweep(beak, lambda t: (2.7 * (1 - t) + 0.12, 3.2 * (1 - t) + 0.12), n=4, section=[(1, 0), (0, 1), (-1, 0), (0, -1)], up=Y))
    socket(p, 72, 85, 3.0)
    point(p, 85.2, 9, 2.8)
    return m


def two_handed_warhammer():
    m = Model("TwoHandedWarhammer"); p = m.piece("Main")
    haft(p, -26, 140, 2.6, 2.75)
    leather_grip(p, -28, 12, 2.85, 9, band=0.55)
    for x in (-29.5, 12):
        collar(p, x, x + 1.8, 3.3)
    butt_spike(p, -29.5, 2.9, 4)
    langets(p, 120, 36, 2.75, width=1.4, rivets=3)
    # Maul head: an octagonal iron block along Z, its faces banded and studded.
    p.add_mesh(METAL, lathe([(-19.5, 0), (-19.5, 7.6), (-18.6, 9.0), (-15.5, 9.6), (15.5, 9.6), (18.6, 9.0), (19.5, 7.6), (19.5, 0)], (140, 0, 0), Z, n=8, phase=math.pi / 8))
    for zc in (-13.5, 13.5):
        p.add_mesh(TRIM, lathe([(zc - 2.2, 9.5), (zc - 1.8, 10.2), (zc + 1.8, 10.2), (zc + 2.2, 9.5)], (140, 0, 0), Z, n=8, phase=math.pi / 8))
        for k in range(8):
            th = math.pi / 8 + k * math.pi / 4 + math.pi / 8
            r = 10.2 * math.cos(math.pi / 8)
            stud(p, (140 + r * math.cos(th), r * math.sin(th), zc), (math.cos(th), math.sin(th), 0), 0.75)
    for s in (1, -1):
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                if i == 0 and j == 0:
                    continue
                p.add_mesh(TRIM, lathe([(0, 1.3), (0.8, 1.1), (1.4, 0)], (140 + i * 4.2, j * 4.2, s * 19.4), (0, 0, s), n=4, phase=math.pi / 4))
    socket(p, 119, 131, 3.4)
    point(p, 149.5, 14, 4.4)
    return m


def trident():
    m = Model("Trident"); p = m.piece("Main")
    haft(p, -18, 152, 2.0, 2.15)
    butt_spike(p, -18, 2.2, 5)
    leather_grip(p, 20, 44, 2.2, 6, band=0.45)
    langets(p, 150, 26, 2.15, width=1.0, rivets=2)
    socket(p, 149, 163, 2.9)
    # Crossbar curving up into the side tines.
    bar = bezier((168, 0, -15.5), (160, 0, -16), (160, 0, 16), (168, 0, 15.5), n=16)
    p.add_mesh(METAL, sweep(bar, (1.1, 1.5), n=8))
    p.add_mesh(TRIM, lathe([(161, 3.2), (162.5, 4.0), (165, 3.6), (166, 1.5)], axis=X, n=10))
    for s in (1, -1):
        tine = bezier((167, 0, s * 15.5), (180, 0, s * 15.8), (190, 0, s * 15.0), (198, 0, s * 13.5), n=12)
        p.add_mesh(METAL, sweep(tine, lambda t: (1.15 * (1 - 0.85 * t) + 0.08, 1.35 * (1 - 0.85 * t) + 0.08), n=6))
        p.add_mesh(METAL, slab([(190, s * 14.6), (192.5, s * 14.6), (186, s * 19.8)], 0.55, u_axis=X, v_axis=Z, step=0.4, edge_slope=0.5, blunt=lambda u, v: 0.5 if abs(v) < 15 else 0.0))
    # Centre tine: a barbed leaf blade.
    blade(p, 165, 42, 2.4, 0.9, 13, taper=0.85, step=0.6)
    for s in (1, -1):
        p.add_mesh(METAL, slab([(194, s * 1.6), (197, s * 1.6), (190, s * 6.2)], 0.6, u_axis=X, v_axis=Z, step=0.4, edge_slope=0.5, blunt=lambda u, v: 0.55 if abs(v) < 2.0 else 0.0))
    return m


def bow():
    """Enemy archers' bow: held upright (along Z), string toward -X."""
    m = Model("Bow"); p = m.piece("Main")
    p.add_mesh(GRIP, sweep([(0.4, 0, -7.5), (0.4, 0, 7.5)], (2.0, 2.4), n=12))
    p.add_mesh(GRIP, wrap([(0.4, 0, -7), (0.4, 0, 7)], 2.2, 5, band=0.35, n=5, rise=0.05))
    for s in (1, -1):
        limb = bezier((0.6, 0, s * 7), (2.5, 0, s * 26), (-4, 0, s * 46), (-12.5, 0, s * 54), n=16)
        p.add_mesh(WOOD, sweep(limb, lambda t: (2.0 * (1 - 0.55 * t), 1.0 * (1 - 0.35 * t)), n=10, up=X))
        p.add_mesh(BONE, lathe([(0, 0.95), (1.4, 1.05), (3.0, 0.6), (3.6, 0)], (-12.5, 0, s * 54), (-0.55, 0, s * 0.83), n=8))   # horn nocks
    p.add_mesh(TRIM, sweep([(-13.4, 0, 55.2), (-13.4, 0, -55.2)], 0.28, n=5))
    for zc in (-8, 8):
        p.add_mesh(TRIM, lathe([(zc - 0.5, 2.4), (zc, 2.65), (zc + 0.5, 2.4)], (0.4, 0, 0), Z, n=12, cap_ends=False))
    return m


# ---- Shields ---------------------------------------------------------------------------------------
def clip_strip(poly, lo, hi):
    """The part of a 2D polygon with lo <= u <= hi (Sutherland-Hodgman on two edges)."""
    def clip(pts, keep, cut):
        out = []
        for i in range(len(pts)):
            a, b = pts[i - 1], pts[i]
            ia, ib = keep(a), keep(b)
            if ib:
                if not ia:
                    out.append(cut(a, b))
                out.append(b)
            elif ia:
                out.append(cut(a, b))
        return out
    def cut_at(u0):
        return lambda a, b: (u0, a[1] + (b[1] - a[1]) * (u0 - a[0]) / ((b[0] - a[0]) or 1e-9))
    pts = clip(list(poly), lambda q: q[0] >= lo, cut_at(lo))
    return clip(pts, lambda q: q[0] <= hi, cut_at(hi)) if pts else []


def small_shield():
    """A round wooden shield with a domed iron boss, an iron rim and clamps."""
    m = Model("SmallShield"); p = m.piece("Main")
    R = 27.5
    outline = [(R * math.cos(2 * math.pi * k / 48), R * math.sin(2 * math.pi * k / 48)) for k in range(48)]
    dish = lambda u, v: 2.2 - 0.003 * (u * u + v * v)
    edges = np.linspace(-R, R, 8)
    for i in range(len(edges) - 1):
        piece = clip_strip(outline, edges[i] + 0.2, edges[i + 1] - 0.2)
        if len(piece) >= 3:
            p.add_mesh(WOOD, slab(piece, 1.1 + 0.07 * (i % 2), origin=(0, 0, 0), u_axis=Y, v_axis=Z, step=2.2, edge_slope=2.0, blunt=1.0, centre=dish))
    rim = [(dish(u, v) - 0.1, u * 0.995, v * 0.995) for u, v in outline] + [(dish(*outline[0]) - 0.1, outline[0][0] * 0.995, outline[0][1] * 0.995)]
    p.add_mesh(METAL, sweep(rim, (1.5, 1.3), n=8, cap_ends=False))
    for k in range(0, 48, 3):
        u, v = outline[k]
        stud(p, (dish(u, v) + 1.0, u * 0.94, v * 0.94), X, 0.75, METAL)
    # Boss: a flanged dome with a spike-less crown, riveted to the boards.
    p.add_mesh(METAL, lathe([(0, 8.8), (0.6, 8.8), (1.0, 7.0), (2.0, 6.6), (4.5, 5.6), (6.4, 3.6), (7.2, 1.6), (7.4, 0)], (dish(0, 0) + 0.8, 0, 0), X, n=28))
    for k in range(6):
        th = 2 * math.pi * k / 6
        stud(p, (dish(0, 0) + 1.6, 7.8 * math.cos(th), 7.8 * math.sin(th)), X, 0.65, METAL)
    # Iron clamps across the board seams.
    for k in range(4):
        th = math.pi / 4 + k * math.pi / 2
        a, b = (R - 1, 0), (R - 9, 0)
        path = [(dish(r * math.cos(th), r * math.sin(th)) + 1.15, r * math.cos(th), r * math.sin(th)) for r in np.linspace(R - 2.5, R - 9, 5)]
        p.add_mesh(TRIM, sweep(path, (2.4, 0.35), n=4, section=SQUARE, up=X))
        for r in (R - 3.5, R - 8):
            stud(p, (dish(r * math.cos(th), r * math.sin(th)) + 1.6, r * math.cos(th), r * math.sin(th)), X, 0.6)
    # Back: a centre grip over the boss hollow, and a leather strap.
    p.add_mesh(WOOD, sweep([(-1.3, 0, z) for z in np.linspace(-14, 14, 9)], (1.4, 2.2), n=6))
    p.add_mesh(GRIP, sweep([(-2.5, 0, -7), (-4.8, 0, -4), (-4.8, 0, 4), (-2.5, 0, 7)], (1.5, 1.8), n=8))
    p.add_mesh(GRIP, sweep([(-1.4, -12, 10), (-4.0, -6, 10), (-4.0, 6, 10), (-1.4, 12, 10)], (0.35, 1.5), n=6, up=Z))
    return m


def large_shield():
    """A heater shield: wooden planks under a painted face, a riveted steel rim and a cross pattee."""
    m = Model("LargeShield"); p = m.piece("Main")
    outline = [(-30, 48), (30, 48), (30, 8)] + [tuple(q) for q in bezier((30, 8), (29, -30), (0, -66), n=12)][1:] + \
              [tuple(q) for q in bezier((0, -66), (-29, -30), (-30, 8), n=12)][1:-1]
    dish = lambda u, v: -0.0028 * u * u
    edges = [-30, -18, -6, 6, 18, 30]
    for i in range(len(edges) - 1):
        piece = clip_strip(outline, edges[i] + 0.25, edges[i + 1] - 0.25)
        if len(piece) >= 3:
            p.add_mesh(WOOD, slab(piece, 1.2 + 0.08 * (i % 2), origin=(-1.4, 0, 0), u_axis=Y, v_axis=Z, step=2.2, edge_slope=2.0, blunt=1.1, centre=dish))
    p.add_mesh(CLOTH, slab(inset(outline, 1.6), 0.35, origin=(0.2, 0, 0), u_axis=Y, v_axis=Z, step=2.0, edge_slope=1.0, blunt=0.3, centre=dish))
    rim = [(dish(u, v), u, v) for u, v in inset(outline, 0.3)]
    rim = rim + rim[:1]
    p.add_mesh(METAL, sweep(rim, (1.5, 1.25), n=8, cap_ends=False))
    for k in range(0, len(rim) - 1, 2):
        x, u, v = rim[k]
        stud(p, (x + 1.1, u * 0.93, v * 0.93 + (2 if v > 40 else 0)), X, 0.8, METAL)
    arm = lambda L: [(-2.6, 0), (2.6, 0), (6.0, L), (-6.0, L)]
    for ang, L in ((0, 30), (90, 22), (180, 52), (270, 22)):
        c, s = math.cos(math.radians(ang)), math.sin(math.radians(ang))
        pts = [(u * c - v * s, 16 + u * s + v * c) for u, v in arm(L)]
        p.add_mesh(METAL, slab(pts, 0.6, origin=(0.6, 0, 0), u_axis=Y, v_axis=Z, step=1.2, edge_slope=0.5, blunt=0.15, centre=dish))
    p.add_mesh(TRIM, lathe([(0, 0), (0.2, 7.2), (1.5, 7.0), (2.0, 5.8), (2.0, 0)], (0.9, 0, 16), X, n=24))
    p.add_mesh(GEM, lathe([(0, 4.6), (1.5, 4.6), (3.4, 2.4), (4.0, 0.0)], (2.6, 0, 16), X, n=8))
    p.add_mesh(WOOD, sweep([(-2.8 + dish(u, 0), u, 12) for u in np.linspace(-25, 25, 11)], (0.9, 2.2), n=6))
    for z0 in (10, -10):
        p.add_mesh(GRIP, sweep([(-3.0, -9, z0), (-6.5, -5, z0), (-6.5, 5, z0), (-3.0, 9, z0)], (0.4, 1.6), n=6, up=Z))
        for s in (-1, 1):
            stud(p, (-2.9, s * 9, z0), (-1, 0, 0), 0.7, METAL)
    p.add_mesh(LEATHER, slab([(-8, -6), (8, -6), (8, 6), (-8, 6)], 0.9, origin=(-3.2, 0, 0), u_axis=Y, v_axis=Z, step=1.5, edge_slope=0.6, blunt=0.4))
    p.add_mesh(GRIP, sweep([(-2.5, 0, -9), (-5.5, 0, -6), (-5.5, 0, 6), (-2.5, 0, 9)], (1.5, 1.8), n=8))
    return m


def build_items():
    return [short_sword(), longsword(), two_handed_sword(), battle_axe(), halberd(), mace(), warhammer(),
            two_handed_warhammer(), trident(), bow(), small_shield(), large_shield()]


# ---- Pickups ---------------------------------------------------------------------------------------
def draught():
    m = Model("Draught", display_scale=1.0); p = m.piece("Main")
    belly = [(0.0, 0.0), (0.0, 5.5), (0.6, 8.0), (2.2, 9.8), (4.8, 10.8), (8.0, 11.0), (11.0, 10.4), (13.4, 8.8)]
    p.add_mesh(GEM, lathe(belly, (0, 0, 0), Z, n=28))
    glass = [(13.0, 9.3), (14.2, 8.4), (16.0, 6.4), (17.8, 4.2), (19.2, 3.2), (26.0, 3.0), (26.6, 3.7), (27.4, 3.7), (27.8, 3.0)]
    p.add_mesh(METAL, lathe(glass, (0, 0, 0), Z, n=28, cap_ends=False))
    p.add_mesh(METAL, lathe([(0.0, 5.0), (0.2, 6.6), (0.7, 7.0), (1.0, 6.4), (0.8, 5.0)], (0, 0, -0.5), Z, n=28))
    p.add_mesh(WOOD, lathe([(25.5, 2.7), (29.5, 2.9), (31.0, 3.2), (31.3, 2.6), (31.4, 0.0)], (0, 0, 0), Z, n=14))
    p.add_mesh(FLESH, lathe([(26.8, 3.95), (28.0, 4.15), (29.6, 3.6), (30.4, 0.0)], (0, 0, 0), Z, n=20))
    for k in range(5):
        th = k * 2 * math.pi / 5 + 0.3
        L = 2.5 + (k * 1.7) % 3.4
        path = [(3.3 * math.cos(th), 3.3 * math.sin(th), 27.4), (3.15 * math.cos(th), 3.15 * math.sin(th), 27.0 - L * 0.6),
                (3.1 * math.cos(th), 3.1 * math.sin(th), 27.0 - L)]
        p.add_mesh(FLESH, sweep(path, lambda t: 0.75 - 0.2 * t, n=10, cap_ends=False))
        p.add_mesh(FLESH, lathe([(0, 0), (0.25, 0.62), (0.7, 0.7), (1.0, 0.55), (1.3, 0)], path[-1], (0, 0, -1), n=10))
    p.add_mesh(GRIP, wrap([(0, 0, 21.0), (0, 0, 23.5)], 3.0, 2.5, band=0.28, n=5, rise=0.05))
    p.add_mesh(GRIP, sweep(bezier((3.1, 0.6, 22.6), (6.5, 1.2, 23.6), (8.6, 1.2, 22.8), n=6), 0.2, n=5))
    p.add_mesh(BONE, slab([(-2.2, -3.0), (2.2, -3.0), (2.4, 2.6), (0, 3.6), (-2.4, 2.6)], 0.15, origin=(8.8, 1.2, 19.4),
                          u_axis=Y, v_axis=Z, step=0.7, edge_slope=1, blunt=0.12, centre=lambda u, v: 0.04 * u * u))
    return m


def key():
    """A large iron key: a trefoil bow round a gem, a moulded shank and a warded bit."""
    m = Model("Key", display_scale=1.0); p = m.piece("Main")
    for k in range(3):
        th = math.pi / 2 + k * 2 * math.pi / 3
        p.add_mesh(METAL, ring_torus((0, 4.6 * math.cos(th), 12 + 4.6 * math.sin(th)), X, 4.0, 1.05, n=20, m=7))
    p.add_mesh(METAL, ring_torus((0, 0, 12), X, 2.6, 0.7, n=16, m=6))
    p.add_mesh(GEM, lathe([(-1.0, 0), (-1.0, 1.6), (0, 2.2), (1.0, 1.6), (1.0, 0)], (0, 0, 12), X, n=8))
    p.add_mesh(METAL, lathe([(3.6, 1.2), (2.6, 2.2), (1.6, 1.7), (0.8, 1.9), (-0.4, 1.5), (-21, 1.3), (-22.5, 1.6), (-28.5, 1.5), (-29, 0)],
                            (0, 0, 2.5), Z, n=12))
    p.add_mesh(METAL, ring_torus((0, 0, 0.6), Z, 1.8, 0.45, n=12, m=5))
    bit = [(0, -18.5), (7.5, -18.5), (7.5, -20.5), (5.0, -20.5), (5.0, -22.0), (7.5, -22.0), (7.5, -25.8), (0, -25.8)]
    p.add_mesh(METAL, slab(bit, 1.1, u_axis=Y, v_axis=Z, step=0.6, edge_slope=1.2, blunt=0.9))
    return m


def gold_pile():
    """A heap of stamped coins."""
    m = Model("GoldPile", display_scale=1.0); p = m.piece("Main")
    coin = lathe([(0, 0), (0, 4.3), (0.15, 4.5), (1.05, 4.5), (1.2, 4.3), (1.2, 3.7), (1.1, 3.5), (1.1, 0)], (0, 0, 0), Z, n=22)
    coin += lathe([(1.1, 3.1), (1.28, 2.95), (1.28, 2.6), (1.1, 2.45)], (0, 0, 0), Z, n=22, cap_ends=False)   # stamped bead ring
    coin += lathe([(1.1, 1.5), (1.3, 1.2), (1.38, 0)], (0, 0, 0), Z, n=12)                                 # and a raised centre
    rng = np.random.default_rng(11)
    spots = [(0, 0, 0), (3, 2, 1.3), (-2, 3, 2.5), (1, -2, 3.8), (0.5, 0.5, 5.0), (8, -6, 0), (-7, -5, 0), (-6, 7, 0), (7, 6, 0), (0, 9, 0),
             (-9, 1, 0.9), (4, -9, 0), (11, 1, 0), (-3, -10, 0), (-11, -6, 0), (9.5, -1, 0.6), (-4, 5, 0.4)]
    for i, (x, y, z) in enumerate(spots):
        tilt = 0 if z == 0 else rng.uniform(-16, 16)
        p.add_mesh(METAL, transform(coin, rot=(tilt, rng.uniform(0, 360), rng.uniform(-8, 8) if z else 0), t=(x, y, z + 0.05)))
    for k, (x, y) in enumerate(((-12.5, 6.5), (12, 8))):          # two little stacks
        for j in range(4):
            p.add_mesh(METAL, transform(coin, rot=(0, rng.uniform(0, 360), 0), t=(x + rng.uniform(-0.4, 0.4), y + rng.uniform(-0.4, 0.4), j * 1.22)))
    return m


def build_misc():
    """Pickups that aren't gear."""
    return [draught(), key(), gold_pile()]
