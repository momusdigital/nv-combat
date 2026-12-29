#!/usr/bin/env python3
"""claw_set.py OUT [NAME ...] : every deathclaw clip the plugin plays, from the player's own Fallout 4, on New Vegas's
deathclaw skeleton (claw_retarget.py), under OUT/meshes/creatures/deathclaw/nvcombat/ :

  base/     group overrides for kNVSE (SetActorAnimationPath): walk, run, strafes, back, turns, idle, attacks
  lean_*/   the run banked by the turn rate (F4 blends five clips by TurnDeltaSmoothed; -180, -25, 0, 25, 180 deg/s)
  sprint/   the run group as F4's sprint
  special/  clips played by path (evades, staggers, critical hits, taunts, turns, deaths), in place, each with its root
            motion as <clip>.tsv (t, right, forward, yaw in radians) for dodge.h's carry

A run at New Vegas's size covers 0.78 of F4's ground per stride; moving clips are played 1 / 0.78 faster, so a normal deathclaw
runs F4's 519.5 units a second with its feet planted (DEATHCLAWS.md, choice 1b). New Vegas scales that by the record's speed.
Text keys: Hit at F4's HitFrame, the steps at F4's FootLeft / FootRight, the swing sound at weaponSwing; the voice keys are
New Vegas's own (its sound slots Auxiliary1 to 6), at the times its clips have them."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import claw_retarget as R
from claw_retarget import Claw, Kf, NV, F4
from nvskel import load
from kfsample import block_name
from build_crawl import make_interp
from fk import m_to_q
import tp_hkxref as X
from f4clips import annots

LOCO = [  # file, New Vegas group, F4 clip, template
    ("mtforward", "Forward", "WalkForward", "locomotion/mtfoward.kf"), ("mtbackward", "Backward", "WalkBack", "locomotion/mtbackward.kf"),
    ("mtleft", "Left", "WalkLeft", "locomotion/mtleft.kf"), ("mtright", "Right", "WalkRight", "locomotion/mtright.kf"),
    ("mtfastforward", "FastForward", "RunForward", "locomotion/mtfastforward.kf"), ("mtfastbackward", "FastBackward", "RunBack", "locomotion/mtfastforward.kf"),
    ("mtfastleft", "FastLeft", "RunLeft", "locomotion/mtfastforward.kf"), ("mtfastright", "FastRight", "RunRight", "locomotion/mtfastforward.kf"),
    ("mtturnleft", "TurnLeft", "TurnLeft90", "locomotion/mtturnleft.kf"), ("mtturnright", "TurnRight", "TurnRight90", "locomotion/mtturnright.kf"),
    ("mtidle", "Idle", "Idle", "mtidle.kf"), ("h2haim", "Aim", "IdleCombat", "h2haim.kf")]
BANKS = [("lean_left2", "RunForwardLeanLeftHard"), ("lean_left1", "RunForwardLeanLeft"), ("lean_right1", "RunForwardLeanRight"), ("lean_right2", "RunForwardLeanRightHard"), ("sprint", "SprintForward")]
ATTACKS = [  # file, group, F4 clip, New Vegas's voice slot
    ("h2hattackleft", "AttackLeft", "AttackLeft", 5), ("h2hattackright", "AttackRight", "AttackRight", 6),
    ("h2hattackforwardpower", "AttackForwardPower", "AttackPowerForward", 3), ("h2hattackleftpower", "AttackLeftPower", "AttackPowerHornRam", 3),
    ("h2hattackrightpower", "AttackRightPower", "AttackPowerComboTail", 3)]
SWIPES = [("swipe", "h2hattackleft", "AttackLeft", "AttackLeftSideSwipe", 5), ("swipe", "h2hattackright", "AttackRight", "AttackRightSideSwipe", 6)]
SPECIAL = ["EvadeForwardLeft", "EvadeForwardRight", "EvadeForward", "StaggerSmall", "StaggerLarge", "StaggerForwardSmall", "CritHitChest", "CritHitFace",
           "CritHitLeftArm", "CritHitRightArm", "CritHitLeftLeg", "CritHitRightLeg", "InjuredBothLegsStart", "InjuredBothLegsExit", "IdleTaunt", "IdleTauntTwist",
           "IdleTauntRoar", "IdleTauntStomp", "IdleTauntStompShorter", "RunForward_Start", "Turn180FromRun", "Turn180FromStop", "TurnLeft90FromStop",
           "TurnRight90FromStop", "DeathAnimationA", "DeathAnimationB", "AttackLeft_Recoil", "AttackRight_Recoil"]


def find(clip):
    """F4's files are DeathClaw_, Deathclaw_ and DeathClaw_attack...: the name as it is on disk"""
    for n in os.listdir(F4):
        if n.lower() == ("deathclaw_" + clip + ".hkx").lower(): return n[:-4]
    raise SystemExit("no F4 clip " + clip)


def write(cl, out, group, template, keys, rate=1.0, loop=False, priority=None, root=True, fps=60, whole=False, length=None):
    d = load(NV + template); q = d.roots[0]; full = length or cl.T; T = full / rate
    n = max(2, round(full * fps) + 1); ts = [full * i / (n - 1) for i in range(n)]; to = [t / rate for t in ts]; P = cl.poses(ts, loop)
    if loop:  # the last frame is the first one
        P[-1] = {k: v.copy() for k, v in P[0].items()}
    for cb in q.controlled_blocks:
        b = block_name(cb)
        if priority is not None: cb.priority = priority
        # New Vegas plays the standing combat pose over the run, and it owns the forearms, hands and fingers (35 to 30) and half of the spine and
        # upper arms (30 to 30): running, the claws hung from a leaning body in the standing pose, 70 units into the ground, the hands crooked
        # (the creator, 27 Dec 2026). Fallout 4's run is the whole body's; an attack (55) still goes over it
        elif whole and cb.priority < 95: cb.priority = 40
        if b not in cl.rest: continue
        if b == "Bip01":
            r = [cl.root(t) if root else np.zeros(4) for t in ts]; tr = [(x[0] * cl.s, x[1] * cl.s, 0.0) for x in r]; ro = []
            for x in r:
                y = x[3]; Rz = np.array([[math.cos(y), -math.sin(y), 0], [math.sin(y), math.cos(y), 0], [0, 0, 1]]); ro.append(m_to_q(Rz))
        else:
            # New Vegas's way: Bip01 carries the travel alone (flat, unturned), Bip01 NonAccum the hips' height and the quarter turn
            L = [W[b] if b == "Bip01 NonAccum" else np.linalg.inv(W[cl.par[b]]) @ W[b] for W in P]; tr = [tuple(M[:3, 3]) for M in L]; ro = [m_to_q(M[:3, :3]) for M in L]
        for i in range(1, len(ro)):
            if sum(x * y for x, y in zip(ro[i - 1], ro[i])) < 0: ro[i] = tuple(-x for x in ro[i])
        cb.interpolator = make_interp(to, tr, ro, 1.0)
    q.name = group.encode(); q.start_time, q.stop_time = 0.0, T; q.frequency = 1.0; q.cycle_type = 0 if loop else 2
    ks = [(0.0, "start")] + sorted((round(min(max(t / rate, .001), T - .001), 4), v) for t, v in keys) + [(T, "end")]
    tk = q.text_keys; tk.num_text_keys = len(ks); tk.text_keys.update_size()
    for k, (t, v) in zip(tk.text_keys, ks): k.time, k.value = t, v.encode()
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f: d.write(f)


def steps(A, run=False):
    return [(t, "Enum: " + ("Back" if run else "") + ("Left" if "Left" in a else "Right")) for t, a in A if a.startswith("Foot")]


def turn(cl): return abs(cl.root(cl.T)[3]) > .1


def shift(cl, by):
    """a loop that starts `by` seconds later in F4's own"""
    world, root, T = cl.c.world, cl.root, cl.T; a = root(by); cl.by = by
    cl.c.world = lambda t, rest=False: world(t, rest=True) if rest else world((t + by) % T)
    cl.root = lambda t: root((t + by) % T) + (root(T) if t + by >= T else 0) - a


def annots_at(A, cl): return sorted(((t - cl.by) % cl.T, a) for t, a in A)


def check(cl, out, root=True):
    """the file read back: planted feet against F4's, the claw tip, the lowest skin joint"""
    k = Kf(out, cl); n = 61; ts = np.linspace(0, cl.T, n); rate = cl.T / k.T; lo = 1e9; hi = 0; drift = [0, 0]
    F = [cl.c.world(t) for t in ts]; K = [k.pose(t / rate, root=False) for t in ts]
    e = max(np.linalg.norm(cl.claw(K[i], s) - cl.claw4(F[i], s)) for i in range(n - 1) for s in "LR")
    foot = max(np.linalg.norm((cl.ball(K[i], s) - cl.ball(cl.rest, s)) - (F[i][s + "Toe1"][:3, 3] - cl.r4[s + "Toe1"][:3, 3]) * cl.s) for i in range(n - 1) for s in "LR")
    low = min((K[i][b] @ cl.tip[b])[2] for i in range(n) for b in cl.tip)
    low4 = min((F[i][b][:3, 3] + F[i][b][:3, :3] @ np.array(t))[2] for i in range(n) for b, t in cl.tip4.items()) * cl.s
    return "claw off %.1f, foot off %.1f, lowest claw %.1f (F4 %.1f)" % (e, foot, low, low4)


def main():
    out = os.path.join(sys.argv[1], "meshes/creatures/deathclaw/nvcombat/"); only = set(sys.argv[2:]); fast = None; n = 0
    def go(rel, group, clip, template, keys, **kw):
        nonlocal n
        if only and not (only & {clip, rel, rel.split("/")[0]}): return None
        name = find(clip); cl = Claw(name); A = annots(F4 + name + ".hkx"); r = 1 / cl.s if kw.pop("moving", False) else 1.0
        p = out + rel + ".kf"; write(cl, p, group, template, keys(A, cl), rate=r, **kw); n += 1
        x = cl.root(cl.T); print("%-32s %-26s %.3f s, root %7.1f %7.1f yaw %4.0f | %s" % (rel, clip, cl.T / r, x[0] * cl.s, x[1] * cl.s, math.degrees(x[3]), check(cl, p))); return cl, p
    def loco(run):
        def f(A, cl):
            s = steps(A, run); k = s + ([(.033, "Enum: Auxiliary1")] if run else [])
            m = sorted(((t - .15 * cl.T) % cl.T, "m:R" if v.endswith("Left") else "m:L") for t, v in [next(x for x in s if x[1].endswith(k)) for k in ("Left", "Right")])  # New Vegas's m: the foot in the air
            if len(m) == 2 and m[0][1] != "m:R" and not turn(cl):  # New Vegas matches steps only between clips with their m: in one order
                shift(cl, m[0][0] + .034); m = annots_at(m, cl); k = [x for x in annots_at(k, cl) if "Auxiliary" not in x[1]] + ([(.033, "Enum: Auxiliary1")] if run else [])
            return k + m
        return f
    def attack(voice, chain):
        def f(A, cl):
            hit = [t for t, a in A if a == "HitFrame"]; sw = [t for t, a in A if a == "weaponSwing"]
            k = [(.033, "Blend:6"), (.033, "Enum: Auxiliary%d" % voice)] + [(t, "Enum: Auxiliary4") for t in sw] + steps(A)
            if hit: k.append((hit[0], "Hit"))
            return k + ([(cl.T - .033, chain)] if chain else [])
        return f
    for f, g, c, t in LOCO: go("base/" + f, g, c, t, loco("ast" in f) if f not in ("mtidle", "h2haim") else lambda A, cl: [], loop=True, moving=f not in ("mtidle", "h2haim") and "turn" not in f, whole=f not in ("mtidle", "h2haim"))
    # Fallout 4's deathclaw draws nothing: New Vegas's own draw stood it up straight for a second as a fight began. Its times and keys stay
    for f, g in (("h2hequip", "Equip"), ("h2hunequip", "Unequip")):
        q = load(NV + f + ".kf").roots[0]; go("base/" + f, g, "IdleCombat", f + ".kf", lambda A, cl: [(k.time, k.value.decode("latin1")) for k in q.text_keys.text_keys if k.value not in (b"start", b"end")], priority=25, length=q.stop_time - q.start_time)
    for d, c in BANKS: go(d + "/mtfastforward", "FastForward", c, "locomotion/mtfastforward.kf", loco(True), loop=True, moving=True, whole=True)
    for f, g, c, v in ATTACKS: go("base/" + f, g, c, "h2hattackforwardpower.kf", attack(v, {"AttackLeft": "a:R", "AttackRight": "a:L"}.get(g)))
    for d, f, g, c, v in SWIPES: go(d + "/" + f, g, c, "h2hattackforwardpower.kf", attack(v, "a:R" if "Left" in g else "a:L"))
    if not only:  # what Fallout 4 asks of an attack before it starts one (CalculateAnimationData): its length, the time it hits, how far it has gone by then
        with open(out + "attacks.tsv", "w") as f:
            for d, g, c in [("base", g, c) for _, g, c, _ in ATTACKS] + [(d, g, c) for d, _, g, c, _ in SWIPES]:
                name = find(c); cl = Claw(name); hit = [t for t, a in annots(F4 + name + ".hkx") if a == "HitFrame"][0]; h, e = cl.root(hit), cl.root(cl.T)
                f.write("%s\t%s\t%s\t%.4f\t%.4f\t%.2f\t%.2f\t%.2f\t%.2f\n" % (c, d, g, cl.T, hit, h[0] * cl.s, h[1] * cl.s, e[0] * cl.s, e[1] * cl.s))
    for c in SPECIAL:
        r = go("special/" + c, "SpecialIdle_nvcClaw" + c.replace("_", ""), c, "h2hattackforwardpower.kf", lambda A, cl: [(.033, "Blend:6")] + steps(A), priority=120, root=False)
        if r:
            cl, p = r; m = max(2, round(cl.T * 30) + 1)
            with open(p[:-3] + ".tsv", "w") as f:
                for i in range(m):
                    t = cl.T * i / (m - 1); x = cl.root(t); f.write("%.4f\t%.2f\t%.2f\t%.4f\n" % (t, x[0] * cl.s, x[1] * cl.s, x[3]))
    print("%d clips" % n)


if __name__ == "__main__":
    main()
