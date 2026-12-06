"""Monsters and bosses.

Each model is authored at a reference capsule (ref_radius, ref_half_height) with the capsule centre
at the origin, and the game scales it to the real capsule. Colours come from the enemy's data:
BODY = its colour, ACCENT = its accent, EYE = a glow. Animated parts are separate pieces:
Head, ArmL/ArmR, LegL/LegR, Leg0..Leg7, WingL/WingR, Tail, Lid.
"""
import math
import random
from meshkit import *
from body import TORSO, HEAD, ARM_L, ARM_R, LEG_L, LEG_R, HAND, torso_rings, head_parts, arm_parts, leg_parts


def rock_pts(c, r, n=14, seed=0, squash=(1, 1, 1)):
    rng = random.Random(seed)
    pts = []
    for _ in range(n):
        z = rng.uniform(-1, 1)
        a = rng.uniform(0, 2 * math.pi)
        k = math.sqrt(1 - z * z)
        f = rng.uniform(0.88, 1.0)
        pts.append((c[0] + r * squash[0] * k * math.cos(a) * f, c[1] + r * squash[1] * k * math.sin(a) * f, c[2] + r * squash[2] * z * f))
    return pts


def arc(p, role, centre, rx, ry, z, a0, a1, segs, r):
    """A curved rod (ribs, horns) around centre in a horizontal plane."""
    prev = None
    for i in range(segs + 1):
        a = a0 + (a1 - a0) * i / segs
        pt = (centre[0] + rx * math.cos(a), centre[1] + ry * math.sin(a), z)
        if prev:
            p.add(role, limb_pts(prev, pt, r, r, 5))
        prev = pt


def biped(m, skin=BODY, shirt=ACCENT, pants=DARK, feet=None, head_scale=1.0, hunch=0.0, thin=1.0, hair=None, beard=False):
    """A humanoid on the adventurer's realistic frame (feet at -92). Returns (torso, head, arms, legs)."""
    feet = pants if feet is None else feet
    t = m.piece("Body", TORSO)
    t.add(pants, ellipsoid_pts(12 * thin, 15.5 * thin, 8, (0, 0, -2), 12, 6))
    rings = torso_rings(thin)
    t.add(shirt, [(rx * math.cos(a) + hunch * max(0, z - 20) / 35, ry * math.sin(a), z) for rx, ry, z in rings for a in [2 * math.pi * i / 24 for i in range(24)]])
    h = m.piece("Head", (HEAD[0] + hunch * 1.4, 0, HEAD[2] - hunch * 0.6))
    head_parts(h, skin, hair if hair is not None else skin, DARK, head_scale, hair_on=hair is not None, beard=beard, hunch=hunch * 0.3)
    arms, legs = [], []
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        arm_parts(a, sleeve=shirt, bracer=skin, skin=skin, guard=None, thick=thin)
        arms.append(a)
        l = m.piece("LegL" if side < 0 else "LegR", LEG_L if side < 0 else LEG_R)
        leg_parts(l, boot=feet, pants=pants, thick=thin, cuff=False)
        legs.append(l)
    return t, h, arms, legs


def eyes(h, x, y, z, r, role=EYE, socket=None):
    for s in (1, -1):
        if socket is not None:
            h.add(socket, ellipsoid_pts(r * 0.6, r * 1.5, r * 1.5, (x - r * 0.3, s * y, z), 6, 3))
        h.add(role, ellipsoid_pts(r * 0.7, r, r, (x, s * y, z), 6, 3))


# ---------------------------------------------------------------------------------------------------
def zombie():
    m = Model("Zombie", 38, 92, category="enemy")
    t, h, arms, legs = biped(m, BODY, ACCENT, DARK, BODY, hunch=5, hair=HAIR)
    for i in range(9):  # ragged hem
        a = 2 * math.pi * i / 9
        t.add(ACCENT, [(13.4 * math.cos(a), 17.4 * math.sin(a), 6), (13 * math.cos(a + 0.3), 17 * math.sin(a + 0.3), 6),
                       (13.2 * math.cos(a + 0.15), 17.2 * math.sin(a + 0.15), -4 - (i % 3) * 3), (12 * math.cos(a + 0.15), 16 * math.sin(a + 0.15), 6)])
    t.add(BODY, ellipsoid_pts(4, 6, 5, (14.6, 7, 28), 8, 4))       # flesh through a tear
    t.add(BONE, limb_pts((14, -6, 36), (15, -2, 33), 0.9, 0.9, 6, 3))
    hx = 1.5 + 5 * 0.3
    for y in (-1, 1):
        h.add(EYE, ellipsoid_pts(0.7, 1.4, 1.2, (10.3 + hx - 1.5, 3.6 * y, 21.5), 6, 3))
    h.add(DARK, box_pts(2, 6.5, 2.4, (10.6 + hx - 1.5, 0, 12.5), bevel=0.6))
    return m


def skeleton():
    m = Model("Skeleton", 38, 92, category="enemy")
    t = m.piece("Body", TORSO)
    t.add(BODY, [(x, y, z) for x in (-6, 6) for y in (-14, 14) for z in (-4, 4)] + [(0, 0, -8), (3, 0, 7)])            # pelvis
    t.add(ACCENT, zring(8.5, 15.5, 14, 7) + zring(9.5, 16.5, 14, 0))                                                    # rag belt
    t.add(ACCENT, [(x, y, z) for x in (8.6, 10.2) for y in (-7, 7) for z in (-22, 4)])
    t.add(ACCENT, [(x, y, z) for x in (-9.6, -8) for y in (-7, 7) for z in (-24, 4)])
    for i in range(16):
        t.add(BODY, box_pts(4.4, 5, 2.4, (-5, 0, 6 + i * 2.9), bevel=0.8))
    for i in range(7):
        z = 21 + i * 4.2
        w = 13 + 3 * math.sin(math.pi * (i + 1) / 8)
        pts = [(-5 + 12 * math.cos(tt), w * math.sin(tt), z - 2.5 * math.cos(tt)) for tt in [-2.6 + 5.2 * k / 10 for k in range(11)]]
        for pa, pb in zip(pts[:-1], pts[1:]):
            t.add(BODY, limb_pts(pa, pb, 0.9, 0.9, 6, 3))
    t.add(BODY, box_pts(2.5, 4, 20, (8, 0, 36), bevel=1))
    for side in (-1, 1):
        t.add(BODY, limb_pts((4, 0, 51), (-3, side * 18, 53), 1.4, 1.4, 6, 3))
        t.add(BODY, [(-6, side * 10, 52), (-9, side * 18, 51), (-7, side * 12, 34), (-9, side * 15, 40)])
    h = m.piece("Head", HEAD)
    h.add(BODY, limb_pts((-5, 0, -8), (-4, 0, 1), 1.8, 1.8, 6, 3))
    h.add(BODY, ellipsoid_pts(11, 9.2, 11, (0, 0, 21), 12, 7))
    h.add(BODY, [(x, y, z) for x in (3, 9.5) for y in (-6, 6) for z in (11, 17)])
    h.add(BODY, [(x, y, z) for x in (1, 9) for y in (-5.4, 5.4) for z in (5, 10)] + [(9.5, 0, 4)])
    for y in (-1, 1):
        h.add(BODY, ellipsoid_pts(3, 2.5, 2, (7, 6.8 * y, 15.5), 8, 4))
        h.add(DARK, ellipsoid_pts(1.6, 2.8, 2.6, (8.8, 3.9 * y, 20), 8, 4))
        h.add(EYE, ellipsoid_pts(0.8, 0.8, 0.8, (9.6, 3.7 * y, 19.8), 6, 3))
    h.add(DARK, [(10, -1.2, 13.5), (10, 1.2, 13.5), (10.4, 0, 16.5), (9.4, 0, 13.5)])
    for i in range(6):
        h.add(BONE, box_pts(1.2, 1.4, 1.8, (9.8, -3.2 + i * 1.3, 10.4), bevel=0.3))
    h.add(METAL, [pp for pp in ellipsoid_pts(12, 10.2, 12, (0, 0, 22), 12, 7) if pp[2] > 22.5])                       # rusted cap
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add(BODY, ellipsoid_pts(3, 3, 3, (0, 0, 0), 8, 4))
        a.add(BODY, limb_pts((0, 0, -1), (1, 0, -28), 1.8, 1.5, 8, 3))
        a.add(BODY, ellipsoid_pts(2.2, 2.2, 2.2, (1, 0, -29), 8, 4))
        a.add(BODY, limb_pts((1, 0, -30), (1.6, 0, -52), 1.3, 1.1, 8, 3))
        a.add(BONE, limb_pts((-0.4, side * 1.4, -30), (0.4, side * 1.4, -52), 0.9, 0.8, 6, 3))
        a.add(BODY, box_pts(6, 3, 8, (2, 0, -57), bevel=1.2))
        l = m.piece("LegL" if side < 0 else "LegR", LEG_L if side < 0 else LEG_R)
        l.add(BODY, ellipsoid_pts(3.2, 3.2, 3.2, (0, 0, 0), 8, 4))
        l.add(BODY, limb_pts((0, 0, -2), (0, 0, -38), 2.6, 2.1, 8, 3))
        l.add(BODY, ellipsoid_pts(3.3, 3.3, 3.3, (0.6, 0, -40), 8, 4))
        l.add(BODY, limb_pts((0, 0, -43), (0, 0, -84), 1.9, 1.6, 8, 3))
        l.add(BONE, limb_pts((-1.6, side * 1, -45), (-1.4, side * 1, -82), 1.2, 1.1, 6, 3))
        l.add(BODY, box_pts(18, 7, 5, (5, 0, -89.5), bevel=2))
    return m


def _ooze_surface(n_around=72, n_down=48, seed=7):
    """One continuous, sagging surface of ooze (pivot-relative triangles, base at z=0).

    A lathe profile (dome -> low bulge -> spreading skirt) displaced by lumps on top,
    thick runs down the sides, puddle lobes at the rim and a pseudopod reaching forward."""
    rng = random.Random(seed)
    prof = np.array([(0, 56), (13, 55), (25, 51), (35, 43), (42, 33), (46, 22), (46, 13),
                     (48, 7), (52, 3.5), (55, 1.5), (57, 0.4)], float)
    seg = np.r_[0, np.cumsum(np.linalg.norm(np.diff(prof, axis=0), axis=1))]
    s_ctrl = seg / seg[-1]
    from scipy.interpolate import CubicSpline
    prof_r = CubicSpline(s_ctrl, prof[:, 0], bc_type=((1, 0), 'natural'))
    prof_z = CubicSpline(s_ctrl, prof[:, 1], bc_type=((1, 0), 'natural'))
    lumps = [(rng.uniform(0, 2 * math.pi), rng.uniform(0.12, 0.4), rng.uniform(4, 7), rng.uniform(0.35, 0.6), rng.uniform(0.08, 0.14))
             for _ in range(9)]
    runs = [(2 * math.pi * i / 7 + 0.5 + rng.uniform(-0.25, 0.25), rng.uniform(0.3, 0.45), rng.uniform(7, 10), rng.uniform(0.09, 0.13))
            for i in range(7)]
    lobes = [(rng.uniform(0, 2 * math.pi), rng.uniform(4, 8), rng.uniform(0.2, 0.35)) for _ in range(6)]

    def wrap(d):
        return (d + math.pi) % (2 * math.pi) - math.pi

    def point(th, t):
        r = float(prof_r(t)); z = float(prof_z(t))
        dr = (0.05 * math.sin(3 * th + 1) + 0.035 * math.sin(5 * th + 2.3)) * r
        dz = 0.0
        for a, tc, amp, wa, wt in lumps:            # soft lumps settling on top
            g = math.exp(-(wrap(th - a) / wa) ** 2 - ((t - tc) / wt) ** 2)
            fade = min(1.0, t / 0.18)
            dz += amp * g * (1 - t) * fade; dr += amp * 0.5 * g * fade
        for a, t0, amp, wa in runs:                  # runs sagging down the sides, fattening as they go
            if t > t0:
                k = min(1.0, (t - t0) / (0.86 - t0)) if t < 0.86 else max(0.0, 1 - (t - 0.86) / 0.14 * 0.4)
                dr += amp * k * math.exp(-(wrap(th - a) / (wa * (0.6 + 0.6 * k))) ** 2)
        if t > 0.7:                                  # uneven puddle lobes
            k = (t - 0.7) / 0.3
            for a, amp, wa in lobes:
                dr += amp * k * k * math.exp(-(wrap(th - a) / wa) ** 2)
        if t > 0.45:                                 # pseudopod oozing forward (+X)
            k = math.sin(min(1.0, (t - 0.45) / 0.45) * math.pi * 0.5)
            dr += 12 * k * math.exp(-(wrap(th) / 0.3) ** 2)
            dz += 3 * k * (1 - t) * math.exp(-(wrap(th) / 0.3) ** 2)
        r = max(0.0, r + dr) if t > 0 else 0.0
        return (r * math.cos(th), r * math.sin(th), max(0.25, z + dz))

    ths = [2 * math.pi * i / n_around for i in range(n_around)]
    ts = [(j / n_down) for j in range(n_down + 1)]
    grid = [[point(th, t) for th in ths] for t in ts]
    top = point(0, 0)
    tris = []
    for j in range(n_down):
        for i in range(n_around):
            i2 = (i + 1) % n_around
            a, b2, c, d = grid[j][i], grid[j][i2], grid[j + 1][i], grid[j + 1][i2]
            if j == 0:
                tris.append((top, c, d))
            else:
                tris.append((a, c, d)); tris.append((a, d, b2))
    base = (0.0, 0.0, 0.25)
    for i in range(n_around):                        # flat underside
        tris.append((base, grid[-1][(i + 1) % n_around], grid[-1][i]))
    return tris


def slime():
    """A faceless mound of ooze: one sagging, dripping surface spreading into a puddle."""
    m = Model("Slime", 50, 60, category="enemy")
    b = m.piece("Body", (0, 0, -60))
    b.sections.setdefault(BODY, []).extend(_ooze_surface())
    # Half-digested remains poking out.
    b.add(BONE, limb_pts((12, 18, 42), (21, 28, 53), 1.8, 1.4, 6, 3))
    b.add(BONE, ellipsoid_pts(2.6, 2.6, 2.6, (21.5, 28.5, 54), 6, 3))
    b.add(BONE, limb_pts((-24, -20, 40), (-34, -28, 35), 1.5, 1.2, 6, 3))
    return m


def rat():
    m = Model("Rat", 35, 55, category="enemy")
    b = m.piece("Body", (0, 0, -20))
    b.add(BODY, ellipsoid_pts(36, 22, 19, (-4, 0, 0), 10, 6))
    b.add(BODY, ellipsoid_pts(16, 18, 17, (20, 0, 3), 8, 4))
    h = m.piece("Head", (30, 0, -14))
    h.add(BODY, ellipsoid_pts(14, 12, 11, (6, 0, 2), 8, 5) + [(34, 0, -4), (30, -4, -2), (30, 4, -2)])
    h.add(ACCENT, ellipsoid_pts(2.6, 2.6, 2.6, (34, 0, -3), 6, 3))
    eyes(h, 15, 6.5, 6, 2.2, EYE)
    for s in (1, -1):
        h.add(ACCENT, ellipsoid_pts(2, 6.5, 7.5, (2, s * 9.5, 14), 6, 3))
        h.add(BONE, box_pts(1.5, 1.6, 4, (31, s * 1.2, -8)))
    for name, x, y in (("Leg0", 18, -13), ("Leg1", 18, 13), ("Leg2", -24, -14), ("Leg3", -24, 14)):
        l = m.piece(name, (x, y, -26))
        l.add(BODY, limb_pts((0, 0, 4), (2, 0, -24), 5.5, 3.6, 6))
        l.add(ACCENT, ellipsoid_pts(5.2, 3.4, 2.6, (4, 0, -27), 8, 4))
    tl = m.piece("Tail", (-38, 0, -22))
    prev = (0, 0, 0)
    for i in range(1, 7):
        pt = (-9 * i, 4 * math.sin(i * 0.9), -2 * i + 1.2 * i * i * 0.3)
        tl.add(ACCENT, limb_pts(prev, pt, 3 - i * 0.35, 3 - (i + 1) * 0.35, 5))
        prev = pt
    return m


def wing(p, side, span, chord, role_skin, role_bone, lift=8.0):
    """A bat/imp wing reaching out to -Y (left) or +Y (right) from the pivot, tips raised by lift."""
    s = side
    tips = [(12, s * span * 0.5, lift), (0, s * span, lift * 0.8), (-chord * 0.6, s * span * 0.82, lift * 0.3), (-chord, s * span * 0.38, -lift * 0.2)]
    for tip in tips:
        p.add(role_bone, limb_pts((0, 0, 0), tip, 1.3, 0.6, 4))
    for a, b in zip(tips[:-1], tips[1:]):
        # Each membrane panel is a thin wedge between two fingers, scalloped toward the trailing edge.
        mid = ((a[0] + b[0]) * 0.42, (a[1] + b[1]) * 0.42, (a[2] + b[2]) * 0.42)
        p.add(role_skin, [(0, 0, 0.7), (0, 0, -0.7), (a[0], a[1], a[2] + 0.5), (a[0], a[1], a[2] - 0.5),
                          (b[0], b[1], b[2] + 0.5), (b[0], b[1], b[2] - 0.5), (mid[0], mid[1], mid[2] + 0.5)])


def bat():
    m = Model("Bat", 30, 90, category="enemy")
    b = m.piece("Body", (0, 0, 27))
    b.add(BODY, ellipsoid_pts(13, 12, 17, (0, 0, 0), 8, 5))
    b.add(BODY, ellipsoid_pts(10, 10, 9, (6, 0, 16), 8, 4))
    for s in (1, -1):
        b.add(BODY, [(4, s * 3, 22), (8, s * 6, 22), (2, s * 8, 22), (4, s * 7, 34)])
        b.add(BODY, limb_pts((-2, s * 4, -14), (-3, s * 5, -24), 1.4, 1.0, 4))
    eyes(b, 14.5, 3.6, 17, 1.6, EYE)
    for s in (1, -1):
        b.add(BONE, cone_pts((14.5, s * 1.6, 11.5), (15, s * 1.6, 7.5), 0.9, 4))
    for side in (-1, 1):
        w = m.piece("WingL" if side < 0 else "WingR", (0, side * 9, 33))
        wing(w, side, 48, 34, ACCENT, BODY)
    return m


def spider():
    m = Model("Spider", 55, 60, category="enemy")
    b = m.piece("Body", (0, 0, -24))
    b.add(BODY, ellipsoid_pts(22, 20, 14, (12, 0, 0), 10, 5))
    b.add(BODY, ellipsoid_pts(34, 30, 26, (-28, 0, 12), 10, 6))
    b.add(ACCENT, [(x, y, z) for x, y, z in ellipsoid_pts(26, 8, 4, (-28, 0, 36.5), 8, 3)])
    b.add(ACCENT, ellipsoid_pts(6, 12, 3, (-24, 0, 37.6), 6, 3))
    for i, (x, y, z, r) in enumerate([(32, 5, 5, 2.6), (32, -5, 5, 2.6), (31, 10, 7, 1.8), (31, -10, 7, 1.8), (30, 3, 10, 1.6), (30, -3, 10, 1.6)]):
        b.add(EYE, ellipsoid_pts(r, r, r, (x, y, z), 6, 3))
    for s in (1, -1):
        b.add(DARK, cone_pts((32, s * 4, -3), (36, s * 3, -14), 2.6, 5))
    for i in range(8):
        side = -1 if i % 2 == 0 else 1
        k = i // 2
        yaw = (55 - k * 35) * side
        l = m.piece(f"Leg{i}", (16 - k * 6, side * 14, -24))
        knee = xform([(0, side * 42, 22)], (0, -yaw * side * 0, 0))[0]
        knee = (34 * math.sin(math.radians(yaw * side)) * 1.0, side * 34 * math.cos(math.radians(yaw)), 22)
        foot = (knee[0] * 1.55, knee[1] * 1.55, -36)
        l.add(BODY, limb_pts((0, 0, 0), knee, 3.6, 2.8, 5))
        l.add(BODY, ellipsoid_pts(3.4, 3.4, 3.4, knee, 6, 3))
        l.add(BODY, limb_pts(knee, foot, 2.8, 1.3, 5))
    return m


def goblin():
    m = Model("Goblin", 38, 92, category="enemy")
    hs = 1.35
    t, h, arms, legs = biped(m, BODY, ACCENT, BODY, DARK, head_scale=hs, hunch=3, thin=0.88)
    t.add(DARK, zring(12, 15.5, 14, 4) + zring(12, 15.5, 14, 9))
    t.add(ACCENT, [(x, y, z) for x in (10, 13) for y in (-8, 8) for z in (-22, 6)])          # loincloth
    hx = 3 * 0.3
    for y in (-1, 1):
        h.add(BODY, [(0.2 * hs + hx, 8.4 * hs * y, 23 * hs), (-3 * hs + hx, 8.4 * hs * y, 19 * hs), (2 * hs + hx, 8.8 * hs * y, 18 * hs), (-9 * hs + hx, 22 * hs * y, 28 * hs)])   # ears
        h.add(EYE, ellipsoid_pts(1.0, 1.8, 1.5, (10.4 * hs + hx, 3.8 * hs * y, 21.6 * hs), 6, 3))
        h.add(BONE, cone_pts((10.4 * hs + hx, 3 * hs * y, 13.6 * hs), (11 * hs + hx, 3.1 * hs * y, 16.4 * hs), 0.9, 4))
    h.add(BODY, [(9 * hs + hx, -2.2, 21 * hs), (9 * hs + hx, 2.2, 21 * hs), (9 * hs + hx, 0, 16.6 * hs), (17.6 * hs + hx, 0, 17 * hs)])        # long nose
    h.add(DARK, box_pts(2, 8, 2.2, (10.8 * hs + hx, 0, 13 * hs), bevel=0.5))
    return m


def cultist():
    m = Model("Cultist", 38, 92, category="enemy")
    t = m.piece("Body", TORSO)
    t.add(BODY, zring(24, 24, 16, -89) + zring(16, 19.5, 16, 6) + zring(14, 21.5, 16, 45) + zring(9, 14, 16, 55))
    t.add(ACCENT, zring(24.4, 24.4, 16, -89.5) + zring(23.4, 23.4, 16, -84))
    t.add(ACCENT, [(x, y, z) for x in (14.6, 21.6) for y in (-3, 3) for z in (-84, 6)] + [(x, y, 44) for x in (13.8, 15) for y in (-3, 3)])
    t.add(ACCENT, zring(16.6, 20.2, 16, 6) + zring(16.6, 20.2, 16, 9.5))
    h = m.piece("Head", HEAD)
    h.add(BODY, limb_pts((0, 0, -8), (1, 0, 3), 5.4, 5, 8, 3))
    h.add(BODY, ellipsoid_pts(15, 14, 17, (-1, 0, 21), 12, 7) + [(-6, 0, 43), (-18, 0, 27)])
    h.add(DARK, ellipsoid_pts(4, 9, 11, (12.6, 0, 20), 10, 5))
    eyes(h, 15.6, 3.4, 22, 1.4, EYE)
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", ARM_L if side < 0 else ARM_R)
        a.add(BODY, ellipsoid_pts(7, 7, 7, (0, 0, 0), 10, 5))
        a.add(BODY, zring(6, 6, 12, -2) + zring(10, 10, 12, -48))
        a.add(ACCENT, zring(10.3, 10.3, 12, -48.5) + zring(9.9, 9.9, 12, -45))
        a.add(BONE, ellipsoid_pts(3.6, 3, 5, HAND, 8, 4))
    return m


def golem():
    m = Model("Golem", 85, 170, category="enemy")
    b = m.piece("Body", (0, 0, -30))
    b.add(BODY, rock_pts((0, 0, 48), 74, 24, 1, (0.85, 1.05, 0.95)))
    b.add(BODY, rock_pts((-6, 0, -12), 56, 18, 2, (0.9, 1.1, 0.75)))
    for i, (x, y, z) in enumerate([(48, 18, 70), (52, -22, 40), (46, 8, 18), (-30, 40, 90), (-35, -30, 80)]):
        b.add(BODY, rock_pts((x, y, z), 18, 10, 10 + i))
    b.add(ACCENT, [(52, y, z) for y in (-10, 10) for z in (48, 62)] + [(60, 0, 55), (49, 0, 44), (49, 0, 66)])
    for (y, z) in ((24, 30), (-28, 66), (8, 86)):
        b.add(ACCENT, [(55, y + dy, z + dz) for dy in (-1.4, 1.4) for dz in (-9, 9)] + [(51, y, z)])
    h = m.piece("Head", (24, 0, 94))
    h.add(BODY, rock_pts((4, 0, 14), 26, 14, 5, (1.0, 1.0, 0.8)))
    for s in (1, -1):
        h.add(ACCENT, [(x, s * y, z) for x in (25, 28) for y in (6, 13) for z in (16, 20)])
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 74, 82))
        a.add(BODY, rock_pts((0, side * 4, -10), 34, 14, 20 + side))
        a.add(BODY, rock_pts((4, side * 6, -58), 30, 14, 30 + side, (0.9, 0.9, 1.3)))
        a.add(BODY, rock_pts((10, side * 6, -108), 36, 16, 40 + side))
        l = m.piece("LegL" if side < 0 else "LegR", (0, side * 34, -60))
        l.add(BODY, rock_pts((0, 0, -26), 36, 14, 50 + side, (1, 1, 1.25)))
        l.add(BODY, rock_pts((10, 0, -88), 34, 14, 60 + side, (1.4, 1.1, 0.75)))
    return m


def wraith():
    m = Model("Wraith", 40, 92, category="enemy")
    b = m.piece("Body", (0, 0, 0))
    b.add(BODY, zring(14, 22, 10, 42) + zring(24, 28, 10, 0) + zring(26, 26, 10, -40))
    for i in range(9):
        a = 2 * math.pi * i / 9
        r = 22
        b.add(BODY, [(r * math.cos(a), r * math.sin(a), -38), (r * math.cos(a + 0.5), r * math.sin(a + 0.5), -38),
                     (18 * math.cos(a + 0.25), 18 * math.sin(a + 0.25), -36), ((r + 4) * math.cos(a + 0.25), (r + 4) * math.sin(a + 0.25), -80 - (i % 3) * 8)])
    b.add(ACCENT, zring(14.6, 22.6, 10, 40) + zring(16, 24, 10, 30))
    h = m.piece("Head", (0, 0, 46))
    h.add(BODY, ellipsoid_pts(15, 14, 17, (-1, 0, 13), 10, 6) + [(-8, 0, 34), (-20, 0, 16)])
    h.add(DARK, ellipsoid_pts(4, 9.5, 11, (12.4, 0, 12), 8, 4))
    eyes(h, 15.4, 3.6, 14, 1.8, EYE)
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 22, 36))
        a.add(BODY, zring(6, 6, 8, 2) + zring(11, 11, 8, -34))
        for k in range(3):
            a.add(ACCENT, cone_pts((3, side * (k - 1) * 3, -34), (8, side * (k - 1) * 4, -50), 1.6, 4))
    return m


def mushroom():
    m = Model("Mushroom", 60, 100, category="enemy")
    b = m.piece("Body", (0, 0, -100))
    b.add(ACCENT, zring(30, 30, 10, 2) + zring(36, 36, 10, 55) + zring(28, 28, 10, 115))
    eyes(b, 35, 11, 78, 3.6, DARK)
    b.add(DARK, [(x, y, z) for x in (33, 36) for y in (-9, 9) for z in (58, 62)] + [(35, 0, 55)])
    h = m.piece("Head", (0, 0, 8))
    h.add(BODY, ellipsoid_pts(72, 72, 52, (0, 0, 2), 14, 8, zmin=-0.05))
    h.add(ACCENT, zring(68, 68, 14, -2) + zring(26, 26, 10, -10))
    rng = random.Random(4)
    for i in range(9):
        a = rng.uniform(0, 2 * math.pi)
        el = rng.uniform(0.25, 1.1)
        n = (math.cos(el) * math.cos(a), math.cos(el) * math.sin(a), math.sin(el))
        c = (72 * n[0], 72 * n[1], 2 + 52 * n[2])
        rr = rng.uniform(7, 11)
        h.add(BONE, [(c[0] + n[0] * d + u, c[1] + n[1] * d + v, c[2] + n[2] * d + w)
                     for d in (-1.5, 2.5) for (u, v, w) in [(rr, 0, 0), (-rr, 0, 0), (0, rr, 0), (0, -rr, 0), (0, 0, rr * 0.7), (0, 0, -rr * 0.7)]])
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 34, -30))
        a.add(ACCENT, limb_pts((0, 0, 0), (6, side * 10, -34), 8, 6.5, 6))
        a.add(ACCENT, ellipsoid_pts(10, 10, 10, (8, side * 12, -40), 6, 3))
        l = m.piece("LegL" if side < 0 else "LegR", (0, side * 16, -78))
        l.add(ACCENT, limb_pts((0, 0, 0), (0, 0, -14), 11, 12, 6))
        l.add(ACCENT, ellipsoid_pts(14, 10, 5.5, (5, 0, -17), 10, 5))
    return m


def imp():
    m = Model("Imp", 30, 90, category="enemy")
    b = m.piece("Body", (0, 0, 22))
    b.add(BODY, ellipsoid_pts(10, 11, 14, (0, 0, 0), 8, 5))
    h = m.piece("Head", (2, 0, 38))
    h.add(BODY, ellipsoid_pts(9, 8.5, 9, (2, 0, 4), 8, 5))
    for s in (1, -1):
        prev = (0, s * 5, 10)
        for i, pt in enumerate([(-2, s * 8, 15), (-6, s * 10, 18), (-11, s * 10, 18)]):
            h.add(ACCENT, limb_pts(prev, pt, 1.9 - i * 0.5, 1.4 - i * 0.45, 4))
            prev = pt
        h.add(BODY, [(0, s * 7.5, 6), (-2, s * 8, 3), (2, s * 8, 3), (-4, s * 14, 9)])
    eyes(h, 9.8, 3.3, 6, 1.7, EYE)
    h.add(DARK, [(x, y, z) for x in (9, 10.6) for y in (-4, 4) for z in (0, 1.4)] + [(10, 0, -0.8)])
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 11, 32))
        a.add(BODY, limb_pts((0, 0, 0), (2, 0, -20), 2.6, 2, 5))
        for k in (-1, 0, 1):
            a.add(ACCENT, cone_pts((2.5, k * 1.5, -20), (5, k * 2, -25), 1, 3))
        l = m.piece("LegL" if side < 0 else "LegR", (0, side * 6, 10))
        l.add(BODY, limb_pts((0, 0, 0), (3, 0, -12), 3.4, 2.6, 5))
        l.add(BODY, limb_pts((3, 0, -12), (-1, 0, -22), 2.6, 2, 5))
        l.add(ACCENT, ellipsoid_pts(3.4, 2.2, 1.8, (0.5, 0, -24), 8, 4))
        w = m.piece("WingL" if side < 0 else "WingR", (-7, side * 7, 30))
        wing(w, side, 34, 24, ACCENT, BODY, 6)
    tl = m.piece("Tail", (-9, 0, 12))
    prev = (0, 0, 0)
    for i in range(1, 6):
        pt = (-6 * i, 0, -5 * math.sin(i * 0.7) - i * 1.5)
        tl.add(BODY, limb_pts(prev, pt, 1.6, 1.4, 4))
        prev = pt
    tl.add(ACCENT, [(prev[0], 0, prev[2] + 1), (prev[0] - 8, 0, prev[2]), (prev[0] - 3, -4, prev[2]), (prev[0] - 3, 4, prev[2]), (prev[0] - 3, 0, prev[2] + 1.5), (prev[0] - 3, 0, prev[2] - 1.5)])
    return m


def mimic():
    m = Model("Mimic", 70, 80, category="enemy")
    b = m.piece("Body", (0, 0, -80))
    b.add(BODY, box_pts(90, 130, 60, (0, 0, 30), bevel=2))
    b.add(DARK, box_pts(80, 120, 4, (0, 0, 59.5)))
    for y in (-42, 42):
        b.add(ACCENT, box_pts(93, 9, 62, (0, y, 30)))
    b.add(ACCENT, box_pts(93, 133, 6, (0, 0, 3)))
    for i in range(11):
        y = -50 + i * 10
        b.add(BONE, cone_pts((40, y, 59), (41, y, 70 + (i % 2) * 3), 3.2, 4))
    for s in (1, -1):
        b.add(EYE, ellipsoid_pts(4, 6, 6, (-28, s * 22, 60.5), 6, 3))
    b.add(FLESH, limb_pts((12, 0, 59), (44, 0, 52), 9, 7, 10, 4))
    b.add(FLESH, limb_pts((44, 0, 52), (58, 0, 36), 7, 5, 10, 4))
    lid = m.piece("Lid", (-45, 0, -20))
    lid.add(BODY, box_pts(90, 130, 12, (45, 0, 6), bevel=2) + [(x, y, 22) for x in (8, 82) for y in (-65, 65)])
    for y in (-42, 42):
        lid.add(ACCENT, box_pts(93, 9, 14, (45, y, 7)) + [(x, y + d, 23.5) for x in (6, 84) for d in (-4.5, 4.5)])
    lid.add(ACCENT, box_pts(5, 18, 14, (91, 0, 4)))
    for i in range(10):
        y = -45 + i * 10
        lid.add(BONE, cone_pts((84, y, 0.5), (85, y, -10 - (i % 2) * 3), 3.2, 4))
    return m


def knight():
    m = Model("Knight", 38, 92, category="enemy")
    t, h, arms, legs = biped(m, BODY, BODY, BODY, BODY)
    t.add(BODY, zring(14.6, 18.8, 16, 8) + zring(16.8, 22.4, 16, 30) + zring(13.8, 22.8, 16, 45) + zring(9, 13, 16, 54))
    t.add(DARK, zring(18.6, 22.6, 16, -18) + zring(16.4, 20.4, 16, -4))
    t.add(ACCENT, [(x, y, z) for x in (-14, -16) for y in (-18, 18) for z in (50, 54)] + [(x, y, -52) for x in (-18, -24) for y in (-23, 23)])   # cape
    h.add(BODY, ellipsoid_pts(12, 10.6, 14, (1, 0, 21), 12, 8, zmin=-0.8))
    h.add(DARK, box_pts(2, 15, 2.4, (12.6, 0, 21.5), bevel=0.6))
    for y in (-4, 4):
        h.add(EYE, box_pts(1.2, 3.4, 1.4, (13.5, y, 21.5), bevel=0.3))
    h.add(ACCENT, [(x, 0, z) for x in (-14, 6) for z in (34, 39)] + [(-22, 0, 27), (2, 0, 45)] + [(-4, y, 37) for y in (-2, 2)])   # plume
    for a, side in zip(arms, (-1, 1)):
        a.add(BODY, ellipsoid_pts(10, 10.4, 8.4, (0, side * 1.5, 2), 12, 7, zmin=-0.25))
        a.add(BODY, limb_pts((0.2, 0, -29), (1, 0, -50), 5.2, 4.5))
        a.add(BODY, ellipsoid_pts(4.6, 3.8, 6, (1.6, 0, -58), 10, 5))
    for l in legs:
        l.add(BODY, limb_pts((0, 0, -2), (0.6, 0, -36), 8.9, 6.9))
        l.add(ACCENT, ellipsoid_pts(5, 6, 5, (5.8, 0, -38), 10, 5))
        l.add(BODY, limb_pts((0, 0, -43), (0, 0, -70), 6.8, 6.3))
    return m


def ogre(two_heads=False):
    m = Model("OgreTwinHead" if two_heads else "Ogre", 60, 100, category="enemy")
    b = m.piece("Body", (0, 0, -40))
    b.add(BODY, ellipsoid_pts(34, 44, 38, (6, 0, 34), 12, 7))
    b.add(BODY, ellipsoid_pts(30, 52, 22, (-2, 0, 66), 10, 5))
    b.add(ACCENT, zring(34, 42, 10, -2) + zring(30, 38, 10, 14))
    b.add(DARK, zring(31, 39, 10, 13) + zring(31, 39, 10, 18))
    b.add(ACCENT, [(x, y, z) for x in (28, 34) for y in (-12, 12) for z in (-24, 4)])
    heads = [(-14,), (14,)] if two_heads else [(0,)]
    for k, (hy,) in enumerate(heads):
        h = m.piece("Head" if k == 0 else "Head2", (14, hy, 42))
        h.add(BODY, ellipsoid_pts(14, 13, 14, (6, 0, 10), 8, 5))
        h.add(BODY, box_pts(18, 22, 9, (10, 0, 2), bevel=2))
        h.add(BODY, box_pts(8, 20, 4, (16, 0, 17)))                     # brow
        eyes(h, 19.5, 5, 13, 1.6, EYE)
        for s in (1, -1):
            h.add(BONE, cone_pts((18.5, s * 6.5, 4), (20, s * 7.5, 15), 2.0, 4))
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 50, 22))
        a.add(BODY, ellipsoid_pts(15, 15, 15, (0, 0, 0), 8, 4))
        a.add(BODY, limb_pts((0, 0, 0), (4, side * 6, -36), 13, 11, 6))
        a.add(BODY, limb_pts((4, side * 6, -36), (12, side * 6, -66), 11, 12, 6))
        a.add(BODY, ellipsoid_pts(13, 12, 12, (14, side * 6, -74), 8, 4))
        l = m.piece("LegL" if side < 0 else "LegR", (0, side * 22, -38))
        l.add(BODY, limb_pts((0, 0, 0), (0, 0, -34), 16, 13, 6))
        l.add(BODY, limb_pts((0, 0, -33), (0, 0, -56), 12, 11, 6))
        l.add(DARK, ellipsoid_pts(16, 11, 5, (6, 0, -57), 10, 5))
    return m


def hound():
    m = Model("Hound", 50, 55, category="enemy")
    b = m.piece("Body", (0, 0, -8))
    b.add(BODY, ellipsoid_pts(40, 20, 20, (-6, 0, 0), 10, 6))
    b.add(BODY, ellipsoid_pts(20, 22, 24, (20, 0, 4), 8, 5))
    for i in range(7):
        x = 20 - i * 9
        b.add(ACCENT, cone_pts((x, 0, 18 - abs(i - 2) * 0.8), (x - 6, 0, 31 - i * 1.4), 3.6, 4))
    h = m.piece("Head", (32, 0, 6))
    h.add(BODY, ellipsoid_pts(13, 12, 12, (4, 0, 4), 8, 5))
    h.add(BODY, [(10, -6, 6), (10, 6, 6), (10, -6, -4), (10, 6, -4), (32, -3.5, 1), (32, 3.5, 1), (32, -3, -4), (32, 3, -4)])
    h.add(BODY, [(8, -5, -6), (8, 5, -6), (28, -3, -8), (28, 3, -8), (8, -5, -3), (28, 0, -5)])       # jaw
    h.add(DARK, ellipsoid_pts(2.2, 2.6, 2, (32, 0, 1), 6, 3))
    eyes(h, 15.5, 6, 9, 1.8, EYE)
    for s in (1, -1):
        h.add(BODY, [(0, s * 6, 12), (4, s * 8, 13), (-2, s * 9, 12), (-2, s * 9, 25)])
        h.add(BONE, cone_pts((27, s * 2.6, -4.5), (27.5, s * 2.6, -9.5), 1.2, 4))
    for name, x, y in (("Leg0", 20, -11), ("Leg1", 20, 11), ("Leg2", -30, -11), ("Leg3", -30, 11)):
        l = m.piece(name, (x, y, -14))
        l.add(BODY, limb_pts((0, 0, 6), (2, 0, -20), 6.5, 4.5, 6))
        l.add(BODY, limb_pts((2, 0, -20), (0, 0, -36), 4.5, 3.6, 6))
        l.add(DARK, ellipsoid_pts(5.6, 3.8, 2.6, (3, 0, -39), 8, 4))
    tl = m.piece("Tail", (-44, 0, 6))
    tl.add(BODY, limb_pts((0, 0, 0), (-16, 0, 8), 4.5, 3.4, 5))
    tl.add(BODY, limb_pts((-16, 0, 8), (-30, 0, 4), 3.4, 1.6, 5))
    return m


def serpent():
    m = Model("Serpent", 55, 60, category="enemy")
    b = m.piece("Body", (0, 0, -50))
    pts = [(14, 0, 10), (-6, 14, 9), (-26, 6, 8), (-40, -12, 7)]
    prev = (26, 0, 12)
    for pt in pts:
        b.add(BODY, limb_pts(prev, pt, 13, 12, 8))
        b.add(BODY, ellipsoid_pts(12.5, 12.5, 12, pt, 8, 4))
        b.add(ACCENT, limb_pts((prev[0], prev[1], prev[2] - 8), (pt[0], pt[1], pt[2] - 8), 6, 6, 6))
        prev = pt
    h = m.piece("Head", (24, 0, -40))
    neck = [(0, 0, 0), (6, 0, 22), (8, 0, 44), (14, 0, 60)]
    for a, c in zip(neck[:-1], neck[1:]):
        h.add(BODY, limb_pts(a, c, 11, 9.5, 8))
        h.add(ACCENT, limb_pts((a[0] + 7, 0, a[2]), (c[0] + 6, 0, c[2]), 5, 4.5, 6))
    h.add(ACCENT, ellipsoid_pts(4, 20, 17, (4, 0, 50), 10, 6))   # hood
    h.add(BODY, [(10, -9, 58), (10, 9, 58), (10, -8, 66), (10, 8, 66), (34, -5, 63), (34, 5, 63), (34, -4, 59), (34, 4, 59)])
    eyes(h, 25, 7, 66, 1.8, EYE)
    for s in (1, -1):
        h.add(BONE, cone_pts((31, s * 3, 59), (31.5, s * 3, 53), 1.1, 4))
    h.add(FLESH, [(34, -0.6, 60.5), (34, 0.6, 60.5), (34, 0, 61.5), (44, -3, 60), (44, 3, 60)])
    tl = m.piece("Tail", (-40, 0, -43))
    prev = (0, 0, 0)
    for i in range(1, 5):
        pt = (-8 * i, -10 * i + 2 * i * i, -1.0 * i)
        tl.add(BODY, limb_pts(prev, pt, 11 - i * 2.2, 11 - (i + 1) * 2.2 + 0.5, 6))
        prev = pt
    return m


def moth():
    m = Model("Moth", 50, 85, category="enemy")
    b = m.piece("Body", (0, 0, 22))
    b.add(BODY, ellipsoid_pts(12, 11, 13, (4, 0, 2), 8, 5))
    for i in range(4):
        b.add(BODY, ellipsoid_pts(9 - i * 1.5, 8 - i * 1.4, 8 - i * 1.3, (-10 - i * 8, 0, -1 - i * 3), 8, 4))
    b.add(BODY, ellipsoid_pts(7, 8, 7, (16, 0, 5), 8, 4))
    eyes(b, 19, 5, 7, 3.4, EYE)
    for s in (1, -1):
        b.add(ACCENT, limb_pts((20, s * 3, 11), (32, s * 12, 28), 0.8, 0.6, 4))
        b.add(ACCENT, [(26, s * 8, 20), (30, s * 14, 22), (28, s * 9, 26), (33, s * 13, 30), (31, s * 12.5, 27)])
    for side in (-1, 1):
        w = m.piece("WingL" if side < 0 else "WingR", (2, side * 8, 26))
        s = side
        w.add(BODY, ellipsoid_pts(16, 30, 1.6, (2, s * 30, 3), 14, 3) + ellipsoid_pts(4, 4, 1.4, (0, 0, 0), 6, 2))
        w.add(BODY, ellipsoid_pts(12, 18, 1.4, (-20, s * 17, -6), 12, 3) + ellipsoid_pts(3, 3, 1.2, (-6, 0, -1), 6, 2))
        w.add(ACCENT, ellipsoid_pts(7, 7, 1.0, (4, s * 34, 4.6), 10, 2))
        w.add(EYE, ellipsoid_pts(3, 3, 1.1, (4, s * 34, 5.0), 8, 2))
        w.add(ACCENT, ellipsoid_pts(5, 5, 1.0, (-22, s * 19, -4.4), 8, 2))
    return m


# ---------------------------------------------------------------------------------------------------
# Native monsters: one for each of Ember Forge, Frost Hollows and Crystal Grotto.

def crystal_pts(base, tip, r, n=5, point=0.32, twist=0.0):
    """A faceted crystal: an n-sided prism from base that comes to a point at tip (raw facets, no QUALITY)."""
    a, b = np.array(base, float), np.array(tip, float)
    d = b - a
    L = np.linalg.norm(d)
    d = d / L
    helper = np.array([0, 0, 1.0]) if abs(d[2]) < 0.9 else np.array([1.0, 0, 0])
    u = np.cross(d, helper); u /= np.linalg.norm(u)
    v = np.cross(d, u)
    shoulder = a + d * L * (1 - point)
    pts = []
    for i in range(n):
        ang = twist + 2 * math.pi * i / n
        off = (u * math.cos(ang) + v * math.sin(ang)) * r
        pts.append(tuple(a + off * 0.85))
        pts.append(tuple(shoulder + off))
    pts.append(tuple(b))
    return pts


def slagback():
    """Ember Forge: a squat forge lizard under a shell of cooled slag. Break the shell (the Shell piece) and
    the molten hide underneath shows."""
    m = Model("Slagback", 50, 55, category="enemy")
    b = m.piece("Body", (0, 0, -18))
    b.add(BODY, ellipsoid_pts(46, 27, 17, (-4, 0, 0), 12, 6))
    b.add(BODY, ellipsoid_pts(22, 25, 18, (26, 0, 1), 10, 5))
    b.add(BODY, ellipsoid_pts(22, 22, 15, (-34, 0, -1), 10, 5))
    b.add(ACCENT, ellipsoid_pts(40, 23, 12, (-4, 0, 6), 12, 5))                   # molten back under the shell
    b.add(ACCENT, ellipsoid_pts(34, 15, 5, (-2, 0, -14), 10, 3))                  # glowing belly seam
    h = m.piece("Head", (42, 0, -16))
    h.add(BODY, ellipsoid_pts(15, 17, 11, (6, 0, 4), 10, 5))
    h.add(BODY, [(8, y, z) for y in (-14, 14) for z in (-2, 10)] + [(30, y, z) for y in (-9, 9) for z in (0, 7)])     # broad flat snout
    h.add(BODY, [(6, y, -6) for y in (-13, 13)] + [(28, y, -4) for y in (-8, 8)] + [(6, y, -1) for y in (-13, 13)] + [(28, 0, -1.5)])  # jaw
    h.add(ACCENT, [(9, y, -2) for y in (-12.5, 12.5)] + [(29, y, -1) for y in (-7.6, 7.6)] + [(9, 0, -0.5), (29, 0, -0.2)])   # glowing mouth line
    eyes(h, 18, 9.5, 10, 2.2, EYE, socket=TRIM)
    for s in (1, -1):                                                              # brow ridges
        h.add(TRIM, rock_pts((14, s * 9, 13.5), 4.5, 10, 70 + s, (1.4, 1, 0.6)))
    sh = m.piece("Shell", (0, 0, -18))
    rng = random.Random(11)
    k = 0
    for row, (y, z, r, xs) in enumerate([(0, 19, 10, (-34, 36)), (11, 16, 9, (-30, 32)), (-11, 16, 9, (-30, 32)),
                                          (20, 9, 8, (-22, 26)), (-20, 9, 8, (-22, 26))]):
        n = int((xs[1] - xs[0]) / (r * 1.45)) + 1
        for i in range(n):
            x = xs[0] + (xs[1] - xs[0]) * i / max(1, n - 1) + (row % 2) * 3
            hump = 1 - (x / 46) ** 2
            sh.add(TRIM, rock_pts((x, y + rng.uniform(-1.2, 1.2), z * (0.75 + 0.25 * hump)), r * rng.uniform(0.95, 1.15), 12, 80 + k, (1.15, 1.0, 0.55)))
            k += 1
    for name, x, y in (("Leg0", 24, -20), ("Leg1", 24, 20), ("Leg2", -26, -20), ("Leg3", -26, 20)):
        s = 1 if y > 0 else -1
        l = m.piece(name, (x, y, -26))
        knee = (2, s * 20, 2)
        l.add(BODY, limb_pts((0, 0, 4), knee, 8, 6.5, 8))
        l.add(BODY, limb_pts(knee, (4, s * 24, -26), 6.5, 5, 8))
        l.add(BODY, ellipsoid_pts(8, 6.5, 3, (7, s * 24, -27), 8, 3))
        for k in (-1, 0, 1):
            l.add(DARK, cone_pts((12, s * 24 + k * 3.5, -27), (17, s * 24 + k * 4.5, -28.5), 1.3, 4))
    tl = m.piece("Tail", (-50, 0, -20))
    prev = (0, 0, 0)
    for i in range(1, 6):
        pt = (-10 * i, 3 * math.sin(i * 0.8), -1.6 * i)
        tl.add(BODY, limb_pts(prev, pt, 10 - i * 1.6, 10 - (i + 1) * 1.6 + 0.4, 6))
        if i < 4:
            tl.add(TRIM, rock_pts((pt[0] + 4, pt[1], pt[2] + 7 - i), 5 - i * 0.8, 8, 140 + i, (1.2, 1, 0.6)))
        prev = pt
    return m


def rime_lurker():
    """Frost Hollows: a gaunt, long-armed stalker with a ridge of ice along its back. It waits buried under
    the floor with only the ice showing."""
    m = Model("RimeLurker", 45, 70, category="enemy")
    b = m.piece("Body", (0, 0, 0))
    b.add(BODY, ellipsoid_pts(22, 21, 19, (16, 0, 14), 10, 6))                   # deep chest, high at the front
    b.add(BODY, limb_pts((14, 0, 12), (-22, 0, 2), 17, 13, 10))
    b.add(BODY, ellipsoid_pts(16, 17, 14, (-26, 0, 2), 10, 5))
    spines = [(26, 31, 26), (16, 33, 32), (6, 30, 28), (-4, 26, 22), (-14, 22, 18), (-24, 17, 13), (-32, 13, 9)]
    for i, (x, z, hgt) in enumerate(spines):
        for s, lean in ((0, 0), (1, 7), (-1, 7)):
            if s and i % 2:
                continue
            k = 1 if s == 0 else 0.6
            b.add(ACCENT, crystal_pts((x, s * 6, z - 5), (x - 8 - lean * 0.3, s * lean, z + hgt * k), 4.2 * k, 5, 0.35, i * 0.7))
    h = m.piece("Head", (36, 0, 22))
    h.add(BODY, ellipsoid_pts(11, 10, 10, (2, 0, 2), 8, 5))
    h.add(BODY, [(4, y, z) for y in (-8, 8) for z in (-2, 8)] + [(28, y, z) for y in (-3.5, 3.5) for z in (0, 5)])     # long narrow skull
    h.add(BODY, [(2, y, -7) for y in (-7, 7)] + [(24, y, -6) for y in (-3, 3)] + [(2, y, -2) for y in (-7, 7)] + [(25, 0, -3)])  # jaw
    h.add(DARK, [(6, y, -2.5) for y in (-6.5, 6.5)] + [(24.5, y, -2) for y in (-3, 3)] + [(6, 0, -1.5)])
    for i in range(4):
        for s in (1, -1):
            h.add(ACCENT, cone_pts((20 - i * 4, s * (3 - i * 0.3), -1), (20.5 - i * 4, s * (3 - i * 0.3), -7 + i * 0.8), 1.0, 4))   # ice fangs
    eyes(h, 15.5, 5.6, 6, 1.6, EYE, socket=DARK)
    for s in (1, -1):
        h.add(ACCENT, crystal_pts((0, s * 6, 9), (-14, s * 12, 20), 2.6, 5, 0.4))       # ice horns swept back
    # Long front legs reaching down to knuckles; short, bent back legs.
    for name, x, y in (("Leg0", 24, -17), ("Leg1", 24, 17)):
        s = 1 if y > 0 else -1
        l = m.piece(name, (x, y, 12))
        elbow = (-4, s * 6, -40)
        l.add(BODY, limb_pts((0, 0, 0), elbow, 7.5, 5.5, 8))
        l.add(BODY, limb_pts(elbow, (8, s * 4, -78), 5.5, 4, 8))
        l.add(ACCENT, crystal_pts((-5, s * 9, -36), (-14, s * 14, -26), 2.4, 5, 0.4))   # frost on the elbow
        for k in (-1, 0, 1):
            l.add(BONE, limb_pts((9, s * 4 + k * 3, -79), (17, s * 4 + k * 4, -81), 1.6, 0.8, 5, 3))
    for name, x, y in (("Leg2", -28, -15), ("Leg3", -28, 15)):
        s = 1 if y > 0 else -1
        l = m.piece(name, (x, y, 0))
        knee = (14, s * 5, -24)
        hock = (-6, s * 5, -50)
        l.add(BODY, limb_pts((0, 0, 0), knee, 10, 6, 8))
        l.add(BODY, limb_pts(knee, hock, 6, 4, 8))
        l.add(BODY, limb_pts(hock, (4, s * 5, -69), 4, 3.4, 8))
        l.add(BONE, limb_pts((5, s * 5, -70), (13, s * 5, -71), 2, 1, 5, 3))
    tl = m.piece("Tail", (-38, 0, 2))
    prev = (0, 0, 0)
    for i in range(1, 5):
        pt = (-9 * i, 0, -6 * i + 1.0 * i * i)
        tl.add(BODY, limb_pts(prev, pt, 6 - i * 1.1, 6 - (i + 1) * 1.1 + 0.3, 6))
        prev = pt
    tl.add(ACCENT, crystal_pts(prev, (prev[0] - 14, 0, prev[2] + 4), 2.6, 5, 0.5))
    return m


def prism_warden():
    """Crystal Grotto: a floating crystal construct. It raises a ward of crystal panels (the Ward piece)
    that turns blows back on whoever strikes it."""
    m = Model("PrismWarden", 45, 95, category="enemy")
    b = m.piece("Body", (0, 0, 0))
    b.add(BODY, crystal_pts((0, 0, 8), (0, 0, -88), 22, 6, 0.62, 0.3))           # long point hanging below
    b.add(BODY, crystal_pts((0, 0, 4), (0, 0, 46), 22, 6, 0.3, 0.3))
    b.add(EYE, [(19.5, y, z) for y in (-5, 5) for z in (2, 10)] + [(23, 0, 6), (18, 0, -2), (18, 0, 14)])    # the core showing through a facet
    for i in range(6):
        a = 2 * math.pi * i / 6 + 0.3
        c = (17 * math.cos(a), 17 * math.sin(a), 18)
        b.add(ACCENT, crystal_pts(c, (27 * math.cos(a), 27 * math.sin(a), 38 + (i % 2) * 8), 4, 5, 0.4, i))
    for i in range(3):                                                             # chips orbiting low
        a = 2 * math.pi * i / 3
        c = (20 * math.cos(a), 20 * math.sin(a), -40)
        b.add(ACCENT, crystal_pts(c, (c[0] * 1.4, c[1] * 1.4, -62), 3, 5, 0.5))
    h = m.piece("Head", (0, 0, 62))                                                # a crown shard floating above, apart from the body
    h.add(BODY, crystal_pts((0, 0, -10), (0, 0, 26), 9, 5, 0.5, 0.6))
    h.add(BODY, crystal_pts((0, 0, -4), (0, 0, -18), 7, 5, 0.7, 0.6))
    for side in (-1, 1):                                                           # loose shards drifting at its flanks
        a = m.piece("ArmL" if side < 0 else "ArmR", (2, side * 50, 6))
        a.add(BODY, crystal_pts((0, 0, -26), (0, side * 3, 30), 6.5, 5, 0.3, 0.2))
        a.add(BODY, crystal_pts((0, 0, -20), (0, side * 2, -42), 6.5, 5, 0.6, 0.2))
        a.add(ACCENT, crystal_pts((-4, side * 10, -4), (-6, side * 20, 18), 3.2, 5, 0.45))
        a.add(ACCENT, crystal_pts((5, side * 9, -14), (8, side * 18, -32), 3, 5, 0.45))
    w = m.piece("Ward", (0, 0, 0))
    for i in range(6):
        a = 2 * math.pi * i / 6
        c, t = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
        R = 62
        pts = []
        for dz in (-46, 36):
            for dt in (-11, 11):
                for dr in (0, 2):
                    pts.append(((R + dr) * c[0] + dt * t[0], (R + dr) * c[1] + dt * t[1], dz - abs(dt) * 0.6))
        pts += [((R + 1) * c[0], (R + 1) * c[1], 52), ((R + 1) * c[0], (R + 1) * c[1], -60)]
        w.add(ACCENT, pts)
    return m


def arc_sentry():
    """Engine Halls: a cast-bronze guardian beast, like a temple hound come to life. A twisted iron rod
    rises from its back with a storm stone caged at the top; two sentries in a room share a crackling
    arc between their stones."""
    m = Model("ArcSentry", 45, 70, category="enemy")
    b = m.piece("Body", (0, 0, -22))
    b.add(BODY, ellipsoid_pts(24, 20, 19, (12, 0, 6), 10, 6))                      # deep cast chest
    b.add(BODY, limb_pts((10, 0, 6), (-18, 0, 4), 16, 14, 10))
    b.add(BODY, ellipsoid_pts(17, 17, 16, (-20, 0, 4), 10, 5))                     # haunches
    for x, r in ((16, 20.2), (-4, 16.4), (-20, 17.6)):                            # iron bands where the casting was joined
        b.add(TRIM, [(x + dx, r * math.cos(t), 5 + r * math.sin(t)) for dx in (-1.4, 1.4) for t in [2 * math.pi * k / 14 for k in range(14)] if math.sin(t) > -0.55])
    for i in range(4):                                                            # rune plates down the flank, lit when charged
        for s in (1, -1):
            b.add(ACCENT, box_pts(4, 1.2, 5, (12 - i * 9, s * (18.6 - abs(i - 1.5) * 0.9), 7), bevel=0.4))
    # The storm rod: twisted iron rising from the shoulders, a caged storm stone at its tip.
    for k in range(3):
        a0 = k * 2 * math.pi / 3
        prev = None
        for j in range(7):
            t = a0 + j * 0.9
            p = (2 + 2.2 * math.cos(t), 2.2 * math.sin(t), 20 + j * 5)
            if prev:
                b.add(TRIM, limb_pts(prev, p, 1.6, 1.6, 6, 2))
            prev = p
    b.add(TRIM, zring(7, 7, 10, 52) + zring(7, 7, 10, 53.5))                       # the cage's collar
    for k in range(4):
        a0 = k * math.pi / 2
        b.add(TRIM, limb_pts((2 + 6.5 * math.cos(a0), 6.5 * math.sin(a0), 53), (2 + 1.2 * math.cos(a0), 1.2 * math.sin(a0), 70), 1.0, 0.8, 5, 2))
    b.add(EYE, crystal_pts((2, 0, 54), (2, 0, 68), 5, 6, 0.35, 0.4))              # the storm stone
    b.add(EYE, crystal_pts((2, 0, 56), (2, 0, 51), 5, 6, 0.8, 0.4))
    h = m.piece("Head", (34, 0, -10))
    h.add(BODY, ellipsoid_pts(12, 12, 11, (3, 0, 3), 8, 5))
    h.add(BODY, [(6, y, z) for y in (-8, 8) for z in (-2, 8)] + [(22, y, z) for y in (-5, 5) for z in (-1, 5)])          # blunt muzzle
    h.add(BODY, [(5, y, -6) for y in (-7, 7)] + [(20, y, -4.5) for y in (-4.5, 4.5)] + [(5, y, -2) for y in (-7, 7)])   # jaw
    h.add(DARK, [(8, y, -2.4) for y in (-6.5, 6.5)] + [(21, y, -1.6) for y in (-4, 4)] + [(8, 0, -1.8)])
    eyes(h, 13.5, 5, 6, 1.6, EYE, socket=DARK)
    for i, (y, z, ln) in enumerate([(0, 11, 12), (6, 9, 11), (-6, 9, 11), (9, 4, 10), (-9, 4, 10)]):                   # a cast mane of flat locks
        h.add(BODY, cone_pts((-2, y * 0.8, z), (-2 - ln, y * 1.4, z + 3), 3.4, 5))
    for s in (1, -1):
        h.add(TRIM, ellipsoid_pts(1.8, 1.8, 1.8, (20, s * 5.5, -1), 6, 3))         # iron studs at the jaw hinge
    for name, x, y in (("Leg0", 20, -13), ("Leg1", 20, 13), ("Leg2", -22, -13), ("Leg3", -22, 13)):
        s = 1 if y > 0 else -1
        l = m.piece(name, (x, y, -28))
        front = x > 0
        knee = (2 if front else 7, s * 2, -18)
        foot = (4 if front else -1, s * 2, -36)
        l.add(BODY, limb_pts((0, 0, 6), knee, 10, 7.5, 8))
        l.add(BODY, limb_pts(knee, foot, 7.5, 6.5, 8))
        cuff = (knee[0] * 0.4 + foot[0] * 0.6, s * 2, knee[2] * 0.4 + foot[2] * 0.6)
        l.add(TRIM, [(cuff[0] + 7.2 * math.cos(t), cuff[1] + 7.2 * math.sin(t), cuff[2] + dz) for dz in (-1.5, 1.5) for t in [2 * math.pi * k / 10 for k in range(10)]])   # iron cuff
        l.add(BODY, ellipsoid_pts(8.5, 7, 4, (foot[0] + 4, s * 2, foot[2] - 2), 8, 3))   # broad paw
        for k in (-1, 0, 1):
            l.add(DARK, cone_pts((foot[0] + 10, s * 2 + k * 3.2, foot[2] - 3), (foot[0] + 14, s * 2 + k * 3.8, foot[2] - 4.5), 1.1, 4))
    tl = m.piece("Tail", (-36, 0, -16))
    prev = (0, 0, 0)
    for i in range(1, 6):
        pt = (-7 * i, 0, 4 * math.sin(i * 0.7) + i * 1.5)
        tl.add(BODY, limb_pts(prev, pt, 4 - i * 0.5, 4 - (i + 1) * 0.5, 6))
        prev = pt
    tl.add(TRIM, cone_pts(prev, (prev[0] - 6, 0, prev[2] + 2), 2.2, 4))
    return m


def gloam_stalker():
    """The Gloam: a lanky, lightless hunter. Out of the light only its pale skull face can be seen, so the
    skull and eyes sit on the Head piece and the rest of the body on the others."""
    m = Model("GloamStalker", 40, 85, category="enemy")
    b = m.piece("Body", (0, 0, 6))
    b.add(BODY, ellipsoid_pts(20, 13, 14, (12, 0, 8), 10, 6))                      # narrow, deep chest
    b.add(BODY, limb_pts((10, 0, 6), (-24, 0, 2), 11, 8, 8))
    b.add(BODY, ellipsoid_pts(13, 12, 11, (-26, 0, 2), 8, 5))
    for i in range(6):                                                            # ragged shadow fur along the spine
        x = 20 - i * 8
        b.add(DARK, cone_pts((x, 0, 16 - i * 0.8), (x - 9, 0, 27 - i * 1.2), 3.2, 4))
    h = m.piece("Head", (30, 0, 18))
    h.add(BONE, ellipsoid_pts(9, 8, 8, (3, 0, 2), 8, 5))                          # pale skull face
    h.add(BONE, [(6, y, z) for y in (-6, 6) for z in (-3, 6)] + [(22, y, z) for y in (-2.5, 2.5) for z in (-1, 3)])
    h.add(BONE, [(4, y, -6) for y in (-5, 5)] + [(19, y, -4.5) for y in (-2, 2)] + [(4, y, -2) for y in (-5, 5)])
    eyes(h, 12, 4.6, 4, 1.7, EYE, socket=DARK)
    for i in range(3):
        for s in (1, -1):
            h.add(BONE, cone_pts((17 - i * 3, s * 2.2, -2), (17.4 - i * 3, s * 2.2, -6.5), 0.8, 4))
    for name, x, y in (("Leg0", 22, -10), ("Leg1", 22, 10), ("Leg2", -28, -10), ("Leg3", -28, 10)):
        s = 1 if y > 0 else -1
        l = m.piece(name, (x, y, 0))
        front = x > 0
        mid = (4 if front else 12, s * 4, -40)
        foot = (10 if front else -2, s * 5, -90)
        l.add(BODY, limb_pts((0, 0, 0), mid, 6, 3.8, 8))
        l.add(BODY, limb_pts(mid, foot, 3.8, 2.6, 8))
        for k in (-1, 0, 1):
            l.add(DARK, cone_pts((foot[0] + 1, foot[1] + k * 2, foot[2] + 1), (foot[0] + 11, foot[1] + k * 3, foot[2]), 0.9, 4))
    tl = m.piece("Tail", (-36, 0, 4))
    prev = (0, 0, 0)
    for i in range(1, 7):
        pt = (-9 * i, 2 * math.sin(i), 3 * math.sin(i * 0.6) - i * 2)
        tl.add(BODY, limb_pts(prev, pt, 4.5 - i * 0.55, 4.5 - (i + 1) * 0.55, 6))
        prev = pt
    return m


def stonewatch():
    """Petrified Court: a crouched gargoyle statue on clawed feet, wings folded, horned and beaked. Not a
    person: a carved beast that only moves when no one is looking at it."""
    m = Model("Stonewatch", 55, 100, category="enemy")
    b = m.piece("Body", (0, 0, -20))
    b.add(BODY, ellipsoid_pts(22, 26, 30, (4, 0, 22), 10, 6))                      # hunched chest
    b.add(BODY, ellipsoid_pts(20, 22, 16, (-6, 0, -4), 10, 5))
    b.add(BODY, ellipsoid_pts(16, 34, 12, (-4, 0, 46), 10, 5))                     # heavy shoulders
    b.add(TRIM, [(x, y, z) for x in (22, 26) for y in (-12, 12) for z in (6, 34)])  # carved breast plate
    for s in (1, -1):                                                             # half-folded bat wings, wider than its shoulders
        b.add(BODY, [(-14, s * 22, 52), (-20, s * 26, 54), (-26, s * 48, 98), (-22, s * 54, 92), (-30, s * 58, 40),
                     (-26, s * 30, 8), (-32, s * 44, 18)])
        b.add(TRIM, limb_pts((-16, s * 24, 54), (-24, s * 52, 96), 3, 1.8, 6, 3))
        for k in range(3):                                                        # finger bones fanning down
            b.add(TRIM, limb_pts((-24, s * 51, 94), (-31, s * (58 - k * 8), 44 - k * 14), 1.6, 1.0, 5, 3))
    h = m.piece("Head", (30, 0, 28))
    h.add(BODY, ellipsoid_pts(12, 12, 11, (2, 0, 4), 8, 5))
    h.add(BODY, [(8, y, z) for y in (-8, 8) for z in (0, 10)] + [(23, 0, 1), (19, 0, -7)] + [(12, y, -6) for y in (-5, 5)])  # beak
    h.add(DARK, [(12, y, -1) for y in (-5, 5)] + [(20, 0, -2), (12, 0, -3)])
    eyes(h, 12, 5, 7, 1.7, EYE, socket=DARK)
    for s in (1, -1):
        h.add(TRIM, cone_pts((2, s * 7, 12), (-14, s * 14, 26), 3.2, 5))           # swept-back horns
        h.add(BODY, rock_pts((9, s * 7, 11), 3.2, 8, 300 + s, (1.4, 1, 0.6)))      # brow
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (6, side * 34, 22))
        a.add(BODY, ellipsoid_pts(11, 11, 11, (0, 0, 0), 8, 4))
        a.add(BODY, limb_pts((0, 0, 0), (12, side * 4, -34), 9, 7, 6))
        a.add(BODY, limb_pts((12, side * 4, -34), (20, side * 2, -62), 7, 6.5, 6))
        for k in (-1, 0, 1):
            a.add(BONE, cone_pts((22, side * 2 + k * 3, -64), (28, side * 2 + k * 4, -72), 1.6, 4))   # stone talons
        l = m.piece("LegL" if side < 0 else "LegR", (-4, side * 20, -26))
        knee, hock = (22, side * 4, -22), (-6, side * 6, -48)                    # beast legs: knee forward, hock back
        l.add(BODY, limb_pts((0, 0, 0), knee, 14, 9, 6))
        l.add(BODY, limb_pts(knee, hock, 9, 6.5, 6))
        l.add(BODY, limb_pts(hock, (4, side * 6, -68), 6.5, 6, 6))
        l.add(BODY, ellipsoid_pts(12, 8, 4, (10, side * 6, -70), 8, 4))
        for k in (-1, 0, 1):
            l.add(BONE, cone_pts((18, side * 6 + k * 4, -71), (25, side * 6 + k * 5, -73), 1.8, 4))
    tl = m.piece("Tail", (-22, 0, -30))
    prev = (0, 0, 0)
    for i in range(1, 6):
        pt = (-8 * i, 3 * math.sin(i * 0.9), -6 * i + i * i * 0.6)
        tl.add(BODY, limb_pts(prev, pt, 6 - i * 0.8, 6 - (i + 1) * 0.8, 6))
        prev = pt
    tl.add(TRIM, cone_pts(prev, (prev[0] - 10, prev[1], prev[2] + 2), 3, 4))
    return m


def vein_leech():
    """Heartstone Deep: a fat, segmented leech with a round mouth of hooked teeth. It clamps on and drinks."""
    m = Model("VeinLeech", 38, 45, category="enemy")
    b = m.piece("Body", (0, 0, -45))
    segs = [(-30, 14, 13), (-18, 18, 16), (-5, 20, 18), (8, 19, 17), (20, 16, 15)]
    for i, (x, ry, rz) in enumerate(segs):
        b.add(BODY, ellipsoid_pts(9, ry, rz, (x, 0, rz), 10, 6))
        b.add(ACCENT, ellipsoid_pts(1.8, ry * 1.03, rz * 1.03, (x, 0, rz), 14, 7))                  # glowing vein band round each segment
    b.add(BODY, ellipsoid_pts(10, 13, 12, (29, 0, 13), 10, 6))                     # the head end
    b.add(DARK, [(38.5, 8 * math.cos(a), 13 + 8 * math.sin(a)) for a in [2 * math.pi * i / 10 for i in range(10)]] + [(33, 0, 13)])
    for i in range(10):
        a = 2 * math.pi * i / 10
        c = (38.6, 7 * math.cos(a), 13 + 7 * math.sin(a))
        b.add(BONE, cone_pts(c, (35, 3.5 * math.cos(a), 13 + 3.5 * math.sin(a)), 1.1, 4))   # hooked teeth ringing the mouth
    b.add(ACCENT, ellipsoid_pts(28, 15, 3, (-4, 0, 3), 10, 3))                     # glowing underside
    return m


def echo():
    """Unmade Deep: a faceless wisp, a smoothed blank of a head over a frayed shroud. It blinks back to
    wherever you stood a few seconds ago."""
    m = Model("Echo", 40, 92, category="enemy")
    b = m.piece("Body", (0, 0, 0))
    b.add(BODY, zring(12, 16, 12, 40) + zring(20, 24, 12, 8) + zring(22, 22, 12, -34))
    for i in range(10):                                                           # fraying into nothing
        a = 2 * math.pi * i / 10
        b.add(BODY, [(20 * math.cos(a), 20 * math.sin(a), -32), (20 * math.cos(a + 0.45), 20 * math.sin(a + 0.45), -32),
                     (16 * math.cos(a + 0.22), 16 * math.sin(a + 0.22), -30),
                     ((22 + (i % 2) * 4) * math.cos(a + 0.22), (22 + (i % 2) * 4) * math.sin(a + 0.22), -70 - (i % 3) * 7)])
    for k in range(3):                                                            # glowing seams where it was unmade
        a = 0.6 + k * 2.1
        b.add(ACCENT, [(18 * math.cos(a), 18 * math.sin(a), 30 - k * 12), (18.6 * math.cos(a + 0.12), 18.6 * math.sin(a + 0.12), 30 - k * 12),
                       (22 * math.cos(a + 0.3), 22 * math.sin(a + 0.3), -10 - k * 6), (22.6 * math.cos(a + 0.4), 22.6 * math.sin(a + 0.4), -10 - k * 6)])
    h = m.piece("Head", (0, 0, 48))
    h.add(BODY, ellipsoid_pts(13, 11, 15, (1, 0, 12), 10, 6))                      # blank, smooth: no face at all
    h.add(ACCENT, ellipsoid_pts(1.2, 8, 1.2, (13.5, 0, 12), 6, 3))                 # a single faint seam where the face should be
    for side in (-1, 1):
        a = m.piece("ArmL" if side < 0 else "ArmR", (0, side * 20, 34))
        a.add(BODY, limb_pts((0, 0, 0), (6, side * 6, -34), 5, 3.4, 6))
        a.add(BODY, limb_pts((6, side * 6, -34), (16, side * 6, -62), 3.4, 2, 6))
        for k in range(3):
            a.add(ACCENT, cone_pts((16, side * 6 + (k - 1) * 2, -62), (21, side * 6 + (k - 1) * 3, -74), 0.9, 4))
    return m


def build_enemies():
    """Every monster, in id order. Some are rebuilt with the finer kit and the rest get its detail
    layers on top (monsters_fine.py)."""
    from monsters_fine import full_models, enrich
    base = [zombie(), skeleton(), slime(), rat(), bat(), spider(), goblin(), cultist(), golem(), wraith(),
            mushroom(), imp(), mimic(), knight(), ogre(False), ogre(True), hound(), serpent(), moth(),
            slagback(), rime_lurker(), prism_warden(),
            arc_sentry(), gloam_stalker(), stonewatch(), vein_leech(), echo()]
    F = full_models()
    return [F[m.name] if m.name in F else enrich(m) for m in base]


# Preview colours taken from the enemy data.
PREVIEW_COLOURS = {
    "Zombie": {BODY: (0.35, 0.45, 0.30), ACCENT: (0.30, 0.22, 0.18), EYE: (1, 0.85, 0.3)},
    "Skeleton": {BODY: (0.85, 0.82, 0.72), ACCENT: (0.35, 0.3, 0.25), EYE: (0.3, 1, 0.8)},
    "Slime": {BODY: (0.30, 0.72, 0.32), ACCENT: (0.9, 0.95, 0.9)},
    "Rat": {BODY: (0.35, 0.28, 0.25), ACCENT: (0.9, 0.6, 0.6), EYE: (1, 0.2, 0.2)},
    "Bat": {BODY: (0.22, 0.16, 0.22), ACCENT: (0.12, 0.08, 0.12), EYE: (1, 0.3, 0.2)},
    "Spider": {BODY: (0.15, 0.12, 0.12), ACCENT: (0.9, 0.1, 0.1), EYE: (0.9, 0.1, 0.1)},
    "Goblin": {BODY: (0.35, 0.55, 0.20), ACCENT: (0.4, 0.25, 0.15), EYE: (1, 0.85, 0.2)},
    "Cultist": {BODY: (0.35, 0.08, 0.12), ACCENT: (0.9, 0.75, 0.3), EYE: (0.9, 0.75, 0.3)},
    "Golem": {BODY: (0.45, 0.42, 0.38), ACCENT: (0.3, 0.8, 1.0)},
    "Wraith": {BODY: (0.55, 0.60, 0.75), ACCENT: (0.2, 0.25, 0.4), EYE: (0.6, 0.9, 1.0)},
    "Mushroom": {BODY: (0.70, 0.30, 0.25), ACCENT: (0.95, 0.9, 0.8)},
    "Imp": {BODY: (0.80, 0.25, 0.10), ACCENT: (0.3, 0.05, 0.02)},
    "Mimic": {BODY: (0.42, 0.26, 0.14), ACCENT: (0.95, 0.8, 0.3)},
    "Knight": {BODY: (0.25, 0.27, 0.30), ACCENT: (0.3, 0.9, 0.7), EYE: (0.3, 0.9, 0.7)},
    "Ogre": {BODY: (0.65, 0.55, 0.40), ACCENT: (0.35, 0.2, 0.1)},
    "OgreTwinHead": {BODY: (0.65, 0.55, 0.40), ACCENT: (0.35, 0.2, 0.1)},
    "Hound": {BODY: (0.55, 0.12, 0.10), ACCENT: (0.95, 0.9, 0.8)},
    "Serpent": {BODY: (0.15, 0.40, 0.38), ACCENT: (0.9, 0.85, 0.3)},
    "Moth": {BODY: (0.45, 0.40, 0.55), ACCENT: (0.95, 0.85, 0.5), EYE: (0.2, 0.2, 0.25)},
    "Slagback": {BODY: (0.24, 0.13, 0.10), ACCENT: (1.0, 0.42, 0.08), EYE: (1.0, 0.78, 0.3), TRIM: (0.28, 0.26, 0.24)},
    "RimeLurker": {BODY: (0.60, 0.68, 0.76), ACCENT: (0.72, 0.92, 1.0), EYE: (0.86, 1.0, 1.0)},
    "PrismWarden": {BODY: (0.55, 0.35, 0.85), ACCENT: (0.85, 0.92, 1.0), EYE: (1.0, 1.0, 1.0)},
    "ArcSentry": {BODY: (0.42, 0.30, 0.12), ACCENT: (0.55, 0.85, 1.0), EYE: (0.55, 0.85, 1.0), TRIM: (0.16, 0.15, 0.14)},
    "GloamStalker": {BODY: (0.07, 0.06, 0.09), ACCENT: (0.20, 0.18, 0.26), EYE: (0.85, 0.9, 1.0), BONE: (0.82, 0.80, 0.74)},
    "Stonewatch": {BODY: (0.50, 0.49, 0.46), ACCENT: (0.40, 0.39, 0.37), EYE: (0.75, 0.95, 0.8), TRIM: (0.40, 0.39, 0.37)},
    "VeinLeech": {BODY: (0.30, 0.08, 0.10), ACCENT: (1.0, 0.22, 0.22), EYE: (1.0, 0.4, 0.3)},
    "Echo": {BODY: (0.62, 0.62, 0.68), ACCENT: (0.75, 0.55, 1.0), EYE: (0.85, 0.75, 1.0)},
}
