#!/usr/bin/env python3
"""The left-hand animation set: every vanilla weapon animation mirrored left for right, so an actor who lost the
right arm draws, aims, fires, reloads, swings and throws with the left. Built on the player's machine from their own
game files (bsa_extract.py), like the crawl set.

    build_lefthand.py --skeleton vanilla/meshes/characters/_male/skeleton.nif \
        --src vanilla/meshes/characters/_male OUT [--jobs 14] [--only REGEX]

How a bone is mirrored. In the skeleton's root frame the body faces +y with its left-right axis along x (left hand
at x -44, right at +44), so M = diag(-1, 1, 1) is the mirror. With B the bind pose in that frame and b' the bone's
partner (L <-> R; middle bones are their own), a mirrored pose puts b' where b was, reflected:
    W'(b') = M W(b) C(b),   C(b) = B(b)^-1 M B(b')
and in local terms (parent p):  L'(b') = C(p)^-1 L(b) C(b).  Every sampled frame of every bone track is rewritten
that way, under the partner's name. The game frame is used, not the NIF's: in game Bip01 is unrotated and the body's
90-degree turn sits on NonAccum (see build_crawl.py), so the bind is rearranged the same way first.

The Weapon bone. The game re-parents it to the node named by the draw animation's `prn:` text key (0x00923960
attaches it there), so the mirrored keys say `prn: Bip01 L Hand` and the gun moves to the left hand by itself. Its
own track is mirrored relative to that parent, with C(Weapon) a reflection across the gun's own side axis rather
than a partner: the real gun is turned to where its mirror image would be (guns are near enough symmetric), never
turned inside out.
"""
import argparse
import glob
import os
import re
import sys
from multiprocessing import Pool

import numpy as np
from pyffi.formats.nif import NifFormat

from build_crawl import UNSET, make_interp
from fk import Skeleton, q_to_m, m_to_q
from kfsample import Channel, block_name

FPS = 30
# Weapon groups only: the unarmed movement (mt*) is symmetric and stays as it is.
WEAPON = re.compile(r"^(sneak|pa)?(1hp|1hm|2hr|2ha|2hl|2hm|2hh|h2h|1gt|1md|1lm)", re.I)
# Groups with a direction: a mirrored step or turn goes the other way (the creator, 8 Nov: left and right swapped with the
# right arm gone; Bip01 carries the sideways travel), so each is built from its opposite. Attacks keep their names.
SIDED = re.compile(r"^((?:sneak|pa)?(?:1hp|1hm|2hr|2ha|2hl|2hm|2hh|h2h|1gt|1md|1lm)(?:jumpstart|jumploop|jumpland|turn|fast)?)(left|right)(_hurt)?\.kf$",
                   re.I)
SWAPS = ((" L ", " R "), ("Bip01 LUp", "Bip01 RUp"), ("Bip01 LPauldron", "Bip01 RPauldron"))


def partner(nm):
    for a, b in SWAPS:
        if a in nm:
            return nm.replace(a, b)
        if b in nm:
            return nm.replace(b, a)
    return nm


def mat(r, t):
    m = np.eye(4)
    m[:3, :3] = np.array(r, dtype=float)
    m[:3, 3] = t
    return m


class Rig:
    """Bind pose in the game frame and the C matrices."""

    def __init__(self, path):
        sk = Skeleton(path)
        self.parent = dict(sk.parent)
        local = {nm: mat(sk.bind_r[nm], sk.bind_t[nm]) for nm in sk.parent}
        # Game frame: Bip01 unrotated, its 90-degree turn moved onto NonAccum (Bip01 * NonAccum is unchanged).
        if "Bip01 NonAccum" in local and self.parent.get("Bip01 NonAccum") == "Bip01":
            turn = local["Bip01"].copy()
            turn[:3, 3] = 0.0
            local["Bip01"][:3, :3] = np.eye(3)
            local["Bip01 NonAccum"] = turn @ local["Bip01 NonAccum"]
        self.local = local
        self.world = {}
        for nm in sk.parent:
            self._w(nm)
        # The mirror: the axis that separates the hands, through their midpoint (third person: x = 0; the
        # first-person skeleton is its own frame).
        lh, rh = self.world["Bip01 L Hand"][:3, 3], self.world["Bip01 R Hand"][:3, 3]
        axis = int(np.argmax(np.abs(lh - rh)))
        mid = (lh[axis] + rh[axis]) / 2.0
        M = np.eye(4)
        M[axis, axis] = -1.0
        M[axis, 3] = 2.0 * mid
        self.M, self.axis = M, axis
        self.C = {}
        for nm in sk.parent:
            pn = partner(nm)
            if pn in self.world:
                self.C[nm] = np.linalg.inv(self.world[nm]) @ M @ self.world[pn]
        self.C[None] = M  # above the scene root
        print("mirror across %s = %.2f" % ("xyz"[axis], mid))
        self.weapon_side = None

    def _w(self, nm):
        if nm in self.world:
            return self.world[nm]
        p = self.parent.get(nm)
        w = (self._w(p) if p else np.eye(4)) @ self.local[nm]
        self.world[nm] = w
        return w

    def set_weapon_side(self, axis):
        g = np.eye(4)
        g[axis, axis] = -1.0
        self.C["Weapon"] = g
        self.weapon_side = axis


def find_weapon_side(rig, aim_kf):
    """The Weapon bone's local axis that points sideways (world x) while the vanilla pistol aim holds the gun."""
    d = NifFormat.Data()
    with open(aim_kf, "rb") as f:
        d.read(f)
    seq = d.roots[0]
    loc = dict(rig.local)
    for cb in seq.controlled_blocks:
        nm = block_name(cb)
        if nm in loc and cb.interpolator and "Transform" in type(cb.interpolator).__name__:
            ch = Channel(cb.interpolator)
            r = ch.rotation(seq.start_time) if (ch.has_rotation() or ch.fixed_rotation()) else None
            t = ch.translation(seq.start_time) if (ch.has_translation() or ch.fixed_translation()) else None
            m = loc[nm].copy()
            if r is not None:
                m[:3, :3] = q_to_m(r)
            if t is not None:
                m[:3, 3] = t
            loc[nm] = m

    def w(nm):
        p = rig.parent.get(nm)
        return (w(p) if p else np.eye(4)) @ loc[nm]
    wr = w("Weapon")[:3, :3]
    fwd = 1 if rig.axis != 1 else 0
    side = int(np.argmax([abs(wr[rig.axis, i]) for i in range(3)]))
    barrel = int(np.argmax([abs(wr[fwd, i]) for i in range(3)]))
    print("Weapon bone in the pistol aim: side axis %s, barrel axis %s" % ("xyz"[side], "xyz"[barrel]))
    return side


def other_side(name):
    """left <-> right in a file or sequence name, in the same case."""
    return re.sub(r"left|right", lambda m: {"left": "right", "right": "left", "Left": "Right", "Right": "Left"}.get(m.group(0), m.group(0)), name,
                  flags=re.I)


def mirror_kf(args):
    src, dst, rig = args
    d = NifFormat.Data()
    with open(src, "rb") as f:
        d.read(f)
    changed = 0
    for seq in d.roots:
        if not isinstance(seq, NifFormat.NiControllerSequence):
            continue
        prn = "Bip01 R Hand"
        if SIDED.match(os.path.basename(dst)):
            seq.name = other_side(seq.name.decode()).encode()
        if seq.text_keys:
            for k in seq.text_keys.text_keys:
                v = k.value.decode(errors="replace")
                if v.lower().startswith("prn:"):
                    bone = v[4:].strip().split("  ")[0].strip()
                    if bone in rig.parent:
                        prn = bone
                        k.value = v.replace(bone, partner(bone)).encode()
        length = seq.stop_time - seq.start_time
        n = max(2, int(round(length * FPS)) + 1)
        times = [seq.start_time + length * i / (n - 1) for i in range(n)]
        for cb in seq.controlled_blocks:
            ip = cb.interpolator
            if not ip or "Transform" not in type(ip).__name__:
                continue
            nm = block_name(cb)
            if nm not in rig.C or nm.startswith("##"):
                continue
            pn = partner(nm)
            parent = prn if nm == "Weapon" else rig.parent.get(nm)
            if parent not in rig.C:
                continue
            Cp_inv = np.linalg.inv(rig.C[parent])
            Cb = rig.C[nm]
            ch = Channel(ip)
            anim_r, anim_t = ch.has_rotation(), ch.has_translation()
            fix_r, fix_t = ch.fixed_rotation(), ch.fixed_translation()
            bind = rig.local.get(nm, np.eye(4))
            sample = times if (anim_r or anim_t) else [seq.start_time]
            rots, trans = [], []
            for t in sample:
                m = bind.copy()
                if anim_r or fix_r:
                    m[:3, :3] = q_to_m(ch.rotation(t) if anim_r else fix_r)
                if anim_t or fix_t:
                    m[:3, 3] = ch.translation(t) if anim_t else fix_t
                mm_ = Cp_inv @ m @ Cb
                rots.append(tuple(m_to_q(mm_[:3, :3].tolist())))
                trans.append(tuple(mm_[:3, 3]))
            if anim_r or anim_t:
                new = make_interp([t for t in sample], trans if anim_t else None, rots if anim_r else None, ch.static_s,
                                  leave_translation=not (anim_t or fix_t),
                                  static_t=trans[0] if fix_t else None, static_r=rots[0] if fix_r else (UNSET,) * 4)
            else:
                new = make_interp([], None, None, ch.static_s, leave_translation=not fix_t,
                                  static_t=trans[0] if fix_t else None, static_r=rots[0] if fix_r else (UNSET,) * 4)
            cb.interpolator = new
            cb.set_node_name(pn.encode())
            changed += 1
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "wb") as f:
        d.write(f)
    return os.path.basename(dst), changed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--skeleton", required=True)
    ap.add_argument("--src", required=True, help="the extracted characters/_male folder")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    ap.add_argument("--only", help="regex on file names")
    o = ap.parse_args()
    rig = Rig(o.skeleton)
    rig.set_weapon_side(find_weapon_side(rig, os.path.join(o.src, "1hpaim.kf")))
    files = sorted(glob.glob(os.path.join(o.src, "*.kf")) + glob.glob(os.path.join(o.src, "locomotion", "*.kf")))
    files = [f for f in files if WEAPON.match(os.path.basename(f))]
    if o.only:
        files = [f for f in files if re.search(o.only, os.path.basename(f))]
    jobs = [(f, os.path.join(o.out, other_side(os.path.basename(f)) if SIDED.match(os.path.basename(f)) else os.path.basename(f)), rig)
            for f in files]
    with Pool(o.jobs) as pool:
        done = pool.map(mirror_kf, jobs, chunksize=4)
    # The Weapon bone's local transform under the left hand in the bind pose, for the plugin (an actor whose gun is
    # already drawn when it loses the arm: no draw animation has run to move it).
    wl = np.linalg.inv(rig.C["Bip01 R Hand"]) @ rig.local["Weapon"] @ rig.C["Weapon"]
    with open(os.path.join(o.out, "weapon_local.txt"), "w") as f:
        f.write(" ".join("%.6f" % v for v in list(wl[:3, :3].flatten()) + list(wl[:3, 3])) + "\n")
    print("mirrored %d animation(s), %d bone tracks; weapon side axis %s" % (len(done), sum(c for _, c in done),
                                                                            "xyz"[rig.weapon_side]))


if __name__ == "__main__":
    sys.exit(main())
