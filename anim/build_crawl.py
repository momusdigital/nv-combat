#!/usr/bin/env python3
"""Build Lost Limbs' crawl locomotion KFs from the vanilla crawl (dlc05crawlintovent.kf) in the player's own game.

    build_crawl.py SOURCE_KF OUT_DIR --idle MTIDLE_KF [--start 1.73] [--length 2.13] [--blend 0.4] [--seat 18]

Takes the seamless 2.13 s loop find_loop.py found in the vent crawl and writes the crawl movement set
(forward, backward, sideways) plus a sit pose for standing still and turning (the vanilla idle with the hips on
the stumps), under every weapon type's group names, for kNVSE per-actor overrides. Nothing from the game is shipped: these files are generated on the player's machine.
"""
import argparse
import json
import math
import os
import shutil
from pyffi.formats.nif import NifFormat
from kfsample import Channel, block_name, slerp
from fk import Skeleton, axis_angle, m_to_q, mm, mv, q_to_m, tr, turn

FPS = 30.0
# Prefixes of the vanilla movement groups: weapon types (mt = holstered), power armour (pamt) and sneaking. Any
# group left out plays the vanilla walk or limp, and a legless actor walks on its stumps.
PREFIXES = ("mt", "h2h", "1hp", "1hm", "1gt", "1lm", "1md", "2ha", "2hh", "2hl", "2hm", "2hr", "pamt", "sneakmt",
            "sneak2hh")
CRAWL_PRIORITY = 70  # above the sit pose (60), which keeps playing under the movement


def ramp(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3 - 2 * x)  # smoothstep


UNSET = -3.402823466e+38  # Gamebryo's "not animated" value for an interpolator's static transform


def make_interp(times, trans, rots, scale, leave_translation=False, static_t=None, static_r=None):
    """leave_translation: no translation keys and the node's own translation left alone (for Bip01, whose
    translation the game reads as movement). static_t / static_r: the value a bone without keys holds. Without
    them it held (0, 0, 0): the vent crawl keys no translation on 59 bones (neck, head, clavicles, arms, thighs),
    so in game the neck sat on the spine and the head inside the chest, and both thighs at the middle of the
    pelvis (the creator: heads tucked in, legs merged into one). The Pose Lab filled in the skeleton's own values, so
    it never showed."""
    ip = NifFormat.NiTransformInterpolator()
    data = NifFormat.NiTransformData()
    ip.data = data
    ip.translation.x, ip.translation.y, ip.translation.z = (
        trans[0] if trans else static_t if static_t else (UNSET,) * 3 if leave_translation else (0, 0, 0))
    q = rots[0] if rots else static_r if static_r else (1, 0, 0, 0)
    ip.rotation.w, ip.rotation.x, ip.rotation.y, ip.rotation.z = q
    ip.scale = scale
    if rots:
        data.rotation_type = 1  # linear quaternion keys
        data.num_rotation_keys = len(rots)
        data.quaternion_keys.update_size()
        for k, t, r in zip(data.quaternion_keys, times, rots):
            k.time = t
            k.value.w, k.value.x, k.value.y, k.value.z = r
    if trans:
        data.translations.num_keys = len(trans)
        data.translations.interpolation = 1  # linear
        data.translations.keys.update_size()
        for k, t, v in zip(data.translations.keys, times, trans):
            k.time = t
            k.value.x, k.value.y, k.value.z = v
    return ip


# kind -> (root direction per unit of travel, Bip01 yaw quaternion): strafes crawl sideways, facing the way they go
KINDS = {
    "forward": ((0.0, 1.0), (1.0, 0.0, 0.0, 0.0)),
    "backward": ((0.0, -1.0), (1.0, 0.0, 0.0, 0.0)),
    "left": ((-1.0, 0.0), (math.sqrt(0.5), 0.0, 0.0, math.sqrt(0.5))),
    "right": ((1.0, 0.0), (math.sqrt(0.5), 0.0, 0.0, -math.sqrt(0.5))),
}


# The vent crawl is a hands-and-knees crawl: hips 33 units up on the knees, spine level, neck pointing straight
# ahead, so the head sat at shoulder height inside a power armour collar (headless from the front) and the thighs
# propped the body up side by side (one leg). pose_fix re-poses every frame on the skeleton instead. The neck and
# head sit on the chest exactly as they do standing (the vanilla idle's own rotations, the creator 5 Nov): a helmet
# sticks out of its collar the same way it does on a standing actor.
PELVIS_Z = 15.0       # hips on the ground (units; the vent crawl's 31-35 mean is moved here)
PELVIS_BOB = 0.4      # how much of the vent crawl's hip bob is kept
TORSO_PITCH = 24.0    # degrees the upper body tips up about the lower spine, onto the hands
HEAD_LOOKUP = 0.0     # extra degrees the head (alone) tips back to look ahead; 0 = exactly the standing placement
HEAD_BONES = ("Bip01 Neck", "Bip01 Neck1", "Bip01 Head")
ARM_ROOTS = ("Bip01 L Clavicle", "Bip01 R Clavicle")  # children of the neck: kept where the crawl puts them
THIGH_SPREAD = 13.0   # degrees each thigh splays out from straight back
THIGH_DROP = 4.0      # degrees the thighs angle down from level
LEG_BONES = ("Bip01 L Calf", "Bip01 L Foot", "Bip01 L Toe0", "Bip01 R Calf", "Bip01 R Foot", "Bip01 R Toe0")


# the creator's own adjustments from the Pose Lab (poselab/README.md), read with --overrides: per pose ("crawl", "sit"),
# a local rotation per bone, applied on top of every frame (key * delta), and a hip move added to Bip01 NonAccum.
#   {"crawl": {"rot": {"Bip01 Head": [w, x, y, z], ...}, "move": [x, y, z]}, "sit": {...}}
OVERRIDES = {}


def apply_overrides(pose, rots, trans):
    o = OVERRIDES.get(pose) or {}
    for nm, q in o.get("rot", {}).items():
        if not rots.get(nm):
            print("  override for %s skipped: the %s animation has no rotation keys for it" % (nm, pose))
            continue
        dm, prev, new = q_to_m(q), None, []
        for r in rots[nm]:
            r2 = m_to_q(mm(q_to_m(r), dm))
            if prev and sum(x * y for x, y in zip(r2, prev)) < 0:
                r2 = tuple(-c for c in r2)
            new.append(r2)
            prev = r2
        rots[nm] = new
    move = o.get("move")
    if move and trans.get("Bip01 NonAccum"):
        trans["Bip01 NonAccum"] = [tuple(a + b for a, b in zip(p, move)) for p in trans["Bip01 NonAccum"]]


def frame_locals(sk, rots, trans, i):
    return {nm: (q_to_m(r[i]) if r else sk.bind_r[nm], trans[nm][i] if trans.get(nm) else sk.bind_t[nm])
            for nm, r in rots.items() if nm in sk.parent}


def report_frames(sk, rots, trans, report):
    for i in range(len(rots["Bip01 Pelvis"])):
        report.append(sk.world(frame_locals(sk, rots, trans, i)))


def pose_fix(sk, rots, trans, idle):
    """Re-pose each frame in place (rots/trans: bone -> per-frame lists) per the parameters above."""
    x_axis = lambda m: (m[0][0], m[1][0], m[2][0])
    n = len(rots["Bip01 Pelvis"])
    na = trans["Bip01 NonAccum"]
    mean_z = sum(p[2] for p in na) / n
    trans["Bip01 NonAccum"] = [(x, y, PELVIS_Z + (z - mean_z) * PELVIS_BOB) for x, y, z in na]
    sp, dr = math.radians(THIGH_SPREAD), math.radians(THIGH_DROP)
    thigh_dir = {"Bip01 L Thigh": (-math.sin(sp) * math.cos(dr), -math.cos(sp) * math.cos(dr), -math.sin(dr)),
                 "Bip01 R Thigh": (math.sin(sp) * math.cos(dr), -math.cos(sp) * math.cos(dr), -math.sin(dr))}
    pitch = axis_angle((1.0, 0.0, 0.0), TORSO_PITCH)
    lookup = axis_angle((1.0, 0.0, 0.0), HEAD_LOOKUP)
    out = {nm: [] for nm in ("Bip01 Spine",) + HEAD_BONES + ARM_ROOTS + tuple(thigh_dir) + LEG_BONES
           if nm in rots}  # also bones the vent crawl leaves unkeyed (Bip01 Neck): they get keys here
    for i in range(n):
        local = frame_locals(sk, rots, trans, i)
        for nm in LEG_BONES:
            if nm in local and nm in idle:
                local[nm] = (q_to_m(idle[nm].rotation(0.0)), local[nm][1])

        def set_world(nm, w):
            parent_w = sk.world(local)[sk.parent[nm]][0]
            local[nm] = (mm(tr(parent_w), w), local[nm][1])
        w = sk.world(local)
        set_world("Bip01 Spine", mm(pitch, w["Bip01 Spine"][0]))
        for nm, d in thigh_dir.items():
            wt = sk.world(local)[nm][0]
            set_world(nm, mm(turn(x_axis(wt), d), wt))
        w = sk.world(local)
        arms = {nm: w[nm][0] for nm in ARM_ROOTS}
        for nm in HEAD_BONES:
            if nm in local and nm in idle:
                local[nm] = (q_to_m(idle[nm].rotation(0.0)), local[nm][1])
        for nm in ARM_ROOTS:
            set_world(nm, arms[nm])
        if HEAD_LOOKUP:
            set_world("Bip01 Head", mm(lookup, sk.world(local)["Bip01 Head"][0]))
        for nm in out:
            q = m_to_q(local[nm][0])
            if out[nm] and sum(x * y for x, y in zip(q, out[nm][-1])) < 0:
                q = tuple(-c for c in q)  # keep neighbouring keys on the same hemisphere
            out[nm].append(q)
    rots.update(out)


def build(src, out_path, name, kind, a, L, blend, idle, sk, report=None):
    """idle: channels of the vanilla standing idle (straight legs). sk: the vanilla skeleton (fk.Skeleton)."""
    d = NifFormat.Data()
    with open(src, "rb") as f:
        d.read(f)
    seq = d.roots[0]
    d.roots = [seq]
    chans = {}
    for cb in seq.controlled_blocks:
        if cb.interpolator and type(cb.interpolator).__name__ != "NiFloatInterpolator":
            chans[block_name(cb)] = Channel(cb.interpolator)
    assert "Bip01" not in chans
    na_ch = chans["Bip01 NonAccum"]
    y0 = na_ch.translation(a)[1]
    travel = na_ch.translation(a + L)[1] - y0
    v = travel / L
    (dx, dy), yaw = KINDS[kind]
    reverse = kind == "backward"

    length, n = L, int(round(L * FPS)) + 1
    times = [length * i / (n - 1) for i in range(n)]

    def src_time(t):
        return a + (L - t if reverse else t)

    def sample(ch, nm, t, what):
        st = src_time(t)
        val = ch.rotation(st) if what == "r" else ch.translation(st)
        # close the seam: over the last `blend` seconds fade into the pose one loop earlier. NonAccum carries the
        # body's travel, so the earlier pose is shifted by one stroke first (unshifted, the body slid back a whole
        # stroke at the end of every loop: the rubber band).
        w = ramp((t - (length - blend)) / blend) if blend > 0 else 0.0
        if w > 0:
            other = st + L if reverse else st - L
            if what == "r":
                val = slerp(val, ch.rotation(other), w)
            else:
                ov = ch.translation(other)
                if nm == "Bip01 NonAccum":
                    ov = (ov[0], ov[1] + (-travel if reverse else travel), ov[2])
                val = tuple(x + (y - x) * w for x, y in zip(val, ov))
        return val

    blocks = [cb for cb in seq.controlled_blocks
              if cb.interpolator and type(cb.interpolator).__name__ != "NiFloatInterpolator"]
    rots, trans = {}, {}
    for cb in blocks:
        nm = block_name(cb)
        ch = chans[nm]
        rots[nm] = [sample(ch, nm, t, "r") for t in times] if ch.has_rotation() else None
        trans[nm] = [sample(ch, nm, t, "t") for t in times] if ch.has_translation() else None
        if nm == "Bip01 NonAccum":
            # the body's own travel moves to the root; NonAccum keeps only the in-place motion
            base = y0 + (travel if reverse else 0.0)
            sign = -1.0 if reverse else 1.0
            trans[nm] = [(x, y - base - sign * v * t, z) for (x, y, z), t in zip(trans[nm], times)]
    pose_fix(sk, rots, trans, idle)
    apply_overrides("crawl", rots, trans)
    if report is not None:
        report_frames(sk, rots, trans, report)
    # In game Bip01 stays unrotated, as for vanilla actors (the bone probe: the skeleton's 90-degree turn on Bip01
    # is not used; the vanilla idle carries the body's facing on NonAccum). The strafes' turn goes on NonAccum
    # too, so Bip01 is never left turned when the crawl stops.
    b = [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]
    turn_na = mm(tr(b), q_to_m(yaw))
    trans["Bip01 NonAccum"] = [mv(turn_na, p) for p in trans["Bip01 NonAccum"]]
    rots["Bip01 NonAccum"] = [m_to_q(mm(turn_na, q_to_m(r))) for r in rots["Bip01 NonAccum"]]
    for cb in blocks:
        nm = block_name(cb)
        ch = chans[nm]
        cb.interpolator = make_interp(times, trans[nm], rots[nm], ch.static_s,
                                      static_t=None if trans[nm] else ch.fixed_translation() or sk.bind_t.get(nm),
                                      static_r=None if rots[nm] or nm not in sk.bind_r
                                      else ch.fixed_rotation() or m_to_q(sk.bind_r[nm]))
        cb.priority = CRAWL_PRIORITY

    # Bip01, the accum root: travel (the game moves the actor by it), held unrotated. The game
    # takes Bip01's translation as movement, so a height offset on it does not show (an earlier 45-unit drop left
    # crawlers floating at knee height).
    first = seq.controlled_blocks[0]
    seq.num_controlled_blocks += 1
    seq.controlled_blocks.update_size()
    root_cb = seq.controlled_blocks[-1]
    root_cb.priority = CRAWL_PRIORITY
    root_cb.controller_type = first.controller_type
    root_cb.set_node_name(b"Bip01")
    root_cb.interpolator = make_interp(times, [(dx * v * t, dy * v * t, 0.0) for t in times],
                                       [m_to_q(b)] * len(times), 1.0)

    seq.name = name.encode()
    seq.start_time, seq.stop_time = 0.0, length
    seq.cycle_type = 0  # loop
    seq.frequency = 1.0
    tk = seq.text_keys
    if tk:
        tk.num_text_keys = 2
        tk.text_keys.update_size()
        tk.text_keys[0].time, tk.text_keys[0].value = 0.0, b"start"
        tk.text_keys[1].time, tk.text_keys[1].value = length, b"end"
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        d.write(f)
    print("wrote %s  %s  %.2f s  %d keys/bone  speed %.0f units/s" % (out_path, name, length, n, v))


# Bones the sit pose owns. Everything above the hips is left at the vanilla idle's low priority (10), so the
# weapon aim, attack and reload layers (25-55) drive the torso and arms: the actor sits up to shoot. (A crawl
# pose at high priority under the aim folded the body in half.)
SIT_BONES = {"Bip01 NonAccum", "Bip01 Pelvis", "Bip01 L Thigh", "Bip01 L Calf", "Bip01 L Foot", "Bip01 L Toe0",
             "Bip01 R Thigh", "Bip01 R Calf", "Bip01 R Foot", "Bip01 R Toe0"}


def build_sit(idle_src, out_path, name, seat, sk):
    """The vanilla standing idle (locomotion/mtidle.kf) with the hips lowered to `seat` units off the ground.
    It leaves Bip01 alone (unrotated in game, as the crawl keys it)."""
    d = NifFormat.Data()
    with open(idle_src, "rb") as f:
        d.read(f)
    seq = d.roots[0]
    d.roots = [seq]
    length = seq.stop_time - seq.start_time
    n = int(round(length * FPS)) + 1
    times = [seq.start_time + length * i / (n - 1) for i in range(n)]
    adjusted = set((OVERRIDES.get("sit") or {}).get("rot", {})) | {"Bip01 NonAccum"}
    for cb in seq.controlled_blocks:
        nm = block_name(cb)
        if not cb.interpolator or "Transform" not in type(cb.interpolator).__name__:
            continue
        if nm in SIT_BONES:
            cb.priority = 60
        if nm not in adjusted:
            continue
        ch = Channel(cb.interpolator)
        trans = {nm: [ch.translation(t) for t in times] if ch.has_translation() else None}
        rots = {nm: [ch.rotation(t) for t in times] if ch.has_rotation() else None}
        if nm == "Bip01 NonAccum":
            z0 = ch.translation(seq.start_time)[2]
            trans[nm] = [(x, y, z - z0 + seat) for (x, y, z) in trans[nm]]
        if rots[nm] is None and ch.fixed_rotation() and nm in (OVERRIDES.get("sit") or {}).get("rot", {}):
            rots[nm] = [ch.fixed_rotation()] * len(times)  # an override needs keys to multiply
        apply_overrides("sit", rots, trans)
        # NonAccum has no rotation keys but a fixed 90-degree turn (the body faces +y with it); dropping it left
        # sitting shooters facing 90 degrees to their right (the creator, 5 Nov)
        cb.interpolator = make_interp([t - seq.start_time for t in times], trans[nm], rots[nm], ch.static_s,
                                      static_t=None if trans[nm] else ch.fixed_translation() or sk.bind_t.get(nm),
                                      static_r=None if rots[nm] else ch.fixed_rotation())
    seq.name = name.encode()
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        d.write(f)
    print("wrote %s  %s  %.2f s  seat %.0f" % (out_path, name, length, seat))


# Every other standing idle the vanilla game has (fists, one-handed melee, blocking). Without the sit under these
# names a legless actor that raised its fists or blocked stood up on its stumps until it moved. Swimming is left out.
SIT_IDLES = ("h2hidle", "1hmidle", "sneak1hmidle", "mtblockidle", "1hmblockidle", "2hmblockidle",
             "sneak1hmblockidle", "sneak2hmblockidle")

# group (file name without the weapon prefix) -> (sequence name, kind); "sit" groups come from the vanilla idle
GROUPS = {
    "idle": ("Idle", "sit"),
    "turnleft": ("TurnLeft", "sit"),
    "turnright": ("TurnRight", "sit"),
    "forward": ("Forward", "forward"),
    "fastforward": ("FastForward", "forward"),
    "backward": ("Backward", "backward"),
    "fastbackward": ("FastBackward", "backward"),
    "left": ("Left", "left"),
    "fastleft": ("FastLeft", "left"),
    "right": ("Right", "right"),
    "fastright": ("FastRight", "right"),
}


def report(frames):
    """Min/max height (z) and forward position (y) of key joints over the loop, in Bip01 space."""
    for nm in ("Bip01 Pelvis", "Bip01 Spine2", "Bip01 L Clavicle", "Bip01 Neck", "Bip01 Head", "Bip01 L Hand",
               "Bip01 R Hand", "Bip01 L Calf", "Bip01 R Calf"):
        zs = [w[nm][1][2] for w in frames]
        ys = [w[nm][1][1] for w in frames]
        xs = [w[nm][1][0] for w in frames]
        print("  %-17s z %6.1f..%6.1f   y %6.1f..%6.1f   x %6.1f..%6.1f" % (nm, min(zs), max(zs), min(ys), max(ys),
                                                                          min(xs), max(xs)))
    w = frames[0]
    hd = [w["Bip01 Head"][0][i][0] for i in range(3)]
    print("  head crown direction %.2f %.2f %.2f" % tuple(hd))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source")
    ap.add_argument("out")
    ap.add_argument("--start", type=float, default=1.73)
    ap.add_argument("--length", type=float, default=2.13)
    ap.add_argument("--blend", type=float, default=0.4)
    ap.add_argument("--idle", help="vanilla locomotion/mtidle.kf (the sit pose is built from it)", required=True)
    ap.add_argument("--seat", type=float, default=18.0, help="hip height when sitting on the stumps")
    ap.add_argument("--skeleton", help="vanilla characters/_male/skeleton.nif (the crawl is posed on it)", required=True)
    ap.add_argument("--report", action="store_true", help="print joint heights over the forward loop")
    ap.add_argument("--overrides", help="the creator's Pose Lab adjustments (JSON, see OVERRIDES)")
    o = ap.parse_args()
    if o.overrides and os.path.exists(o.overrides):
        with open(o.overrides) as f:
            OVERRIDES.update(json.load(f))
        print("overrides: %s" % ", ".join("%s %d bone(s)%s" % (k, len(v.get("rot", {})), " + hip move" if v.get("move") else "")
                                         for k, v in OVERRIDES.items()))
    d = NifFormat.Data()
    with open(o.idle, "rb") as f:
        d.read(f)
    idle = {block_name(cb): Channel(cb.interpolator) for cb in d.roots[0].controlled_blocks
            if cb.interpolator and "Transform" in type(cb.interpolator).__name__}
    sk = Skeleton(o.skeleton)
    for group, (name, kind) in GROUPS.items():
        path = os.path.join(o.out, "mt" + group + ".kf")
        if kind == "sit":
            build_sit(o.idle, path, name, o.seat, sk)
        else:
            rep = [] if o.report and kind == "forward" and group == "forward" else None
            build(o.source, path, name, kind, o.start, o.length, o.blend, idle, sk, rep)
            if rep:
                report(rep)
    # kNVSE takes the animation group from the file name: the same crawl stands in for every prefix's movement,
    # and for the "hurt" variants the game picks while the legs are crippled (missing legs count as crippled).
    n = 0
    for prefix in PREFIXES:
        for group, (_, kind) in GROUPS.items():
            if group == "idle" and not prefix.endswith("mt"):
                continue  # the idle plays under every weapon's aim; the other vanilla idles are in SIT_IDLES
            src = os.path.join(o.out, "mt" + group + ".kf")
            names = [prefix + group] + ([prefix + group + "_hurt"] if kind != "sit" else [])
            for nm in names:
                if nm != "mt" + group:
                    shutil.copyfile(src, os.path.join(o.out, nm + ".kf"))
                    n += 1
    for nm in SIT_IDLES:
        shutil.copyfile(os.path.join(o.out, "mtidle.kf"), os.path.join(o.out, nm + ".kf"))
        n += 1
    print("wrote %d aliases" % n)


if __name__ == "__main__":
    main()
