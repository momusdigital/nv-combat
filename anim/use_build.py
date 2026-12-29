#!/usr/bin/env python3
"""use_build: Fallout 4's first-person clips of using a thing (a stimpak, a Stealth Boy) as New Vegas's arms play them
(26 Dec 2026). Runs on the player's machine at install; the table is written into Data\\NVSE\\Plugins and never shipped.

    use_build.py DECODED_DIR NV_FIRST_PERSON_SKELETON.nif OUT.tsv [--grip 2HLATTACKRIGHT.kf] [--check]

The gun and the view of these clips play through the pose table (fp_pose_build.py, plugin/fppose.h). This one has what is new: the
arms the clip shows, joint by joint, in the view's axes (x right, y forward, z up; from the clip's Camera node), and the thing in the hand.

The two games' hand bones point different ways, and their hands rest differently. So a hand is matched by its own bones: from the wrist
to the middle finger's knuckle, and from the little finger's knuckle to the first one's. The knuckles go where Fallout 4's are. Each finger
joint turns from its rest as Fallout 4's does, then its bone is laid along Fallout 4's. The forearm is laid along Fallout 4's with no twist
against the hand (the twist would wring New Vegas's sleeve); the plugin bends the elbow to New Vegas's shoulder.

Rows: `clip NAME DURATION FRAMES USE_TIME ARMS` (ARMS: L, or LR), then `f` t, then for each arm: hand place 3, hand turn 4, elbow place 3,
forearm turn 4, upper arm turn 4 (all in the view), then 15 finger joints' turns in their parents (4 each, x y z w; thumb first, knuckle first);
then the thing's place 3 and turn 4 in the left hand (Fallout 4's AnimObjectL1).
`grip 9` + 15 turns: the right hand's fingers on a launcher (weapon type 9), from New Vegas's own shot with one. Its aim clip (2hlaim) has none
but the thumb: the hand lies flat and open beside the grip, below New Vegas's view but in Fallout 4's when it sprints or bashes."""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from common_glbclip import Clip  # noqa: E402
from f4add import events  # noqa: E402
from fp_pose_build import m2q  # noqa: E402
from throw_build import P, ortho  # noqa: E402
from tp_build import Rig, norm_name, turn  # noqa: E402

CLIPS = (("UseStimpakOnSelf", "UseStimpak", "L"), ("UseStealthBoy", "UseStealthBoy", "LR"))
NV_FINGER = ("Thumb1", "Finger1", "Finger2", "Finger3", "Finger4")


def basis(hand, middle, first, little):
    a = middle - hand
    a = a / np.linalg.norm(a)
    b = first - little
    b = b - a * (b @ a)
    b = b / np.linalg.norm(b)
    return np.column_stack([a, b, np.cross(a, b)])


class Hand:
    def __init__(self, side, f4ref, rig):
        self.side = side
        self.h4 = "%sArm_Hand" % side
        self.f4 = [["%sArm_Finger%d%d" % (side, f, j) for j in (1, 2, 3)] for f in range(1, 6)]
        self.nv = [["Bip01 %s %s%s" % (side, n, j) for j in ("", "1", "2")] for n in NV_FINGER]
        H, N = f4ref[self.h4], rig.world["Bip01 %s Hand" % side]
        self.H0, self.N0 = H, N

        def local(M, W):
            return M[:3, :3].T @ (W[:3, 3] - M[:3, 3])
        k4 = [local(H, f4ref[f[0]]) for f in self.f4]
        kn = [local(N, rig.world[f[0]]) for f in self.nv]
        self.A = ortho(basis(np.zeros(3), kn[2], kn[1], kn[4]) @ basis(np.zeros(3), k4[2], k4[1], k4[4]).T)
        self.k4, self.kn = k4[2], kn[2]
        self.rel4 = {b: H[:3, :3].T @ f4ref[b][:3, :3] for f in self.f4 for b in f}
        self.reln = {b: N[:3, :3].T @ rig.world[b][:3, :3] for f in self.nv for b in f}
        self.seg = {f[j]: local(N, rig.world[f[j + 1]]) - local(N, rig.world[f[j]]) for f in self.nv for j in (0, 1)}
        self.parent = {f[0]: N[:3, :3].T @ rig.world[rig.parent[f[0]]][:3, :3] for f in self.nv}
        fore, up = "Bip01 %s Forearm" % side, "Bip01 %s UpperArm" % side
        self.fore = N[:3, :3].T @ rig.world[fore][:3, :3]
        self.up = rig.world[fore][:3, :3].T @ rig.world[up][:3, :3]
        self.fseg = N[:3, :3].T @ (N[:3, 3] - rig.world[fore][:3, 3])
        self.useg = rig.world[fore][:3, :3].T @ (rig.world[fore][:3, 3] - rig.world[up][:3, 3])
        self.size = np.linalg.norm(self.k4), np.linalg.norm(self.kn)

    def pose(self, W, view):
        """view: a Fallout 4 world matrix in the view's axes (turn, place)"""
        H, h = view(W[self.h4])
        R = ortho(H @ self.A.T)
        at = h + H @ self.k4 - R @ self.kn
        _, e = view(W["%sArm_ForeArm1" % self.side])
        _, s = view(W["%sArm_UpperArm" % self.side])
        d = (h - e) / np.linalg.norm(h - e)
        F = R @ self.fore
        F = turn(R @ self.fseg, d) @ F
        elbow = at - d * np.linalg.norm(self.fseg)
        U = F @ self.up
        U = turn(F @ self.useg, e - s) @ U
        row = [*at, *m2q(R), *elbow, *m2q(F), *m2q(U)]
        for f4, nv in zip(self.f4, self.nv):
            par, fix = self.parent[nv[0]], np.eye(3)
            for j in range(3):
                q = W[self.h4][:3, :3].T @ W[f4[j]][:3, :3] @ self.rel4[f4[j]].T
                q = self.A @ ortho(q) @ self.A.T
                J = q @ self.reln[nv[j]]
                if j < 2:
                    want = self.A @ W[self.h4][:3, :3].T @ (W[f4[j + 1]][:3, 3] - W[f4[j]][:3, 3])
                    fix = turn(q @ self.seg[nv[j]], want)
                J = ortho(fix @ J)
                row += list(m2q(par.T @ J))
                par = J
        return row, R, at


def build(glb, rig, arms, fps=30):
    c = Clip(glb)
    ref = {norm_name(k): v for k, v in c.world(0, rest=True).items()}
    hands = [Hand(s, ref, rig) for s in arms]
    rows = []
    for k in range(int(round(c.duration * fps)) + 1):
        t = min(k / fps, c.duration)
        W = {norm_name(n): v for n, v in c.world(t).items()}
        C = np.linalg.inv(W["Camera"])

        def view(M):
            X = C @ M
            return P @ ortho(X[:3, :3]), P @ X[:3, 3]
        row = [t]
        for i, h in enumerate(hands):
            r, R, at = h.pose(W, view)
            row += r
            if i == 0:
                O, o = view(W["AnimObjectL1"])
                thing = [*(R.T @ (o - at)), *m2q(R.T @ O)]
        rows.append(row + thing)
    return c.duration, rows, hands


def grip(path):
    from pyffi.formats.nif import NifFormat
    from tp_build import Channel, block_name
    d = NifFormat.Data()
    with open(path, "rb") as f:
        d.read(f)
    have = {}
    for cb in d.roots[0].controlled_blocks:
        if cb.interpolator and "Transform" in type(cb.interpolator).__name__:
            ch = Channel(cb.interpolator)
            q = ch.rotation(0.0) if ch.has_rotation() else ch.fixed_rotation()
            if q is not None:
                have[block_name(cb)] = [q[1], q[2], q[3], q[0]]  # x y z w, as the rest of the table
    return [x for n in NV_FINGER for j in ("", "1", "2") for x in have["Bip01 R %s%s" % (n, j)]]


def main():
    src, nif, out = sys.argv[1:4]
    rig = Rig(nif)
    lines = []
    if "--grip" in sys.argv:
        lines.append("grip\t9\t" + "\t".join("%.5f" % x for x in grip(sys.argv[sys.argv.index("--grip") + 1])))
    for name, ev, arms in CLIPS:
        p = os.path.join(src, "common__%s" % name.lower())
        dur, rows, hands = build(p + ".glb", rig, arms)
        use = [t for t, e in events(p + ".hkx") if e == ev]
        lines.append("clip\t%s\t%.4f\t%d\t%.4f\t%s" % (name, dur, len(rows), use[0], arms))
        lines += ["f\t" + "\t".join("%.5g" % (v if abs(v) > 5e-7 else 0.0) for v in r) for r in rows]
        print("%s: %.2f s, used at %.3f s, arms %s; wrist to knuckles %.1f in Fallout 4, %.1f here" % (name, dur, use[0], arms, *hands[0].size))
        if "--check" in sys.argv:
            a = np.array(rows)
            np.set_printoptions(precision=1, suppress=True)
            for r in a[::6]:
                print("  %.2f hand %s elbow %s thing in the hand %s %s" % (r[0], r[1:4], r[8:11], r[-7:-4], r[-4:]))
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    open(out, "w").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
