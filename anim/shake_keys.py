"""shake_keys: Fallout 4's camera shake, from the player's own CameraShake.nif, for plugin/camera.h.

    shake_keys.py F4_DATA OUT.tsv

Meshes\\Actors\\Character\\CameraShake.nif holds one node turned by a NiTransformData with x, y and z rotation keys (101 each, one every
1/30 s, looping, quadratic: time, value, forward and backward tangent). Fallout 4 plays them scaled by the shake's strength
(GetCameraShake 0x14082dd50). Written: axis, time (s), value and tangents (radians).
"""
import struct
import sys
from pathlib import Path

import common_ba2 as ba2

NIF = "Meshes\\Actors\\Character\\CameraShake.nif"


def block(d, want):
    """the first block of a type in a Fallout 4 .nif"""
    o = d.index(b"\n") + 1 + 4 + 1 + 4  # version, endian, user version
    count, _stream = struct.unpack_from("<II", d, o)
    o += 8
    for _ in range(4):  # author, a process script, an export script, a max file path
        o += 1 + d[o]
    n, = struct.unpack_from("<H", d, o)
    o += 2
    types = []
    for _ in range(n):
        k, = struct.unpack_from("<I", d, o)
        types.append(d[o + 4:o + 4 + k].decode())
        o += 4 + k
    index = struct.unpack_from("<%dH" % count, d, o)
    o += 2 * count
    sizes = struct.unpack_from("<%dI" % count, d, o)
    o += 4 * count
    strings, _longest = struct.unpack_from("<II", d, o)
    o += 8
    for _ in range(strings):
        o += 4 + struct.unpack_from("<I", d, o)[0]
    o += 4 + 4 * struct.unpack_from("<I", d, o)[0]  # groups
    for i, size in zip(index, sizes):
        if types[i & 0x7FFF] == want:
            return d[o:o + size]
        o += size
    raise SystemExit("no %s in %s" % (want, NIF))


def keys(b):
    n, kind = struct.unpack_from("<II", b, 0)
    if n != 1 or kind != 4:
        raise SystemExit("CameraShake.nif's rotation isn't x, y, z keys (%d, %d)" % (n, kind))
    o, out = 8, []
    for axis in "xyz":
        count, interp = struct.unpack_from("<II", b, o)
        o += 8
        if interp != 2:
            raise SystemExit("CameraShake.nif's %s keys aren't quadratic (%d)" % (axis, interp))
        for _ in range(count):
            out.append((axis,) + struct.unpack_from("<4f", b, o))
            o += 16
    return out


def main():
    for p in sorted(Path(sys.argv[1]).glob("Fallout4 - Meshes*.ba2")):
        a = ba2.BA2(str(p))
        if NIF.lower() in a.by_name:
            ks = keys(block(a.read(NIF), "NiTransformData"))
            break
    else:
        raise SystemExit("no CameraShake.nif in %s" % sys.argv[1])
    Path(sys.argv[2]).write_text("# Fallout 4's CameraShake.nif (anim/shake_keys.py): axis, time, value, tangents\n" +
                                 "".join("%s\t%.6f\t%.7g\t%.7g\t%.7g\n" % k for k in ks))
    print("camera shake: %d keys" % len(ks))


if __name__ == "__main__":
    main()
