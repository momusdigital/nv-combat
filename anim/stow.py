"""stow: a weapon that is put away hangs as New Vegas hangs it (26 Dec 2026: sledges stuck out sideways, guns lay turned on every back).

New Vegas parents the Weapon node to the hand or to the back, thigh or hip (a clip's "prn:" text key), and the same node's angle is
right for only one of the two. Fallout 4's clips say nothing of New Vegas's back, so in equip, unequip and holster clips the Weapon
track is New Vegas's own while the weapon is not in the hand: before Attach, from Detach on, and all through a holster clip.

    stow.py OUR_FOLDER NV_FOLDER [--check]   the clips of a built set put right (or only measured) against New Vegas's own
"""
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from pyffi.formats.nif import NifFormat  # noqa: E402
from kfsample import Channel, block_name  # noqa: E402


def load(p):
    d = NifFormat.Data()
    with open(p, "rb") as f:
        d.read(f)
    return d


def weapon(seq):
    return next((cb for cb in seq.controlled_blocks if block_name(cb) == "Weapon" and "Transform" in type(cb.interpolator).__name__), None)


def away(name, seq):
    """(from, to) in seconds while the weapon hangs, or None"""
    n = name.lower()
    keys = {bytes(k.value).decode("latin1").strip().lower(): k.time for k in seq.text_keys.text_keys} if seq.text_keys else {}
    if n.endswith("holster"):
        return 0.0, seq.stop_time
    if n.endswith("unequip"):
        return (keys["detach"], seq.stop_time) if "detach" in keys else None
    if n.endswith("equip"):
        return (0.0, keys["attach"]) if "attach" in keys else None
    return None


def at(cb, t):
    c = Channel(cb.interpolator)
    q = c.rotation(t) if c.has_rotation() else c.fixed_rotation()
    p = c.translation(t) if c.has_translation() else c.fixed_translation()
    return None if q is None else np.array(q, float), None if p is None else np.array(p, float)


def put(path, nv_path, make_interp):
    """OUR clip's Weapon track over New Vegas's where the weapon hangs. True: changed"""
    name = Path(path).stem
    d, nv = load(path), load(nv_path)
    seq, ns = d.roots[0], nv.roots[0]
    if name.lower().endswith("holster"):  # nothing but where the weapon hangs is in it: New Vegas's own file
        Path(path).write_bytes(Path(nv_path).read_bytes())
        return True
    w, span, a, b = away(name, seq), away(name, ns), weapon(seq), weapon(ns)
    if not w or not span or a is None or b is None:
        return False
    k = seq.stop_time / max(ns.stop_time, 1e-6)
    first = w[0] == 0  # put away at the start (equip) or at the end (unequip)
    edge = w[1] if first else w[0]
    ts = [(float(t), t < edge) for t in np.linspace(0, seq.stop_time, int(round(seq.stop_time * 30)) + 1) if abs(t - edge) > 2e-3]
    ts = sorted(ts + [(edge - .001, True), (edge, False)])  # the change of hands is a step, at the key
    times, rot, pos = [], [], []
    for t, before in ts:
        if before == first:  # New Vegas's value read inside its span: its own track turns over around the key
            q, p = at(b, min(max(t / k, span[0] + (0 if first else .06)), span[1] - (.06 if first else 0)))
        else:
            q, p = at(a, t)
        if q is None or p is None:
            return False
        if rot and np.dot(rot[-1], q) < 0:
            q = -q
        times.append(t), rot.append(tuple(q)), pos.append(tuple(p))
    a.interpolator = make_interp(times, pos, rot, Channel(a.interpolator).static_s)
    with open(path, "wb") as f:
        d.write(f)
    return True


def off(path, nv_path):
    """degrees and units between our Weapon and New Vegas's in the middle of the time it hangs; None: it doesn't in this clip"""
    s, n = load(path).roots[0], load(nv_path).roots[0]
    w, v, a, b = away(Path(path).stem, s), away(Path(path).stem, n), weapon(s), weapon(n)
    if not w or not v or a is None or b is None:
        return None
    (q, p), (r, o) = at(a, sum(w) / 2), at(b, sum(v) / 2)
    return float(np.degrees(2 * np.arccos(min(1, abs(np.dot(q, r)))))), float(np.linalg.norm(p - o)) if p is not None and o is not None else 0.0


def main():
    import tp_build
    ours, nv, bad = Path(sys.argv[1]), Path(sys.argv[2]), 0
    for p in sorted(ours.rglob("*.kf")):
        if p.stem.lower().endswith(("equip", "holster")) and (nv / p.name).exists():
            if "--check" not in sys.argv:
                put(p, nv / p.name, tp_build.make_interp)
            o = off(p, nv / p.name)
            if o:
                bad += o[0] > 1 or o[1] > .5
                print("%-5s %-60s %5.1f degrees %5.1f units off New Vegas's" % ("BAD" if o[0] > 1 or o[1] > .5 else "ok", p.relative_to(ours), *o))
            else:
                print("-     %s: never put away in it, or no key for it" % p.relative_to(ours))
    print("stow: %d bad" % bad)
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
