#!/usr/bin/env python3
"""stagger_build: Fallout 4's first-person gun-out stagger (the additive Common\\Stagger*Add clips, decoded by
anim/fp_decode.sh) as a per-frame table for NV Combat's plugin (plugin/fpanim.h). Runs at install on the player's
machine: the table is derived from the player's own Fallout 4 and is never committed or shipped.

    stagger_build.py [DECODED_DIR] [OUT.tsv]     (defaults ~/f4pa/convwork/fp, DECODED_DIR/out/NVCombatFPStagger.tsv)

What F4 does with them (its decomp, 1.10.163): in first person the view is the first-person skeleton's Camera node:
FirstPersonState::GetTranslation (0x141243ba0) takes the node's world position (minus the camera's offset) and
FirstPersonState::Update (0x1412435e0 area, "FirstPersonState::Update") builds the camera root from it each frame. The
stagger additives move that Camera node (StaggerBackSmall: 7.3 deg and 12 units back in the first frames, settled by
0.3 s; StaggerBackLarge: up to 44 deg and 85 units over 2 s) and the body (COM, which carries the arms and the gun).
So each frame of a clip gives:
  view: the Camera node against its first frame, in the camera's own axes (X right, Y forward, Z up: New Vegas's
        camera root's); rotation as a 3x3 (row major) and translation in units;
  arms: the body's motion (COM against its first frame) seen from the first frame's camera: its turn as camera.h's
        gun turn takes angles (cam::g_kick: yaw + barrel right, pitch + up, roll + right side up, degrees) and where it
        takes the camera's own point (units). The plugin turns New Vegas's gun point g with it: the gun's shift is
        R g + T - g, its turn R about the gun (F4's reference-pose gun, behind the arms of its T pose, is not used).
New Vegas's arms and gun hang from the first-person skeleton, which the view's move does not carry, so the two together
put the gun where F4's is against the view.

Output rows: `clip NAME DURATION FRAMES` then per frame `f T vR00..vR22 vX vY vZ aYaw aPitch aRoll aTx aTy aTz`.
"""
import math
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common_glbclip import Clip  # noqa: E402

FPS = 30
CLIPS = ["StaggerBackSmallAdd", "StaggerBackSmallAltAdd", "StaggerBackMediumAdd", "StaggerBackMediumAltAdd",
         "StaggerBackLargeAdd", "StaggerBackLargeAltAdd", "StaggerForwardSmallAdd", "StaggerForwardMediumAdd"]
# the Camera node's local axes in these clips -> the view's (x right, y forward, z up). Measured against F4 (f4c, 10 Dec,
# f4/f4_fpstagger_take.py: `player.sae staggerBackSmall` etc. with the Camera node watched): the turns' pitch matched
# and their yaw and roll came out mirrored with x as the node's +x, so the node's x is the view's left (the stagger
# clips store their frame mirrored against the weapon clips: throw_build.py's clips have x right, y up, z back)
# WRONG, 25 Dec 2026 (v2/proof/stagger_view.py): F4 keeps rotations by rows, and the 10 Dec reader took columns, so what F4 was
# "measured" to do was itself mirrored in yaw and roll. This table is kept as the creator tested it; [FPAnim] bStaggerExact=1 plays the
# clips through the pose layer the right way round.
P = np.array([[-1, 0, 0], [0, 0, 1], [0, -1, 0]], float)


def lean_angles(m):
    """camera.h's LeanMatrix(yaw, pitch, roll) = Rz(-yaw) Rx(pitch) Ry(-roll): the angles back from a rotation."""
    b = math.asin(max(-1.0, min(1.0, m[2, 1])))
    a = math.atan2(-m[0, 1], m[1, 1])
    c = math.atan2(-m[2, 0], m[2, 2])
    return -math.degrees(a), math.degrees(b), -math.degrees(c)


def lean_matrix(yaw, pitch, roll):
    a, b, c = math.radians(-yaw), math.radians(pitch), math.radians(-roll)
    z = np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]])
    x = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]])
    y = np.array([[math.cos(c), 0, math.sin(c)], [0, 1, 0], [-math.sin(c), 0, math.cos(c)]])
    return z @ x @ y


def body(clip, t):
    """the bones against Root: Root's own track is the clip's root motion (StaggerBackLarge walks the character ~200
    units back; New Vegas's player isn't moved by it: APPROX(f4-stagger-root-motion)), not the view's move on the body"""
    W = clip.world(t)
    ri = np.linalg.inv(W["Root"])
    return {k: ri @ v for k, v in W.items()}


def build(clip):
    W0 = body(clip, 0)
    C0 = W0["Camera"]
    C0i = np.linalg.inv(C0)
    com0i = np.linalg.inv(W0["COM"])
    g = (C0i @ W0["Weapon"])[:3, 3]  # the gun in the first frame's camera (F4 axes)
    rows = []
    n = int(round(clip.duration * FPS)) + 1
    for k in range(n):
        t = min(k / FPS, clip.duration)
        W = body(clip, t)
        D = C0i @ W["Camera"]  # the view's move, in the camera's own axes
        vR = P @ D[:3, :3] @ P.T
        vT = P @ D[:3, 3]
        A = C0i @ W["COM"] @ com0i @ C0  # the body's move, seen from the first frame's camera
        u, _, vt = np.linalg.svd(P @ A[:3, :3] @ P.T)  # (the clips' bones carry scale 0.99999...: made exact)
        aR = u @ vt
        aT = P @ A[:3, 3]  # the camera point's move under the body's: the plugin turns its own gun point with aR
        yaw, pitch, roll = lean_angles(aR)
        assert np.allclose(lean_matrix(yaw, pitch, roll), aR, atol=1e-4), (t, aR)
        rows.append([t] + list(vR.reshape(-1)) + list(vT) + [yaw, pitch, roll] + list(aT))
    return rows, P @ g


def main():
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.home() / "f4pa/convwork/fp"
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else src / "out" / "NVCombatFPStagger.tsv"
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "w") as f:
        f.write("# NV Combat: Fallout 4's first-person gun-out stagger, built at install from the player's Fallout 4 "
                "(anim/stagger_build.py)\n")
        for name in CLIPS:
            c = Clip(src / ("common__" + name.lower() + ".glb"))
            rows, gun = build(c)
            f.write("clip\t%s\t%.4f\t%d\n" % (name, c.duration, len(rows)))
            for r in rows:
                f.write("f\t" + "\t".join("%.5g" % v for v in r) + "\n")
            peak = max(rows, key=lambda r: abs(math.degrees(math.acos(max(-1, min(1, (r[1] + r[5] + r[9] - 1) / 2))))))
            pa = math.degrees(math.acos(max(-1, min(1, (peak[1] + peak[5] + peak[9] - 1) / 2))))
            print("%-24s %.2f s %3d frames; view peak %.1f deg at %.2f s, move %s; gun at %s" % (
                name, c.duration, len(rows), pa, peak[0], np.round(peak[10:13], 1), np.round(gun, 1)))
    print("->", out)


if __name__ == "__main__":
    main()
