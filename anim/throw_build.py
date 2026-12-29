#!/usr/bin/env python3
"""throw_build: Fallout 4's quick throw clips (first person, decoded by fp_decode.sh) as the plugin's pose table
(nvc-melee, 10 Dec 2026; anim/FP_NOTES.md). Runs on the player's machine at install; the table is written into
Data\\NVSE\\Plugins and never shipped.

    throw_build.py [DECODED_DIR] [OUT.tsv]    (default ~/f4pa/convwork/fp, OUT DECODED_DIR/out/NVCombatFPThrow.tsv)

What F4's clip does (WPNGrenadeThrow / WPNMineThrow, per gun family): the gun stays in the right hand and dips; the
left hand throws (the grenade overarm: back past the left shoulder, then forward to arm's length; the mine underarm).
So New Vegas keeps its own gun in the hand and its own arms, and the table carries, per 1/30 s, in the view's axes
(x right, y forward, z up; the clip's Camera node, as stagger_build.py; these clips' Camera node has x right, y up,
z back: F4's own ready pose has the gun 25 units ahead at its local -z):
- the gun's move from its first frame: its turn (yaw pitch roll, camera.h's gun turn) and its shift (units). The
  plugin turns New Vegas's arms and gun about the gun by it (the gun's motion, not F4's grip);
- the left hand's and elbow's positions in the view's frame (the IK's target and bend direction; New Vegas's own left
  hand isn't a reference: with a one-handed gun it hangs at the side, 40 units below and behind the eye, while both
  games hold the gun itself at nearly the same point, F4's 10mm at (7, 25, -9), New Vegas's at (8, 27, -10)), and the
  hand's turn from its first frame; and F4's left shoulder (LArm_UpperArm), so the plugin can scale the path from
  New Vegas's shoulder by the two arms' lengths.

Rows: `class WEAPONCLASS FAMILY` (families.tsv's, when it is given), `clip NAME DURATION FRAMES RELEASE FREE` (RELEASE: the clip's
own mark, weaponFire.2; FREE: when the gun may fire again, its trigger initiateStart 0.4 s before the end), then `f t yaw pitch roll gx gy gz hx hy hz ex ey ez hR00..hR22 sx sy sz`.
"""
import glob
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from common_glbclip import Clip  # noqa: E402
from f4add import events  # noqa: E402

P = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)  # Camera node (x right, y up, z back) -> view axes

def ortho(m):
    u, _, vt = np.linalg.svd(m)
    r = u @ vt
    if np.linalg.det(r) < 0:
        u[:, -1] *= -1
        r = u @ vt
    return r

def lean_angles(m):  # inverse of camera.h's LeanMatrix: Rz(-yaw) Rx(pitch) Ry(-roll)
    b = math.asin(max(-1.0, min(1.0, m[2, 1])))
    a = math.atan2(-m[0, 1], m[1, 1])
    c = math.atan2(-m[2, 0], m[2, 2])
    return -math.degrees(a), math.degrees(b), -math.degrees(c)

def in_cam(W, name):
    M = np.linalg.inv(W["Camera"]) @ W[name]
    return ortho(P @ M[:3, :3] @ P.T), P @ M[:3, 3]

def slerp_m(A, B, u):  # rotation matrices: A turned toward B by the fraction u
    D = ortho(B @ A.T)
    ang = math.acos(max(-1.0, min(1.0, (np.trace(D) - 1) / 2)))
    if ang < 1e-6:
        return A
    ax = np.array([D[2, 1] - D[1, 2], D[0, 2] - D[2, 0], D[1, 0] - D[0, 1]]) / (2 * math.sin(ang))
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    a = ang * u
    return (np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K) @ A

# The left hand's turns jump 70-177 degrees between frames in the throw's whip as Bethesda stored them: Havok's own
# decompressor in Fallout4.exe gives the same frames within 0.024 degrees (v2/review/ENEMY.md, f4call), and F4 never
# shows them, the hand being out of the picture then. So they go in as they are; the plugin takes the shorter turn between
# two frames, as F4's sampler does. (Until 24 Dec a repair_turns here evened them out.)

def build(path, fps=30):
    c = Clip(path)
    n = int(round(c.duration * fps)) + 1
    W0 = c.world(0.0)
    g0R, g0 = in_cam(W0, "Weapon")
    h0R, h0 = in_cam(W0, "LArm_Hand")
    _, e0 = in_cam(W0, "LArm_ForeArm1")
    rows = []

    for k in range(n):
        t = min(k / fps, c.duration)
        W = c.world(t)
        gR, g = in_cam(W, "Weapon")
        hR, h = in_cam(W, "LArm_Hand")
        _, e = in_cam(W, "LArm_ForeArm1")
        _, sh = in_cam(W, "LArm_UpperArm")
        D = ortho(gR @ g0R.T)
        yaw, pitch, roll = lean_angles(D)
        gs = g - g0
        hd = h
        ed = e
        hD = ortho(hR @ h0R.T)

        rows.append([t, yaw, pitch, roll, *gs, *hd, *ed, *hD.reshape(-1), *sh])
    return c.duration, rows

def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser("~/f4pa/convwork/fp")
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(src, "out", "NVCombatFPThrow.tsv")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    lines = []
    have = {os.path.basename(p).split("__")[0] for p in glob.glob(os.path.join(src, "*__wpngrenadethrow.glb"))}
    for l in open(sys.argv[3]) if len(sys.argv) > 3 else []:
        f = l.rstrip("\n").split("\t")
        if not l.startswith("#") and f[0] != "class" and len(f) >= 4 and f[3]:
            g = [x.split("\\")[-1].lower() for x in f[3].split(",")]
            g = [x for x in g if x in have]
            if g:
                lines.append("class\t%s\t%s" % (f[0], g[0]))
    for p in sorted(glob.glob(os.path.join(src, "*__wpn*throw.glb"))):
        fam, clip = os.path.basename(p)[:-4].split("__")
        name = "%s_%s" % (fam, clip)
        dur, rows = build(p)
        fire = [t for t, e in events(p[:-4] + ".hkx") if e == "weaponFire.2"]
        lines.append("clip\t%s\t%.4f\t%d\t%.4f\t%.4f" % (name, dur, len(rows), fire[0] if fire else 0, dur - 0.4))
        lines += ["f\t" + "\t".join("%.4f" % v for v in r) for r in rows]
        a = np.array(rows)
        print("%-28s %.2f s: gun dips to %.0f units, turns to %.0f deg; left hand %.0f units out" % (
            name, dur, a[:, 6].min(), np.abs(a[:, 1:4]).max(), np.linalg.norm(a[:, 7:10] - a[0, 7:10], axis=1).max()))
    open(out, "w").write("\n".join(lines) + "\n")
    print("wrote", out)

if __name__ == "__main__":
    main()
