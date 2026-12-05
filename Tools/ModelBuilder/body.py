"""The adventurer (style C4, realistic proportions) and everything that can be worn on it.

About 180 cm tall, 7.5 heads. Pieces attach to the body's slots. Pivots are in the character's
visual space (capsule centre at the origin, feet at z = -92); each piece's geometry is relative to
its pivot. Arms and legs hang straight down (-Z) from shoulder and hip so the game can swing and aim
them. The hand sits ARM_REACH below the shoulder.

Roles on the body: SKIN, HAIR, CLOTH (gambeson), BODY (gambeson's darker skirt and seams), CLOTH2
(trousers), LEATHER (boots, shoulder guards, pouches), GRIP (belt, bracers, baldric), TRIM (buckle),
DARK (eyes, brows). The cloak is a separate model (ACCENT) so a backpack can replace it.
"""
import math
from meshkit import *

TORSO = (0, 0, 0)
HEAD = (0, 0, 53)
ARM_L, ARM_R = (0, -21, 50), (0, 21, 50)
LEG_L, LEG_R = (0, -9, -2), (0, 9, -2)
ARM_REACH = 57.0          # shoulder to the middle of the hand
HAND = (1.5, 0, -57)      # hand centre in arm space


def torso_rings(scale=1.0, grow=0.0):
    """The gambeson's silhouette as (rx, ry, z) rings, optionally inflated for armour worn over it."""
    rings = [(13.5, 17.5, 5), (13, 16.5, 16), (15.5, 21, 32), (12.5, 21.5, 47), (7.5, 11, 55)]
    return [(rx * scale + grow, ry * scale + grow, z) for rx, ry, z in rings]


def head_parts(h, skin=SKIN, hair=HAIR, dark=DARK, scale=1.0, hair_on=True, beard=True, hunch=0.0):
    """A realistic head on the neck pivot. Head centre ~21 cm above the pivot."""
    s = scale
    h.add(skin, limb_pts((hunch * 0.5, 0, -9), (1 + hunch, 0, 3), 5.2 * s, 4.8 * s))
    c = (1.5 * s + hunch, 0, 21 * s)
    h.add(skin, ellipsoid_pts(10 * s, 8.6 * s, 12 * s, c, 12, 7))
    h.add(skin, ellipsoid_pts(6.8 * s, 6.4 * s, 5.4 * s, (4.6 * s + hunch, 0, 13.6 * s), 10, 5))                    # jaw
    h.add(skin, [(7 * s + hunch, -4 * s, 19 * s), (7 * s + hunch, 4 * s, 19 * s), (11.4 * s + hunch, 0, 18.5 * s), (9.8 * s + hunch, 0, 15 * s), (8 * s + hunch, 0, 14 * s)])   # nose
    for y in (-1, 1):
        h.add(skin, ellipsoid_pts(1.9 * s, 1.1 * s, 3 * s, (0.2 * s + hunch, 8.4 * s * y, 20 * s), 6, 3))                   # ears
        h.add(dark, ellipsoid_pts(0.8 * s, 1.6 * s, 1.0 * s, (9.6 * s + hunch, 3.6 * s * y, 21.5 * s), 6, 3))
        h.add(hair if hair_on else skin, box_pts(1.5 * s, 5 * s, 1.4 * s, (10 * s + hunch, 3.8 * s * y, 24.2 * s), bevel=0.5))
    if hair_on:
        h.add(hair, [p for p in ellipsoid_pts(10.8 * s, 9.4 * s, 12.6 * s, (0.5 * s + hunch, 0, 22.5 * s), 14, 9) if p[2] > 26 * s or p[0] < -4 * s + hunch])
    if beard:
        h.add(hair, [p for p in ellipsoid_pts(8.4 * s, 8.4 * s, 6.5 * s, (3.5 * s + hunch, 0, 15 * s), 12, 7) if p[2] < 16 * s and p[0] > 1 * s + hunch])


def arm_parts(a, sleeve=CLOTH, bracer=GRIP, skin=SKIN, guard=LEATHER, thick=1.0):
    t = thick
    if guard is not None:
        a.add(guard, [p for p in ellipsoid_pts(9 * t, 9 * t, 7 * t, (0, 0, 1), 12, 7) if p[2] > -2])
    a.add(sleeve, limb_pts((0, 0, 0), (0, 0, -28), 5.6 * t, 4.8 * t))
    a.add(bracer, limb_pts((0, 0, -28), (1, 0, -52), 4.7 * t, 3.8 * t))
    a.add(skin, ellipsoid_pts(3.8 * t, 3 * t, 5 * t, HAND, 10, 5))
    a.add(skin, limb_pts((3, 0, -55), (4.6, 0, -59), 1.3 * t, 1.1 * t, 6, 3))


def leg_parts(l, boot=LEATHER, pants=CLOTH2, thick=1.0, cuff=True):
    t = thick
    l.add(boot, box_pts(24, 11.5 * t, 7, (6, 0, -86.5), bevel=3))
    l.add(boot, limb_pts((0, 0, -86), (0, 0, -52), 5.6 * t, 5.4 * t))
    if cuff:
        l.add(boot, zring(6.4 * t, 6.4 * t, 10, -56) + zring(6.6 * t, 6.6 * t, 10, -51))
    l.add(pants, limb_pts((0, 0, -52), (1, 0, -38), 5.2 * t, 5.4 * t))
    l.add(pants, ellipsoid_pts(5.6 * t, 5.6 * t, 5.6 * t, (1.6, 0, -38), 10, 5))
    l.add(pants, limb_pts((1, 0, -37), (0, 0, 0), 6 * t, 8.4 * t))


def build_body():
    m = Model("Adventurer", category="body")
    t = m.piece("Torso", TORSO)
    t.add(CLOTH2, ellipsoid_pts(12, 15.5, 8, (0, 0, -2), 12, 6))
    t.add(BODY, zring(15, 18.5, 16, 6) + zring(17.5, 21.5, 16, -22))                       # gambeson skirt
    t.add(CLOTH, [(rx * math.cos(a), ry * math.sin(a), z) for rx, ry, z in torso_rings() for a in [2 * math.pi * i / 28 for i in range(28)]])
    for z in (20, 26, 32, 38):                                                           # quilting seams
        k = (z - 16) / 16
        rx, ry = 13 + 2.5 * min(k, 1) + 0.6, 16.5 + 4.5 * min(k, 1) + 0.6
        t.add(BODY, zring(rx, ry, 16, z - 0.5) + zring(rx, ry, 16, z + 0.5))
    t.add(GRIP, zring(14.5, 18.5, 16, 4) + zring(14.5, 18.5, 16, 9.5))
    t.add(TRIM, box_pts(2, 6, 4.5, (15, 0, 6.8), bevel=0.8))
    for y in (-12, 11):
        t.add(LEATHER, box_pts(7, 6, 8, (10.5, y, 0.5), bevel=2))

    h = m.piece("Head", HEAD)
    head_parts(h)

    for side in (-1, 1):
        arm_parts(m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R))
        leg_parts(m.piece("LegL" if side < 0 else "LegR", LEG_L if side < 0 else LEG_R))
    return m


def build_wearables():
    M = []

    m = Model("Cloak", category="body")
    t = m.piece("Torso", TORSO)
    t.add(ACCENT, [(-11, y, 53) for y in (-20, 20)] + [(-14, y, 49) for y in (-23, 23)] + [(-27, y, -46) for y in (-30, 30)] + [(-24, y, -46) for y in (-30, 30)])
    t.add(ACCENT, zring(9.5, 15, 16, 53.5, 0) + zring(8, 12, 16, 57))
    M.append(m)

    m = Model("Helmet", display_scale=1.6)
    h = m.piece("Head", HEAD)
    h.add(METAL, ellipsoid_pts(11.6, 10.4, 13.2, (1, 0, 22), 14, 9, zmin=0.18))
    h.add(TRIM, zring(11.9, 10.7, 16, 24) + zring(11.9, 10.7, 16, 26.8))
    h.add(TRIM, box_pts(2, 2.6, 11, (12.6, 0, 20.5), bevel=0.6))                           # nasal guard
    h.add(TRIM, box_pts(20, 2.4, 3, (0, 0, 35.5), bevel=1))                                 # crest
    for s in (-1, 1):
        h.add(METAL, [(x, s * y, z) for x in (-4, 7) for y in (9.8, 11.4) for z in (12.5, 24.5)] + [(3, s * 10.2, 9.5)])
    h.add(METAL, [(x, y, z) for x in (-11.2, -9.2) for y in (-8, 8) for z in (12, 24)])
    M.append(m)

    m = Model("PlateArmour", display_scale=1.1)
    t = m.piece("Torso", TORSO)
    t.add(METAL, zring(14.6, 18.8, 16, 8) + zring(16.8, 22.4, 16, 30) + zring(13.8, 22.8, 16, 45) + zring(9, 13, 16, 54))
    t.add(TRIM, limb_pts((16.4, 0, 11), (17.4, 0, 42), 1.2, 1.2, 6, 3))
    t.add(TRIM, zring(15.2, 19.2, 16, -4) + zring(16, 20, 16, 8.5))
    t.add(METAL, zring(18.6, 22.6, 16, -18) + zring(16.4, 20.4, 16, -4))
    t.add(TRIM, zring(8.4, 9, 12, 53) + zring(7.6, 8.2, 12, 59))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add(METAL, ellipsoid_pts(10, 10.4, 8.4, (0, side * 1.5, 2), 12, 7, zmin=-0.25))
        a.add(TRIM, zring(9.6, 10, 12, -7) + zring(8.8, 9.2, 12, -2))
        a.add(METAL, limb_pts((0.2, 0, -29), (1, 0, -50), 5.2, 4.5))
    M.append(m)

    m = Model("ChainArmour", display_scale=1.1)
    t = m.piece("Torso", TORSO)
    t.add(METAL, zring(18.4, 22.2, 16, -24) + zring(15, 18.8, 16, 5) + zring(16.4, 22, 16, 32) + zring(13.4, 22.4, 16, 47) + zring(8.8, 12.4, 16, 55))
    t.add(TRIM, zring(18.8, 22.6, 16, -25) + zring(18.8, 22.6, 16, -21))
    t.add(GRIP, zring(15.8, 19.6, 16, 4) + zring(15.8, 19.6, 16, 9.5))
    t.add(TRIM, zring(8.6, 9.2, 12, 54) + zring(7.8, 8.4, 12, 59))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add(METAL, ellipsoid_pts(7.2, 7.2, 7.2, (0, 0, 0), 10, 5))
        a.add(METAL, limb_pts((0, 0, 1), (0, 0, -30), 6.4, 5.6))
    M.append(m)

    m = Model("PlateLegs", display_scale=1.1)
    for side in (-1, 1):
        l = m.piece("LegL" if side < 0 else "LegR", LEG_L if side < 0 else LEG_R)
        l.add(METAL, limb_pts((0, 0, -2), (0.6, 0, -36), 8.9, 6.9))
        l.add(TRIM, ellipsoid_pts(5, 6, 5, (5.8, 0, -38), 10, 5))
        l.add(METAL, limb_pts((0, 0, -43), (0, 0, -70), 6.8, 6.3))
    M.append(m)

    m = Model("Boots", display_scale=1.4)
    for side in (-1, 1):
        l = m.piece("LegL" if side < 0 else "LegR", LEG_L if side < 0 else LEG_R)
        l.add(METAL, limb_pts((0, 0, -85), (0, 0, -50), 6.4, 6.2) + box_pts(26, 13, 8.4, (6.5, 0, -86.6), bevel=3))
        l.add(TRIM, zring(7, 7, 12, -52) + zring(7, 7, 12, -47.5))
        l.add(TRIM, box_pts(27, 13.6, 1.8, (6.5, 0, -90.6), bevel=0.6))
    M.append(m)

    m = Model("Gloves", display_scale=1.8)
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add(TRIM, rod_pts((0.8, 0, -44), (1.4, 0, -53), 4.6, 5.8, 10))
        a.add(METAL, ellipsoid_pts(4.6, 3.8, 6, (1.6, 0, -58), 10, 5))
        a.add(TRIM, box_pts(2.2, 7.2, 2, (5.8, 0, -57.5), bevel=0.6))
    M.append(m)

    m = Model("Ring", display_scale=1.0)
    r = m.piece("Main")
    for i in range(16):
        a0, a1 = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16
        r.add(METAL, [(x, (7 + d) * math.cos(a), (7 + d) * math.sin(a)) for x in (-1.6, 1.6) for d in (-1.3, 1.3) for a in (a0, a1)])
    r.add(METAL, [(x, y, 7.6) for x in (-2.2, 2.2) for y in (-2.2, 2.2)] + [(0, 0, 9.4)])
    r.add(GEM, ellipsoid_pts(2.6, 2.6, 2.6, (0, 0, 10.5), 8, 4))
    M.append(m)

    m = Model("Necklace", display_scale=1.4)
    t = m.piece("Torso", TORSO)
    pts = []
    for i in range(20):
        a = 2 * math.pi * i / 20
        front = max(0.0, math.cos(a))
        pts.append((10 * math.cos(a), 12 * math.sin(a), 53 - 9 * front ** 2))
    for i in range(20):
        t.add(METAL, rod_pts(pts[i], pts[(i + 1) % 20], 0.8, 0.8, 4))
    t.add(METAL, [(14, -2.6, 45), (14, 2.6, 45), (14.4, 0, 47.5), (14.4, 0, 39), (15.5, 0, 43), (13, 0, 43)])
    t.add(GEM, ellipsoid_pts(1.6, 2.2, 3, (15.4, 0, 43), 6, 3))
    M.append(m)

    m = Model("Bracelet", display_scale=2.2)
    a = m.piece("ArmL", ARM_L)
    for i in range(16):
        a0, a1 = 2 * math.pi * i / 16, 2 * math.pi * (i + 1) / 16
        a.add(METAL, [(0.9 + (4.7 + d) * math.cos(t_), (4.7 + d) * math.sin(t_), z) for z in (-46.8, -49.2) for d in (-0.9, 0.9) for t_ in (a0, a1)])
    a.add(GEM, ellipsoid_pts(1.6, 1.6, 1.8, (6.4, 0, -48), 6, 3))
    M.append(m)

    m = Model("Backpack", display_scale=1.3)
    t = m.piece("Torso", TORSO)
    t.add(METAL, box_pts(18, 30, 34, (-23, 0, 30), bevel=4))
    t.add(TRIM, box_pts(19.5, 31, 9, (-22.5, 0, 43.5), bevel=2.5))
    t.add(TRIM, box_pts(5, 18, 13, (-33.5, 0, 23), bevel=2))
    t.add(GRIP, box_pts(2, 4, 3, (-33.8, 0, 37), bevel=0.5))
    t.add(WOOD, limb_pts((-22, -18, 52), (-22, 18, 52), 6.2, 6.2))
    for s in (-1, 1):
        t.add(GRIP, limb_pts((-13, s * 10, 50), (9, s * 10, 54), 1.2, 1.2, 6, 3))
        t.add(GRIP, limb_pts((9, s * 10, 54), (15.6, s * 10, 18), 1.2, 1.2, 6, 3))
    M.append(m)

    # Townsfolk extras.
    m = Model("TownHat", category="body")
    h = m.piece("Head", HEAD)
    h.add(ACCENT, zring(19, 19, 16, 30.5) + zring(18.5, 18.5, 16, 32.5))
    h.add(ACCENT, zring(11, 11, 14, 32) + zring(9, 9, 14, 45))
    h.add(DARK, zring(11.2, 11.2, 14, 33) + zring(10.9, 10.9, 14, 36))
    M.append(m)

    m = Model("Apron", category="body")
    t = m.piece("Torso", TORSO)
    t.add(GRIP, [(x, y, z) for x in (15.4, 17.6) for y in (-12, 12) for z in (-20, 30)] + [(x, y, 44) for x in (14.2, 16) for y in (-8, 8)])
    M.append(m)
    return M
