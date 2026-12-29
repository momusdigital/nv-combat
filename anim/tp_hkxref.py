# From our Fallout 4 power armor mod's converter.
"""An F4 animation's extracted motion: the hkaDefaultAnimatedReferenceFrame of a Havok 2014 (64-bit) packfile, which
hk_to_gltf leaves out. Found by its layout: up (0,0,1,0) and forward vectors, the duration, then an hkArray of
samples (x, y, z, yaw) right after the object, one per frame. Furniture clips keep the body still and move it here:
F4's power armor EnterFromStand starts the player 75.8 units behind the frame and walks them in from 3.5 s."""
import struct

import numpy as np


def samples(path):
    """(duration, forward, samples (n, 4)) or None."""
    d = open(path, "rb").read()
    for off in range(0, len(d) - 64, 16):
        a = struct.unpack_from("<8f", d, off)
        if a[:4] == (0.0, 0.0, 1.0, 0.0) and a[7] == 0.0 and 0.99 < abs(a[4]) + abs(a[5]) + abs(a[6]) < 1.01:
            dur = struct.unpack_from("<f", d, off + 32)[0]
            n = struct.unpack_from("<I", d, off + 48)[0]
            if not (0 < dur < 600 and 0 < n < 100000):
                continue
            start = (off + 56 + 15) // 16 * 16
            return dur, np.array(a[4:7]), np.frombuffer(d[start:start + 16 * n], "<f4").reshape(n, 4).astype(float)
    return None


def at(ref, t):
    """The motion (x, y, z, yaw) at time t, linear between samples."""
    dur, _f, S = ref
    if len(S) == 1:
        return S[0]
    u = min(max(t / dur, 0.0), 1.0) * (len(S) - 1)
    k = min(int(u), len(S) - 2)
    return S[k] + (u - k) * (S[k + 1] - S[k])


def events(path):
    """the clip's own events, {name: seconds}: hkaAnnotationTrack's (time, text) pairs, found by their pointers"""
    import re
    import struct
    d = open(path, "rb").read()
    base = 0x40 if d[0x40:0x49] == b"__classna" else 0x50
    out = {}
    for i in range(struct.unpack_from("<I", d, 0x14)[0]):
        o = base + i * 0x40
        if not d[o:o + 8] == b"__data__":
            continue
        start, fixes, end = struct.unpack_from("<3I", d, o + 20)
        for p in range(start + fixes, start + end, 8):
            s, t = struct.unpack_from("<ii", d, p)
            text = d[start + t:start + t + 60].split(b"\0")[0] if s >= 8 else b""
            if re.fullmatch(rb"[A-Za-z][\w.:]{3,58}", text):
                when = struct.unpack_from("<f", d, start + s - 8)[0]
                if 1e-3 < when < 20:
                    out[text.decode()] = when
    return out
