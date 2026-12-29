"""Forward kinematics on the vanilla male skeleton, for posing KF frames by where joints end up.

Rotations are 3x3 matrices that map a bone's local vectors into its parent's space (world = parent * local), the
same convention a KF quaternion key converts to with q_to_m. Positions are in Bip01 space: x right, y forward, z up.
"""
import math
from pyffi.formats.nif import NifFormat


def q_to_m(q):
    w, x, y, z = q
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
            [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
            [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]]


def m_to_q(m):
    tr = m[0][0] + m[1][1] + m[2][2]
    if tr > 0:
        s = math.sqrt(tr + 1.0) * 2
        q = (0.25 * s, (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s)
    elif m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        s = math.sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2
        q = ((m[2][1] - m[1][2]) / s, 0.25 * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s)
    elif m[1][1] > m[2][2]:
        s = math.sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2
        q = ((m[0][2] - m[2][0]) / s, (m[0][1] + m[1][0]) / s, 0.25 * s, (m[1][2] + m[2][1]) / s)
    else:
        s = math.sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2
        q = ((m[1][0] - m[0][1]) / s, (m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, 0.25 * s)
    n = math.sqrt(sum(c * c for c in q))
    q = tuple(c / n for c in q)
    return q if q[0] >= 0 else tuple(-c for c in q)


def mm(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def mv(a, v):
    return tuple(sum(a[i][k] * v[k] for k in range(3)) for i in range(3))


def tr(a):
    return [list(r) for r in zip(*a)]


def axis_angle(axis, deg):
    x, y, z = norm(axis)
    h = math.radians(deg) / 2
    s = math.sin(h)
    return q_to_m((math.cos(h), x * s, y * s, z * s))


def norm(v):
    n = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / n for c in v)


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def turn(src, dst):
    """The smallest rotation taking direction src onto direction dst."""
    src, dst = norm(src), norm(dst)
    ax = cross(src, dst)
    if math.sqrt(dot(ax, ax)) < 1e-9:
        return [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
    return axis_angle(ax, math.degrees(math.acos(max(-1.0, min(1.0, dot(src, dst))))))


class Skeleton:
    def __init__(self, path):
        d = NifFormat.Data()
        with open(path, "rb") as f:
            d.read(f)
        self.parent, self.bind_t, self.bind_r = {}, {}, {}

        def walk(n, parent):
            if not isinstance(n, NifFormat.NiNode):
                return
            nm = n.name.decode()
            r = n.rotation
            self.parent[nm] = parent
            self.bind_t[nm] = (n.translation.x, n.translation.y, n.translation.z)
            # NIF rows are the transpose of the parent-from-local matrix
            self.bind_r[nm] = [[r.m_11, r.m_21, r.m_31], [r.m_12, r.m_22, r.m_32], [r.m_13, r.m_23, r.m_33]]
            for c in n.children:
                if c:
                    walk(c, nm)
        for r in d.roots:
            walk(r, None)

    def world(self, local):
        """local: bone -> (R, T) overriding the bind pose. Returns bone -> (world R, world position), Bip01 = origin."""
        out = {}

        def get(nm):
            if nm in out:
                return out[nm]
            if nm == "Bip01" or self.parent.get(nm) is None:
                out[nm] = ([[1, 0, 0], [0, 1, 0], [0, 0, 1]], (0.0, 0.0, 0.0))
                return out[nm]
            r, t = local.get(nm, (self.bind_r[nm], self.bind_t[nm]))
            pr, pt = get(self.parent[nm])
            out[nm] = (mm(pr, r), tuple(a + b for a, b in zip(pt, mv(pr, t))))
            return out[nm]
        for nm in self.parent:
            get(nm)
        return out
