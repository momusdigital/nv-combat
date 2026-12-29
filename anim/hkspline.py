"""hkspline: a Fallout 4 clip's frames, read from its own .hkx.

HavokLib's hk_to_gltf (as built for Windows and Linux, 27 Dec 2026) shows the clips of a second or less too early: at a time t it gives what the clip has at
t x (1 + 1/30), 1/15 more at half a second, 1/10 at a third; so its last keys come from behind the spline's end (legs in runs up to 47 degrees off, the
two builds each in their own way). Its keys aren't of length one either. With both put into the comparison, 5.9 million of its keys lie on these
splines to 0.02 degrees. A clip is an hkaSplineCompressedAnimation (Havok 2014, 64-bit): blocks of up to 256 frames, in each a spline for every
bone's position and rotation. frames() evaluates them, and tp_glbclip.Clip takes its keys from here.
"""
import math
import struct
from pathlib import Path

import numpy as np

ROT = {0: (4, 4), 1: (5, 1), 2: (6, 2), 3: (3, 1), 4: (2, 2), 5: (16, 4)}  # rotation format: bytes, alignment


def objects(d):
    """The packfile's data section: {class name: [offset of each object]}, {pointer's place: where it points}"""
    sec = {}
    for tag in (b"__classnames__", b"__data__"):
        i = d.find(tag + b"\0")
        if i < 0:
            return {}, {}
        sec[tag] = struct.unpack_from("<5I", d, i + 20)  # start, local, global and virtual fixups, exports
    names = sec[b"__classnames__"][0]
    start, lf, gf, vf, ex = sec[b"__data__"]
    to = {}
    for o in range(start + lf, start + gf - 7, 8):
        a, b = struct.unpack_from("<ii", d, o)
        if a >= 0:
            to[start + a] = start + b
    obj = {}
    for o in range(start + vf, start + ex - 11, 12):
        src, _, name = struct.unpack_from("<iii", d, o)
        if src >= 0:
            obj.setdefault(d[names + name:d.index(b"\0", names + name)].decode("latin1"), []).append(start + src)
    return obj, to


def quat(d, o, kind):
    """One packed rotation (x, y, z, w), or None for a format Fallout 4's clips don't use"""
    if kind == 1:  # three parts of 12 bits, which part is left out, its sign
        n = int.from_bytes(d[o:o + 5], "little")
        part, bits, unit = [(n >> (12 * i) & 0xFFF) for i in range(3)], n >> 36, 0.000345436
        part = [(p - 2047) * unit for p in part]
        gone, minus = bits & 3, bits >> 2 & 1
    elif kind == 2:  # three parts of 15 bits, the two spare bits' which and the third's sign
        a = struct.unpack_from("<3H", d, o)
        part = [((p & 0x7FFF) - 16383) * 0.000043161 for p in a]
        gone, minus = (a[0] >> 15) | (a[1] >> 15) << 1, a[2] >> 15
    elif kind == 5:
        return struct.unpack_from("<4f", d, o)
    else:
        return None
    w = math.sqrt(max(0.0, 1.0 - sum(p * p for p in part)))
    part.insert(gone, -w if minus else w)
    return tuple(part)


def basis(knots, degree, n, t):
    """[time][control point] weights at the times t, in frames: the B-spline's own (de Boor), the last knot belonging to the last span"""
    k = np.array(list(knots), float)
    s = np.clip(np.searchsorted(k, t, side="right") - 1, degree, n - 1)
    b = [np.ones(len(t))]
    for d in range(1, degree + 1):
        new = [np.zeros(len(t)) for _ in range(d + 1)]
        for j in range(d):
            lo, hi = k[s - d + 1 + j], k[s + 1 + j]
            u = b[j] / np.where(hi > lo, hi - lo, np.inf)
            new[j] += (hi - t) * u
            new[j + 1] += (t - lo) * u
        b = new
    w = np.zeros((len(t), n))
    for j in range(degree + 1):
        w[np.arange(len(t)), s - degree + j] = b[j]
    return w


def frames(hkx, seconds):
    """{bone: (positions [time][3], rotations [time][4], of length one, or None for a format that isn't read)} at the times SECONDS (rising), or None: not such a clip"""
    d = Path(hkx).read_bytes()
    obj, to = objects(d)
    found = obj.get("hkaSplineCompressedAnimation")
    if not found:
        return None
    a = found[0]
    tracks = struct.unpack_from("<i", d, a + 0x18)[0]
    length = struct.unpack_from("<f", d, a + 0x14)[0]
    total, blocks, most, masks = struct.unpack_from("<4i", d, a + 0x38)
    if a + 0x58 not in to or a + 0x98 not in to:
        return None
    offs, data = to[a + 0x58], to[a + 0x98]
    when = np.clip(np.asarray(seconds, float) * ((total - 1) / length if length > 0 else 0.0), 0, total - 1)
    when = np.where(abs(when - np.rint(when)) < 1e-3, np.rint(when), when)  # on a frame but for the time's rounding
    place = np.minimum(when // max(most - 1, 1), blocks - 1).astype(int)  # a block's last frame is the next one's first

    def block(b):
        at = base = data + struct.unpack_from("<I", d, offs + 4 * b)[0]
        t = when[place == b] - b * (most - 1)
        count, known = len(t), {}
        head = [struct.unpack_from("<4B", d, at + 4 * i) for i in range(tracks)]
        at += masks

        def align(n):
            nonlocal at
            at = base + (at - base + n - 1) // n * n

        def knots():
            nonlocal at
            n, p = struct.unpack_from("<HB", d, at)
            raw = d[at + 3:at + 3 + n + p + 2]
            at += 3 + n + p + 2
            if (raw, p) not in known:
                known[raw, p] = basis(raw, p, n + 1, t)
            return n + 1, known[raw, p]

        def vector(mask, wide, rest):
            nonlocal at
            n, w = knots() if mask & 0x70 else (0, None)
            align(4)
            out, span = np.full((count, 3), rest), []
            for i in range(3):
                if mask >> (4 + i) & 1:
                    span.append((i, *struct.unpack_from("<2f", d, at)))
                    at += 8
                elif mask >> i & 1:
                    out[:, i] = struct.unpack_from("<f", d, at)[0]
                    at += 4
            if span:
                size, full = (2, 65535.0) if wide else (1, 255.0)
                points = np.frombuffer(d, "<u2" if wide else "u1", n * len(span), at).reshape(n, len(span)) / full
                for k, (i, lo, hi) in enumerate(span):
                    out[:, i] = w @ (lo + (hi - lo) * points[:, k])
                at += n * len(span) * size
            align(4)
            return out

        out = []
        for kinds, pos, rot, scale in head:
            p = vector(pos, kinds & 3, 0.0)
            kind = kinds >> 2 & 15
            size, al = ROT[kind]
            q = np.tile([0.0, 0.0, 0.0, 1.0], (count, 1))
            if rot & 0xF0:
                n, w = knots()
                align(al)
                points = [quat(d, at + i * size, kind) for i in range(n)]
                q = w @ np.array(points) if points[0] else None
                at += n * size
            elif rot & 0x0F:
                align(al)
                one = quat(d, at, kind)
                q = np.tile(one, (count, 1)) if one else None
                at += size
            align(4)
            vector(scale, kinds >> 6, 1.0)
            out.append((p, None if q is None else q / np.linalg.norm(q, axis=1)[:, None]))
        return out
    parts = [block(b) for b in range(blocks)]
    join = lambda i, what: None if any(p[i][what] is None for p in parts) else np.concatenate([p[i][what] for p in parts])
    bone = range(tracks)
    for b in obj.get("hkaAnimationBinding", [])[:1]:
        n = struct.unpack_from("<i", d, b + 0x28)[0]
        if n == tracks and b + 0x20 in to:
            bone = struct.unpack_from("<%dh" % n, d, to[b + 0x20])
    return {i: (join(k, 0), join(k, 1)) for k, i in enumerate(bone)}
