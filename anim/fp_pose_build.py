#!/usr/bin/env python3
"""fp_pose_build: Fallout 4's first-person gun clips as one table for NV Combat's pose layer (plugin/fppose.h). Runs at
install on the player's machine: the table is made from the player's own Fallout 4 and is never committed or shipped.

    fp_pose_build.py CLIPS_DIR FAMILIES.tsv OUT.tsv [--check]
        CLIPS_DIR     the clips as FAMILY__NAME.hkx + .glb (build_all.py fetches and decodes them: plain ones as usual,
                      additive ones raw, f4add.py) and skeleton.hkx
        FAMILIES.tsv  data/f4_fp_families.tsv: each weapon class's clip folders, first searched first

What the layer needs of a first-person pose is three rigid pieces, because the skeleton is that simple: Camera and COM
both hang from Root, and the arms and gun hang from COM. So each frame is
    cam  Camera in Root         com  COM in Root         gun  Weapon in COM        (place, then turn as x y z w)
and for an additive clip the differences of the same three (cam and com as Havok stores them, with the clip's rule: 1
difference x base, 2 base x difference; gun as base x difference, worked out on the family's own ready or sighted pose).
The plugin blends plain poses and adds differences bone by bone, as the behaviour graph does, and reads the gun in the
camera's axes from the result. Clips that hold still are cut to one frame, tails that hold still to the last moving one.

Rows:  class CLASS FAMILY
       clip FAMILY NAME RULE(0 plain) DURATION FRAMES
       f cam(7) com(7) gun(7) fov
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common_glbclip import Clip, q2m  # noqa: E402
from f4add import IDN, Additive, Pose, events, hint  # noqa: E402

FPS = 30
PLAIN = ["IdleReady", "IdleSighted", "IdleGunDown", "RunForwardReady", "RunGunDown", "WalkForwardSighted", "Sprint",
         "Melee", "EquipFast"]
ONE = {"IdleReady", "IdleSighted", "IdleGunDown"}  # New Vegas's own idle breathes: only the pose is taken
ADD = ["TurnLeftReadyAdd", "TurnRightReadyAdd", "PitchUpReadyAdd", "PitchDownReadyAdd", "TurnLeftSightedAdd",
       "TurnRightSightedAdd", "PitchUpSightedAdd", "PitchDownSightedAdd", "TurnLeftJiggleAdd", "TurnRightJiggleAdd",
       "AfterJiggleAdd", "AfterJiggleSightedAdd", "JumpStartAdd", "JumpFallAdd", "JumpLandAdd", "IdleSightedWobble"]
COMMON = ["AfterJiggleSneakDown", "AfterJiggleSneakUp", "StaggerBackSmallAdd", "StaggerBackSmallAltAdd",
          "StaggerBackMediumAdd", "StaggerBackMediumAltAdd", "StaggerBackLargeAdd", "StaggerBackLargeAltAdd",
          "StaggerForwardSmallAdd", "StaggerForwardMediumAdd", "UseStimpakOnSelf", "UseStealthBoy"]
FOV_NODE = "Camera Control"  # its height is added to the first-person FOV (FirstPersonState::Update 0x141243220)


def m2q(m):
    """rotation matrix -> x y z w"""
    u, _, v = np.linalg.svd(m)
    m = u @ v
    k = np.array([[m[0, 0] - m[1, 1] - m[2, 2], 0, 0, 0], [m[1, 0] + m[0, 1], m[1, 1] - m[0, 0] - m[2, 2], 0, 0],
                  [m[2, 0] + m[0, 2], m[2, 1] + m[1, 2], m[2, 2] - m[0, 0] - m[1, 1], 0],
                  [m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], m[0, 0] + m[1, 1] + m[2, 2]]]) / 3
    w, v = np.linalg.eigh(k)
    q = v[:, -1]
    return q if q[3] >= 0 else -q


def rigid(m):
    return np.r_[m[:3, 3], m2q(m[:3, :3])]


def gun_in_com(pose):
    c, w = pose.world("COM", "Weapon")
    return np.linalg.inv(c) @ w


def times(c):
    n = int(round(c.duration * FPS)) + 1
    return [min(k / FPS, c.duration) for k in range(n)]


def plain(clip, one):
    rows = []
    for t in [0.0] if one else times(clip):
        p = Pose(clip, t)
        cam, com = p.loc[p.names.index("Camera")], p.loc[p.names.index("COM")]
        fov = p.loc[p.names.index(FOV_NODE)][0][2] if FOV_NODE in p.names else 0.0
        rows.append(np.r_[cam[0], cam[1], com[0], com[1], rigid(gun_in_com(p)), fov])
    return rows


def additive(a, base):
    g0 = np.linalg.inv(gun_in_com(base))
    rows = []
    for t in times(a.clip):
        r = []
        for bone in ("Camera", "COM"):
            i = a.clip.names.index(bone)
            T, q = (np.array(v, float) for v in a.clip.local(i, t))
            r += list(T if (i, "translation") in a.clip.tracks else np.zeros(3))
            r += list(q if (i, "rotation") in a.clip.tracks else IDN)
        rows.append(np.r_[r, rigid(g0 @ gun_in_com(a.on(base, t))), 0.0])
    return rows


def still(rows):
    """a tail (or a whole clip) that doesn't move cut off"""
    n = len(rows)
    while n > 1 and np.abs(rows[n - 1] - rows[n - 2]).max() < 2e-4:
        n -= 1
    return rows[:n]


def main():
    src, fam, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    classes = []
    for l in open(fam):
        f = l.rstrip("\n").split("\t")
        if l.startswith("#") or f[0] == "class" or len(f) < 4 or not f[3]:
            continue
        classes.append((f[0], [x.split("\\")[-1] for x in f[3].split(",")]))

    def find(folders, name):
        for d in folders + ["Common"]:
            p = src / ("%s__%s" % (d, name))
            if p.with_suffix(".glb").exists():
                return p
        return None

    done, lines, missing = {}, [], []
    for cls, folders in classes:
        key = "+".join(folders)
        lines.append("class\t%s\t%s" % (cls, key))
        if key in done:
            continue
        done[key] = {}
        base = {s: Pose(Clip(find(folders, n).with_suffix(".glb"))) for s, n in ((0, "IdleReady"), (1, "IdleSighted"))}
        for name in PLAIN + ADD + COMMON:
            p = find(folders, name)
            if not p:
                missing.append(key + " " + name)
                continue
            g, h = p.with_suffix(".glb"), hint(p.with_suffix(".hkx"))
            if h == 0 and name in ADD:  # (the pipe revolver's wobble is stored whole)
                missing.append(key + " " + name + " (not additive)")
                continue
            if h == 0:
                c = Clip(g)
                rows, dur = plain(c, name in ONE), c.duration
            else:
                c = Additive(g, p.with_suffix(".hkx"))
                rows, dur = additive(c, base["Sighted" in name]), c.duration
            rows = still(rows)
            done[key][name] = rows
            if name == "Melee":  # the hit's mark; the next shot is taken from initiateStart, 0.233 s before the clip's end
                hit = [t for t, e in events(p.with_suffix(".hkx")) if e == "HitFrame"]
                lines.append("bash\t%s\t%.4f\t%.4f" % (key, hit[0] if hit else 0.5, dur - 0.233))
            lines.append("clip\t%s\t%s\t%d\t%.4f\t%d" % (key, name, h, dur, len(rows)))
            lines += ["f\t" + "\t".join("%.5g" % (v if abs(v) > 5e-7 else 0.0) for v in r) for r in rows]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("# NV Combat: Fallout 4's first-person gun poses, built at install from the player's Fallout 4 "
                   "(anim/fp_pose_build.py)\n" + "\n".join(lines) + "\n")
    print("first-person poses: %d classes, %d clip families, %d clips, %.1f MB%s" % (
        len(classes), len(done), sum(len(v) for v in done.values()), out.stat().st_size / 1e6,
        "; missing " + ", ".join(missing) if missing else ""))
    if "--check" in sys.argv:
        check(done)


def check(done):
    """each family's held poses against its ready pose: the gun in the camera's axes (x right, y forward, z up)"""
    from stagger_build import lean_angles
    P = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)

    def mat(v):
        m = np.eye(4)
        m[:3, :3] = q2m(v[3:7] / np.linalg.norm(v[3:7]))
        m[:3, 3] = v[:3]
        return m

    def gun(r):
        return np.linalg.inv(mat(r[0:7])) @ mat(r[7:14]) @ mat(r[14:21])
    np.set_printoptions(precision=1, suppress=True, linewidth=160)
    for key, clips in done.items():
        m0 = gun(clips["IdleReady"][0])
        for n in ("Sprint", "IdleGunDown", "RunForwardReady"):
            v = []
            for r in clips[n]:
                m = gun(r)
                u, _, w = np.linalg.svd(P @ m[:3, :3] @ m0[:3, :3].T @ P.T)
                v.append(np.r_[lean_angles(u @ w), P @ (m[:3, 3] - m0[:3, 3])])
            v = np.array(v)
            print("  %-34s %-16s mean %s swing %s fov %.2f" % (key, n, v.mean(0), np.ptp(v, axis=0), clips[n][-1][21]))


if __name__ == "__main__":
    main()
