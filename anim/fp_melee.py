#!/usr/bin/env python3
"""fp_melee: Fallout 4's first-person swings, blade in hand or fists, as New Vegas clips (26 Dec 2026). Runs on the player's machine at install, from their own two games; nothing of it ships.

    fp_melee.py CLIPS_DIR NV_DIR OUT [--check]
        CLIPS_DIR  Fallout 4's first-person clips as FOLDER__NAME.hkx + .glb (build_all.py)
        NV_DIR     New Vegas's _1stperson: skeleton.nif and the .kf the clips take their names, bones and keys from
        OUT        a Data folder: meshes\\characters\\_1stperson\\nvcombat\\melee\\KIND\\*.kf, ...\\KIND_sprint\\ (a blow out of a sprint),
                   ...\\stagger\\KIND\\*.kf, and NVSE\\Plugins\\NVCombatMelee.tsv (plugin/playermelee.h: when each blow lands, when the next
                   may come, in both games)

New Vegas's view is the clip's Camera1st, as Fallout 4's is its Camera, so the view's own motion goes in the clip. Everything else is placed
against it, frame by frame: the palm where Fallout 4's is, the shaft along Fallout 4's (tp_build MeleeHold: the same grip as the people's),
the shoulder where Fallout 4's is, the elbow on its side. Bare hands and the free one take its fingers too (use_build Hand); a hand on
a weapon keeps New Vegas's grip of its own models. The body stays as New Vegas's bare-handed stance has it, behind the eye.

A blow keeps New Vegas's keys: Hit on Fallout 4's HitFrame, the next one (a:L, a:R) from its attackWinStart. New Vegas's own stay: the moves
Fallout 4 has none of (attackcustom*, the spins, stomp, counter, power blows to a side), drawing and putting away, blocking."""
import os
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from pyffi.formats.nif import NifFormat  # noqa: E402
import common_glbclip  # noqa: E402
from common_glbclip import q2m  # noqa: E402
from f4add import events  # noqa: E402
from fk import m_to_q  # noqa: E402
from throw_build import P, ortho  # noqa: E402
from tp_build import GRIP, MeleeHold, Rig, block_name, kf_locals, kf_worlds, make_interp, norm_name, turn  # noqa: E402
from use_build import NV_FINGER, Hand  # noqa: E402

# kind -> New Vegas's prefix, Fallout 4's folders (first searched first), how it is held
KINDS = {"1hm": ("1hm", ["1HM"], "one"), "short": ("1hm", ["1HMShort", "1HM"], "one"), "2hm": ("2hm", ["2HMWide", "2HM"], "two"),
         "bat": ("2hm", ["2HM"], "two"), "h2h": ("h2h", ["H2H"], "bare"), "fist": ("h2h", ["PowerFist", "H2H"], "bare"),
         "claw": ("h2h", ["DeathClawGauntlet", "H2H"], "bare")}
RIGHT = ["attackright", "attack3", "attack5", "attack7"]  # Fallout 4 starts with A and goes on to B, New Vegas with its right and left
LEFT = ["attackleft", "attack4", "attack6", "attack8"]
CLIPS = ["Idle", "AttackA", "AttackB", "AttackPowerStanding", "AttackSprinting", "RecoilRight", "StaggerSmall", "StaggerMedium", "StaggerLarge"]
FPS = 60  # a swing turns up to 70 degrees between two frames of 30: New Vegas goes straight from key to key


class Clip(common_glbclip.Clip):
    """Between two frames the reader's turn isn't of length one, and a swing seen there came out up to 15 degrees off."""

    def local(self, i, t):
        T, q = super().local(i, t)
        return T, q / np.linalg.norm(q)


class Arms:
    def __init__(self, nv, f4, kind):
        self.rig, self.kind = Rig(str(nv / "skeleton.nif")), kind
        self.q, self.folders, self.held = KINDS[kind]
        self.f4 = f4
        body = kf_locals(str(nv / "h2haim.kf"), self.rig)
        own = kf_locals(str(nv / (self.q + "aim.kf")), self.rig, body)
        self.base = dict(body)
        for n in own:  # the fingers on the grip, the weapon's own moving parts
            if n == "Weapon" or "Finger" in n or "Thumb" in n:
                self.base[n] = own[n]
        if self.held == "bare":  # a power fist hangs where every bare-handed clip but the aim (it has no key for it) puts it, not at the skeleton's rest
            self.base["Weapon"] = kf_locals(str(nv / "h2hequip.kf"), self.rig, body)["Weapon"]
        self.W0 = kf_worlds(self.base, self.rig)
        idle = Clip(str(self.find("Idle").with_suffix(".glb")))
        ref = {norm_name(k): v for k, v in idle.world(0, rest=True).items()}
        self.hands = {s: Hand(s, ref, self.rig) for s in "LR"}
        self.cam0 = {norm_name(k): v for k, v in idle.world(0).items()}["Camera"]
        self.hold = None
        if self.held != "bare":
            self.hold = MeleeHold(self.held, [str(nv / "2hmaim.kf"), str(nv / "1hmaim.kf")],
                                  [str(f4 / "2HMWide__Idle.glb"), str(f4 / "1HM__Idle.glb")], self.rig, 1.0)
        self.len = {s: (np.linalg.norm(self.rig.local["Bip01 %s Forearm" % s][:3, 3]), np.linalg.norm(self.rig.local["Bip01 %s Hand" % s][:3, 3])) for s in "LR"}
        self.short = 0.0

    def find(self, name):
        for d in self.folders:
            p = self.f4 / ("%s__%s.hkx" % (d, name))
            if p.with_suffix(".glb").exists():
                return p
        return None

    def frame(self, W):
        """New Vegas's local matrices for one of Fallout 4's poses"""
        loc = dict(self.base)
        X = np.linalg.inv(self.cam0) @ W["Camera"]
        V = np.eye(4)
        V[:3, :3], V[:3, 3] = P @ ortho(X[:3, :3]) @ P.T, P @ X[:3, 3]
        cam = self.W0["Camera1st"] @ V
        loc["Camera1st"] = np.linalg.inv(self.W0[self.rig.parent["Camera1st"]]) @ cam
        C = np.linalg.inv(W["Camera"])

        def view(M):  # (turn, place) in the view's axes
            Y = C @ M
            return P @ ortho(Y[:3, :3]), P @ Y[:3, 3]
        G4, g4 = view(W["Weapon"])
        fing, target = {}, {}
        for s in "RL":  # a weapon is where the right hand has it, the left goes to its place on the shaft
            h = self.hands[s]
            H4, h4 = view(W["%sArm_Hand" % s])
            on = self.hold and (s == "R" or self.held == "two")
            if on:
                R = H4 @ self.hold.frame[s]
                palm = h4 + H4 @ self.hold.palm4[s]
                at = palm - R @ self.hold.palm[s]
                if s == "R":
                    G = G4 @ GRIP
                    M = np.eye(4)
                    M[:3, :3], M[:3, 3] = G, palm - G @ (GRIP @ G4.T @ (palm - g4) + np.array([0, self.hold.shift, 0]))
                    weapon = M
                else:
                    y = GRIP @ G4.T @ (palm - g4) + np.array([0, self.hold.shift, 0])
                    at = weapon[:3, 3] + weapon[:3, :3] @ y - R @ self.hold.palm[s]
            else:
                row, R, at = h.pose(W, view)
                fing[s] = row[18:]
            target[s] = (R, at)
        for s in "LR":
            R, at = target[s]
            self.arm(loc, cam, s, R, at, view(W["%sArm_UpperArm" % s])[1], view(W["%sArm_ForeArm1" % s])[1])
            if s in fing:
                names = ["Bip01 %s %s%s" % (s, n, j) for n in NV_FINGER for j in ("", "1", "2")]
                for i, n in enumerate(names):  # turns in the hand's (or the last joint's) frame, as use_build has them
                    par = self.rig.parent[n]
                    if i % 3 == 0 and par != "Bip01 %s Hand" % s:  # New Vegas's Hand01..04 stand between: they rest
                        loc[par] = self.rig.local[par]
                    loc[n] = self.rig.local[n].copy()
                    loc[n][:3, :3] = q2m(fing[s][i * 4:i * 4 + 4])
        if self.hold:
            H = np.eye(4)
            H[:3, :3], H[:3, 3] = target["R"]
            loc["Weapon"] = np.linalg.inv(H) @ weapon
        return loc

    def arm(self, loc, cam, s, R, at, shoulder, elbow):
        """The wrist at (R, at), the elbow bent toward `elbow`, the shoulder at `shoulder`, nearer when the arm is too short: all in the view"""
        up, lo = self.len[s]
        d = at - shoulder
        n = np.linalg.norm(d)
        if n > (up + lo) * .995:
            self.short = max(self.short, n - (up + lo) * .995)
            shoulder = at - d / n * (up + lo) * .995
            n = (up + lo) * .995
        ax = d / np.linalg.norm(d)
        a = (up * up - lo * lo + n * n) / (2 * n)
        r = np.sqrt(max(0.0, up * up - a * a))
        side = elbow - shoulder - ax * ((elbow - shoulder) @ ax)
        side = side / (np.linalg.norm(side) + 1e-9)
        el = shoulder + ax * a + side * r
        h, rig = self.hands[s], self.rig
        fw = ortho(turn(R @ h.fseg, at - el) @ (R @ h.fore))
        uw = ortho(turn(fw @ h.up @ rig.local["Bip01 %s Forearm" % s][:3, 3], el - shoulder) @ (fw @ h.up))
        M = {}
        for n_, r_, p_ in (("UpperArm", uw, shoulder), ("Forearm", fw, el), ("Hand", R, at)):
            m = np.eye(4)
            m[:3, :3], m[:3, 3] = r_, p_
            M[n_] = cam @ m
        clav = "Bip01 %s Clavicle" % s
        K = self.W0[clav].copy()  # the collar bone turns to the shoulder and goes the rest of the way there
        reach = rig.local["Bip01 %s UpperArm" % s][:3, 3]
        K[:3, :3] = turn(K[:3, :3] @ reach, M["UpperArm"][:3, 3] - K[:3, 3]) @ K[:3, :3]
        K[:3, 3] = M["UpperArm"][:3, 3] - K[:3, :3] @ reach
        loc[clav] = np.linalg.inv(self.W0[rig.parent[clav]]) @ K
        loc["Bip01 %s UpperArm" % s] = np.linalg.inv(K) @ M["UpperArm"]
        loc["Bip01 %s Forearm" % s] = np.linalg.inv(M["UpperArm"]) @ M["Forearm"]
        loc["Bip01 %s Hand" % s] = np.linalg.inv(M["Forearm"]) @ M["Hand"]

    def clip(self, name, stop=None, still=False):
        c = Clip(str(self.find(name).with_suffix(".glb")))
        T = min(stop or c.duration, c.duration)
        ts = [0.0] if still else [min(k / FPS, T) for k in range(int(round(T * FPS)) + 1)]
        return ts, [self.frame({norm_name(k): v for k, v in c.world(t).items()}) for t in ts]


def moving(n):
    return n in ("Camera1st", "Weapon") or any(w in n for w in ("Clavicle", "Arm", "Forearm", "Hand", "Finger", "Thumb"))


BODY = ("Bip", "Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2", "Bip01 Neck")


def write(out, tpl, arms, ts, locs, keys=None, name=None, priority=None):
    """The template's own sequence with our tracks: its name, its loop, its other bones (a razor's blade)"""
    d = NifFormat.Data()
    with open(tpl, "rb") as f:
        d.read(f)
    seq = d.roots[0]
    if name:
        seq.name = name.encode()
    total = ts[-1] if len(ts) > 1 else seq.stop_time
    have = {block_name(cb): cb for cb in seq.controlled_blocks}
    like = have["Bip01 R Hand"]
    want = [n for n in arms.rig.local if n in BODY or moving(n) and "Twist" not in n]
    for n in want:
        cb = have.get(n)
        if cb is None:
            seq.num_controlled_blocks += 1
            seq.controlled_blocks.update_size()
            cb = seq.controlled_blocks[-1]
            cb.node_name, cb.controller_type, cb.priority = n.encode(), like.controller_type, like.priority
        elif len(ts) == 1 and n == "Camera1st":
            continue  # the stance leaves the view to the walk's own clip, as New Vegas's does
        if n != "Camera1st" or len(ts) > 1:
            cb.priority = max(cb.priority, like.priority)
        T = [0.0, total] if len(ts) == 1 else ts
        L = locs * 2 if len(ts) == 1 else locs
        rots = []
        for l in L:
            q = np.array(m_to_q(ortho(l[n][:3, :3]).tolist()))
            rots.append(tuple(-q if rots and np.dot(rots[-1], q) < 0 else q))
        cb.interpolator = make_interp(T, [tuple(float(x) for x in l[n][:3, 3]) for l in L], rots, 1.0)
    for n, cb in have.items():
        if "Twist" in n:  # they rest: the forearm has no twist against the hand
            m = arms.rig.local.get(n)
            if m is not None:
                cb.interpolator = make_interp([0.0, total], [tuple(float(x) for x in m[:3, 3])] * 2, [tuple(m_to_q(m[:3, :3].tolist()))] * 2, 1.0)
        if priority:
            cb.priority = priority
    if priority:
        for cb in seq.controlled_blocks:
            cb.priority = priority
    old = seq.stop_time
    seq.start_time, seq.stop_time = 0.0, total
    tk = seq.text_keys
    if keys is not None:
        rows = keys([(k.time, bytes(k.value)) for k in tk.text_keys], old, total)
        tk.num_text_keys = len(rows)
        tk.text_keys.update_size()
        for k, (t, v) in zip(tk.text_keys, sorted(rows, key=lambda r: r[0])):
            k.time, k.value = float(t), v
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        d.write(f)


def blow_keys(ev, nxt):
    def f(rows, old, total):
        out = []
        for t, v in rows:
            s = v.strip().lower()
            if s == b"start":
                t = 0.0
            elif s == b"end":
                t = total
            elif s == b"hit" or s.startswith(b"decal"):
                t = ev["HitFrame"]
            elif s.startswith(b"sound"):
                t = ev.get("weaponSwing", ev["HitFrame"])
            elif s.startswith(b"a:"):
                t = nxt
            elif s.startswith(b"blend"):
                pass
            else:
                t = t * total / old
            out.append((min(t, total), v))
        return out
    return f


def nv_marks(path):
    """when New Vegas's own blow lands and when the next may follow (its a: key; without one, the end)"""
    d = NifFormat.Data()
    with open(path, "rb") as f:
        d.read(f)
    s = d.roots[0]
    k = [(x.time, bytes(x.value).strip().lower()) for x in s.text_keys.text_keys]
    return next((t for t, v in k if v == b"hit"), 0.0), next((t for t, v in k if v.startswith(b"a:")), s.stop_time)


def f4_marks(p):
    ev = events(str(p))
    ev = {n: t for t, n in ev} if isinstance(ev, list) else dict(ev)
    ev = {("attackStop" if k == "AttackStop" else k): v for k, v in ev.items()}
    nxt = ev.get("attackWinStart") or ev.get("initiateStartA") or ev.get("initiateStartB") or ev.get("attackStop")
    return ev, nxt


def build(f4, nv, root, kind):
    """one kind's clips; (the rows of the table, how many, what to say)"""
    rows, n = [], 0
    a = Arms(nv, f4, kind)
    q = a.q
    ts, locs = a.clip("Idle", still=True)
    write(root / "melee" / kind / (q + "aim.kf"), nv / (q + "aim.kf"), a, ts, locs)
    ps = a.find("AttackSprinting")
    sprint = a.clip("AttackSprinting"), *f4_marks(ps), kind + "_sprint"
    for groups, f4clip in ((RIGHT, "AttackA"), (LEFT, "AttackB"), (["attackpower"], "AttackPowerStanding")):
        ev, nxt = f4_marks(a.find(f4clip))
        own = a.clip(f4clip, ev.get("attackStop") if f4clip.endswith("Standing") else None), ev, nxt, kind
        for g in groups:
            for v in ("", "_a", "_b"):
                tpl = nv / (q + g + v + ".kf")
                if not tpl.exists():
                    continue
                h, nx = nv_marks(tpl)
                for (ts, locs), e, nn, folder in (own, sprint):
                    write(root / "melee" / folder / tpl.name, tpl, a, ts, locs, blow_keys(e, nn))
                    rows.append((folder, g + v, e["HitFrame"], nn, h, nx))
                    n += 1
    ts, locs = a.clip("RecoilRight")  # the blow stopped by a block, New Vegas's group for it
    write(root / "melee" / kind / (q + "recoil.kf"), nv / (q + "recoil.kf"), a, ts, locs, lambda r, o, T: [(t * T / o, v) for t, v in r])
    for s in ("StaggerSmall", "StaggerMedium", "StaggerLarge"):
        ts, locs = a.clip(s)
        write(root / "stagger" / kind / (s + ".kf"), nv / (q + "recoil.kf"), a, ts, locs, lambda r, o, T: [(0.0, b"start"), (T, b"end")],
              "SpecialIdle_nvcFP%s%s" % (s, kind), 120)
    return rows, n + 5, "%s: the arm short of Fallout 4's by %.1f units at most%s" % (kind, a.short, ", grip %+.1f along the shaft" % a.hold.shift if a.hold else "")


def main():
    f4, nv, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    root = out / "meshes" / "characters" / "_1stperson" / "nvcombat"
    if sys.argv[4:]:  # one kind, its rows for the run that started this one
        rows, n, said = build(f4, nv, root, sys.argv[4])
        print("".join("row\t%s\t%s\t%.4f\t%.4f\t%.4f\t%.4f\n" % r for r in rows) + "clips\t%d\n%s" % (n, said))
        return
    import build_all  # its own process each, also inside the exe
    with ThreadPoolExecutor(min(len(KINDS), os.cpu_count() or 1)) as ex:
        said = list(ex.map(lambda k: build_all.step("fp_melee.py", [str(x) for x in (f4, nv, out, k)], dict(os.environ)).splitlines(), KINDS))
    lines = [l for s in said for l in s]
    plug = out / "NVSE" / "Plugins"
    plug.mkdir(parents=True, exist_ok=True)
    (plug / "NVCombatMelee.tsv").write_text("# kind, group, Fallout 4's hit and next blow, New Vegas's hit and next blow (seconds, before the weapon's speed)\n" +
                                            "".join(l[4:] + "\n" for l in lines if l.startswith("row\t")))
    print("\n".join(l for l in lines if ": the arm" in l))
    print("first-person melee: %d clips" % sum(int(l.split("\t")[1]) for l in lines if l.startswith("clips\t")))


if __name__ == "__main__":
    main()
