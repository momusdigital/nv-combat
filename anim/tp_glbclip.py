# From our Fallout 4 power armor mod's converter.
"""Reading a glTF (.glb) written by HavokLib's hk_to_gltf: its nodes (the F4 skeleton, reference pose), and its first
animation sampled at any time (forward kinematics). The files stay Z-up, as Havok's are."""
import json
import math
import struct

import numpy as np


def load(p):
    d = open(p, "rb").read()
    jl = struct.unpack_from("<I", d, 12)[0]
    j = json.loads(d[20:20 + jl])
    return j, d[20 + jl + 8:]


def acc(j, b, i):
    a = j["accessors"][i]
    bv = j["bufferViews"][a["bufferView"]]
    n = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[a["type"]]
    ct = a["componentType"]
    fmt = {5126: "f", 5123: "H", 5121: "B", 5122: "h"}[ct]
    sz = struct.calcsize(fmt)
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", sz * n)
    out = []
    for k in range(a["count"]):
        v = struct.unpack_from("<" + fmt * n, b, off + k * stride)
        if a.get("normalized") and ct == 5123:
            v = tuple(x / 65535 for x in v)
        if a.get("normalized") and ct == 5122:
            v = tuple(max(x / 32767, -1) for x in v)
        out.append(v if n > 1 else v[0])
    return out

def q2m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])

def slerp(a, b, u):
    a = np.array(a); b = np.array(b)
    d = np.dot(a, b)
    if d < 0: b, d = -b, -d
    if d > 0.9995: r = a + u * (b - a); return r / np.linalg.norm(r)
    th = math.acos(d); return (math.sin((1 - u) * th) * a + math.sin(u * th) * b) / math.sin(th)

def mend(path, tracks, duration):
    """The clip's keys, 60 a second, from the .hkx beside it instead of the decoder's (hkspline.py says why): {what: how many tracks}"""
    from pathlib import Path
    import hkspline
    done = {"taken": 0, "not matched": 0}
    hkx = Path(path).with_suffix(".hkx")
    if not duration or not hkx.exists():
        return done
    times = np.linspace(0.0, duration, int(round(duration * 60)) + 1)
    for node, parts in (hkspline.frames(hkx, times) or {}).items():  # hk_to_gltf's nodes are the skeleton's bones, in order
        for what, true, near in (("translation", parts[0], 0.02), ("rotation", parts[1], 0.001)):
            t, v = tracks.get((node, what), ((), ()))
            if len(v) < 2 or true is None:
                continue
            if min(np.linalg.norm(true[0] - v[0]), np.linalg.norm(true[0] + v[0]) if what == "rotation" else 9) > near:
                done["not matched"] += 1  # an additive clip decoded onto the reference pose: not the values in the file
            else:
                tracks[(node, what)] = (times, [tuple(x) for x in true])
                done["taken"] += 1
    return done


class Clip:
    def __init__(self, path):
        j, b = load(path)
        self.j = j
        self.nodes = j["nodes"]
        self.names = [n.get("name", "n%d" % i) for i, n in enumerate(self.nodes)]
        self.parent = {}
        for i, n in enumerate(self.nodes):
            for c in n.get("children", []):
                self.parent[c] = i
        self.tracks = {}
        self.duration = 0
        for an in j.get("animations", [])[:1]:
            for ch in an["channels"]:
                s = an["samplers"][ch["sampler"]]
                t = np.array(acc(j, b, s["input"])); v = acc(j, b, s["output"])
                self.tracks[(ch["target"]["node"], ch["target"]["path"])] = (t, v)
                self.duration = max(self.duration, t[-1])
        self.mended = mend(path, self.tracks, self.duration)

    def local(self, i, t):
        n = self.nodes[i]
        T = np.array(n.get("translation", [0, 0, 0]), float)
        R = n.get("rotation", [0, 0, 0, 1])
        for path in ("translation", "rotation"):
            tr = self.tracks.get((i, path))
            if not tr: continue
            ts, vs = tr
            k = int(np.searchsorted(ts, t, side="right")) - 1
            k = max(0, min(k, len(ts) - 1))
            if k + 1 < len(ts) and ts[k + 1] > ts[k]:
                u = (t - ts[k]) / (ts[k + 1] - ts[k]); u = max(0, min(1, u))
            else:
                u = 0
            if path == "translation":
                a = np.array(vs[k]); bb = np.array(vs[min(k + 1, len(vs) - 1)])
                T = a + u * (bb - a)
            else:
                R = slerp(vs[k], vs[min(k + 1, len(vs) - 1)], u)
        return T, np.array(R)

    def world(self, t, rest=False):
        W = {}
        def get(i):
            if i in W: return W[i]
            if rest and self.parent.get(i) is not None:
                n = self.nodes[i]; T = np.array(n.get("translation", [0, 0, 0]), float); R = n.get("rotation", [0, 0, 0, 1])
            elif rest:
                # the skeleton's top node: hk_to_gltf gives Root a 180 degree turn about X in the reference pose that
                # the clips never have (identity in every frame), so the reference uses the clip's own value
                T, R = self.local(i, 0)
            else:
                T, R = self.local(i, t)
            M = np.eye(4); M[:3, :3] = q2m(R); M[:3, 3] = T
            p = self.parent.get(i)
            W[i] = get(p) @ M if p is not None else M
            return W[i]
        for i in range(len(self.nodes)): get(i)
        return {self.names[i]: W[i] for i in W}
