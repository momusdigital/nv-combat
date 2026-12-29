#!/usr/bin/env python3
"""enemy_set.py: Fallout 4's gun set for New Vegas's people (13 Dec 2026; audit/AUDIT.md "Four enemy animation ports").
Runs on the player's machine at install; nothing of either game ships.

Two override sets for kNVSE (Data\\Meshes\\AnimGroupOverride, one JSON):
- NVCombatF4Enemy: every person but the player, every gun type. For each of New Vegas's gun groups the F4 clip of the
  matching grip (WeaponBehavior's RifleDrawnDefault_SM set, per grip folder, F4's root set when a grip has none):
    idle, aim                          WPNIdleReady          (F4's ready stance)
    aim up/down                        WPNIdleReady pitched as New Vegas pitches that group: spine, head, then the arms
                                       for the rest of the barrel angle (tp_build nv_aim_split; F4 pitches by a graph
                                       modifier and has no up/down clips) APPROX(enemy-aim-pitch)
    every clip                         the gun turned onto F4's barrel line (tp_build --gun-align; 13 Dec: New
                                       Vegas's hand bind put the barrel 28-90 degrees off to the side)
    aim through sights (IS)            WPNIdleSighted (+ pitch)
    attacks (single shots)             WPNFireSingleReady / Sighted, at New Vegas's length (its Hit key fires the shot;
                                       the AI's fire rate stays New Vegas's)
    attack loop (automatic)            WPNFireAutoReady / Sighted
    equip, unequip, holster            WPNEquip, WPNUnequip (New Vegas's length: the gun goes to the hand on its key)
    turn left/right                    TurnInPlaceLeft/Right60_loop
    walk 4 ways, run 4 ways            WPNWalk*Ready, WPNRun*Ready (backpedal backward), time-scaled to F4's NPC speeds
                                       (walk 101, run 360, backpedal 270: F4_SPEED) so they move as fast as in F4
  New Vegas keeps: reloads and jams (F4's reach for F4's magazines), jumps, sneaking, crippled-leg (_hurt) walks.
  (Down, the reloads and jams are New Vegas's arms and gun only, over the on-ground pose: down_reload.py.)
- characters\\_male\\nvcombat\\down\\set: both legs crippled (plugin/downed.h gives it): F4's Injured\\OnGround set (Pistol, Rifle; others the Rifle
  one) on the same groups; movement groups hold the on-ground ready pose (the plugin stops the actor).
Plus the fall (RifleCritBothLegsFallDown) and the get-up (EssentialDownExit) per grip as special idles the plugin plays
(meshes\\characters\\_male\\nvcombat\\down\\<grip>\\).

    enemy_set.py F4_DATA NV_DATA WORK OUT [--jobs N] [--only 1hp,...] [--sets enemy,down,clips,blows]
      F4_DATA  the player's Fallout 4 Data folder (Fallout4 - Animations*.ba2)
      NV_DATA  New Vegas's Data folder (Fallout - Meshes.bsa)
      WORK     scratch (decoded clips, New Vegas templates)
      OUT      a Data folder to install into (meshes\\...)
"""
import argparse
import json
import numpy as np
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

# New Vegas weapon type prefix -> F4 grip folder (Weapon\<grip>, "root" = Animations\ itself: F4's default rifle set,
# pistol-gripped). Rifles (service, hunting, lever, laser: straight stocks) take GripRifleStraight as hitreact.h's
# flinches do; automatics (assault carbine, R91, SMG: pistol grips) the default set. APPROX(enemy-grip-map)
# Each attack and equip runs at New Vegas's own length (--match-length): New Vegas's fire rate drives the actor.
# APPROX(enemy-clip-timing). Walks and runs run at F4's speeds (F4_SPEED below, since 13 Dec).
GRIPS = {"1hp": "Pistol", "2hr": "GripRifleStraight", "2ha": "root", "2hh": "GripHeavy", "2hl": "GripShoulderFired"}
ONGROUND = {"1hp": "Pistol", "2hr": "GripRifleStraight", "2ha": "Rifle", "2hh": "Rifle", "2hl": "GripShoulderFired"}
# the down set for people holding a melee weapon or nothing (13 Dec; in the lab a downed ganger disarmed or holding a
# machete stood up and froze): F4's own on-ground melee and unarmed
# sets (Animations\1HM|2HM|H2H\Injured\OnGround: Idle, AttackStandingA, Block, Equip, UnEquip, turns for 1HM)
MELEE_DOWN = {"h2h": "H2H\\Injured\\OnGround", "1hm": "1HM\\Injured\\OnGround", "2hm": "2HM\\Injured\\OnGround"}
# People fighting with a melee weapon or their hands, standing: F4's own folders (HumanRaceSubGraphData). New Vegas's two-hand
# melee weapons are F4's wide ones (sledges, axes, boards, cues) or its bats, by weapon (bat_weapons.py, plugin/stagger.h Grip): "bat" is
# New Vegas's 2hm again with F4's bat clips, in sets of its own. Which of New Vegas's weapons without a twin is held as a bat (its big
# swords, golf clubs, the rebar club) and which as a pole: APPROX(enemy-melee-bat)
MELEE_SET = {"h2h": "H2H", "1hm": "1HM", "2hm": "2HMWide", "bat": "2HM"}


def nvp(p):
    """New Vegas's file prefix for one of our weapon types."""
    return "2hm" if p == "bat" else p


# where F4's subgraph looks next when a folder lacks a clip
MELEE_NEXT = {"2HMWide": "2HM", "2HM": "1HM", "H2H": "1HM"}
# F4's reactions and moves per folder that the plugin plays itself (downed.h, dodge.h): stagger.h's Grip names
MELEE_GRIPS = {"H2H": "H2H", "1HM": "1HM", "2HM": "2HM", "2HMWide": "2HMWide", "MT": "MT\\Neutral"}
ATTACKS = ["attackleft", "attackright"] + ["attack%d" % i for i in range(3, 10)]
LOCO = {"forward": "wpnwalkforwardready", "backward": "wpnwalkbackwardready", "left": "wpnwalkleftready",
        "right": "wpnwalkrightready", "fastforward": "wpnrunforwardready", "fastbackward": "wpnrunbackpedalready",
        "fastleft": "wpnrunleftready", "fastright": "wpnrunrightready"}
# F4's walk and run speeds for an NPC with a gun out and with a melee weapon (Fallout4.esm MOVT NPC_Gun_MT 001A4C08,
# NPC_Melee_MT 001A4C07, SPED). The clips are time-scaled to them, and New Vegas moves an NPC by the clip's root motion, so
# enemies walk and run at F4's speeds (audit gaps M1, M2).
# F4's sprint (500) has no New Vegas group: APPROX(enemy-move-speed)
def speeds(walk, run, back):
    return {"forward": walk, "backward": walk, "left": walk, "right": walk,
            "fastforward": run, "fastbackward": back, "fastleft": run, "fastright": run}


F4_SPEED = speeds(100.8, 359.5, 270.0)
F4_MELEE_SPEED = speeds(82.4, 350.9, 235.7)
MELEE_LOCO = {"forward": "walkforward", "backward": "walkbackward", "left": "walkleft", "right": "walkright",
              "fastforward": "runforward", "fastbackward": "runbackward", "fastleft": "runleft", "fastright": "runright"}
# a gun in the hands and no fight: WeaponBehavior's RelaxedState (GunPlayBehavior), as every F4 NPC outside combat
RELAXED = {"forward": "wpnwalkforwardrelaxed", "backward": "wpnwalkbackwardrelaxed", "left": "wpnwalkleftrelaxed", "right": "wpnwalkrightrelaxed",
           "fastforward": "wpnrunforwardrelaxed", "fastbackward": "wpnrunbackpedalrelaxed", "fastleft": "wpnrunleftrelaxed",
           "fastright": "wpnrunrightrelaxed"}
DODGES = ["wpndodgeleft", "wpndodgeright", "wpndodgeleft_var1", "wpndodgeright_var1",
          "wpndodgeavoidleft", "wpndodgeavoidright"]  # avoid: out of a line of fire (IDLE RaiderDodgeAvoidLeft1/Right1, F4's anim flag bit 8)
THROWS = ["wpngrenadethrow", "sneakrifleidlereadykneelsightedgrenadethrowoverleft"]  # the gun stays in the right hand; the second from behind a low wall
CONDITION_ENEMY = "GetIsReference player == 0 && GetIsCreature == 0"


def downset(out):
    """Where the on-ground set goes: plugin/downed.h gives it to each person who goes down, so its switch rules it (until 25 Dec an
    AnimGroupOverride folder with a polled condition, which laid people down with the feature off or the plugin gone)."""
    return Path(out) / "meshes" / "characters" / "_male" / "nvcombat" / "down" / "set"


def groups(prefix, down=False):
    """(New Vegas group, F4 clip, options) for one weapon type."""
    ready, sighted = "wpnidleready", "wpnidlesighted"
    single, ssight, auto, asight = "wpnfiresingleready", "wpnfiresinglesighted", "wpnfireautoready", "wpnfireautosighted"
    out = [("idle", ready, {"loop": True}),
           ("aim", ready, {}), ("aimup", ready, {"delta": ("aim", "aimup")}), ("aimdown", ready, {"delta": ("aim", "aimdown")}),
           ("aimis", sighted, {}), ("aimisup", sighted, {"delta": ("aimis", "aimisup")}),
           ("aimisdown", sighted, {"delta": ("aimis", "aimisdown")})]
    for a in ATTACKS + ["attackloop", "attackspin", "attackspin2"]:
        f, fs = (auto, asight) if a == "attackloop" else (single, ssight)
        if a.startswith("attackspin"):
            f = fs = ready
        L = {"length": True}
        out += [(a, f, L), (a + "up", f, dict(L, delta=("aim", "aimup"))), (a + "down", f, dict(L, delta=("aim", "aimdown"))),
                (a + "is", fs, L), (a + "isup", fs, dict(L, delta=("aimis", "aimisup"))),
                (a + "isdown", fs, dict(L, delta=("aimis", "aimisdown")))]
    out += [("equip", "wpnequip", {"length": True}), ("unequip", "wpnunequip" if not down else "wpnequip", {"length": True}),
            ("holster", "wpnunequip" if not down else "wpnequip", {"length": True})]
    if down:
        out += [("turnleft", "turninplaceleft90", {}), ("turnright", "turninplaceright90", {})]
        out += [(g, ready, {"loop": True}) for g in LOCO]
    else:
        out += [("turnleft", "turninplaceleft60_loop", {}), ("turnright", "turninplaceright60_loop", {})]
        out += [(g, c, {"speed": F4_SPEED[g]}) for g, c in LOCO.items()]
    return out


def relaxed_groups():
    """(New Vegas group, F4 clip, options): the gun held low, New Vegas's aim groups too (it plays them whenever a gun is out)."""
    pose = "posea_idle1"
    out = [("idle", pose, {"loop": True})] + [(g, pose, {}) for g in ("aim", "aimup", "aimdown")]
    out += [("turnleft", "relaxedturninplaceleft60_loop", {}), ("turnright", "relaxedturninplaceright60_loop", {})]
    return out + [(g, c, {"speed": F4_SPEED[g]}) for g, c in RELAXED.items()]


def melee_groups(prefix):
    """(New Vegas group, F4 clip, options) for a melee or unarmed person down on both legs (MELEE_DOWN)."""
    idle, atk = "idle", "attackstandinga"
    block = "block" if prefix != "h2h" else idle
    L = {"length": True}
    out = [("idle", idle, {"loop": True}), ("aim", idle, {}), ("aimup", idle, {"delta": ("aim", "aimup")}),
           ("aimdown", idle, {"delta": ("aim", "aimdown")})]
    for a in ATTACKS + ["attackloop", "attackpower", "attackforwardpower", "attackbackpower", "attackleftpower",
                        "attackrightpower"] + ["attackcustom%dpower" % i for i in range(1, 6)] + \
            ["attackspin", "attackspin2", "stomp", "counter"]:
        out += [(a, atk, L), (a + "up", atk, dict(L, delta=("aim", "aimup"))),
                (a + "down", atk, dict(L, delta=("aim", "aimdown")))]
    out += [("recoil", idle, L), ("blockidle", block, {"loop": True}), ("blockhit", block, L),
            ("equip", "equip", L), ("unequip", "unequip", L), ("holster", "unequip", L)]
    turn = prefix == "1hm"
    out += [("turnleft", "turninplaceleft90" if turn else idle, {}), ("turnright", "turninplaceright90" if turn else idle, {})]
    out += [(g, idle, {"loop": True}) for g in LOCO]
    return out


def melee_standing(prefix, have):
    """The same for people on their feet: idle, aim, turns, walks, runs, blows, power blows, the recoil. A blow runs F4's clip from
    its start to its attackStop mark, New Vegas's Hit key on F4's HitFrame. New Vegas's own stay: blocking (F4's block clip is one
    raise of the weapon, not a stance), the special moves (attackcustom*, spin, stomp, counter), sneaking, jumps."""
    L = {"length": True}
    out = [("idle", "idle", {"loop": True}), ("aim", "idle", {}), ("aimup", "idle", {"delta": ("aim", "aimup")}),
           ("aimdown", "idle", {"delta": ("aim", "aimdown")})]
    for a in ATTACKS:
        for v, clip in (("", "a"), ("_a", "a"), ("_b", "b")):
            c = "attackstanding" + ({"a": "b", "b": "a"}[clip] if a == "attackleft" else clip)
            out += [(a + d + v, c, dict({"blow": True}, **({"delta": ("aim", "aim" + d)} if d else {}))) for d in ("", "up", "down")]
    for a, c in (("attackpower", "attackstandingpower"), ("attackforwardpower", "attackforwardpower"),
                 ("attackbackpower", "attackbackwardpowerfromrunning"), ("attackleftpower", "attackleftpowerfromrunning"),
                 ("attackrightpower", "attackrightpowerfromrunning")):
        out.append((a, c, {"blow": True}))
    out += [("recoil", "recoilright", {}), ("equip", "equip", L), ("unequip", "unequip", L), ("holster", "unequip", L),
            ("turnleft", "turninplaceleft90", {}), ("turnright", "turninplaceright90", {})]
    out += [(g, c, {"speed": F4_MELEE_SPEED[g]}) for g, c in MELEE_LOCO.items()]
    return [x for x in out if x[0] in LOCO or x[0] in ("idle", "turnleft", "turnright") or have(prefix + x[0])]


# A person's swings as Fallout 4's melee people pick them (HumanRace's attack events; plugin/aimelee.h): event, New Vegas's group, the
# clips it starts (MeleeBehavior's first state, then the one a second blow in a row goes on to). Each is a folder of its own that the
# plugin gives him for the swing: New Vegas has no group for a swing taken forward, back or to a side
BLOWS = [("Start", "attackright", ("attackstandinga", "attackstandingb")), ("ForwardStart", "attackright", ("attackforwarda", "attackforwardb")),
         ("BackStart", "attackright", ("attackbackwardb", "attackbackwarda")), ("LeftStart", "attackright", ("attacklefta", "attackleftb")),
         ("RightStart", "attackright", ("attackrighta", "attackrightb")), ("BehindStart", "attackright", ("attack180behind",)),
         ("PowerStart", "attackpower", ("attackstandingpower",)), ("PowerForwardStart", "attackforwardpower", ("attackforwardpower",)),
         ("PowerBackStart", "attackbackpower", ("attackbackwardpowerfromrunning",)), ("PowerLeftStart", "attackleftpower", ("attackleftpowerfromrunning",)),
         ("PowerRightStart", "attackrightpower", ("attackrightpowerfromrunning",))]
F4_SPRINT = 500.0  # MOVT NPC_Melee_MT


def blowset(out):
    return Path(out) / "meshes" / "characters" / "_male" / "nvcombat" / "blow"


def over(ev):
    """When he can swing again: attackWinStart, a tenth of a second before the clip is over (attackStop). New Vegas starts no swing while one plays."""
    return ev.get("attackWinStart", ev["attackStop"])


def blow_jobs(src, prefixes):
    """The swings (blow\\<clip>\\, a bat's in blow\\bat_<clip>\\), the parry (F4's block: one raise of the weapon, until its blockStop) and the sprint."""
    import tp_hkxref
    jobs = []
    for p in [x for x in prefixes if x in MELEE_SET]:
        q, own = nvp(p), "bat_" if p == "bat" else ""

        def add(folder, group, clip, tpl, args):
            f, hkx = MELEE_SET[p], None
            while hkx is None and f:
                hkx, f = src.f4_clip(f, clip, root=False), MELEE_NEXT.get(f)
            if hkx and tpl:
                ev = tp_hkxref.events(str(hkx))
                jobs.append((blowset(OUT) / (own + folder) / (q + group + ".kf"), hkx.with_suffix(".glb"), hkx, tpl, ["--keep"] + args(ev)))
        for _, g, clips in BLOWS:
            for c in clips:
                add(c, g, c, src.nv_kf(q + g) or src.nv_kf(q + g + "_a"), lambda ev: ["--stop", "%.4f" % over(ev), "--hit-at", "%.4f" % ev["HitFrame"]])
        add("sprint", "fastforward", "sprintforward", src.nv_kf(q + "fastforward") or src.nv_kf("mtfastforward"),
            lambda ev: ["--name", q + "FastForward", "--speed", "%.1f" % F4_SPRINT])
        add("parry", "blockidle", "block", src.nv_kf(q + "blockidle"), lambda ev: ["--stop", "%.4f" % ev["blockStop"]])
    return jobs


def blow_table(jobs, skeleton):
    """blow\\attacks.tsv for plugin/aimelee.h: weapon type, event, group, clip, its second clip, seconds, when it hits, how far he has
    gone by then and in all (right, forward; New Vegas units)."""
    import tp_hkxref
    built = {(j[0].parent.name, j[0].name[:3]): j for j in jobs if j[0].exists() and j[0].parent.parent.name == "blow"}
    if not built:
        return 0
    scale, rows = hip_scale(next(iter(built.values()))[1], skeleton), []
    for p in MELEE_SET:
        for ev, g, clips in BLOWS:
            if p == "bat":
                clips = tuple("bat_" + c for c in clips)
            q = nvp(p)
            j = built.get((clips[0], q))
            if not j:
                continue
            e, ref = tp_hkxref.events(str(j[2])), tp_hkxref.samples(str(j[2]))
            side = np.cross(ref[1], [0.0, 0.0, 1.0])
            n = len(ref[2]) - 1
            at = lambda t: [float(np.interp(t, np.linspace(0, ref[0], n + 1), ref[2][:, :3] @ v)) * scale for v in (side, ref[1])]
            for c in clips:  # beside each clip its own way, for dodge.h's Carry: t, right, forward
                if (c, q) in built:
                    k = built[c, q]
                    e1, r1 = tp_hkxref.events(str(k[2])), tp_hkxref.samples(str(k[2]))
                    s1, T = np.cross(r1[1], [0.0, 0.0, 1.0]), np.append(np.arange(0, over(e1), 1 / 30), over(e1))
                    way = [np.interp(T, np.linspace(0, r1[0], len(r1[2])), r1[2][:, :3] @ v) * scale for v in (s1, r1[1])]
                    k[0].with_suffix(".tsv").write_text("".join("%.4f\t%.3f\t%.3f\n" % x for x in zip(T, *way)))
            second = clips[1] if len(clips) > 1 and (clips[1], q) in built else clips[0]
            rows.append("%s\t%s\t%s\t%s\t%s\t%.4f\t%.4f\t%.2f\t%.2f\t%.2f\t%.2f" % (p, ev, g, clips[0], second, over(e), e["HitFrame"], *at(e["HitFrame"]), *at(over(e))))
    (blowset(OUT) / "attacks.tsv").write_text("\n".join(rows) + "\n")
    return len(rows)


def hip_scale(glb, skeleton):
    """New Vegas's hip height over Fallout 4's: what tp_build scales root motion by."""
    for pth in (str(HERE / "deps"),):
        if pth not in sys.path:
            sys.path.insert(0, pth)
    from tp_glbclip import Clip
    from build_lefthand import Rig
    return Rig(str(skeleton)).world["Bip01 Pelvis"][2, 3] / Clip(str(glb)).world(0, rest=True)["Pelvis"][2, 3]


class Sources:
    def __init__(self, f4_data, nv_data, work):
        import nv_bsa
        import tp_ba2
        self.work = Path(work)
        self.f4 = [tp_ba2.BA2(p) for p in sorted(Path(f4_data).glob("Fallout4 - Animations*.ba2"))]
        self.nv = nv_bsa.BSA(str(Path(nv_data) / "Fallout - Meshes.bsa"))

    def f4_read(self, name):
        for a in self.f4:
            if name.lower() in a.by_name:
                return a.read(name)
        return None

    def f4_clip(self, folder, clip, fallback=None, root=True, where="f4"):
        """Animations\\<folder>\\<clip>.hkx (F4's root set when the folder has none, unless root=False: a standing
        clip from the root set would stand a downed person up) into WORK/f4/<folder>/ (WORK/f4raw for additive clips)."""
        od = self.work / where / (folder.replace("\\", "_") or "root")
        od.mkdir(parents=True, exist_ok=True)
        dst = od / (clip + ".hkx")
        if dst.exists():
            return dst
        for f in [folder] + ([fallback] if fallback else []) + ([""] if root else []):
            p = r"Meshes\Actors\Character\Animations" + ("\\" + f if f else "") + "\\" + clip + ".hkx"
            b = self.f4_read(p)
            if b:
                dst.write_bytes(b)
                return dst
        return None

    def nv_kf(self, name):
        """New Vegas's characters\\_male\\<name>.kf (or locomotion\\) into WORK/nv/."""
        od = self.work / "nv"
        od.mkdir(parents=True, exist_ok=True)
        dst = od / (name + ".kf")
        if dst.exists():
            return dst
        for sub in ("", "locomotion\\", "locomotion\\male\\", "locomotion\\hurt\\"):  # the shared walks and runs are in male (and female); *_hurt
            key = ("meshes\\characters\\_male\\" + sub + name + ".kf").lower()
            if key in self.nv.files:
                dst.write_bytes(self.nv.read(key))
                return dst
        return None


def decode(work, skeleton):
    """Every WORK/f4/<folder>/*.hkx without a .glb, through HavokLib's hk_to_gltf (anim/tp_decode.sh's tool)."""
    import build_all
    T = Path(os.environ.get("HAVOK", Path.home() / "nvc-anim" / "havok"))
    for d in sorted(p for w in ("f4", "f4raw") if (Path(work) / w).is_dir() for p in (Path(work) / w).iterdir()):
        todo = [h.name for h in d.glob("*.hkx") if not h.with_suffix(".glb").exists()]
        if todo:
            build_all.havok_decode(T, skeleton, d, todo, raw=d.parent.name == "f4raw")
        print("decoded %s: %d glb" % (d.name, len(list(d.glob("*.glb")))))


def job_list(src, prefixes, sets):
    import tp_hkxref
    jobs = []  # (out kf, glb, hkx, template, name, extra args)
    for setname in ("enemy", "relaxed", "alert", "down"):
        if setname not in sets:
            continue
        folder = "NVCombatF4Enemy"
        for p in prefixes:
            melee = p in MELEE_SET
            folder = "NVCombatF4EnemyBat" if p == "bat" else "NVCombatF4EnemyMelee" if melee else "NVCombatF4Enemy"
            if setname in ("relaxed", "alert") and melee or setname == "down" and p == "bat":  # on the ground all two-hand weapons take F4's 2HM set
                continue
            q = nvp(p)
            if melee and setname == "enemy":
                f4folder, glist = MELEE_SET[p], melee_standing(q, lambda n: src.nv_kf(n) is not None)
            elif melee:
                f4folder, glist = MELEE_DOWN[p], melee_groups(p)
            elif setname == "relaxed":
                folder, f4folder, glist = "NVCombatF4EnemyRelaxed", "" if GRIPS[p] == "root" else "Weapon\\" + GRIPS[p], relaxed_groups()
            elif setname == "alert":  # in a fight, the target too far aside: plugin/gunalert.h gives it
                f4folder, glist = "" if GRIPS[p] == "root" else "Weapon\\" + GRIPS[p], [x for x in groups(p) if x[0] in ("idle", "aim", "aimup", "aimdown")]
                extra = src.f4_clip(f4folder, "wpnidlealertadd", where="f4raw")
            else:
                grip = GRIPS[p]
                f4folder = ("" if grip == "root" else "Weapon\\" + grip) if setname == "enemy" else \
                    "Weapon\\%s\\Injured\\OnGround" % ONGROUND[p]
                glist = groups(p, setname == "down")
            for g, clip, o in glist:
                tpl = src.nv_kf(q + g)
                rename = ""
                if tpl is None:
                    # New Vegas has no clip of its own for this type: built on the shared one (mtidle, mtforward...)
                    if g == "idle" or g in LOCO or g.startswith("turn"):
                        tpl = src.nv_kf("mt" + g)
                        rename = q + g[0].upper() + g[1:]
                    if setname == "down":
                        rename = ""  # outside AnimGroupOverride kNVSE doesn't repair "1hpIdle": the shared name stays (cover_set.py)
                    if tpl is None:
                        continue
                fb = (MELEE_DOWN["h2h"] if melee else "Weapon\\Rifle\\Injured\\OnGround") if setname == "down" else None
                hkx = src.f4_clip(f4folder, clip, fb, root=not melee)
                if melee and setname == "enemy":
                    f = f4folder
                    while hkx is None and f in MELEE_NEXT:
                        f = MELEE_NEXT[f]
                        hkx = src.f4_clip(f, clip, root=False)
                if hkx is None:
                    print("no F4 clip %s\\%s for %s%s" % (f4folder, clip, p, g))
                    continue
                args = ["--keep"]
                if rename:
                    args += ["--name", rename]
                if o.get("length"):
                    args += ["--match-length"]
                if o.get("speed"):
                    args += ["--speed", "%.1f" % o["speed"]]
                if o.get("blow"):
                    ev = tp_hkxref.events(str(hkx))
                    args += ["--stop", "%.4f" % ev["attackStop"], "--hit-at", "%.4f" % ev["HitFrame"]]
                if "delta" in o:
                    a, b = (src.nv_kf(q + x) for x in o["delta"])
                    if a and b:
                        args += ["--pitch-from", str(a), str(b)]  # tp_build: pitched as New Vegas pitches the group
                if setname == "alert":
                    args += ["--add", str(extra.with_suffix(".glb")), str(extra)]
                out = (downset(OUT) if setname == "down" else downset(OUT).parents[1] / "alert" if setname == "alert" else Path(OUT) / "meshes" / "AnimGroupOverride" / folder / "_male") / (q + g + ".kf")
                jobs.append((out, hkx.with_suffix(".glb"), hkx, tpl, args))
        if setname == "down":
            # mtidle while down (nothing in the hands): F4's own, MT\\Injured\\OnGround
            hkx = src.f4_clip("MT\\Injured\\OnGround", "PoseA_Idle1", root=False)
            tpl = src.nv_kf("mtidle")
            if hkx and tpl:
                jobs.append((downset(OUT) / "mtidle.kf",
                             hkx.with_suffix(".glb"), hkx, tpl, ["--keep"]))
    if "blows" in sets:
        jobs += blow_jobs(src, prefixes)
    if "enemy" in sets:
        # a crippled leg: F4's own limps, by the leg (<grip>\\Injured\\Left, Right). F4 has no limping run for most grips: a gun's
        # comes from its Rifle folder, a melee weapon's stays New Vegas's (its _hurt clip, which the standing set would hide)
        for side in ("Left", "Right"):
            for p in prefixes:
                melee, q = p in MELEE_SET, nvp(p)
                f0 = MELEE_SET[p] if melee else "Weapon\\" + ("Rifle" if GRIPS[p] == "root" else GRIPS[p])
                for g, clip in (MELEE_LOCO if melee else LOCO).items():
                    out = Path(OUT) / "meshes" / "AnimGroupOverride" / ("NVCombatF4Enemy" + ("BatLimp" if p == "bat" else "Limp") + side) / "_male" / (q + g + ".kf")
                    tpl, rename = src.nv_kf(q + g), []
                    if tpl is None:
                        tpl, rename = src.nv_kf("mt" + g), ["--name", q + g[0].upper() + g[1:]]
                    f, hkx = f0, None
                    while hkx is None and f:
                        hkx = src.f4_clip(f + "\\Injured\\" + side, clip, root=False)
                        if hkx is None and clip == "wpnrunleftready":  # F4 has none: it blends the two beside it
                            hkx = src.f4_clip(f + "\\Injured\\" + side, "wpnrunforwardleftready", root=False)
                        f = MELEE_NEXT.get(f) if melee else "Weapon\\Rifle" if f != "Weapon\\Rifle" else None
                    if hkx is not None:
                        speed = (F4_MELEE_SPEED if melee else F4_SPEED)[g]
                        jobs.append((out, hkx.with_suffix(".glb"), hkx, tpl, ["--keep", *rename, "--speed", "%.1f" % speed]))
                    else:
                        hurt = src.nv_kf(q + g + "_hurt") or src.nv_kf("mt" + g + "_hurt")
                        if hurt:
                            out.parent.mkdir(parents=True, exist_ok=True)
                            out.write_bytes(hurt.read_bytes())
    if "clips" in sets:
        # the fall and the get-up, played by the plugin (deathanim-style special idles)
        tpl = src.nv_kf("mtidle")
        for gname, folder in MELEE_GRIPS.items() if any(p in MELEE_SET for p in prefixes) else []:
            for clips, sub, nm in ((("critbothlegsfalldown",), "down", "Fall"), (("essentialdownexit",), "down", "GetUp"),
                                   (("dodgeleft",), "dodge", "wpndodgeleft"), (("dodgeright",), "dodge", "wpndodgeright")):
                f, hkx = folder, None
                while hkx is None and f:
                    hkx = src.f4_clip(f, clips[0], root=False)
                    f = MELEE_NEXT.get(f) if sub == "down" else None  # no dodge clip: no dodge
                if hkx is None:
                    continue
                out = Path(OUT) / "meshes" / "characters" / "_male" / "nvcombat" / sub / gname / (nm + ".kf")
                jobs.append((out, hkx.with_suffix(".glb"), hkx, tpl,
                             ["--name", "SpecialIdle_nvc%s%s%s" % (sub, nm, gname), "--priority", "122" if sub == "down" else "120"] + (["--in-place"] if sub == "dodge" else [])))
        for p in prefixes:
            if p not in GRIPS:
                continue
            grip = GRIPS[p]
            folder = "" if grip == "root" else "Weapon\\" + grip
            gname = "root" if grip == "root" else grip
            for clip, nm in (("riflecritbothlegsfalldown", "Fall"), ("essentialdownexit", "GetUp")):
                # a man with a minigun sits as one with a rifle (Fallout 4 has no OnGround clips for GripHeavy, and its GetUp there starts
                # from a knee, 30 units up): so he gets up as one
                hkx = src.f4_clip("Weapon\\GripRifleStraight" if (grip, nm) == ("GripHeavy", "GetUp") else folder, clip)
                if hkx is None:
                    continue
                out = Path(OUT) / "meshes" / "characters" / "_male" / "nvcombat" / "down" / gname / (nm + ".kf")
                # over a dodge, a stagger, a throw or a step out of cover under way (120): with the same priority New Vegas showed the half of
                # both, a foot 15 units under the floor until the other was over
                jobs.append((out, hkx.with_suffix(".glb"), hkx, tpl,
                             ["--name", "SpecialIdle_nvcDown%s%s" % (nm, gname), "--priority", "122"]))
            # the dodges (dodge.h plays them when New Vegas starts a dodge path): in place, and dodge_tracks() writes
            # their root motion next to them for dodge.h to carry the actor along
            for clip in DODGES:
                hkx = src.f4_clip(folder, clip)
                if hkx is None:
                    continue
                out = Path(OUT) / "meshes" / "characters" / "_male" / "nvcombat" / "dodge" / gname / (clip + ".kf")
                jobs.append((out, hkx.with_suffix(".glb"), hkx, tpl,
                             ["--name", "SpecialIdle_nvcDodge%s%s" % (clip, gname), "--priority", "120", "--in-place"]))
            for clip in THROWS:  # aithrow.h plays them
                hkx = src.f4_clip(folder, clip)
                if hkx is None:
                    continue
                out = Path(OUT) / "meshes" / "characters" / "_male" / "nvcombat" / "throw" / gname / (clip + ".kf")
                jobs.append((out, hkx.with_suffix(".glb"), hkx, tpl,
                             ["--name", "SpecialIdle_nvcThrow%s%s" % (clip[:8], gname), "--priority", "120", "--in-place"]))
    return jobs


def dodge_tracks(jobs, skeleton):
    """Next to each dodge clip (built in place), its F4 root motion as <clip>.tsv: t, x (right), y (forward) in New
    Vegas units (F4's x scaled by the two skeletons' hip heights, as tp_build's Retarget.scale). dodge.h moves the
    actor along it while the clip plays (13 Dec)."""
    env_paths = [str(HERE / "deps")]
    for pth in env_paths:
        if pth not in sys.path:
            sys.path.insert(0, pth)
    import tp_hkxref
    from tp_glbclip import Clip
    from build_lefthand import Rig
    rig, n = None, 0
    for out, glb, hkx, tpl, args in jobs:
        if "/nvcombat/throw/" in out.as_posix() and out.exists():
            ev, ref = tp_hkxref.events(str(hkx)), tp_hkxref.samples(str(hkx))
            out.with_suffix(".tsv").write_text("%.4f\t%.4f\t%.4f\n" % (ev["weaponAttach.2"], ev["weaponFire.2"], ref[0]))  # in the hand, away, over
        if "/nvcombat/dodge/" not in out.as_posix() or not out.exists():
            continue
        ref = tp_hkxref.samples(str(hkx))
        if ref is None:
            continue
        if rig is None:
            rig = Rig(str(skeleton))
        f4 = Clip(str(glb)).world(0, rest=True)
        scale = rig.world["Bip01 Pelvis"][2, 3] / f4["Pelvis"][2, 3]
        dur, fwd, samples = ref
        side = np.cross(fwd, [0.0, 0.0, 1.0])
        rows = ["%.4f\t%.2f\t%.2f" % (dur * i / max(len(samples) - 1, 1), float(np.dot(m[:3], side)) * scale,
                                       float(np.dot(m[:3], fwd)) * scale) for i, m in enumerate(samples)]
        out.with_suffix(".tsv").write_text("\n".join(rows) + "\n")
        n += 1
    return n


def pyenv():
    """What tp_build and down_reload import: build_all's paths, or (run by hand on the lab machine) the limb mod's copy there."""
    limb = HERE / "deps"
    here = [str(limb / "blender/scripts/addons/io_scene_niftools/dependencies"), str(limb / "anim")]
    return dict(os.environ, OPENBLAS_NUM_THREADS="1", OMP_NUM_THREADS="1", PYTHONPATH=os.pathsep.join([p for p in [os.environ.get("PYTHONPATH", "")] if p] + here))


HOLD_REF = []  # New Vegas's 2hm and 1hm aims, Fallout 4's 2HMWide and 1HM idles


# New Vegas's own hold of each kind of gun (tp_build GunHold): the shot of the kind that holds it levelled, both hands on it. A pistol's
# shots leave the left hand free; its aim down the sights has both, as Fallout 4's pistols do. All guns of a kind share one hold in
# New Vegas's own clips, whatever the gun.
GUN_HOLD = {"1hp": "1hpaimis", "2hr": "2hraimis", "2ha": "2haattackleft", "2hh": "2hhattackloop", "2hl": "2hlattackleft"}
GUN_REF = {}  # type -> its hold and its aim; Fallout 4's grip folder -> its ready clips


def references(src):
    """The clips the holds are measured in: once the sources are open, before decode()."""
    HOLD_REF[:] = [src.nv_kf("2hmaim"), src.nv_kf("1hmaim")] + [src.f4_clip(f, "idle", root=False).with_suffix(".glb") for f in ("2HMWide", "1HM")]
    for p, g in GRIPS.items():
        GUN_REF[p] = [src.nv_kf(GUN_HOLD[p]), src.nv_kf(p + "aim")]
        f = "" if g == "root" else "Weapon\\" + g
        GUN_REF[g] = [x.with_suffix(".glb") for x in (src.f4_clip(f, c, root=False) or src.f4_clip("", c) for c in ("wpnidleready", "wpnidlesighted"))]


def gun_args(kind, folder):
    """kind: New Vegas's type; folder: where Fallout 4 has the clip (Weapon_<grip>_Injured_Left, root, Player, Rifle)"""
    f = folder.split("_")
    grip = f[1] if len(f) > 1 and f[0] == "Weapon" else f[0]
    return ["--gun-align"] + [str(x) for x in GUN_REF[kind] + GUN_REF[grip if grip in GUN_REF else "root"]]


def hold_args(glb, out):
    """What the hands hold in this clip: the folder Fallout 4 has it in (a sledge's swing behind him is its one-handed one), but
    nothing in the clips for bare hands and for a weapon still away."""
    f = glb.parent.name.split("_")[0]
    if f not in ("1HM", "2HM", "2HMWide", "H2H", "MT"):
        name = out.name[5:] if out.name.startswith("sneak") else out.name  # a group's clip by its name, one the plugin plays by its folder
        by = {g: p for p, g in GRIPS.items()}
        kind = name[:3] if name[:3] in GRIPS else next((by[d.name] for d in out.parents if d.name in by), "2ha")
        return gun_args(kind, glb.parent.name)
    bare = f in ("H2H", "MT") or out.name.startswith(("h2h", "mt")) or out.parent.name in ("H2H", "MT")
    return ["--hold", "bare" if bare else "one" if f == "1HM" else "two"] + [str(x) for x in HOLD_REF]


def run(job, skeleton):
    out, glb, hkx, tpl, args = job
    if out.exists() and out.stat().st_mtime > max(x.stat().st_mtime for x in (glb, HERE / "tp_build.py", HERE / "enemy_set.py") if x.exists()):  # no scripts beside the exe
        return out, True, "kept"
    out.parent.mkdir(parents=True, exist_ok=True)
    root = [] if "--in-place" in args else ["--hkx", str(hkx)]
    # every clip holds the weapon: a gun by its barrel (tp_build _align_gun), a melee weapon by its shaft (MeleeHold)
    args = [a for a in args if a != "--in-place"] + hold_args(glb, out) + (["--floor"] if "/nvcombat/down/" in out.as_posix() else [])
    import build_all
    code, said = build_all.run_clip("tp_build.py", [str(glb), str(out), "--template", str(tpl), "--skeleton", str(skeleton)] + root + args, pyenv())
    log = said.strip().splitlines()
    return out, code == 0, log[-1] if log else ""


def main():
    global OUT
    ap = argparse.ArgumentParser()
    ap.add_argument("f4_data")
    ap.add_argument("nv_data")
    ap.add_argument("work")
    ap.add_argument("out")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--only", default=",".join(list(GRIPS) + list(MELEE_DOWN)))
    ap.add_argument("--sets", default="enemy,relaxed,alert,down,clips,blows")
    ap.add_argument("--skeleton", default=str(Path.home() / "nvc-anim" / "nv" / "skeleton.nif"))
    ap.add_argument("--f4-skeleton", default=str(Path.home() / "nvc-anim" / "hkx" / "skeleton.hkx"))
    o = ap.parse_args()
    OUT = o.out
    src = Sources(o.f4_data, o.nv_data, o.work)
    only = o.only.split(",")
    jobs = job_list(src, only + ["bat"] * ("2hm" in only), o.sets.split(","))
    references(src)
    decode(o.work, o.f4_skeleton)
    jobs = [j for j in jobs if j[1].exists()]
    ok = 0
    with ThreadPoolExecutor(o.jobs) as ex:
        for out, good, last in ex.map(lambda j: run(j, o.skeleton), jobs):
            ok += good
            if not good:
                print("FAILED", out.name, last)
    print("%d of %d built" % (ok, len(jobs)))
    if ok != len(jobs):
        raise SystemExit("%d clips failed" % (len(jobs) - ok))
    if "down" in o.sets.split(","):
        # reloads and jams for the on-ground set: New Vegas's own, arms and gun only (down_reload.py)
        import build_all
        r = subprocess.run(build_all.command("down_reload.py", [o.nv_data, o.out, "--only", o.only]), capture_output=True, text=True, errors="replace", env=pyenv())
        if r.returncode:
            raise SystemExit("down_reload.py failed: " + (r.stdout + r.stderr)[-400:])
        print((r.stdout + r.stderr).strip().splitlines()[-1:] or "down_reload: no output")
        # New Vegas's combat makes people crouch, legs or no legs, and asks for the sneaking groups then: the same clips, or he would get up
        # into New Vegas's own crouch and drop back
        clips = [f for f in downset(o.out).glob("*.kf") if not f.name.startswith("sneak")]
        for f in clips:
            shutil.copyfile(f, f.with_name("sneak" + f.name))
        print("sneaking while down: %d clips" % len(clips))
    blows = blow_table(jobs, o.skeleton)
    if blows:
        print("swings: %d" % blows)
    tracks = dodge_tracks(jobs, o.skeleton)
    if tracks:
        print("dodge tracks: %d" % tracks)
    js = Path(o.out) / "meshes" / "AnimGroupOverride" / "NVCombatF4Enemy.json"
    js.parent.mkdir(parents=True, exist_ok=True)
    # F4's GunRelaxedRoot: no fight, not sneaking, no limb crippled. Its 2.5 s of waiting after a fight (fGunRelaxedWaitTime) is not
    # in a clip's condition: APPROX(enemy-relaxed-wait)
    relaxed = CONDITION_ENEMY + " && IsInCombat == 0 && IsSneaking == 0" + "".join(
        " && GetActorValue %sCondition > 0" % x for x in ("LeftAttack", "RightAttack", "LeftMobility", "RightMobility"))
    limp = CONDITION_ENEMY + " && GetActorValue %sMobilityCondition <= 0"
    for name, cond, pri in (("NVCombatF4Enemy", CONDITION_ENEMY, 10), ("NVCombatF4EnemyMelee", CONDITION_ENEMY, 10),
                            ("NVCombatF4EnemyRelaxed", relaxed, 15),
                            ("NVCombatF4EnemyLimpLeft", limp % "Left", 21), ("NVCombatF4EnemyLimpRight", limp % "Right", 20)):
        js = js.with_name(name + ".json")  # each its own file: take one out and New Vegas's clips are back
        js.write_text(json.dumps([dict({"folder": name, "condition": cond, "priority": pri}, **({"pollCondition": True} if "Relaxed" in name else {}))], indent=2))
        print("wrote", js)
    # a bat's sets belong to its weapon: kNVSE looks there before everyone's. The low priority leaves the place to another mod's clips for it
    from bat_weapons import BATS
    for name, cond, pri in (("NVCombatF4EnemyBat", CONDITION_ENEMY, -30), ("NVCombatF4EnemyBatLimpLeft", limp % "Left", -20),
                            ("NVCombatF4EnemyBatLimpRight", limp % "Right", -21)):
        js = js.with_name(name + ".json")
        js.write_text(json.dumps([{"mod": m, "form": ids, "folder": name, "condition": cond, "priority": pri} for m, ids in BATS.items()], indent=2))
        print("wrote", js)


OUT = None
if __name__ == "__main__":
    main()
