#!/usr/bin/env python3
"""cover_set.py: Fallout 4's cover poses as clip sets for New Vegas's people (25 Dec 2026; v2/design/ENEMY_BEHAVIOUR.md 7.4).
Runs on the player's machine from the player's own Fallout 4; nothing of either game ships.

Per grip and stance, under meshes\\characters\\_male\\nvcombat\\cover\\<grip>\\:
  <stance>_in\\   behind the edge: New Vegas's idle, aim (+ up, down, sights) and turn groups hold F4's cover idle; attacks
                 are F4's blind fire, reloads F4's at that edge
  <stance>_blind\\ blind fire: the gun out, the head behind; every group holds F4's blind-fire pose, attacks fire it
  <stance>_out\\  leaned out: the same groups hold F4's sighted cover pose; attacks are F4's sighted cover fire
  <stance>_Peek.kf, <stance>_Back.kf    the moves between them, played once by the plugin
The plugin (cover.h) gives a set to one person with kNVSE's SetActorAnimationPath.

Stances (F4's stance numbers, 0x141009C00; the right-hand side, as F4 stores them, and its mirror, as F4's graph makes it):
  rk, lk  crouched at the edge (4)      rs, ls  standing at the edge (5)      ok, ol  over low cover (1, 3)

    cover_set.py F4_DATA NV_DATA WORK OUT [--only 1hp,2ha,2hr] [--stances rk,rs,ok] [--jobs N]
"""
import argparse, shutil
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import enemy_set as es

K = "rifleidlereadykneelright"
STANCES = {
    "rk": {"in": "rifleidlereadycoverrightkneel", "blind": K + "blindfiresingle", "blindauto": K + "blindfireauto",
           "out": K + "sighted", "fire": K + "sightedfiresingle", "auto": K + "sightedfireauto",
           "Peek": K + "sightedtrans", "Back": K + "sightedtransrev", "reload": "riflereloadcoverrightkneel"},
    "rs": {"in": "riflecoverstandingidle", "blind": "riflecoverstandingrightfiresingleblind",
           "blindauto": "riflecoverstandingrightfireautoblind", "out": "riflecoverstandingidlesighted",
           "fire": "riflecoverstandingsightedfiresingle", "auto": "riflecoverstandingsightedfireauto",
           "Peek": "riflecoverstandingidlesightedtrans", "Back": "riflecoverstandingidlesightedtransrev",
           "reload": "riflereloadcoverstanding"},
    # over: up into the ordinary sighted stance, which it fires from
    "ok": {"in": "rifleidlereadycoverrightkneel", "blind": K + "blindfireoversingle", "blindauto": K + "blindfireoverauto",
           "out": "wpnidlesighted", "fire": "wpnfiresinglesighted", "auto": "wpnfireautosighted",
           "Peek": K + "oversightedtrans", "Back": K + "oversightedtransrev", "reload": "riflereloadcoverrightkneel"},
}


STANCES.update({l: dict(STANCES[r], mirror=True) for r, l in (("rk", "lk"), ("rs", "ls"), ("ok", "ol"))})


def groups(st, side):
    pose, one, auto = (st["out"], st["fire"], st["auto"]) if side == "out" else (st["blind" if side == "blind" else "in"], st["blind"], st["blindauto"])
    P = {"still": True} if side == "blind" else {}  # F4 has no blind-fire idle: the shot's first moment, held
    out = [(g, pose, P) for g in ["idle", "turnleft", "turnright"] + list(es.LOCO)]
    L = {"length": True}
    for s in ("", "is"):
        a = "aim" + s
        out += [(a, pose, P), (a + "up", pose, dict(P, delta=(a, a + "up"))), (a + "down", pose, dict(P, delta=(a, a + "down")))]
        for g in es.ATTACKS + ["attackloop"]:
            c = auto if g == "attackloop" else one
            out += [(g + s, c, L), (g + s + "up", c, dict(L, delta=(a, a + "up"))), (g + s + "down", c, dict(L, delta=(a, a + "down")))]
    # F4's reload at the edge (behind it: nobody reloads leaned out), at New Vegas's length for the gun
    return out + [("reload" + x, st["reload"], L) for x in "abcdefghijklmnopqrs"]


def job_list(src, prefixes, stances, out):
    jobs, missing = [], set()
    base = Path(out) / "meshes" / "characters" / "_male" / "nvcombat" / "cover"
    for p in prefixes:
        grip = es.GRIPS[p]
        folder = "" if grip == "root" else "Weapon\\" + grip
        for name in stances:
            st = STANCES[name]
            turned = ["--mirror"] if st.get("mirror") else []
            for side in ("in", "out", "blind"):
                for g, clip, o in groups(st, side):
                    tpl, args = src.nv_kf(p + g), ["--keep"] + turned
                    if tpl is None and (g == "idle" or g in es.LOCO or g.startswith("turn")):
                        tpl = src.nv_kf("mt" + g)  # keeps its name ("Idle"): kNVSE only repairs "1hpIdle" inside AnimGroupOverride
                    if tpl is None:
                        continue
                    hkx = src.f4_clip(folder, clip)
                    if hkx is None:
                        missing.add((folder, clip))
                        continue
                    if o.get("still"):
                        args += ["--stop", "0.1"]
                    if o.get("length"):
                        args += ["--match-length"]
                    if "delta" in o:
                        a, b = (src.nv_kf(p + x) for x in o["delta"])
                        if a and b:
                            args += ["--pitch-from", str(a), str(b)]
                    folder_out = base / grip / ("%s_%s" % (name, side))
                    jobs.append((folder_out / (p + g + ".kf"), hkx.with_suffix(".glb"), hkx, tpl, args))
                    if g == "idle" or g in es.LOCO or g.startswith("turn"):  # after an idle New Vegas falls back to these
                        mt = src.nv_kf("mt" + g)
                        if mt:
                            jobs.append((folder_out / ("mt" + g + ".kf"), hkx.with_suffix(".glb"), hkx, mt, args))
            for mv in ("Peek", "Back"):
                hkx = src.f4_clip(folder, st[mv])
                if hkx is None:
                    missing.add((folder, st[mv]))
                    continue
                jobs.append((base / grip / ("%s_%s.kf" % (name, mv)), hkx.with_suffix(".glb"), hkx, src.nv_kf("mtidle"),
                             ["--name", "SpecialIdle_nvcCover%s%s%s" % (name, mv, grip), "--priority", "120"] + turned))
    for m in sorted(missing):
        print("no F4 clip", m)
    return jobs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("f4_data"); ap.add_argument("nv_data"); ap.add_argument("work"); ap.add_argument("out")
    ap.add_argument("--only", default="1hp,2ha,2hr"); ap.add_argument("--stances", default="rk,rs,ok,lk,ls,ol")
    ap.add_argument("--jobs", type=int, default=6)
    ap.add_argument("--skeleton", default=str(Path.home() / "nvc-anim" / "nv" / "skeleton.nif"))
    ap.add_argument("--f4-skeleton", default=str(Path.home() / "nvc-anim" / "hkx" / "skeleton.hkx"))
    o = ap.parse_args()
    src = es.Sources(o.f4_data, o.nv_data, o.work)
    jobs = job_list(src, o.only.split(","), o.stances.split(","), o.out)
    es.references(src)
    es.decode(o.work, o.f4_skeleton)
    jobs = [j for j in jobs if j[1].exists()]
    ok = 0
    with ThreadPoolExecutor(o.jobs) as ex:
        for out, good, last in ex.map(lambda j: es.run(j, o.skeleton), jobs):
            ok += good
            if out.name[3:] in ("Peek.kf", "Back.kf") or out.name in ("1hpaim.kf",):
                print(out.parent.name, out.name, last)
            if not good:
                print("FAILED", out, last)
    # how long each move takes, for the plugin (cover\moves.tsv: grip, stance, move, seconds)
    from tp_glbclip import Clip
    base = Path(o.out) / "meshes" / "characters" / "_male" / "nvcombat" / "cover"
    lines = ["%s\t%s\t%s\t%.3f\n" % (j[0].parent.name, *j[0].stem.split("_"), Clip(str(j[1])).duration) for j in jobs if j[0].stem.endswith(("_Peek", "_Back"))]
    old = [l for l in (base / "moves.tsv").read_text().splitlines(True) if l.split("\t")[:3] not in [n.split("\t")[:3] for n in lines]] if (base / "moves.tsv").exists() else []
    (base / "moves.tsv").write_text("".join(sorted(old + lines)))
    # a person who is hit crouches (New Vegas's own answer), and crouching plays the groups' "sneak" names: the same clips
    n = 0
    for f in (Path(o.out) / "meshes" / "characters" / "_male" / "nvcombat" / "cover").glob("*/*_*/*.kf"):
        if not f.name.startswith("sneak"):
            shutil.copyfile(f, f.with_name("sneak" + f.name))
            n += 1
    print("%d crouching copies" % n)
    print("%d of %d built" % (ok, len(jobs)))
    if ok != len(jobs):
        raise SystemExit("%d clips failed" % (len(jobs) - ok))


if __name__ == "__main__":
    main()
