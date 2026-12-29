#!/usr/bin/env python3
"""f4add: Fallout 4's additive clips put on a pose the way Havok does it.

HavokLib's hk_to_gltf rebuilds an additive clip on the skeleton's reference pose, and gets the positions wrong: its
MorphData gives glm::quat a bone's rotation as (w, x, y, z) where that build of glm takes (x, y, z, w), so every
position difference is turned by another rotation (COM's depth and height come out with their signs flipped, the
Camera's axes swapped). So additive clips are decoded with blend-override="NORMAL" (build_all.py havok_decode raw=True:
the differences as they are stored) and put together here.

A clip's binding says which of Havok's two rules it was made with (hkaAnimationBinding +0x50):
  2 ADDITIVE             bone = base x difference
  1 ADDITIVE_DEPRECATED  bone = difference x base
Proof (25 Dec 2026): the 10mm's turns and looks against Fallout 4's own gun, frame by frame (v2/proof/fp_pose_check.py).
"""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common_glbclip import Clip, q2m, slerp  # noqa: E402

IDN = np.array([0.0, 0.0, 0.0, 1.0])


def qmul(a, b):
    x, y, z, w = a
    X, Y, Z, W = b
    return np.array([w * X + x * W + y * Z - z * Y, w * Y - x * Z + y * W + z * X,
                     w * Z + x * Y - y * X + z * W, w * W - x * X - y * Y - z * Z])


def hint(hkx):
    """hkaAnimationBinding's blendHint: 0 a plain clip, 1 and 2 additive (a Havok 2014 packfile: the data section's
    virtual fixups name each object's class)"""
    d = Path(hkx).read_bytes()
    sec = {}
    for tag in (b"__classnames__", b"__data__"):
        i = d.find(tag + b"\0")
        sec[tag] = struct.unpack_from("<5I", d, i + 20)  # start, local, global and virtual fixups, exports
    names = sec[b"__classnames__"][0]
    start, _, _, vf, ex = sec[b"__data__"]
    for o in range(start + vf, start + ex - 11, 12):
        src, _, name = struct.unpack_from("<iii", d, o)
        if src >= 0 and d[names + name:].startswith(b"hkaAnimationBinding\0"):
            return d[start + src + 0x50]
    raise ValueError("%s: no hkaAnimationBinding" % hkx)


def events(hkx):
    """the clip's own timed marks, [(seconds, text)]: hkaAnimation's annotationTracks (+0x28: 0x18 a track, its marks at
    +0x08, each a time and a string), found through the data section's local fixups"""
    d = Path(hkx).read_bytes()
    sec = {}
    for tag in (b"__classnames__", b"__data__"):
        sec[tag] = struct.unpack_from("<5I", d, d.find(tag + b"\0") + 20)
    names = sec[b"__classnames__"][0]
    start, lf, gf, vf, ex = sec[b"__data__"]
    to = {}
    for o in range(start + lf, start + gf - 7, 8):
        a, b = struct.unpack_from("<ii", d, o)
        if a >= 0:
            to[a] = b
    out = []
    for o in range(start + vf, start + ex - 11, 12):
        src, _, name = struct.unpack_from("<iii", d, o)
        if src < 0 or not d[names + name:].startswith((b"hkaSplineCompressedAnimation\0", b"hkaInterleavedUncompressedAnimation\0",
                                                       b"hkaLosslessCompressedAnimation\0")):
            continue
        for t in range(struct.unpack_from("<i", d, start + src + 0x30)[0]):
            track = to[src + 0x28] + 0x18 * t
            for k in range(struct.unpack_from("<i", d, start + track + 0x10)[0]):
                mark = to[track + 8] + 0x10 * k
                text = start + to[mark + 8]
                out.append((struct.unpack_from("<f", d, start + mark)[0], d[text:d.index(b"\0", text)].decode("latin1")))
    return sorted(out)


class Pose:
    """a skeleton's bones: local places (T, q) in the clip's bone order, and world matrices"""

    def __init__(self, clip, t=0.0):
        self.names, self.parent = clip.names, clip.parent
        self.loc = [(np.array(T, float), np.array(q, float)) for T, q in (clip.local(i, t) for i in range(len(clip.names)))]

    def copy(self):
        p = Pose.__new__(Pose)
        p.names, p.parent, p.loc = self.names, self.parent, list(self.loc)
        return p

    def world(self, *names):
        memo = {}

        def get(i):
            if i not in memo:
                T, q = self.loc[i]
                M = np.eye(4)
                M[:3, :3] = q2m(q / np.linalg.norm(q))
                M[:3, 3] = T
                memo[i] = get(self.parent[i]) @ M if i in self.parent else M
            return memo[i]
        return [get(self.names.index(n)) for n in names]


class Additive:
    def __init__(self, glb, hkx):
        self.clip, self.hint = Clip(glb), hint(hkx)
        assert self.hint in (1, 2), "%s isn't additive" % hkx
        self.duration = self.clip.duration
        self.bones = sorted({i for i, _ in self.clip.tracks})

    def on(self, pose, t, w=1.0):
        """a copy of POSE with the clip at T seconds added at weight W"""
        out = pose.copy()
        for i in self.bones:
            j = out.names.index(self.clip.names[i])
            dT, dq = (np.array(v, float) for v in self.clip.local(i, t))
            if (i, "translation") not in self.clip.tracks:
                dT = np.zeros(3)
            if (i, "rotation") not in self.clip.tracks:
                dq = IDN
            T, q = out.loc[j]
            dq, dT = slerp(IDN, dq, w), dT * w
            if self.hint == 2:
                out.loc[j] = (T + q2m(q) @ dT, qmul(q, dq))
            else:
                out.loc[j] = (dT + q2m(dq) @ T, qmul(dq, q))
        return out
