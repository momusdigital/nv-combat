#!/usr/bin/env python3
# From our Fallout 4 power armor mod's converter.
"""Fallout 4's own animations on New Vegas's skeleton: an F4 clip (Havok 2014 HKX, decoded to glTF by HavokLib's
hk_to_gltf on the player's machine) retargeted bone by bone and written as a New Vegas KF. Nothing from either game
ships: the F4 clips come from the player's Fallout 4 - Animations.ba2, the KF template and skeleton from New Vegas.

    build_f4.py CLIP.glb OUT.kf --template mtidle.kf --skeleton skeleton.nif --name NAME [--start S] [--stop S]
                [--fps 30] [--priority 120] [--sheet OUT.png]

How a bone is carried over (CHAIN, convert/retarget.py: F4 deform bone -> New Vegas bone, and each one's child joint):
- its turn away from F4's reference pose, in world space, is applied to the New Vegas bone's bind pose
  (R_nv(t) = D(t) R_nv0, D(t) = R_f4(t) R_f4_ref^-1);
- then a swing makes the New Vegas bone point exactly where the F4 bone points (its child joint's direction): the two
  reference poses differ (arm angles, spine curve), so the turn alone would leave the limbs off;
- the body's position (F4 COM) goes to Bip01 NonAccum, scaled by the two skeletons' hip heights; bones without an F4
  counterpart keep their bind pose under their parent;
- the clip's extracted motion (--hkx: its hkaDefaultAnimatedReferenceFrame, tools/hkxref.py) goes to Bip01, New
  Vegas's root motion (+y forward, as anim/build_pa.py's climbs), scaled the same: F4's EnterFromStand walks the
  player 75.8 units into the frame from 3.5 s; ExitToStand walks them back out from 2.0 s;
- --lead S --lead-dist D: S seconds first holding the clip's first pose while root motion carries the (hidden) player
  D units forward (the climb out's approach back into the suit, as anim/build.sh --exit-approach).
"""
import argparse
import math
import os
import sys

import numpy as np
from pyffi.formats.nif import NifFormat

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from build_crawl import make_interp  # noqa: E402  (limbmod/anim)
from build_lefthand import Rig  # noqa: E402,F401  (use_build.py and others take it from here)
from kfsample import Channel, block_name  # noqa: E402
from fk import m_to_q  # noqa: E402
import tp_retarget as retarget  # noqa: E402
import tp_hkxref as hkxref  # noqa: E402
from tp_glbclip import Clip  # noqa: E402
import tp_memo  # noqa: E402

FPS = 30


def swap(n):
    """The New Vegas bone on the other side of the body."""
    return n.replace("Bip01 L", "Bip01 #").replace("Bip01 R", "Bip01 L").replace("Bip01 #", "Bip01 R")


def norm_name(n):
    """The F4 human skeleton spells some bones differently from the power armor's (Spine1 / SPINE1, Head / HEAD)."""
    return {"Spine1": "SPINE1", "Spine2": "SPINE2", "Head": "HEAD"}.get(n, n)


def blend_rot(A, B, u):
    """The rotation u of the way from A to B (3x3), about their relative axis."""
    D = A.T @ B
    c = max(-1.0, min(1.0, (np.trace(D) - 1.0) / 2.0))
    ang = math.acos(c)
    if ang < 1e-6:
        return A.copy()
    w = np.array([D[2, 1] - D[1, 2], D[0, 2] - D[2, 0], D[1, 0] - D[0, 1]])
    if np.linalg.norm(w) < 1e-9:  # half a turn: any axis D keeps
        k = np.argmax(np.diag(D))
        w = (D[:, k] + np.eye(3)[k])
    w = w / np.linalg.norm(w)
    K = np.array([[0, -w[2], w[1]], [w[2], 0, -w[0]], [-w[1], w[0], 0]])
    a = u * ang
    return A @ (np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K)


def ease(t, t0, t1, t2, t3):
    """0 before t0, up to 1 over t0-t1, 1 to t2, down to 0 over t2-t3 (smoothstep)."""
    if t <= t0 or t >= t3:
        return 0.0
    u = 1.0 if t1 <= t <= t2 else ((t - t0) / (t1 - t0) if t < t1 else (t3 - t) / (t3 - t2))
    return u * u * (3 - 2 * u)


def rot_axis(k, a):
    """The turn by a radians about the unit axis k."""
    K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
    return np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K


def turn(a, b):
    """The smallest rotation (3x3) taking direction a onto b."""
    a = a / (np.linalg.norm(a) + 1e-12)
    b = b / (np.linalg.norm(b) + 1e-12)
    v = np.cross(a, b)
    c = float(np.dot(a, b))
    if c < -0.9999:
        p = np.array([1.0, 0, 0]) if abs(a[0]) < 0.9 else np.array([0, 1.0, 0])
        v = np.cross(a, p)
        v /= np.linalg.norm(v)
        return 2 * np.outer(v, v) - np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K / (1.0 + c)


FEET = ("LLeg_Foot", "RLeg_Foot")


# Fallout 4's Weapon node to New Vegas's for a melee weapon: the shaft +y in both, the grip turned half round it (where the right
# palm is, and the side a tire iron's hook is on in both games' meshes)
GRIP = np.diag([-1.0, 1.0, -1.0])


class MeleeHold:
    """How the two games' hands hold a shaft, measured in New Vegas's aim and Fallout 4's idle with the same kind of weapon. For each
    hand: `palm`, from the hand bone to the nearest point of the shaft, in the hand's frame; `frame`, Fallout 4's hand bone to New
    Vegas's, by the shaft and that direction. `shift`: how much nearer the butt New Vegas's hands are (its models hang lower in it).
    kind: two (both hands on it), one (the right), bare (the hands alone are turned, New Vegas's Weapon node stays)."""

    def __init__(self, kind, aims, idles, rig, scale):
        self.kind, self.palm, self.palm4, self.frame = kind, {}, {}, {}

        def hand(H, G):  # palm vector in the hand's frame, the basis (shaft, palm, their cross) there, how far up the shaft
            y = float(np.dot(H[:3, 3] - G[:3, 3], G[:3, 1]))
            p = H[:3, :3].T @ (G[:3, 3] + G[:3, 1] * y - H[:3, 3])
            s, q = H[:3, :3].T @ G[:3, 1], p / np.linalg.norm(p)
            return p, np.column_stack([s, q, np.cross(s, q)]), y
        at = {}
        for two in (True, False):  # both frames from the two-handed hold; one hand's place on the shaft from its own
            W = kf_worlds(kf_locals(aims[0 if two else 1], rig), rig)
            F = {norm_name(k): v for k, v in Clip(idles[0 if two else 1]).world(0).items()}
            for side in "LR" if two else "R":
                pn, bn, yn = hand(W["Bip01 %s Hand" % side], W["Weapon"])
                p4, b4, y4 = hand(F["%sArm_Hand" % side], F["Weapon"])
                at[two, side] = yn - y4 * scale
                if two or kind == "one":
                    self.palm[side], self.palm4[side], self.frame[side] = pn, p4, b4 @ bn.T
        self.shift = at[False, "R"] if kind == "one" else (at[True, "L"] + at[True, "R"]) / 2


class GunHold:
    """How New Vegas's own hands hold a kind of gun, measured in one of its clips (enemy_set.py GUN_HOLD) and put on Fallout 4's poses.

    26 Dec: the hand was under the magazine. The left hand went where Fallout 4 has it on Fallout 4's gun,
    whose fore-end, magazine and handles sit elsewhere: fingers 5 to 7 units off the wood of New Vegas's rifles, 15 off a minigun's
    handle, 16 off a launcher; New Vegas's own holds have 1 to 3 (v2/proof/hold_check.py, against the guns' meshes). A launcher's
    barrel is also not the Weapon node's +x but its -y, so it stood on end. New Vegas has one place for the hands per type of gun;
    a weapon's own HandGrip clip only closes the fingers, over ours as over its own.

    ref: the clip that has the hold; nv_aim: the aim it is blended over; ready: Fallout 4's own ready clips with the same grip."""
    FULL, NONE = 10.0, 18.0  # Fallout 4's hand this far from its ready place on its gun: still on it; off it (a throw, a fall, one hand)

    def __init__(self, ref, nv_aim, ready, rig, scale, work=None):
        self.rig, self.base = rig, kf_locals(nv_aim, rig)
        loc = kf_locals(ref, rig, self.base)
        W = kf_worlds(loc, rig)
        G = W["Weapon"]
        self.right = np.linalg.inv(W["Bip01 R Hand"]) @ G  # the gun in the right hand
        self.left = np.linalg.inv(G) @ W["Bip01 L Hand"]   # the left hand on the gun
        self.fingers = {n: loc[n] for n in loc if "Finger" in n or "Thumb" in n}
        self.axes = np.round(G[:3, :3])  # the gun levelled and pointed ahead: its axes to the world's
        if abs(abs(np.linalg.det(self.axes)) - 1) > 1e-6 or np.abs(self.axes - G[:3, :3]).max() > 0.35:
            raise SystemExit("%s doesn't hold the gun level: %s" % (ref, np.round(G[:3, :3], 2).tolist()))
        # a launcher rides on the shoulder, and New Vegas's grip hangs from its tube where Fallout 4's stands under it: with the hand where
        # F4's is, the tube went through the chest. It lies against the shoulder as New Vegas's does (in the gun's axes)
        self.shoulder = G[:3, :3].T @ (G[:3, 3] - W["Bip01 R UpperArm"][:3, 3]) if self.axes[1, 0] < 0.5 else None
        self.usual = []
        for g in ready:
            f4 = {norm_name(k): v for k, v in tp_memo.f4_start(g).items()}
            self.usual.append((np.linalg.inv(f4["Weapon"]) @ f4["LArm_Hand"])[:3, 3])
        self.scale, self.work, self.miss, self.off = scale, None, [0.0, 0.0], [9e9, 0.0]
        if work and "equip" not in os.path.basename(work).lower() and "holster" not in os.path.basename(work).lower():  # an attack that works the gun with the left hand (a pump): where the hand is on it through New Vegas's clip
            n = 24
            self.work = [kf_worlds(kf_locals(work, rig, loc, i / n), rig) for i in range(n + 1)]
            self.work = [np.linalg.inv(w["Weapon"]) @ w["Bip01 L Hand"] for w in self.work]
            if max(np.linalg.norm(m[:3, 3] - self.left[:3, 3]) for m in self.work) > 16:  # it leaves the gun (a bolt, a shell): stays put
                self.work = None

    def on_gun(self, f4):
        """1: Fallout 4's left hand is on its gun; 0: it is elsewhere"""
        p = (np.linalg.inv(f4["Weapon"]) @ f4["LArm_Hand"])[:3, 3]
        d = min(np.linalg.norm(p - u) for u in self.usual) * self.scale
        self.off = [min(self.off[0], d), max(self.off[1], d)]
        u = min(max((self.NONE - d) / (self.NONE - self.FULL), 0.0), 1.0)
        return u * u * (3 - 2 * u)

    def left_at(self, u):
        if not self.work:
            return self.left
        x = min(max(u, 0.0), 1.0) * (len(self.work) - 1)
        i = min(int(x), len(self.work) - 2)
        M = self.work[i].copy()
        M[:3, 3] += (self.work[i + 1][:3, 3] - M[:3, 3]) * (x - i)
        M[:3, :3] = blend_rot(self.work[i][:3, :3], self.work[i + 1][:3, :3], x - i)
        return M


class Retarget:
    def __init__(self, clip, rig, com_first=False, no_step_up=False, settle=None, com_last=False, follow=None,
                 grab=None, match=None, grounded=False, feet_hold=None, anchor=None, suit_legs=None):
        self.clip, self.rig = clip, rig
        # feet_hold (h0, h1, h2, up), with match: both feet kept where the matched pose puts them (the suit's boots) by a
        # leg IK until h0, let go onto the clip's own over h0-h1, and lifted up to `up` units in an arc over h0-h2.
        # F4's player stands on the frame's foot pads until they hop down behind it (2.2-2.6 s of ExitToStand), above
        # the frame's heel spur (up to 16 units high, 18 behind the ankle). Taken down to the ground (no_step_up),
        # their feet stepped back 6-10 units into it and stood there 1.5 s (tools/clipcheck.py, the creator 7 Dec:
        # "the feet kind of phase through the power armor as you're exiting")
        self.feet_hold = feet_hold
        self.soles = {}
        self._fh_delta = None
        # foot_out [(side, t0, t1, t2, t3, out, back, up)]: one foot moved `out` units outward, `back` back and `up` up
        # by the leg IK, eased in over t0-t1 and out over t2-t3. On the way in F4's player steps onto the frame's foot
        # pads and slides into its foot cups; on the ground in New Vegas the feet slid through the frame's heel spur
        # (5.3-6.0 s, 85-150 triangle pairs a foot) and the left one stood on the boot's back (4.5-5.1 s). 8 units
        # outward and a few back clears both (tools/clipcheck.py geometry, offsets tried on capture t45_11, 7 Dec).
        # Entries add up: the right foot's step crosses the open inner calf plate unless lifted over it first, and
        # the left foot's touchdown grazes the pad (t45_14). Lifting the feet over the spur on the way back put them
        # in the frame's shin struts (t45_14): the back of the boot is frame from the ground to 17 units, so the feet
        # come back along the ground and shrink instead (the plugin's fF4FootMin)
        self.foot_out = []
        # match (retarget, t0, t1, t2, t3): the body eased onto another retarget's pose (the frame's, on the same New
        # Vegas skeleton): every joint's turn, the body's height and its place across. F4's player stands inside F4's bigger frame with
        # knees bent; in New Vegas both are one skeleton, and once in the suit the player's pelvis sat 6 units below
        # the suit's and the feet 9 units behind its boots, poking out of the calves (tools/clipcheck.py, 7 Dec: "the
        # player's foot kind of phases through some part of the armor")
        self.match = match
        self.f4ref = {norm_name(k): v for k, v in clip.world(0, rest=True).items()}
        # F4's player steps up onto the frame's foot pads (feet 6 -> 25 units, hips 69 -> 85): New Vegas's suit stands
        # in boots on the ground, so the player rode 19 units (about 1.5 ft) high through the suit (in game 7 Dec).
        # no_step_up takes off how far the supporting (lower) foot stands above the ground, smoothed over 0.2 s.
        self.no_step_up = no_step_up
        self.ground = min(self.f4ref[f][2, 3] for f in FEET) if no_step_up else 0.0
        # settle (t0, t1): the body's place across the ground eased onto where it ends between t0 and t1. F4's player
        # is still ~10 units behind their end spot when the back hatch swings shut (6.25-7.0 s); F4's deep suit hides
        # that, New Vegas's narrower one showed their legs and arm behind and beside it (in game 7 Dec)
        self.settle = None
        if settle:
            we = {norm_name(k): v for k, v in clip.world(clip.duration).items()}
            self.settle = (settle[0], settle[1], (we["COM"] if "COM" in we else we["Pelvis"])[:3, 3])
        # the body's height and place measured from the clip's first frame (the parked frame's pose) rather than the
        # skeleton's reference pose
        self.com0 = None
        if com_first:
            w0 = {norm_name(k): v for k, v in clip.world(0).items()}
            self.com0 = (w0["COM"] if "COM" in w0 else w0["Pelvis"])[:3, 3]
        if com_last:
            # the body's place measured from the clip's last frame: the frame's climb out ends slumped where the
            # parked suit stands (its root), so it starts upright and ahead of it, as the climb in leaves it
            we = {norm_name(k): v for k, v in clip.world(clip.duration).items()}
            self.com0 = (we["COM"] if "COM" in we else we["Pelvis"])[:3, 3]
        # grounded: the height from F4's reference pose (standing) rather than the first or last frame: the parked
        # frame's hips sit 3.2 F4 units below standing, and measured from that frame the empty suit stood ~3 units
        # above the ground in New Vegas (feet 11.2 against the player's 8.7; it rose as the climb began, 7 Dec)
        if grounded and self.com0 is not None:
            self.com0 = self.com0.copy()
            self.com0[2] = (self.f4ref["COM"] if "COM" in self.f4ref else self.f4ref["Pelvis"])[2, 3]
        # anchor (clip, "first"|"last"): the body's place across the ground measured from the FRAME's body in its clip's
        # first or last frame, as F4 has the two (one furniture space): the suit's own clip is measured from there too
        if anchor:
            ac = Clip(anchor[0])
            wa = {norm_name(k): v for k, v in ac.world(0 if anchor[1] == "first" else ac.duration).items()}
            self.com0 = (self.f4ref["COM"] if "COM" in self.f4ref else self.f4ref["Pelvis"])[:3, 3].copy()
            self.com0[:2] = wa["COM"][:2, 3]
        # suit_legs: this clip is the suit's, whose calves the plugin makes that much longer (pa_core.h PaLongApply).
        # The clip keeps the skeleton's own lengths and holds the lower ankle at F4's height; the plugin lengthens the
        # calves and raises the body to keep it there
        self.suit_legs = suit_legs
        # follow: another clip (the frame's) whose body's shift across the ground, from its first frame and at its own
        # scale, this body takes on too, so the two keep F4's places relative to each other (the frame straightens
        # ~6 units forward as the player settles in; without it the player ended up behind the suit's body)
        # grab (t0, t1, t2, t3, inward, forward, up): both hands moved by an arm IK, eased in over t0-t1 and out over
        # t2-t3. F4's player reaches for the wheel on F4's bigger frame; on New Vegas's suit the hands met the back
        # plate's upper corners, 11 units above the wheel and 4.6 short of it (tools/grabcheck.py, 7 Dec: "they're
        # grabbing something in the air")
        self.grab = grab
        self.children = {}
        for n, p in rig.parent.items():
            self.children.setdefault(p, []).append(n)
        self.follow = None
        if follow is not None:
            fr = {norm_name(k): v for k, v in follow.world(0, rest=True).items()}
            fscale = rig.world["Bip01 Pelvis"][2, 3] / fr["Pelvis"][2, 3]
            f0 = {norm_name(k): v for k, v in follow.world(0).items()}
            self.follow = (follow, fscale, (f0["COM"] if "COM" in f0 else f0["Pelvis"])[:3, 3])
        # F4 deform bone -> New Vegas bone, for the bones both skeletons have
        self.map = {}
        for f4, (nv, c4, cn) in retarget.CHAIN.items():
            if f4 in self.f4ref and nv in rig.world:
                self.map[nv] = (f4, c4 if c4 in self.f4ref else None, cn if cn in rig.world else None)
        # the body's height: F4 and New Vegas hips
        self.scale = (rig.world["Bip01 Pelvis"][2, 3] + (suit_legs or 0.0)) / self.f4ref["Pelvis"][2, 3]
        # bones in parent-first order
        self.order = []
        seen = set()

        def visit(n):
            if n in seen:
                return
            p = rig.parent.get(n)
            if p:
                visit(p)
            seen.add(n)
            self.order.append(n)
        for n in rig.local:
            visit(n)

    def pose(self, t):
        """New Vegas world transforms (4x4, game frame) at time t."""
        f4 = {norm_name(k): v for k, v in self.clip.world(t).items()}
        W = {}
        for n in self.order:
            p = self.rig.parent.get(n)
            Pw = W[p] if p else np.eye(4)
            M = Pw @ self.rig.local[n]
            if n in self.map:
                b4, c4, cn = self.map[n]
                D = f4[b4][:3, :3] @ self.f4ref[b4][:3, :3].T
                R = D @ self.rig.world[n][:3, :3]
                if c4 and cn:
                    d4 = f4[c4][:3, 3] - f4[b4][:3, 3]
                    dn0 = self.rig.world[cn][:3, 3] - self.rig.world[n][:3, 3]
                    R = turn(D @ dn0, d4) @ R
                M = M.copy()
                M[:3, :3] = R
            if n == "Bip01 NonAccum":
                c = f4["COM"][:3, 3] if "COM" in f4 else f4["Pelvis"][:3, 3]
                c0 = self.f4ref["COM"][:3, 3] if "COM" in self.f4ref else self.f4ref["Pelvis"][:3, 3]
                if self.com0 is not None:
                    c0 = self.com0
                M = M.copy()
                M[:3, 3] = self.rig.world[n][:3, 3] + (c - c0) * self.scale
                if self.no_step_up:
                    M[2, 3] -= self.lift(t) * self.scale
                if self.settle:
                    t0, t1, ce = self.settle
                    u = min(max((t - t0) / (t1 - t0), 0.0), 1.0)
                    u = u * u * (3 - 2 * u)
                    M[:2, 3] += u * (ce[:2] - c[:2]) * self.scale
                if self.follow:
                    M[:2, 3] += self.follow_shift(t)
            W[n] = M
        if self.hold:
            self._melee_hold(W, f4)
        elif self.gun:
            self._align_gun(W, f4, t)
        if self.floor:
            self._keep_up(W)
        if self.pitch:
            self._pitch(W)
        if self.suit_legs is not None:
            low = min(W["Bip01 %s Foot" % s][2, 3] for s in "LR")
            want = min(self.rig.world["Bip01 %s Foot" % s][2, 3] for s in "LR") + self.scale * (
                min(f4[f][2, 3] for f in FEET) - min(self.f4ref[f][2, 3] for f in FEET))
            for n in self.order:
                if n != "Bip01" and self._under(n):
                    W[n][2, 3] += want - low
        if self.match:
            mt, m0, m1, m2, m3 = self.match
            u = ease(t, m0, m1, m2, m3)
            if u > 0:
                W = self._match(W, mt.pose(t), u)
        if self.feet_hold and self.match and not self._fh_busy:
            W = self._hold_feet(W, t)
        for side, t0, t1, t2, t3, out, back, up in self.foot_out:
            u = ease(t, t0, t1, t2, t3)
            if u > 0:
                W = dict(W)
                f = W["Bip01 %s Foot" % side][:3, 3]
                self.leg_ik(W, side, f + u * np.array([(-1.0 if side == "L" else 1.0) * out, -back, up]))
        if self.grab:
            t0, t1, t2, t3, inward, fwd, up = self.grab
            u = ease(t, t0, t1, t2, t3)
            if u > 0:
                for side, sx in (("R", -1.0), ("L", 1.0)):
                    self.arm_ik(W, side, W["Bip01 %s Hand" % side][:3, 3] + u * np.array([sx * inward, fwd, -up]))
        return W

    gun = False
    pitch = None  # (spine, head, barrel) degrees up, from nv_aim_split

    floor = False
    lifted = 0.0  # the most a foot was lifted

    def _keep_up(self, W):
        """Nobody's feet under the floor (26 Dec: a man sitting on broken legs had them in it). Both
        feet keep Fallout 4's turn; New Vegas's shins and feet are longer against its hips, so lying down a heel or a toe ended up to 5
        units under. Whatever of a sole (heel, ball, toe tip: the bind pose's points on the ground) is under it lifts the whole foot, by
        the knee."""
        if not self.soles:
            for s in "LR":
                f, t = (self.rig.world["Bip01 %s %s" % (s, b)] for b in ("Foot", "Toe0"))
                d = (t - f)[:3, 3] * [1.0, 1.0, 0.0]
                d /= np.linalg.norm(d)
                self.soles[s] = [(b, np.linalg.inv(m) @ np.append((p * [1.0, 1.0, 0.0]), 1.0)) for b, m, p in (
                    ("Foot", f, f[:3, 3] - 4.0 * d), ("Foot", f, t[:3, 3]), ("Toe0", t, t[:3, 3] + 5.0 * d))]
        for s in "LR":
            low = min((W["Bip01 %s %s" % (s, b)] @ p)[2] for b, p in self.soles[s])
            if low < 0.0:
                self.lifted = max(self.lifted, -low)
                foot = "Bip01 %s Foot" % s
                self.leg_ik(W, s, W[foot][:3, 3] + [0.0, 0.0, -low])

    def _pitch(self, W):
        """Aim up/down as New Vegas splits it (nv_aim_split): the three spine bones turned about the body's side axis
        (world x; New Vegas faces +y) by New Vegas's spine angle, a third each; the neck and head by New Vegas's extra
        head angle; then both hands (the gun with the right one) swung about the right shoulder by the rest of New
        Vegas's barrel angle, the arms following by IK. New Vegas blends these clips in by the target's pitch over
        fAimUpDegrees / fAimDownDegrees (90; AimProcess::UpdateAimTurn 0x009295c0), so the full clip is the 90 degree
        pose. 13 Dec: the first build turned only the spine, by the barrel angle, with the sign wrong for most two-handed
        groups (their New Vegas clips carry no arm tracks, so the barrel read garbage): enemies looked at the sky."""
        S, H, P = self.pitch

        def rx(deg):
            th = math.radians(deg)
            c, s_ = math.cos(th), math.sin(th)
            return np.array([[1.0, 0.0, 0.0], [0.0, c, -s_], [0.0, s_, c]])
        for bn in ("Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2"):
            if bn in W:
                self._spin(W, bn, rx(S / 3.0), W[bn][:3, 3].copy())
        for bn in ("Bip01 Neck1", "Bip01 Head"):
            if bn in W and abs(H - S) > 0.1:
                self._spin(W, bn, rx((H - S) / 2.0), W[bn][:3, 3].copy())
        A = P - S
        if abs(A) > 0.1 and "Bip01 R UpperArm" in W:
            R = rx(A)
            pivot = W["Bip01 R UpperArm"][:3, 3].copy()
            want = {}
            for side in "RL":
                h = "Bip01 %s Hand" % side
                want[side] = (R @ (W[h][:3, 3] - pivot) + pivot, R @ W[h][:3, :3])
            for side in "RL":
                h = "Bip01 %s Hand" % side
                self.arm_ik(W, side, want[side][0])
                self._spin(W, h, want[side][1] @ W[h][:3, :3].T, W[h][:3, 3].copy())

    gunhold = None  # GunHold
    span = None  # the clip's seconds an attack's hands run over

    def _align_gun(self, W, f4, t=0.0):
        """The gun aimed where Fallout 4's points (13 Dec, the creator: the enemies' pistols aimed off to the side: the hand's turn from
        F4's reference pose, put on New Vegas's bind hand, left the barrel ~30 degrees to the side and ~27 down), in the place it has
        there, and both hands on it as New Vegas's hold that kind of gun (GunHold). Fallout 4's Weapon: barrel +y, up +z, right +x."""
        if "Weapon" not in W or "Weapon" not in f4 or not self.gunhold:
            return
        h, rh, lh = self.gunhold, "Bip01 R Hand", "Bip01 L Hand"
        R4 = f4["Weapon"][:3, :3]
        # where the gun was: Fallout 4's right hand, turned so that a barrel along +x (the bind pose's) points as F4's does
        old = R4[:, [1, 2, 0]] @ W["Weapon"][:3, :3].T
        at = W[rh][:3, 3] + old @ (W["Weapon"][:3, 3] - W[rh][:3, 3])
        G = np.eye(4)
        G[:3, :3], G[:3, 3] = R4 @ h.axes, at
        if h.shoulder is not None:
            G[:3, 3] = W["Bip01 R UpperArm"][:3, 3] + G[:3, :3] @ h.shoulder
        w = h.on_gun(f4) if "LArm_Hand" in f4 else 0.0
        on = h.left_at((t - self.span[0]) / max(self.span[1] - self.span[0], 1e-6) if self.span else 0.0) if w > 0.0 else None
        if w > 0.0:
            # New Vegas's fore-ends lie further out than Fallout 4's handles: limping, with the gun held away from the chest, the left hand
            # stopped up to 7 units short on a straight arm. The gun comes in towards that shoulder by what is missing
            la, lf = W["Bip01 L UpperArm"][:3, 3], W["Bip01 L Forearm"][:3, 3]
            arm = 0.985 * (np.linalg.norm(lf - la) + np.linalg.norm(W[lh][:3, 3] - lf))
            for _ in range(3):
                d = la - (G @ on)[:3, 3]
                short = np.linalg.norm(d) - arm
                if short <= 0.0:
                    break
                G[:3, 3] += w * short * d / np.linalg.norm(d)
        self._put_hand(W, "R", G @ np.linalg.inv(h.right))
        G = W[rh] @ h.right  # where the hand got to
        W["Weapon"] = G
        if w > 0.0:
            to = G @ on
            if w < 1.0:
                to[:3, 3] = W[lh][:3, 3] + w * (to[:3, 3] - W[lh][:3, 3])
                to[:3, :3] = blend_rot(W[lh][:3, :3], to[:3, :3], w)
            self._put_hand(W, "L", to)
        for n in self.order:  # the fingers, as New Vegas closes them
            if n in h.fingers:
                u = 1.0 if " R " in n else w
                if u > 0.0:
                    p = W[self.rig.parent[n]]
                    L = np.linalg.inv(p) @ W[n]
                    L[:3, :3] = blend_rot(L[:3, :3], h.fingers[n][:3, :3], u)
                    self._spin(W, n, (p @ L)[:3, :3] @ W[n][:3, :3].T, W[n][:3, 3].copy())

    def _put_hand(self, W, side, to):
        hand = "Bip01 %s Hand" % side
        self.arm_ik(W, side, to[:3, 3])
        i = "RL".index(side)
        self.gunhold.miss[i] = max(self.gunhold.miss[i], float(np.linalg.norm(W[hand][:3, 3] - to[:3, 3])))
        # the elbow swung about the line from shoulder to hand as far as eases the wrist (a new turn of the hand on an arm Fallout 4 bent
        # for another): beyond 30 degrees of bend, each degree of swing weighed against it
        ua, fa, kn = ("Bip01 %s %s" % (side, b) for b in ("UpperArm", "Forearm", "Finger2"))
        S, E, H = (W[n][:3, 3].copy() for n in (ua, fa, hand))
        ax = (H - S) / np.linalg.norm(H - S)
        palm = (to @ np.linalg.inv(W[hand]) @ W[kn])[:3, 3] - to[:3, 3]
        a = np.radians(np.arange(-90.0, 91.0, 2.0))
        c = S + ax * ((E - S) @ ax)  # the elbow's circle
        r = E - c
        fore = H - (c + np.outer(np.cos(a), r) + np.outer(np.sin(a), np.cross(ax, r)))
        bend = np.degrees(np.arccos(np.clip(fore @ palm / np.linalg.norm(fore, axis=1) / np.linalg.norm(palm), -1, 1)))
        cost = np.maximum(bend - 30.0, 0.0) ** 2 + 0.1 * np.degrees(a) ** 2
        k = int(np.argmin(cost))
        x = a[k]
        if 0 < k < len(a) - 1:  # between the steps, so the elbow doesn't tick from frame to frame
            d0, d1, d2 = cost[k - 1:k + 2]
            x += np.radians(2.0) * 0.5 * (d0 - d2) / max(d0 - 2 * d1 + d2, 1e-9)
        self._spin(W, ua, rot_axis(ax, x), S)
        self._spin(W, hand, to[:3, :3] @ W[hand][:3, :3].T, W[hand][:3, 3].copy())

    hold = None  # MeleeHold
    hold_miss = 0.0  # how far a hand ended from its place on the shaft (the arm too short), at most

    def _melee_hold(self, W, f4):
        """A melee weapon as Fallout 4's hands hold it (25 Dec: a sledge looked swung like a
        bat). _align_gun took every weapon for a gun, whose barrel is New Vegas's +x: the shaft of a melee weapon is +y in both
        games (their meshes), so every sledge and blade stood a quarter turn off in the hands, and the right hand stayed where it
        was on a shaft that it slides 17 units along in both games' own swings. Here each hand's palm goes where Fallout 4's is on
        the shaft, turned as Fallout 4's is about it, and the weapon follows the right one."""
        h, G4 = self.hold, f4["Weapon"]
        G = G4[:3, :3] @ GRIP
        inv = np.linalg.inv(G4)

        def palm(side):  # Fallout 4's palm in New Vegas's weapon frame, and New Vegas's hand turned as that hand is
            H4 = f4["%sArm_Hand" % side]
            c = inv @ np.append(H4[:3, 3] + H4[:3, :3] @ h.palm4[side], 1.0)
            return GRIP @ c[:3] * self.scale + np.array([0.0, h.shift, 0.0]), H4[:3, :3] @ h.frame[side]
        yr, R = palm("R")
        hand = "Bip01 R Hand"
        self._spin(W, hand, R @ W[hand][:3, :3].T, W[hand][:3, 3].copy())
        if h.kind == "bare":
            L4 = f4["LArm_Hand"][:3, :3] @ h.frame["L"]
            self._spin(W, "Bip01 L Hand", L4 @ W["Bip01 L Hand"][:3, :3].T, W["Bip01 L Hand"][:3, 3].copy())
            return
        M = np.eye(4)
        M[:3, :3] = G
        M[:3, 3] = W[hand][:3, 3] + R @ h.palm["R"] - G @ yr
        W["Weapon"] = M
        if h.kind == "two":
            yl, L = palm("L")
            target = M[:3, 3] + G @ yl - L @ h.palm["L"]
            self.arm_ik(W, "L", target)
            lh = "Bip01 L Hand"
            self.hold_miss = max(self.hold_miss, float(np.linalg.norm(W[lh][:3, 3] - target)))
            self._spin(W, lh, L @ W[lh][:3, :3].T, W[lh][:3, 3].copy())

    def _under(self, n):
        """n is NonAccum or hangs under it."""
        while n and n != "Bip01 NonAccum":
            n = self.rig.parent.get(n)
        return bool(n)

    _fh_busy = False

    def _hold_feet(self, W, t):
        h0, h1, h2, up = self.feet_hold
        if t >= h2:
            return W
        mt = self.match[0]
        if self._fh_delta is None:
            # where the matched pose puts the feet against the matched clip's, at a time the match is whole
            tm = max(self.match[2], 0.0)  # the match is whole from here
            self._fh_busy = True
            Wp = self.pose(tm)
            self._fh_busy = False
            Wm0 = mt.pose(tm)
            self._fh_delta = {s: Wp["Bip01 %s Foot" % s][:3, 3] - Wm0["Bip01 %s Foot" % s][:3, 3] for s in "LR"}
        Wm = mt.pose(t)
        w = ease(t, -1.0, -1.0, h0, h1)  # 1 until h0, 0 from h1
        a = min(max((t - h0) / (h2 - h0), 0.0), 1.0)
        lift = up * math.sin(math.pi * a)
        W = dict(W)
        for s in "LR":
            f = "Bip01 %s Foot" % s
            cur = W[f][:3, 3]
            hold = Wm[f][:3, 3] + self._fh_delta[s]
            target = cur + w * (hold - cur) + np.array([0.0, 0.0, lift])
            if np.linalg.norm(target - cur) > 1e-3:
                self.leg_ik(W, s, target)
        return W

    def leg_ik(self, W, side, target):
        """Two-bone IK: the foot onto target, the knee kept in its bend plane, the foot's own turn kept."""
        th, ca, ft = ("Bip01 %s %s" % (side, b) for b in ("Thigh", "Calf", "Foot"))
        Rf = W[ft][:3, :3].copy()
        S, E, H = W[th][:3, 3], W[ca][:3, 3], W[ft][:3, 3]
        a, b = np.linalg.norm(E - S), np.linalg.norm(H - E)
        d = target - S
        L = min(np.linalg.norm(d), a + b - 1e-3)
        d = d / np.linalg.norm(d)
        pole = (E - S) - np.dot(E - S, d) * d
        pole = pole / max(np.linalg.norm(pole), 1e-9)
        x = (a * a - b * b + L * L) / (2 * L)
        h = math.sqrt(max(a * a - x * x, 0.0))
        E2 = S + d * x + pole * h
        self._spin(W, th, turn(E - S, E2 - S), S)
        E, H = W[ca][:3, 3], W[ft][:3, 3]
        self._spin(W, ca, turn(H - E, (S + d * L) - E), E)
        self._spin(W, ft, Rf @ W[ft][:3, :3].T, W[ft][:3, 3])

    def _match(self, W, Wm, u):
        """W's local turns eased u of the way onto Wm's, and NonAccum's place across and height; the skeleton's lengths
        are shared."""
        out = {}
        for n in self.order:
            p = self.rig.parent.get(n)
            L = np.linalg.inv(W[p]) @ W[n] if p else W[n].copy()
            if p and n in Wm:
                Lm = np.linalg.inv(Wm[p]) @ Wm[n]
                L = L.copy()
                L[:3, :3] = blend_rot(L[:3, :3], Lm[:3, :3], u)
                if n == "Bip01 NonAccum":
                    # its place across (x) and height (z), in the game frame; along (y) the placement keeps it
                    # (the climb out's suit stands g_paF4.stand behind the player, the climb in's settle and follow)
                    cur = (out[p] @ L)[:3, 3]
                    cur[0] += u * (Wm[n][0, 3] - cur[0])
                    cur[2] += u * (Wm[n][2, 3] - cur[2])
                    L[:3, 3] = (np.linalg.inv(out[p]) @ np.append(cur, 1.0))[:3]
            out[n] = (out[p] @ L) if p else L
        return out

    def _spin(self, W, root, R, about):
        """Turns bone `root` and everything under it by R (3x3) about the point `about`, in place."""
        stack = [root]
        while stack:
            n = stack.pop()
            if n not in W:
                continue
            M = W[n].copy()
            M[:3, :3] = R @ M[:3, :3]
            M[:3, 3] = R @ (M[:3, 3] - about) + about
            W[n] = M
            stack += self.children.get(n, [])

    def arm_ik(self, W, side, target):
        """Two-bone IK: the hand onto target, the elbow kept in its bend plane."""
        ua, fa, hd = ("Bip01 %s %s" % (side, b) for b in ("UpperArm", "Forearm", "Hand"))
        S, E, H = W[ua][:3, 3], W[fa][:3, 3], W[hd][:3, 3]
        a, b = np.linalg.norm(E - S), np.linalg.norm(H - E)
        d = target - S
        L = min(np.linalg.norm(d), a + b - 1e-3)
        d = d / np.linalg.norm(d)
        pole = (E - S) - np.dot(E - S, d) * d  # the elbow's side, kept
        pole = pole / max(np.linalg.norm(pole), 1e-9)
        x = (a * a - b * b + L * L) / (2 * L)
        h = math.sqrt(max(a * a - x * x, 0.0))
        E2 = S + d * x + pole * h
        self._spin(W, ua, turn(E - S, E2 - S), S)
        E, H = W[fa][:3, 3], W[hd][:3, 3]
        self._spin(W, fa, turn(H - E, (S + d * L) - E), E)

    def follow_shift(self, t):
        fc, fscale, f0 = self.follow
        w = {norm_name(k): v for k, v in fc.world(min(t, fc.duration)).items()}
        return ((w["COM"] if "COM" in w else w["Pelvis"])[:2, 3] - f0[:2]) * fscale

    def lift(self, t, half=0.1, n=5):
        """How far F4's supporting foot stands above the ground at t (its foot pads), averaged over t +- half."""
        out = 0.0
        for k in range(n):
            u = min(max(t - half + 2 * half * k / (n - 1), 0.0), self.clip.duration)
            w = {norm_name(a): b for a, b in self.clip.world(u).items()}
            out += max(0.0, min(w[f][2, 3] for f in FEET) - self.ground)
        return out / n

    mirror = False

    def _mirror(self, W):
        """The pose of the other side, as Fallout 4's graph makes it (hkbMirrorModifier with RaiderCharacter.hkx's bone pairs: every
        bone takes its partner's place across the body). Each bone's own axes differ left and right, so what the skeleton's rest pose
        needs to land on itself is taken out again. The gun: F4 pairs Weapon with WeaponLeft, which its cover clips keep on the gun,
        turned half round; mirrored, the gun is in the left hand and upright. New Vegas's Weapon: barrel +x, up +y, right +z."""
        X = np.diag([-1.0, 1.0, 1.0, 1.0])
        out = {}
        for n in W:
            m = swap(n) if swap(n) in W else n
            if n == "Bip01":
                out[n] = W[n]
            elif n == "Weapon":
                out[n] = X @ W[n] @ np.diag([1.0, 1.0, -1.0, 1.0])
            else:
                M = X @ W[m] @ X
                M[:3, :3] = M[:3, :3] @ (X @ self.rig.world[m] @ X)[:3, :3].T @ self.rig.world[n][:3, :3]
                out[n] = M
        return out

    def locals(self, t):
        W = self.pose(t)
        if self.mirror:
            W = self._mirror(W)
        out = {}
        for n in self.order:
            p = self.rig.parent.get(n)
            L = np.linalg.inv(W[p]) @ W[n] if p else W[n]
            out[n] = L
        return out, W


def kf_rot(path, bone, t=None):
    """A bone's local rotation (3x3) in a New Vegas KF, at t (default: the middle of the sequence)."""
    from fk import q_to_m
    seq = tp_memo.sequence(path)
    for cb in seq.controlled_blocks:
        if block_name(cb) == bone and cb.interpolator and "Transform" in type(cb.interpolator).__name__:
            ch = Channel(cb.interpolator)
            tt = (seq.start_time + seq.stop_time) / 2 if t is None else t
            q = ch.rotation(tt) if ch.has_rotation() else ch.fixed_rotation()
            return np.array(q_to_m(q)) if q is not None else None
    return None


def kf_barrel_pitch(path, rig):
    """The gun barrel's pitch (degrees above level) in a New Vegas KF on New Vegas's skeleton, mid-sequence: the Weapon
    node's +x (its barrel, measured on vanilla 1hpaim)."""
    from fk import q_to_m
    seq = tp_memo.sequence(path)
    t = seq.start_time + (seq.stop_time - seq.start_time) * u
    loc = dict(rig.local)
    for cb in seq.controlled_blocks:
        nm = block_name(cb)
        if nm in loc and cb.interpolator and "Transform" in type(cb.interpolator).__name__:
            ch = Channel(cb.interpolator)
            r = ch.rotation(t) if ch.has_rotation() else ch.fixed_rotation()
            tr = ch.translation(t) if ch.has_translation() else ch.fixed_translation()
            m = loc[nm].copy()
            if r is not None:
                m[:3, :3] = q_to_m(r)
            if tr is not None:
                m[:3, 3] = tr
            loc[nm] = m

    def w(nm):
        p = rig.parent.get(nm)
        return (w(p) if p else np.eye(4)) @ loc[nm]
    b = w("Weapon")[:3, 0]
    return math.degrees(math.asin(max(-1.0, min(1.0, b[2] / np.linalg.norm(b)))))


def kf_locals(path, rig, base=None, u=0.5):
    """Local transforms (4x4) of a New Vegas KF mid-sequence (or at u of its length) on New Vegas's skeleton; bones the KF has no track for come
    from `base` (the clip it is blended over, New Vegas's aim) or the bind pose."""
    from fk import q_to_m
    seq = tp_memo.sequence(path)
    t = seq.start_time + (seq.stop_time - seq.start_time) * u
    loc = dict(base) if base is not None else dict(rig.local)
    for cb in seq.controlled_blocks:
        nm = block_name(cb)
        if nm in loc and cb.interpolator and "Transform" in type(cb.interpolator).__name__:
            ch = Channel(cb.interpolator)
            r = ch.rotation(t) if ch.has_rotation() else ch.fixed_rotation()
            tr = ch.translation(t) if ch.has_translation() else ch.fixed_translation()
            m = loc[nm].copy()
            if r is not None:
                m[:3, :3] = q_to_m(r)
            if tr is not None:
                m[:3, 3] = tr
            loc[nm] = m
    return loc


def kf_worlds(loc, rig):
    W = {}

    def w(nm):
        if nm not in W:
            p = rig.parent.get(nm)
            W[nm] = (w(p) if p else np.eye(4)) @ loc[nm]
        return W[nm]
    for n in loc:
        w(n)
    return W


def nv_aim_split(base, pitched, rig):
    """How New Vegas pitches a gun group from aim to aimup / aimdown, degrees up (+) about the body's side axis:
    (spine, head, barrel). spine = Bip01 Spine2's turn, head = Bip01 Head's, barrel = the Weapon node's +x. The pitched
    clip is read over the base one (most two-handed aimup/aimdown KFs carry spine tracks only: the arms ride along).
    The barrel axis is +x only for some grips (1hp, 2hh; not 2ha or 2hl), so a barrel reading that disagrees with the
    spine (other sign, or less than the spine) is replaced by the spine's angle: the gun turns with the chest."""
    la = kf_locals(base, rig)
    Wa, Wb = kf_worlds(la, rig), kf_worlds(kf_locals(pitched, rig, la), rig)

    def xturn(b):
        D = Wb[b][:3, :3] @ Wa[b][:3, :3].T
        return math.degrees(math.atan2(D[2, 1], D[1, 1]))
    S, H = xturn("Bip01 Spine2"), xturn("Bip01 Head")

    def bp(W):
        v = W["Weapon"][:3, 0]
        return math.degrees(math.asin(max(-1.0, min(1.0, v[2] / np.linalg.norm(v)))))
    P = bp(Wb) - bp(Wa)
    if P * S < 0 or abs(P) < abs(S) - 5.0:
        P = S
    return S, H, P


def kf_length(path):
    seq = tp_memo.sequence(path)
    return seq.stop_time - seq.start_time


def kf_speed(path):
    """A New Vegas KF's root speed (units/s across the ground): its Bip01 track from start to stop."""
    seq = tp_memo.sequence(path)
    for cb in seq.controlled_blocks:
        if block_name(cb) == "Bip01" and cb.interpolator and "Transform" in type(cb.interpolator).__name__:
            ch = Channel(cb.interpolator)
            a, b = np.array(ch.translation(seq.start_time)), np.array(ch.translation(seq.stop_time))
            dur = seq.stop_time - seq.start_time
            return float(np.linalg.norm((b - a)[:2])) / dur if dur > 0 else None
    return None


def put_on(clip, glb, hkx):
    """CLIP with one of Fallout 4's additive clips on it, as Havok blends one in at full weight (f4add.py; decoded raw).
    The pose is the clip's last frame: F4 plays it once and holds it (WPNIdleAlertAdd: mode 0), its first is the zero it is measured from."""
    import f4add
    extra = f4add.Additive(glb, hkx)
    own, bones = clip.local, {extra.clip.names[i]: i for i in extra.bones}

    def local(i, t):
        T, q = own(i, t)
        k = bones.get(clip.names[i])
        if k is None:
            return T, q
        dT, dq = (np.array(v, float) for v in extra.clip.local(k, extra.duration))
        if (k, "translation") not in extra.clip.tracks:
            dT = np.zeros(3)
        if (k, "rotation") not in extra.clip.tracks:
            dq = f4add.IDN
        T, q = np.array(T, float), np.array(q, float)
        if extra.hint == 2:
            return T + f4add.q2m(q) @ dT, f4add.qmul(q, dq)
        return dT + f4add.q2m(dq) @ T, f4add.qmul(dq, q)
    clip.local = local
    return clip


UPPER = ("Spine1", "Spine2", "Neck", "Head", "Clavicle", "UpperArm", "Forearm", "ForeTwist", "UpArmTwist", "Hand", "Finger", "Thumb")


def build(clip_path, out_path, template, skeleton, name, start, stop, fps, priority, sheet=None, hkx=None, lead=0.0,
          lead_dist=0.0, com_first=False, no_step_up=False, settle=None, com_last=False, follow=None, grab=None,
          match=None, grounded=False, loop=False, tail=0.0, feet_hold=None, foot_out=None,
          anchor=None, suit_legs=None, keep=False, delta=None, time_scale=1.0, delta_bones=None, mirror=False,
          match_speed=False, match_length=False, gun_align=False, pitch_from=None, speed=None, hit_at=None, add=None, hold=None, upper=False, floor=False):
    clip = Clip(clip_path)
    if add:
        clip = put_on(clip, *add)
    rig = tp_memo.rig(skeleton)
    if match:
        # the other clip retargeted as its own KF is built (anim/build.sh): the climb in's frame from its first frame,
        # the climb out's from its last
        mclip = Clip(match[0])
        mrt = Retarget(mclip, rig, com_first=match[1] == "first", com_last=match[1] == "last", grounded=grounded)
        match = (mrt,) + tuple(float(x) for x in match[2:])
    rt = Retarget(clip, rig, com_first, no_step_up, settle, com_last, Clip(follow) if follow else None, grab, match,
                  grounded=grounded and match is None, feet_hold=feet_hold, anchor=anchor, suit_legs=suit_legs)
    rt.foot_out = [(f[0],) + tuple(float(x) for x in f[1:]) for f in (foot_out or [])]
    rt.floor = floor
    if gun_align:
        rt.gun = True
        rt.gunhold = GunHold(gun_align[0], gun_align[1], gun_align[2:], rig, rt.scale, level(template) if match_length else None)
    if hold:
        rt.hold = MeleeHold(hold[0], hold[1:3], hold[3:5], rig, rt.scale)
    rt.mirror = mirror
    if pitch_from:
        rt.pitch = nv_aim_split(pitch_from[0], pitch_from[1], rig)
        print("aim pitch: spine %+.1f, head %+.1f, barrel %+.1f degrees (New Vegas: %s -> %s)" % (
            rt.pitch + (os.path.basename(pitch_from[0]), os.path.basename(pitch_from[1]))))
    if rt.follow:
        print("following %s: its body ends %s units across the ground from its start" % (
            os.path.basename(follow), np.round(rt.follow_shift(rt.follow[0].duration), 2)))
    stop = clip.duration if stop is None else stop
    n = int(round((stop - start) * fps)) + 1
    times = [start + (stop - start) * i / (n - 1) for i in range(n)]
    rt.span = (start, stop)
    frames = [rt.locals(t) for t in times]
    ref = hkxref.samples(hkx) if hkx else None
    if ref is not None:
        print("extracted motion: %d samples over %.2f s, forward %s, end %s" % (len(ref[2]), ref[0], ref[1], ref[2][-1]))
    # Bip01's root motion per frame (forward = the clip's forward axis, New Vegas +y), from the clip's start
    fwd = ref[1] if ref is not None else np.array([0.0, 1.0, 0.0])
    side = np.cross(fwd, [0.0, 0.0, 1.0])
    m0 = hkxref.at(ref, start) if ref is not None else np.zeros(4)
    root = []
    for t in times:
        m = (hkxref.at(ref, t) if ref is not None else np.zeros(4)) - m0
        root.append(np.array([float(np.dot(m[:3], side)) * (-1.0 if mirror else 1.0), float(np.dot(m[:3], fwd)), float(m[2])]) * rt.scale)
    # the lead: the first pose held while the root comes lead_dist forward
    nl = int(round(lead * fps))
    clip_times = [t - start + lead for t in times]
    if nl > 0:
        lt = [lead * i / nl for i in range(nl)]
        frames = [frames[0]] * nl + frames
        root = [np.array([0.0, -lead_dist * (1.0 - (lambda x: x * x * (3 - 2 * x))(u / lead)), 0.0]) for u in lt] + root
        clip_times = lt + clip_times
    if tail > 0:
        # the last pose held tail seconds on: the frame's climb out ends slumped, and the suit is frozen there (its AI
        # off) while the clip still plays, rather than the plugin starting another one (each start passed through New
        # Vegas's upright idle for 0.2 s, 7 Dec)
        nt = int(round(tail * fps))
        t_end = clip_times[-1]
        frames = frames + [frames[-1]] * nt
        root = root + [root[-1]] * nt
        clip_times = clip_times + [t_end + (i + 1) / fps for i in range(nt)]
    if match_speed or speed:
        # a given ground speed (--speed: F4's movement type, enemy_set.py), else New Vegas's own walk speed (its clip's
        # Bip01 track over the clip): the F4 clip's time scaled to it. New Vegas moves an NPC by the playing clip's root
        # motion (MovementAnimation::GetMovement 0x00494390), so this speed is the speed the actor walks at
        nv = speed or kf_speed(template)
        f4d = float(np.linalg.norm((root[-1] - root[0])[:2]))
        f4t = clip_times[-1] - clip_times[0]
        if nv and f4d > 1.0 and f4t > 0:
            time_scale = (f4d / f4t) / nv
            print("speed: F4 clip %.1f u/s, target %.1f u/s: time x%.3f" % (f4d / f4t, nv, time_scale))
    if match_length:
        # an attack, equip or unequip at New Vegas's own length: its keys (the shot, the gun in hand) and the AI's
        # timing (fire rate) stay New Vegas's
        nd = kf_length(template)
        f4t = clip_times[-1] - clip_times[0]
        if nd and f4t > 0:
            time_scale = nd / f4t
            print("length: F4 %.2f s, New Vegas %.2f s: time x%.3f" % (f4t, nd, time_scale))
    if time_scale != 1.0:
        # an enemy's walk at New Vegas's own speed (enemy_set.py): the clip slowed or sped up until its root motion
        # covers New Vegas's distance in the same time, so the feet don't slide and the AI moves as before
        clip_times = [t * time_scale for t in clip_times]
    # New Vegas's own difference between two of its clips (aim up/down against level aim), on the spine's bones: the
    # F4 pose pitched as New Vegas pitches it (F4 aims by a graph modifier, it has no aim up/down clips)
    D = {}
    if delta:
        for bn in (delta_bones or ["Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2", "Bip01 Neck1"]):
            ra, rb = kf_rot(delta[0], bn), kf_rot(delta[1], bn)
            if ra is not None and rb is not None:
                D[bn] = rb @ ra.T
    d = NifFormat.Data()
    with open(template, "rb") as f:
        d.read(f)
    seq = d.roots[0]
    old_stop = seq.stop_time
    d.roots = [seq]
    # the template's Bip01 (its own turn, the game frame's 90 degrees, which Rig moved onto NonAccum): kept as is, and
    # NonAccum written in Bip01's real frame
    b01 = None
    for cb in seq.controlled_blocks:
        if block_name(cb) == "Bip01" and cb.interpolator:
            ch = Channel(cb.interpolator)
            b01 = ch.fixed_rotation() if not ch.has_rotation() else ch.rotation(0.0)
    from fk import q_to_m
    B = np.eye(4)
    if b01 is not None:
        B[:3, :3] = np.array(q_to_m(b01))
    Binv = np.linalg.inv(B)
    # root motion needs a Bip01 track: an idle (the template) has none, and without one the player stepped up in place
    # beside the suit instead of walking into it (in game 6 Dec). One like the game's own walk-ins: NiTransformController
    # on Bip01, its interpolator written below with the rest
    has_na = any(block_name(cb) == "Bip01 NonAccum" for cb in seq.controlled_blocks)
    if has_na and not any(block_name(cb) == "Bip01" for cb in seq.controlled_blocks):
        na = next(cb for cb in seq.controlled_blocks if block_name(cb) == "Bip01 NonAccum")
        seq.num_controlled_blocks += 1
        seq.controlled_blocks.update_size()
        cb = seq.controlled_blocks[-1]
        cb.node_name = b"Bip01"
        cb.controller_type = na.controller_type
        cb.priority = na.priority
        cb.interpolator = NifFormat.NiTransformInterpolator()
        cb.interpolator.scale = 1.0
    like = next((cb for cb in seq.controlled_blocks if block_name(cb) == "Bip01 R Hand"), None)  # none: the arms are the aim clip's
    if (hold and hold[0] != "bare" or gun_align) and like and not any(block_name(cb) == "Weapon" for cb in seq.controlled_blocks):
        seq.num_controlled_blocks += 1
        seq.controlled_blocks.update_size()
        cb = seq.controlled_blocks[-1]
        cb.node_name, cb.controller_type, cb.priority = b"Weapon", like.controller_type, like.priority
        cb.interpolator = NifFormat.NiTransformInterpolator()
        cb.interpolator.scale = 1.0
    if mirror:
        # New Vegas's aim-up and aim-down shots hold one arm only: its partner needs the track now. And the gun changes hands: where
        # the clip holds the hand, the gun needs a track of its own
        have = {block_name(cb): cb for cb in seq.controlled_blocks}
        more = {swap(n): cb for n, cb in have.items() if swap(n) not in have and swap(n) in rig.local}
        if "Bip01 R Hand" in have and "Weapon" not in have:
            more["Weapon"] = have["Bip01 R Hand"]
        for nm, like in more.items():
            seq.num_controlled_blocks += 1
            seq.controlled_blocks.update_size()
            cb = seq.controlled_blocks[-1]
            cb.node_name = nm.encode()
            cb.controller_type = like.controller_type
            cb.priority = like.priority
            cb.interpolator = NifFormat.NiTransformInterpolator()
            cb.interpolator.scale = 1.0
    kept = 0
    for cb in seq.controlled_blocks:
        nm, ip = block_name(cb), cb.interpolator
        if not ip or "Transform" not in type(ip).__name__ or nm not in rig.local:
            continue
        static_s = Channel(ip).static_s
        if hold and hold[0] == "bare" and nm == "Weapon":  # a power fist and the like: New Vegas's own place for them
            ch = Channel(ip)
            q = ch.rotation(0.0) if ch.has_rotation() else ch.fixed_rotation()
            tr = ch.translation(0.0) if ch.has_translation() else ch.fixed_translation()
            if q is not None and tr is not None:
                cb.interpolator = make_interp(clip_times, [tuple(tr)] * len(clip_times), [tuple(q)] * len(clip_times), static_s)
            continue
        rots, trans = [], []
        for (L, W), r in zip(frames, root):
            M = L[nm]
            if nm == "Bip01":
                M = B.copy()
                M[:3, 3] = r
            elif nm == "Bip01 NonAccum":
                # under the KF's Bip01, which stands on the ground (its height 0, as the game's own climbs and idles
                # have it): the body's whole height goes here. From the skeleton's Bip01 (67.8 up) it sank the body
                # into the ground by that much (in game 6 Dec)
                M = Binv @ W[nm]
            if nm in D:
                M = M.copy()
                M[:3, :3] = D[nm] @ M[:3, :3]
            rots.append(tuple(m_to_q(M[:3, :3].tolist())))
            trans.append(tuple(float(x) for x in M[:3, 3]))
        cb.interpolator = make_interp(clip_times, trans, rots, static_s)
        if priority is not None:
            cb.priority = priority
        kept += 1
    if hold:
        print("held %s: hands %+.1f along the shaft, the left hand short of its place by %.1f at most" % (hold[0], rt.hold.shift, rt.hold_miss))
    if gun_align:
        h = rt.gunhold
        print("gun held: F4's left hand %.1f to %.1f from its ready place%s; short of their places by R %.1f L %.1f at most" % (*h.off, ", works the gun" if h.work else "", *h.miss))
    if floor:
        print("feet lifted %.1f at most" % rt.lifted)
    total = clip_times[-1]
    if keep:
        # New Vegas's own clip as the frame (enemy_set.py): its sequence name (the anim group), loop mode, bones,
        # priorities and text keys, the keys moved in proportion (an attack's Hit key fires the shot)
        if name:
            seq.name = name.encode()
        seq.start_time, seq.stop_time = 0.0, total
        if seq.text_keys and old_stop > 0:
            nh = next((k.time for k in seq.text_keys.text_keys if k.value.strip().lower() == b"hit"), None) if hit_at else None
            for k in seq.text_keys.text_keys:
                if nh:  # a blow lands at F4's HitFrame: the keys before and after it moved in proportion on their own side
                    h = (hit_at - start) * time_scale
                    k.time = k.time * h / nh if k.time <= nh else h + (k.time - nh) * (total - h) / max(old_stop - nh, 1e-6)
                else:
                    k.time = k.time * total / old_stop
                k.time = min(total, k.time)
        with open(out_path, "wb") as f:
            d.write(f)
        if os.path.splitext(out_path)[0].lower().endswith(("equip", "holster")):
            import stow  # where the weapon hangs when it isn't in the hand is New Vegas's
            stow.put(out_path, template, make_interp)
        print("wrote %s (keep %s): %d bones, %.2f s (NV %.2f s), time x%.2f, %d deltas, root %s" % (
            out_path, seq.name.decode(), kept, total, old_stop, time_scale, len(D), np.round(root[-1] - root[0], 1)))
        return
    if upper:  # the arms, the chest and the head only: the legs go on with what they do (Fallout 4 plays its item clips so)
        keep_ = [cb for cb in seq.controlled_blocks if any(w in block_name(cb) for w in UPPER)]
        for to, cb in zip(seq.controlled_blocks, keep_):
            if to is not cb:
                for a in ("interpolator", "controller", "priority", "node_name", "property_type", "controller_type", "variable_1", "variable_2"):
                    setattr(to, a, getattr(cb, a))
        seq.num_controlled_blocks = kept = len(keep_)
        seq.controlled_blocks.update_size()
    seq.name = name.encode()
    seq.start_time, seq.stop_time = 0.0, total
    seq.cycle_type = 0 if loop else 2  # loop (an actor's idle) or clamp
    if seq.text_keys:
        tk = seq.text_keys
        tk.num_text_keys = 2
        tk.text_keys.update_size()
        tk.text_keys[0].time, tk.text_keys[0].value = 0.0, b"start"
        tk.text_keys[1].time, tk.text_keys[1].value = total, b"end"
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        d.write(f)
    print("wrote %s: %d bones, %.2f s (F4 %.2f-%.2f s, lead %.2f s), %d keys, hip scale %.3f, root motion %s" % (
        out_path, kept, total, start, stop, lead, len(clip_times), rt.scale, np.round(root[-1] - root[0], 1)))
    if sheet:
        draw_sheet(rt, clip, rig, sheet, [start + (stop - start) * k / 8 for k in range(9)])


def level(kf):
    """A shot's own clip, for its up and down ones: they key the spine and hardly the hands."""
    a, b = os.path.splitext(kf)
    for x in ("down", "up"):
        if a.lower().endswith(x) and os.path.exists(a[:-len(x)] + b):
            return a[:-len(x)] + b
    return kf


def draw_sheet(rt, clip, rig, out, times):
    """F4 (blue, scaled to New Vegas's size) and the retargeted New Vegas pose (orange), side and front."""
    from PIL import Image, ImageDraw
    W_, H_ = 240, 300
    img = Image.new("RGB", (W_ * len(times), H_ * 2), (25, 25, 25))
    dr = ImageDraw.Draw(img)
    for k, t in enumerate(times):
        f4 = {norm_name(a): b for a, b in clip.world(t).items()}
        _L, W = rt.locals(t)
        for row in range(2):
            def pr(p):
                x = p[1] if row == 0 else p[0]
                return (k * W_ + W_ / 2 + x * 1.8, row * H_ + H_ - 15 - p[2] * 1.8)
            for f4b, (nv, c4, cn) in retarget.CHAIN.items():
                if c4 and f4b in f4 and c4 in f4:
                    dr.line([pr(f4[f4b][:3, 3] * rt.scale), pr(f4[c4][:3, 3] * rt.scale)], fill=(90, 160, 255), width=3)
            for n in rig.local:
                p = rig.parent.get(n)
                if p and p in W and "Bip01" in p and p not in ("Bip01", "Bip01 NonAccum"):
                    dr.line([pr(W[p][:3, 3]), pr(W[n][:3, 3])], fill=(255, 170, 60), width=1)
            dr.text((k * W_ + 4, row * H_ + 4), "%.2f s" % t, fill=(230, 230, 230))
    img.save(out)
    print("sheet", out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("clip")
    ap.add_argument("out")
    ap.add_argument("--template", required=True)
    ap.add_argument("--skeleton", required=True)
    ap.add_argument("--name", default="", help="the sequence name: SpecialIdle_<...> (the game finds a sequence's anim group by its name; any other name fails to load)")
    ap.add_argument("--start", type=float, default=0.0)
    ap.add_argument("--stop", type=float)
    ap.add_argument("--fps", type=float, default=FPS)
    ap.add_argument("--priority", type=int)
    ap.add_argument("--sheet")
    ap.add_argument("--hkx", help="the clip's HKX: its extracted motion becomes Bip01's root motion")
    ap.add_argument("--lead", type=float, default=0.0)
    ap.add_argument("--lead-dist", type=float, default=0.0)
    ap.add_argument("--com-first", action="store_true", help="body position from the clip's first frame")
    ap.add_argument("--no-step-up", action="store_true",
                    help="keep the feet on the ground: F4's player steps up onto the frame's foot pads, New Vegas's suit has none")
    ap.add_argument("--settle", type=float, nargs=2, metavar=("T0", "T1"),
                    help="ease the body across the ground onto its end place between T0 and T1 (clip seconds)")
    ap.add_argument("--com-last", action="store_true", help="body position from the clip's last frame")
    ap.add_argument("--follow", help="another clip (the frame's): its body's shift across the ground is added to this one's")
    ap.add_argument("--grab", type=float, nargs=7, metavar=("T0", "T1", "T2", "T3", "IN", "FWD", "DOWN"),
                    help="move both hands IN units inward, FWD forward and DOWN down over T0-T1 .. T2-T3 (arm IK)")
    ap.add_argument("--match", nargs=6, metavar=("CLIP", "FIRST|LAST", "T0", "T1", "T2", "T3"),
                    help="ease the body onto CLIP's pose (retargeted from its first or last frame) over T0-T1 .. T2-T3")
    ap.add_argument("--grounded", action="store_true",
                    help="height from F4's reference pose (with --com-first/--com-last: across the ground only); with --match, the matched clip's")
    ap.add_argument("--feet-hold", type=float, nargs=4, metavar=("H0", "H1", "H2", "UP"),
                    help="with --match: leg IK keeps the feet where the matched pose puts them until H0, lets go over H0-H1, "
                         "and lifts them up to UP units in an arc over H0-H2 (clip seconds)")
    ap.add_argument("--foot-out", nargs=8, action="append", metavar=("L|R", "T0", "T1", "T2", "T3", "OUT", "BACK", "UP"),
                    help="move one foot OUT units outward, BACK back and UP up over T0-T1 .. T2-T3 (leg IK); repeatable, "
                         "the offsets add up")
    ap.add_argument("--anchor", nargs=2, metavar=("CLIP", "FIRST|LAST"),
                    help="the body's place across the ground measured from the frame's in CLIP's first or last frame")
    ap.add_argument("--suit-legs", type=float, metavar="EXT",
                    help="the suit's own clip, its calves lengthened EXT by the plugin (convert.py --long-calf)")
    ap.add_argument("--tail", type=float, default=0.0, help="hold the last pose this many seconds after the clip")
    ap.add_argument("--keep", action="store_true", help="the template is New Vegas's own clip for the group: keep its name, loop mode, bones, priorities and text keys")
    ap.add_argument("--delta", nargs=2, metavar=("BASE.kf", "PITCHED.kf"), help="add New Vegas's spine difference between two of its clips")
    ap.add_argument("--delta-bones", nargs="+")
    ap.add_argument("--pitch-from", nargs=2, metavar=("BASE.kf", "PITCHED.kf"), help="aim up/down as New Vegas "
                    "pitches it between two of its clips (aim -> aimup / aimdown): spine, head, then arms (nv_aim_split)")
    ap.add_argument("--time-scale", type=float, default=1.0)
    ap.add_argument("--match-length", action="store_true", help="time-scale to the template's own length")
    ap.add_argument("--gun-align", nargs="+", metavar="HOLD.kf AIM.kf F4_READY.glb", help="the gun aimed where F4's points, both hands on it "
                    "as New Vegas's hold it (GunHold: its clip with the hold, its aim, F4's ready clips with the same grip)")
    ap.add_argument("--hold", nargs=5, metavar=("two|one|bare", "2HMAIM.kf", "1HMAIM.kf", "2HMWIDE_IDLE.glb", "1HM_IDLE.glb"),
                    help="a melee weapon in the hands as Fallout 4's hold it (MeleeHold), measured in these clips")
    ap.add_argument("--match-speed", action="store_true", help="time-scale to the template's own root speed")
    ap.add_argument("--speed", type=float, help="time-scale to this ground speed (units/s)")
    ap.add_argument("--add", nargs=2, metavar=("RAW.glb", "CLIP.hkx"), help="one of Fallout 4's additive clips on top (f4add.py)")
    ap.add_argument("--hit-at", type=float, help="with --keep: New Vegas's Hit key moved to this time of F4's clip")
    ap.add_argument("--loop", action="store_true", help="a looping sequence (an actor's idle, e.g. --name Idle)")
    ap.add_argument("--mirror", action="store_true", help="left for right, as Fallout 4's graph mirrors its cover clips (Retarget._mirror)")
    ap.add_argument("--floor", action="store_true", help="no foot under the ground (Retarget._keep_up)")
    ap.add_argument("--upper", action="store_true", help="the chest, the arms and the head only")
    o = ap.parse_args()
    build(o.clip, o.out, o.template, o.skeleton, o.name, o.start, o.stop, o.fps, o.priority, o.sheet, o.hkx, o.lead,
          o.lead_dist, o.com_first, o.no_step_up, o.settle, o.com_last, o.follow, o.grab, o.match, o.grounded, o.loop, o.tail,
          o.feet_hold, o.foot_out, o.anchor, o.suit_legs, keep=o.keep, delta=o.delta, time_scale=o.time_scale,
          delta_bones=o.delta_bones, match_speed=o.match_speed, speed=o.speed, match_length=o.match_length,
          gun_align=o.gun_align, pitch_from=o.pitch_from, hit_at=o.hit_at, add=o.add, mirror=o.mirror, hold=o.hold, upper=o.upper, floor=o.floor)


if __name__ == "__main__":
    main()
