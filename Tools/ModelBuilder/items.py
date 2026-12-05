"""Weapons, shields, armour and accessories. Weapons run along +X from the grip at the origin,
with the blade's flat facing Y (edges up and down in Z)."""
import math
from meshkit import *


def blade(m_piece, x0, length, width, thick, tip, taper=0.85, role=METAL):
    """A diamond-section blade starting at x0. Convex, so a single hull."""
    x1 = x0 + length - tip
    pts = [(x0, 0, width / 2), (x0, 0, -width / 2), (x0, thick / 2, 0), (x0, -thick / 2, 0),
           (x1, 0, width * taper / 2), (x1, 0, -width * taper / 2), (x1, thick / 2, 0), (x1, -thick / 2, 0),
           (x0 + length, 0, 0)]
    m_piece.add(role, pts)


def grip(p, x0, x1, r=1.9, wraps=0, role=GRIP):
    p.add(role, rod_pts((x0, 0, 0), (x1, 0, 0), r, r, 6))
    for i in range(wraps):
        x = x0 + (x1 - x0) * (i + 0.5) / wraps
        p.add(TRIM, rod_pts((x - 0.6, 0, 0), (x + 0.6, 0, 0), r * 1.25, r * 1.25, 6))


def pommel(p, x, r=3.0, role=TRIM):
    p.add(role, ellipsoid_pts(r, r, r, (x, 0, 0), 6, 3))


def guard(p, x, span, thick=3.0, depth=3.0, droop=0.0, role=TRIM):
    """A crossguard spanning +/-span in Z. Droop bends the tips toward the blade."""
    if droop == 0:
        p.add(role, box_pts(depth, thick, span * 2, (x, 0, 0), bevel=0.8))
    else:
        for s in (1, -1):
            p.add(role, [(x - depth / 2, -thick / 2, 0), (x + depth / 2, -thick / 2, 0), (x - depth / 2, thick / 2, 0), (x + depth / 2, thick / 2, 0),
                         (x - depth / 2 + droop, -thick / 2, s * span), (x + depth / 2 + droop, -thick / 2, s * span),
                         (x - depth / 2 + droop, thick / 2, s * span), (x + depth / 2 + droop, thick / 2, s * span)])
            p.add(role, ellipsoid_pts(thick * 0.8, thick * 0.8, thick * 0.8, (x + droop, 0, s * span), 6, 3))


def build_items():
    M = []

    # --- Swords ---
    m = Model("ShortSword"); p = m.piece("Main")
    grip(p, -12, 0, 1.8, 2); pommel(p, -13.5, 2.8)
    guard(p, 1.5, 9, 3, 3)
    blade(p, 3, 66, 7.5, 1.6, 12)
    M.append(m)

    m = Model("Longsword"); p = m.piece("Main")
    grip(p, -18, 0, 1.9, 3); pommel(p, -20, 3.2)
    guard(p, 1.5, 13, 3.2, 3.2, droop=3)
    blade(p, 3, 100, 8.5, 1.8, 16, 0.8)
    p.add(TRIM, box_pts(10, 2.2, 2.4, (9, 0, 0)))     # fuller ridge near the guard
    M.append(m)

    m = Model("TwoHandedSword"); p = m.piece("Main")
    grip(p, -32, 0, 2.1, 5); pommel(p, -34.5, 4)
    guard(p, 2, 19, 3.6, 4, droop=4)
    p.add(METAL, box_pts(14, 2.4, 8, (11, 0, 0), bevel=0.6))   # ricasso
    for s in (1, -1):
        p.add(TRIM, ellipsoid_pts(2.2, 2.2, 2.2, (19, 0, s * 5), 6, 3))  # parrying lugs
    blade(p, 18, 140, 11, 2.2, 22, 0.8)
    M.append(m)

    # --- Axes and polearms ---
    m = Model("BattleAxe"); p = m.piece("Main")
    p.add(WOOD, rod_pts((-18, 0, 0), (132, 0, 0), 2.6, 2.3, 6))
    p.add(TRIM, rod_pts((-20, 0, 0), (-16, 0, 0), 3.2, 3.2, 6))
    p.add(TRIM, rod_pts((104, 0, 0), (126, 0, 0), 3.4, 3.4, 6))          # socket
    # Crescent bit (two convex halves so the edge curves).
    p.add(METAL, [(106, -1.6, 3), (124, -1.6, 3), (106, 1.6, 3), (124, 1.6, 3),
                  (97, -0.6, 26), (115, -0.8, 31), (133, -0.6, 27), (97, 0.6, 26), (115, 0.8, 31), (133, 0.6, 27)])
    p.add(METAL, [(108, -1.4, 3), (122, -1.4, 3), (108, 1.4, 3), (122, 1.4, 3), (112, -1.2, -3), (118, -1.2, -3),
                  (112, 1.2, -3), (118, 1.2, -3), (115, 0, -15)])                                 # back spike
    p.add(METAL, cone_pts((127, 0, 0), (138, 0, 0), 2.4, 6))                                    # top point
    M.append(m)

    m = Model("Halberd"); p = m.piece("Main")
    p.add(WOOD, rod_pts((-30, 0, 0), (205, 0, 0), 2.4, 2.2, 6))
    p.add(TRIM, rod_pts((180, 0, 0), (204, 0, 0), 3.0, 3.0, 6))
    p.add(METAL, [(182, -1.4, 2.5), (202, -1.4, 2.5), (182, 1.4, 2.5), (202, 1.4, 2.5),
                  (176, -0.5, 22), (192, -0.7, 26), (206, -0.5, 21), (176, 0.5, 22), (192, 0.7, 26), (206, 0.5, 21)])
    p.add(METAL, [(186, -1.2, -2), (196, -1.2, -2), (186, 1.2, -2), (196, 1.2, -2), (184, 0, -16)])  # rear hook
    blade(p, 203, 44, 6, 1.6, 14)
    M.append(m)

    # --- Blunt ---
    m = Model("Mace"); p = m.piece("Main")
    grip(p, -16, 52, 2.2, 3); pommel(p, -17, 3)
    p.add(TRIM, rod_pts((48, 0, 0), (56, 0, 0), 3.4, 4.2, 6))
    p.add(METAL, ellipsoid_pts(7.5, 7.5, 7.5, (63, 0, 0), 8, 4))
    for i in range(6):
        a = 2 * math.pi * i / 6
        dy, dz = math.cos(a), math.sin(a)
        p.add(METAL, [(56, dy * 5 - dz * 0.8, dz * 5 + dy * 0.8), (56, dy * 5 + dz * 0.8, dz * 5 - dy * 0.8),
                      (70, dy * 5 - dz * 0.8, dz * 5 + dy * 0.8), (70, dy * 5 + dz * 0.8, dz * 5 - dy * 0.8),
                      (61, dy * 12, dz * 12), (66, dy * 12, dz * 12)])
    p.add(METAL, cone_pts((69, 0, 0), (76, 0, 0), 2.5, 6))
    M.append(m)

    m = Model("Warhammer"); p = m.piece("Main")
    grip(p, -15, 70, 2.1, 3); pommel(p, -16.5, 3)
    p.add(TRIM, rod_pts((66, 0, 0), (84, 0, 0), 3, 3, 6))
    p.add(METAL, box_pts(12, 11, 13, (78, 0, 6), bevel=1.5))
    p.add(METAL, box_pts(13, 12, 3, (78, 0, 13.5), bevel=0.8))                 # striking face
    p.add(METAL, [(73, -4, 0), (83, -4, 0), (73, 4, 0), (83, 4, 0), (78, 0, -20)])   # back spike
    p.add(METAL, cone_pts((84, 0, 6), (93, 0, 6), 3, 4))
    M.append(m)

    m = Model("TwoHandedWarhammer"); p = m.piece("Main")
    p.add(WOOD, rod_pts((-30, 0, 0), (140, 0, 0), 2.7, 2.5, 6))
    grip(p, -30, 10, 2.9, 4)
    p.add(TRIM, rod_pts((118, 0, 0), (140, 0, 0), 3.6, 3.6, 6))
    p.add(METAL, box_pts(20, 18, 38, (140, 0, 0), bevel=3))
    for s in (1, -1):
        p.add(TRIM, box_pts(21, 19, 4, (140, 0, s * 17), bevel=1))
    p.add(METAL, cone_pts((150, 0, 0), (164, 0, 0), 5, 4))
    M.append(m)

    m = Model("Trident"); p = m.piece("Main")
    p.add(WOOD, rod_pts((-20, 0, 0), (160, 0, 0), 2.1, 2.0, 6))
    p.add(TRIM, rod_pts((150, 0, 0), (162, 0, 0), 2.8, 2.8, 6))
    p.add(METAL, box_pts(3.5, 2.6, 34, (162, 0, 0), bevel=0.8))
    blade(p, 162, 44, 4.5, 1.6, 10)
    for s in (1, -1):
        p.add(METAL, rod_pts((161, 0, s * 15.5), (186, 0, s * 15.5), 1.3, 1.1, 5))
        p.add(METAL, cone_pts((186, 0, s * 15.5), (197, 0, s * 14.5), 2.0, 5))
        p.add(METAL, [(186, -0.8, s * 15.5), (186, 0.8, s * 15.5), (189, 0, s * 15.5), (183, 0, s * 19.5)])  # barb
    M.append(m)

    m = Model("Bow"); p = m.piece("Main")   # enemy archers: held upright, string toward -X
    p.add(GRIP, rod_pts((0, 0, -7), (0, 0, 7), 2.2, 2.2, 6))
    prev = (0, 0, 7)
    for i in range(1, 6):
        t = i / 5
        pt = (-12 * t * t, 0, 7 + 48 * t)
        p.add(WOOD, rod_pts(prev, pt, 1.8 - 0.8 * t + 0.4, 1.8 - 0.8 * t, 5))
        p.add(WOOD, rod_pts((prev[0], 0, -prev[2]), (pt[0], 0, -pt[2]), 1.8 - 0.8 * t + 0.4, 1.8 - 0.8 * t, 5))
        prev = pt
    p.add(TRIM, rod_pts((-12, 0, 55), (-12, 0, -55), 0.35, 0.35, 4))
    M.append(m)

    # --- Shields (face +X; held on the left arm) ---
    m = Model("SmallShield"); p = m.piece("Main")
    p.add(METAL, ring(27, n=16, x=0) + ring(26, n=16, x=3) + ring(16, n=16, x=6))
    for i in range(16):
        a0, a1 = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16
        p.add(TRIM, [(x, r * math.cos(a), r * math.sin(a)) for x in (-0.5, 4) for r in (26, 28.5) for a in (a0, a1)])
    p.add(TRIM, ellipsoid_pts(5, 7, 7, (6, 0, 0), 8, 4, zmin=-1, zmax=1))
    p.add(GRIP, box_pts(3, 4, 14, (-2.5, 0, 0)))
    M.append(m)

    m = Model("LargeShield"); p = m.piece("Main")
    outline = [(-30, 48), (30, 48), (30, 6), (20, -38), (0, -66), (-20, -38), (-30, 6)]   # (y, z) heater shape
    p.add(METAL, [(0, y, z) for y, z in outline] + [(5, y * 0.88, z * 0.92 + 2) for y, z in outline])
    for i in range(len(outline)):
        (y0, z0), (y1, z1) = outline[i], outline[(i + 1) % len(outline)]
        p.add(TRIM, rod_pts((2.5, y0 * 0.98, z0 * 0.98), (2.5, y1 * 0.98, z1 * 0.98), 2.6, 2.6, 4))
    p.add(TRIM, box_pts(3, 7, 90, (6, 0, -5), bevel=1))
    p.add(TRIM, box_pts(3, 50, 7, (6, 0, 20), bevel=1))
    p.add(GEM, ellipsoid_pts(3, 6, 6, (8, 0, 20), 8, 3))
    p.add(GRIP, box_pts(3, 4, 18, (-2.5, 0, 0)))
    M.append(m)

    return M


def build_misc():
    """Pickups that aren't gear."""
    M = []
    m = Model("Draught", display_scale=1.0)
    p = m.piece("Main")
    p.add(GEM, zring(9, 9, 10, 0) + ellipsoid_pts(10.5, 10.5, 10, (0, 0, 9), 10, 6, zmax=0.75))            # the draught itself
    p.add(METAL, zring(6.2, 6.2, 10, 15.5) + zring(3.6, 3.6, 8, 20))                                       # glass shoulder
    p.add(METAL, rod_pts((0, 0, 18), (0, 0, 27), 3.4, 3.4, 8))
    p.add(TRIM, rod_pts((0, 0, 26), (0, 0, 31), 3.9, 3.5, 8))
    p.add(TRIM, zring(4, 4, 8, 22) + zring(4, 4, 8, 23.5))
    M.append(m)

    m = Model("Key", display_scale=1.0)
    p = m.piece("Main")
    for i in range(10):
        a0, a1 = 2 * math.pi * i / 10, 2 * math.pi * (i + 1) / 10
        p.add(METAL, [(x, y, (8 + d) * math.sin(a) + 12) for x in (-1.2, 1.2) for d in (-1.6, 1.6) for a in (a0, a1) for y in ((8 + d) * math.cos(a),)])
    p.add(METAL, rod_pts((0, 0, 3), (0, 0, -28), 1.5, 1.5, 6))
    p.add(METAL, box_pts(2.4, 7, 3, (0, 3.5, -24)))
    p.add(METAL, box_pts(2.4, 5, 2.6, (0, 2.5, -18.5)))
    p.add(GEM, ellipsoid_pts(1.8, 1.8, 1.8, (0, 0, 4.5), 6, 3))
    M.append(m)

    m = Model("GoldPile", display_scale=1.0)
    p = m.piece("Main")
    coins = [(0, 0, 0), (3, 2, 2), (-2, 3, 4), (1, -2, 6), (8, -6, 0), (-7, -5, 0), (-6, 7, 0), (7, 6, 0), (0, 9, 0), (-9, 1, 2)]
    for i, (x, y, z) in enumerate(coins):
        tilt = 0 if z == 0 else (i * 13) % 20 - 10
        p.add(METAL, xform(zring(4.5, 4.5, 10, 0) + zring(4.5, 4.5, 10, 1.2), (tilt, i * 37, 0), (x, y, z + 0.6)))
    M.append(m)
    return M
