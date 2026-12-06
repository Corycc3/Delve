"""
Tiny low-poly modelling kit for Delve.

Every shape is built as the convex hull of a point cloud, so faces are always oriented outward and
the faceted look comes for free. Non-convex things (axes, ribcages, wings) are unions of convex parts.
Units are centimetres in Unreal space: X forward, Y right, Z up.
"""
import math
import numpy as np
from scipy.spatial import ConvexHull

# ---- Material roles (must match EModelRole in DelveModels.h) ----------------------------------
METAL, GRIP, TRIM, GEM, SKIN, CLOTH, CLOTH2, LEATHER, HAIR, BODY, ACCENT, EYE, DARK, BONE, FLESH, WOOD = range(16)
ROLE_NAMES = ["Metal", "Grip", "Trim", "Gem", "Skin", "Cloth", "Cloth2", "Leather", "Hair",
              "Body", "Accent", "Eye", "Dark", "Bone", "Flesh", "Wood"]


# Faces meeting at more than this angle keep a hard edge (matches DelveModels.cpp).
DEFAULT_CREASE = 60

# Global smoothness: every curved primitive gets this many times the segments it asks for.
QUALITY = 1.8


def _q(n, lo=3):
    return max(lo, int(round(n * QUALITY)))


# ---- Point clouds ---------------------------------------------------------------------------------
def ring(r_y, r_z=None, n=8, x=0.0, phase=0.0):
    """A ring of points in the YZ plane at height x along the X axis."""
    r_z = r_y if r_z is None else r_z
    n = _q(n)
    return [(x, r_y * math.cos(phase + 2 * math.pi * i / n), r_z * math.sin(phase + 2 * math.pi * i / n)) for i in range(n)]


def zring(rx, ry=None, n=8, z=0.0, phase=None):
    """A ring of points in the XY plane at height z (for things standing upright)."""
    ry = rx if ry is None else ry
    n = _q(n)
    phase = (math.pi / n) if phase is None else phase
    return [(rx * math.cos(phase + 2 * math.pi * i / n), ry * math.sin(phase + 2 * math.pi * i / n), z) for i in range(n)]


def box_pts(sx, sy, sz, c=(0, 0, 0), bevel=0.0):
    hx, hy, hz = sx / 2, sy / 2, sz / 2
    pts = []
    if bevel <= 0:
        for x in (-hx, hx):
            for y in (-hy, hy):
                for z in (-hz, hz):
                    pts.append((x, y, z))
    else:
        b = min(bevel, hx * 0.9, hy * 0.9, hz * 0.9)
        for x in (-hx, hx):
            for y in (-hy + b, hy - b):
                for z in (-hz + b, hz - b):
                    pts.append((x if x > 0 else x, y, z))
        for x in (-hx + b, hx - b):
            for y in (-hy, hy):
                for z in (-hz + b, hz - b):
                    pts.append((x, y, z))
        for x in (-hx + b, hx - b):
            for y in (-hy + b, hy - b):
                for z in (-hz, hz):
                    pts.append((x, y, z))
    return [(p[0] + c[0], p[1] + c[1], p[2] + c[2]) for p in pts]


def ellipsoid_pts(rx, ry, rz, c=(0, 0, 0), nu=8, nv=5, zmin=-1.0, zmax=1.0):
    """Points on an ellipsoid. zmin/zmax (in -1..1) cut it into a dome or bowl."""
    nu, nv = _q(nu, 4), _q(nv, 2)
    pts = []
    for j in range(nv + 1):
        v = -math.pi / 2 + math.pi * j / nv
        s = math.sin(v)
        if s < zmin - 1e-6 or s > zmax + 1e-6:
            continue
        cr = math.cos(v)
        if cr < 1e-6:
            pts.append((c[0], c[1], c[2] + rz * s))
            continue
        for i in range(nu):
            u = 2 * math.pi * i / nu + (math.pi / nu if j % 2 else 0)
            pts.append((c[0] + rx * cr * math.cos(u), c[1] + ry * cr * math.sin(u), c[2] + rz * s))
    for s in (zmin, zmax):
        if -1 < s < 1:
            cr = math.sqrt(max(0.0, 1 - s * s))
            for i in range(nu):
                u = 2 * math.pi * i / nu
                pts.append((c[0] + rx * cr * math.cos(u), c[1] + ry * cr * math.sin(u), c[2] + rz * s))
    return pts


def capsule_pts(a, b, r, n=6):
    """A faceted rod from a to b (two rings of points plus end caps)."""
    n = _q(n)
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    L = np.linalg.norm(d)
    d = d / L if L > 1e-9 else np.array([0, 0, 1.0])
    helper = np.array([0, 0, 1.0]) if abs(d[2]) < 0.9 else np.array([1.0, 0, 0])
    u = np.cross(d, helper); u /= np.linalg.norm(u)
    v = np.cross(d, u)
    pts = []
    for i in range(n):
        ang = 2 * math.pi * i / n
        off = (u * math.cos(ang) + v * math.sin(ang)) * r
        pts.append(tuple(a + off))
        pts.append(tuple(b + off))
    pts.append(tuple(a - d * r * 0.6))
    pts.append(tuple(b + d * r * 0.6))
    return pts


def rod_pts(a, b, r0, r1=None, n=6):
    """A faceted tapered cylinder from a (radius r0) to b (radius r1), flat ends."""
    r1 = r0 if r1 is None else r1
    n = _q(n)
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    d = d / np.linalg.norm(d)
    helper = np.array([0, 0, 1.0]) if abs(d[2]) < 0.9 else np.array([1.0, 0, 0])
    u = np.cross(d, helper); u /= np.linalg.norm(u)
    v = np.cross(d, u)
    pts = []
    for i in range(n):
        ang = 2 * math.pi * i / n + math.pi / n
        dirv = u * math.cos(ang) + v * math.sin(ang)
        pts.append(tuple(a + dirv * r0))
        pts.append(tuple(b + dirv * r1))
    return pts


def limb_pts(a, b, r0, r1=None, n=10, rings=4):
    """A smooth tapered capsule: the hull of two spheres (style C4's main building block)."""
    r1 = r0 if r1 is None else r1
    return ellipsoid_pts(r0, r0, r0, a, n, rings) + ellipsoid_pts(r1, r1, r1, b, n, rings)


def cone_pts(base, tip, r, n=6):
    base, tip = np.array(base, float), np.array(tip, float)
    pts = rod_pts(base, base + (tip - base) * 0.001, r, r, n)[0::2]   # rod_pts already applies QUALITY
    return pts + [tuple(tip)]


def xform(pts, rot=(0, 0, 0), t=(0, 0, 0), s=(1, 1, 1)):
    """Scale, then rotate (pitch about Y, yaw about Z, roll about X, in degrees), then translate."""
    P = np.array(pts, float) * np.array(s, float)
    pitch, yaw, roll = [math.radians(a) for a in rot]
    Rx = np.array([[1, 0, 0], [0, math.cos(roll), -math.sin(roll)], [0, math.sin(roll), math.cos(roll)]])
    Ry = np.array([[math.cos(pitch), 0, -math.sin(pitch)], [0, 1, 0], [math.sin(pitch), 0, math.cos(pitch)]])  # +pitch lifts +X up
    Rz = np.array([[math.cos(yaw), -math.sin(yaw), 0], [math.sin(yaw), math.cos(yaw), 0], [0, 0, 1]])
    P = P @ Rx.T @ Ry.T @ Rz.T
    return [tuple(p) for p in (P + np.array(t, float))]


def mirror_y(pts):
    return [(p[0], -p[1], p[2]) for p in pts]


# ---- Hull to triangles ----------------------------------------------------------------------------
def hull(pts):
    """Convex hull of the points as a list of outward-facing triangles [(a,b,c), ...]."""
    P = np.unique(np.round(np.array(pts, float), 3), axis=0)
    H = ConvexHull(P)
    centre = P[H.vertices].mean(axis=0)
    tris = []
    for simplex in H.simplices:
        a, b, c = P[simplex[0]], P[simplex[1]], P[simplex[2]]
        n = np.cross(b - a, c - a)
        if np.dot(n, (a + b + c) / 3 - centre) < 0:
            b, c = c, b
        tris.append((tuple(a), tuple(b), tuple(c)))
    return tris


# ---- Models -----------------------------------------------------------------------------------------
class Piece:
    def __init__(self, slot, pivot):
        self.slot = slot
        self.pivot = tuple(float(v) for v in pivot)
        self.sections = {}   # role -> list of triangles (pivot-relative)
        self.crease = {}     # role -> crease angle in degrees (sharper edges than the default 60)

    def add(self, role, pts, world=False):
        """Adds the hull of pts. Points are pivot-relative unless world=True."""
        if world:
            pts = [(p[0] - self.pivot[0], p[1] - self.pivot[1], p[2] - self.pivot[2]) for p in pts]
        self.sections.setdefault(role, []).extend(hull(pts))
        return self

    def add_mesh(self, role, tris, world=False, crease=None):
        """Adds ready-made outward-wound triangles (from shapes.py). Pivot-relative unless world=True.
        crease (degrees) makes this role's section in this piece keep edges sharper than 60 degrees
        crisp (chiselled stone); the smallest value asked for wins."""
        if crease is not None:
            self.crease[role] = min(self.crease.get(role, DEFAULT_CREASE), crease)
        if world:
            px, py, pz = self.pivot
            tris = [tuple((v[0] - px, v[1] - py, v[2] - pz) for v in t) for t in tris]
        self.sections.setdefault(role, []).extend(tris)
        return self

    def tri_count(self):
        return sum(len(t) for t in self.sections.values())


class Model:
    def __init__(self, name, ref_radius=0.0, ref_half_height=0.0, display_scale=1.0, category="item"):
        self.name = name
        self.ref_radius = ref_radius
        self.ref_half_height = ref_half_height
        self.display_scale = display_scale
        self.category = category
        self.pieces = []

    def piece(self, slot, pivot=(0, 0, 0)):
        p = Piece(slot, pivot)
        self.pieces.append(p)
        return p

    def tri_count(self):
        return sum(p.tri_count() for p in self.pieces)

    def assembled(self, with_crease=False):
        """[(role, tri)] with every piece at its rest pivot ([(role, tri, crease)] with with_crease)."""
        out = []
        for p in self.pieces:
            for role, tris in p.sections.items():
                c = p.crease.get(role, DEFAULT_CREASE)
                for t in tris:
                    tri = tuple(tuple(np.add(v, p.pivot)) for v in t)
                    out.append((role, tri, c) if with_crease else (role, tri))
        return out
