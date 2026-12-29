"""Sample New Vegas KF animation channels at arbitrary times (PyFFI blocks in, plain tuples out).

Supports NiTransformInterpolator (linear/quadratic/TBC keys sampled linearly, quaternion or XYZ rotations) and
NiBSpline(Comp)TransformInterpolator (open uniform cubic B-splines, the format Bethesda's compressed KFs use).
"""
import math


def _norm_q(q):
    n = math.sqrt(sum(c * c for c in q)) or 1.0
    return tuple(c / n for c in q)


def slerp(a, b, t):
    dot = sum(x * y for x, y in zip(a, b))
    if dot < 0:
        b, dot = tuple(-c for c in b), -dot
    if dot > 0.9995:
        return _norm_q(tuple(x + (y - x) * t for x, y in zip(a, b)))
    th = math.acos(max(-1.0, min(1.0, dot)))
    s = math.sin(th)
    wa, wb = math.sin((1 - t) * th) / s, math.sin(t * th) / s
    return tuple(wa * x + wb * y for x, y in zip(a, b))


def euler_to_q(x, y, z):
    # Gamebryo XYZ rotation keys: rotate about X, then Y, then Z (applied as R = Rz * Ry * Rx).
    cx, sx = math.cos(x / 2), math.sin(x / 2)
    cy, sy = math.cos(y / 2), math.sin(y / 2)
    cz, sz = math.cos(z / 2), math.sin(z / 2)
    return (cz * cy * cx + sz * sy * sx, cz * cy * sx - sz * sy * cx, cz * sy * cx + sz * cy * sx,
            sz * cy * cx - cz * sy * sx)


def _lin_keys(keys, t, lerp):
    if not keys:
        return None
    if t <= keys[0][0]:
        return keys[0][1]
    for (t0, v0), (t1, v1) in zip(keys, keys[1:]):
        if t <= t1:
            f = 0.0 if t1 == t0 else (t - t0) / (t1 - t0)
            return lerp(v0, v1, f)
    return keys[-1][1]


def _vlerp(a, b, f):
    return tuple(x + (y - x) * f for x, y in zip(a, b))


def _bspline(cps, u):
    """Open uniform cubic B-spline over n control points, u in [0, 1]."""
    n = len(cps)
    if n == 0:
        return None
    if n < 4:
        return _lin_keys([(i / max(1, n - 1), c) for i, c in enumerate(cps)], u, _vlerp)
    p = 3
    knots = [0.0] * (p + 1) + [float(i) for i in range(1, n - p)] + [float(n - p)] * (p + 1)
    x = max(0.0, min(1.0, u)) * (n - p)
    k = min(max(p, int(x) + p), n - 1)
    d = [list(cps[j + k - p]) for j in range(p + 1)]
    for r in range(1, p + 1):
        for j in range(p, r - 1, -1):
            i = j + k - p
            den = knots[i + p + 1 - r] - knots[i]
            a = 0.0 if den == 0 else (x - knots[i]) / den
            d[j] = [(1 - a) * d[j - 1][c] + a * d[j][c] for c in range(len(d[j]))]
    return tuple(d[p])


class Channel:
    """translation(t) -> (x,y,z) or None, rotation(t) -> (w,x,y,z) or None, scale(t) -> float or None."""

    def __init__(self, ip):
        self.ip = ip
        self.kind = type(ip).__name__
        self.t_keys = self.r_keys = None
        tr, rot = ip.translation, ip.rotation
        self.static_t = (tr.x, tr.y, tr.z)
        self.static_r = (rot.w, rot.x, rot.y, rot.z)
        self.static_s = ip.scale
        if self.kind == "NiTransformInterpolator":
            d = ip.data
            if d:
                self.t_keys = [(k.time, (k.value.x, k.value.y, k.value.z)) for k in d.translations.keys] or None
                if d.rotation_type == 4:
                    axes = [[(k.time, k.value) for k in d.xyz_rotations[i].keys] for i in range(3)]
                    times = sorted({t for ax in axes for t, _ in ax})
                    if times:
                        self.r_keys = [(t, euler_to_q(*[(_lin_keys(ax, t, lambda a, b, f: a + (b - a) * f) or 0.0)
                                                         for ax in axes])) for t in times]
                else:
                    self.r_keys = [(k.time, (k.value.w, k.value.x, k.value.y, k.value.z))
                                   for k in d.quaternion_keys] or None
        else:  # B-spline
            self.start, self.stop = ip.start_time, ip.stop_time
            self.t_cps = [tuple(v) for v in ip.get_translations()] or None
            self.r_cps = [tuple(v) for v in ip.get_rotations()] or None

    def _u(self, t):
        return 0.0 if self.stop == self.start else (t - self.start) / (self.stop - self.start)

    def translation(self, t):
        if self.kind == "NiTransformInterpolator":
            v = _lin_keys(self.t_keys, t, _vlerp) if self.t_keys else None
            return v if v is not None else self.static_t
        return _bspline(self.t_cps, self._u(t)) if self.t_cps else self.static_t

    def rotation(self, t):
        if self.kind == "NiTransformInterpolator":
            v = _lin_keys(self.r_keys, t, slerp) if self.r_keys else None
            return _norm_q(v) if v is not None else _norm_q(self.static_r)
        return _norm_q(_bspline(self.r_cps, self._u(t))) if self.r_cps else _norm_q(self.static_r)

    def has_translation(self):
        return bool(self.t_keys if self.kind == "NiTransformInterpolator" else self.t_cps)

    def has_rotation(self):
        return bool(self.r_keys if self.kind == "NiTransformInterpolator" else self.r_cps)

    # A channel without keys can still hold a fixed value (the vanilla idle's NonAccum carries the body's 90-degree
    # turn that way); -FLT_MAX means "not animated".
    def fixed_translation(self):
        return None if self.has_translation() or self.static_t[0] < -1e37 else self.static_t

    def fixed_rotation(self):
        return None if self.has_rotation() or self.static_r[0] < -1e37 else _norm_q(self.static_r)


def block_name(cb):
    n = cb.get_node_name()
    return n.decode() if isinstance(n, bytes) else str(n)
