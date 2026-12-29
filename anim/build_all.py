"""build_all: the whole animation install step in one run, no bash (anim/INSTALLER.md, step 1).

    build_all.py --f4-data F4\\Data --nv-data NV\\Data --out OUT --havok HAVOK_DIR [--work WORK] [--pythonpath P]

From the player's own games it writes, under OUT (a folder to install as a mod, or to copy into New Vegas's Data):
    meshes\\characters\\_male\\nvcombat\\hit\\<grip>\\Hit<Part><Dir>.kf and Stagger*.kf   (third person)
    meshes\\characters\\_male\\nvcombat\\death\\Death*.kf                                         (third person)
    meshes\\characters\\_male\\nvcombat\\down\\, dodge\\, throw\\, cover\\, meshes\\AnimGroupOverride\\NVCombatF4Enemy\\  (people: enemy_set.py, cover_set.py)
    meshes\\creatures\\deathclaw\\nvcombat\\                                                      (deathclaws: claw/claw_set.py)
    NVSE\\Plugins\\NVCombatFPStagger.tsv, NVCombatFPThrow.tsv                                          (first person)
The steps are today's scripts, called in order: tp_decode.sh's extraction and decode, tp_build_hits.sh's retarget
(tp_build.py per clip), fp_decode.sh's extraction and decode, stagger_build.py, throw_build.py.

HAVOK_DIR holds HavokLib's havok_toolset (havok_toolset.exe on Windows, its upstream release) and its
havok_toolset.config (written with the defaults on first use if missing); the config's skeleton-path is set for each
decode and put back afterwards (the tool's command-line options turn its other settings off). --pythonpath: extra import folders for tp_build.py
(pyffi).
"""
import argparse
import atexit
import contextlib
import io
import json
import os
import re
import runpy
import shutil
import subprocess
import sys
import threading
import time
import traceback
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE / "claw")]
import tp_ba2  # noqa: E402
import nv_bsa  # noqa: E402

# the hit reactions and staggers of every grip (stagger.h's Grip): the folders F4 looks in, in its order (Fallout4.esm RACE
# HumanRaceSubGraphData, per weapon keyword; GripHeavy has no fourth folder there, its missing directions play the shared set's)
ANIMS = r"Meshes\Actors\Character\Animations"
TP_GRIPS = {"Pistol": ["Weapon\\Pistol", ""], "GripRifleStraight": ["Weapon\\GripRifleStraight", ""],
            "GripShoulderFired": ["Weapon\\GripShoulderFired", ""], "GripHeavy": ["Weapon\\GripHeavy", ""], "root": [""],
            "1HM": ["1HM"], "2HM": ["2HM", "1HM"], "2HMWide": ["2HMWide", "2HM", "1HM"], "H2H": ["H2H", "1HM"],
            "MT": ["MT\\Neutral", ""]}
TP_PARTS = ["Chest", "Head", "LeftArm", "RightArm"]
TP_CLIPS = ["Hit%s%s" % (p, d) for p in TP_PARTS for d in ("Front", "Left", "Back", "Right")] + \
    ["HitLeftLegFront", "HitRightLegFront"]
# HitReactionBehavior.hkx plays its clips at 1.5 (hkbClipGenerator m_playbackSpeed), all but these, at 1.0
FLINCH_SPEED = 1.5
FLINCH_AT_1 = {"HitLeftArmLeft", "HitLeftArmRight", "HitRightArmLeft", "HitRightArmRight", "HitLeftLegFront", "HitRightLegFront"}
STAGGER = ["StaggerBackSmall", "StaggerBackMedium", "StaggerBackLarge", "StaggerForwardSmall", "StaggerForwardMedium"]
# F4's death clips (anim/DEATHS.md): the ones plugin/deathanim.h plays, plus the rest of the human graph's death sets
DEATH = ["DeathChest01", "DeathChest02", "DeathChest03", "DeathChest04", "DeathBack01", "DeathBack02", "DeathHead01",
         "DeathHead02", "DeathMelee01", "DeathMelee02", "DeathMelee03", "DeathMovingForward01", "DeathMovingForward02",
         "DeathAnimShotgunChest", "DeathFallBack01", "DeathFallBack02", "DeathMiniGun01", "RaiderStumbleBackward"] + \
    ["Death%d" % i for i in range(1, 9)]
FP = r"Meshes\Actors\Character\_1stPerson"
FP_LIST = [FP + r"\CharacterAssets\skeleton.hkx"] + \
    [FP + "\\Animations\\%s\\%s.hkx" % (g, c) for g in ("Pistol", "Rifle", "Minigun")
     for c in ("WPNGrenadeThrow", "WPNMineThrow", "WPNIdleReady")] + \
    [FP + "\\Animations\\Common\\%s.hkx" % c for c in (
        "StaggerBackSmallAdd", "StaggerBackSmallAltAdd", "StaggerBackMediumAdd", "StaggerBackMediumAltAdd",
        "StaggerBackLargeAdd", "StaggerBackLargeAltAdd", "StaggerForwardSmallAdd", "StaggerForwardMediumAdd",
        "UseStimpakOnSelf", "UseStealthBoy")]


FROZEN = getattr(sys, "frozen", False)  # the Windows exe (PyInstaller): steps run as `exe --step MODULE ARGS`
FAMILIES = HERE / "f4_fp_families.tsv" if FROZEN else HERE.parent / "data" / "f4_fp_families.tsv"
JOBS = int(os.environ.get("NVC_JOBS") or max(1, min(16, (os.cpu_count() or 2) - 1)))  # clips built side by side
LOG = []  # the open log file, once main() has one
UNFINISHED = "It did NOT finish: don't install what it has made so far."
ANTIVIRUS = "If your antivirus stopped it, allow this folder and run it again."


def say(*a):
    print(*a, flush=True)
    if LOG:
        print(time.strftime("%H:%M:%S"), *a, file=LOG[0], flush=True)


def command(script, args):
    """One of the converter scripts as its own process, as it runs by hand or inside the exe."""
    if FROZEN:
        return [sys.executable, "--step", Path(script).stem, *args]
    return [sys.executable, str(HERE / script), *args]


def step(script, args, env):
    """Run one, raising on failure; its output."""
    r = subprocess.run(command(script, args), capture_output=True, text=True, errors="replace", env=env)
    if r.returncode:
        raise SystemExit("%s failed: %s" % (script, (r.stdout + r.stderr)[-600:]))
    return r.stdout


def serve():
    """A worker: one converter script after another in this process ([script, args] a line in, [code, output] a line out). Starting a
    program for each of the 5,600 clips cost more than the clips (Windows, and a virus scanner looking at every start)."""
    back, sys.stdout = sys.stdout, sys.stderr
    for line in sys.stdin:
        script, args = json.loads(line)
        said, code = io.StringIO(), 0
        with contextlib.redirect_stdout(said), contextlib.redirect_stderr(said):
            try:
                sys.argv = [script, *args]
                runpy.run_module(Path(script).stem, run_name="__main__", alter_sys=True)
            except SystemExit as e:
                code = e.code if isinstance(e.code, int) else 0 if e.code is None else 1
                if isinstance(e.code, str):
                    print(e.code)
            except Exception:
                traceback.print_exc()
                code = 1
        back.write(json.dumps([code, said.getvalue()]) + "\n")
        back.flush()


_mine, _all = threading.local(), []


@atexit.register
def _close_workers():
    for p in _all:
        with contextlib.suppress(OSError):
            p.stdin.close()
    for p in _all:
        p.wait()


def run_clip(script, args, env):
    """A step in this thread's own worker: (exit code, output)."""
    if getattr(_mine, "p", None) is None or _mine.p.poll() is not None:
        cmd = [sys.executable, "--serve"] if FROZEN else [sys.executable, str(HERE / "build_all.py"), "--serve"]
        _mine.p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, errors="replace", env=env)
        _all.append(_mine.p)
    try:
        _mine.p.stdin.write(json.dumps([script, args]) + "\n")
        _mine.p.stdin.flush()
        line = _mine.p.stdout.readline()
    except OSError:
        line = ""
    return tuple(json.loads(line)) if line else (1, "%s: the worker stopped. %s" % (script, ANTIVIRUS))


def clip(script, args, env):
    code, said = run_clip(script, args, env)
    if code:
        raise SystemExit("%s failed: %s" % (script, said[-600:]))
    return said


class F4Anims:
    def __init__(self, data):
        self.arcs = [tp_ba2.BA2(p) for p in sorted(Path(data).glob("Fallout4 - Animations*.ba2"))]
        if not self.arcs:
            raise SystemExit("no 'Fallout4 - Animations.ba2' in %s" % data)

    def read(self, name):
        for a in self.arcs:
            if name.lower() in a.by_name:
                return a.read(name)
        raise FileNotFoundError(name)


def havok_decode(havok, skeleton, folder, files, raw=False):
    """hk_to_gltf on FILES in FOLDER with the config's skeleton-path set to SKELETON (put back afterwards). RAW: additive
    clips as they are stored, for f4add.py (hk_to_gltf puts them on the reference pose with their positions wrong)."""
    exe = havok / ("havok_toolset.exe" if os.name == "nt" else "havok_toolset")
    cfg = havok / "havok_toolset.config"
    if not cfg.exists():  # the upstream release ships none: its first run with no arguments writes the defaults
        subprocess.run([str(exe)], cwd=havok, capture_output=True, timeout=120)
    keep = cfg.read_text()
    try:
        text = re.sub(r'skeleton-path="[^"]*"', lambda m: 'skeleton-path="%s"' % skeleton, keep)
        if raw:
            text, n = re.subn(r'blend-override="[^"]*"', 'blend-override="NORMAL"', text)
            if not n:
                raise SystemExit("havok_toolset.config has no blend-override")
        cfg.write_text(text)
        left = list(files)
        while left:
            # Windows takes at most 32,767 characters on a command line, and there are up to 1,000 names here
            n = 1
            while n < len(left) and sum(len(x) + 3 for x in left[:n + 1]) < 20000:
                n += 1
            now, left = left[:n], left[n:]
            for tries in range(DECODE_TRIES):
                try:
                    r = subprocess.run([str(exe), "hk_to_gltf", *now], cwd=folder, capture_output=True, text=True, errors="replace")  # its bar is in the console's own characters
                except FileNotFoundError:
                    raise SystemExit("%s is gone. %s" % (exe, ANTIVIRUS))
                if not r.returncode:
                    break
                for x in now:  # nothing of a run that crashed is used
                    (Path(folder) / x).with_suffix(".glb").unlink(missing_ok=True)
                say("(the decoder closed with an error, %#x, in %s: doing that part again, %d of %d. This is normal.)"
                    % (r.returncode & 0xffffffff, Path(folder).name, tries + 1, DECODE_TRIES))
            else:
                raise SystemExit("havok_toolset failed %d times in %s: %s" % (DECODE_TRIES, folder, r.stderr[-400:]))
        missing = [x for x in files if not (Path(folder) / x).with_suffix(".glb").exists()]
        if missing:
            raise SystemExit("Fallout 4's animations could not be read: %d of %d in %s, the first %s. A Fallout 4 newer than 1.10.163 is untried: please "
                             "report this." % (len(missing), len(files), Path(folder).name, ", ".join(missing[:5])))
    finally:
        cfg.write_text(keep)


def nv_files(nv_data, work):
    """New Vegas's skeletons and an idle as the .kf template, from the player's own archive."""
    meshes = nv_bsa.BSA(str(Path(nv_data) / "Fallout - Meshes.bsa"))
    nv = work / "nv"
    nv.mkdir(parents=True, exist_ok=True)
    (nv / "skeleton.nif").write_bytes(meshes.read(r"meshes\characters\_male\skeleton.nif"))
    (nv / "skeleton1st.nif").write_bytes(meshes.read(r"meshes\characters\_1stperson\skeleton.nif"))
    (nv / "mtidle.kf").write_bytes(meshes.read(r"meshes\characters\_male\locomotion\mtidle.kf"))
    (nv / "2hlattackright.kf").write_bytes(meshes.read(r"meshes\characters\_1stperson\2hlattackright.kf"))
    return meshes, nv


def use_clips(f4, work, out, havok, env, sk):
    """A stimpak and a Stealth Boy used, seen from outside: nvcombat\\use\\<clip>.kf (plugin/useitem.h)."""
    d, nv, to = work / "tp" / "use", work / "nv", out / "meshes" / "characters" / "_male" / "nvcombat" / "use"
    d.mkdir(parents=True, exist_ok=True)
    to.mkdir(parents=True, exist_ok=True)
    for theirs, ours in (("UseStimpackOnSelf", "UseStimpakOnSelf"), ("UseStealthBoy", "UseStealthBoy")):
        (d / (ours + ".hkx")).write_bytes(f4.read("\\".join([ANIMS, "Common", theirs + ".hkx"])))
        havok_decode(havok, sk, d, [ours + ".hkx"])
        step("tp_build.py", [str(d / (ours + ".glb")), str(to / (ours + ".kf")), "--template", str(nv / "mtidle.kf"), "--skeleton",
                             str(nv / "skeleton.nif"), "--name", "SpecialIdle_nvcUse" + ours, "--priority", "120", "--upper"], env)
    say("third person: 2 clips of using an item")


def third_person(f4, nv_data, work, out, havok, env):
    hkx = work / "tp"
    hkx.mkdir(parents=True, exist_ok=True)
    sk = hkx / "skeleton.hkx"
    sk.write_bytes(f4.read(r"Meshes\Actors\Character\CharacterAssets\skeleton.hkx"))
    groups = {}
    for g in [*TP_GRIPS, "death"]:
        od = hkx / g
        od.mkdir(exist_ok=True)
        got = []
        for c in DEATH if g == "death" else TP_CLIPS + STAGGER:
            for sub in [""] if g == "death" else TP_GRIPS[g]:
                try:
                    (od / (c + ".hkx")).write_bytes(f4.read("\\".join([ANIMS] + ([sub] if sub else []) + [c + ".hkx"])))
                    got.append(c + ".hkx")
                    break
                except FileNotFoundError:
                    pass
        havok_decode(havok, sk, od, got)
        groups[g] = got
        say("third person %s: %d clips decoded" % (g, len(got)))
    meshes, nv = nv_files(nv_data, work)
    use_clips(f4, work, out, havok, env, sk)
    # a melee weapon stays in the hands as Fallout 4's hold it (tp_build MeleeHold)
    ref = []
    for p in ("2hm", "1hm"):
        ref.append(nv / (p + "aim.kf"))
        ref[-1].write_bytes(meshes.read("meshes\\characters\\_male\\%saim.kf" % p))
    for g in ("2HMWide", "1HM"):
        (hkx / g / "idle.hkx").write_bytes(f4.read("\\".join([ANIMS, g, "idle.hkx"])))
        havok_decode(havok, sk, hkx / g, ["idle.hkx"])
        ref.append(hkx / g / "idle.glb")

    # and a gun as New Vegas holds that kind, its left hand on it (tp_build GunHold): people's and the player's own clips key the gun so
    # (enemy_set.py), and a flinch without it would leave the gun turned in the hand by as much as New Vegas's hold differs (up to 40 degrees)
    import enemy_set as es
    guns = {}
    for p, g in es.GRIPS.items():
        r = [nv / (es.GUN_HOLD[p] + ".kf"), nv / (p + "aim.kf")]
        for x in r:
            x.write_bytes(meshes.read("meshes\\characters\\_male\\" + x.name))
        ready = ["wpnidleready", "wpnidlesighted"]
        for c in ready:
            for sub in TP_GRIPS[g]:
                try:
                    (hkx / g / (c + ".hkx")).write_bytes(f4.read("\\".join([ANIMS] + ([sub] if sub else []) + [c + ".hkx"])))
                    break
                except FileNotFoundError:
                    pass
        havok_decode(havok, sk, hkx / g, [c + ".hkx" for c in ready])
        guns[g] = ["--gun-align"] + [str(x) for x in r + [hkx / g / (c + ".glb") for c in ready]]

    def hold(g):
        if g in guns:
            return guns[g]
        kind = {"1HM": "one", "2HM": "two", "2HMWide": "two", "H2H": "bare", "MT": "bare"}.get(g)
        return ["--hold", kind] + [str(x) for x in ref] if kind else []
    dest = out / "meshes" / "characters" / "_male" / "nvcombat" / "hit"
    jobs = []
    for g, got in groups.items():
        # death clips go to nvcombat\\death\\<clip>.kf (plugin/hitreact.h Warm, deathanim.h)
        gd = dest.parent / "death" if g == "death" else dest / g
        gd.mkdir(parents=True, exist_ok=True)
        for h in got:
            c = h[:-4]
            scale = 1.0 if g == "death" or c in STAGGER or c in FLINCH_AT_1 else 1.0 / FLINCH_SPEED
            jobs.append([str(hkx / g / (c + ".glb")), str(gd / (c + ".kf")), "--template", str(nv / "mtidle.kf"),
                         "--skeleton", str(nv / "skeleton.nif"), "--name", ("SpecialIdle_nvcDeath" if g == "death" else "SpecialIdle_nvcHit") + c,
                         # a death over a fall (122, enemy_set.py), both over whatever he was at: of two clips with one priority New Vegas shows the half
                         "--priority", "124" if g == "death" else "120", "--time-scale", "%.9f" % scale, "--hkx", str(hkx / g / h)] + hold(g))
    with ThreadPoolExecutor(JOBS) as ex:
        n = len(list(ex.map(lambda j: clip("tp_build.py", j, env), jobs)))
    # each clip's root motion, which dodge.h moves the person along
    say("third person: " + step("clip_tracks.py", [str(out)], env).strip())
    total = sum(1 for _ in dest.parent.rglob("*.kf"))
    say("third person: %d clips built, %d installed" % (n, total))


def first_person(f4, work, out, havok, env):
    fp = work / "fp"
    fp.mkdir(parents=True, exist_ok=True)
    names = []
    families = FAMILIES
    throws = [FP + "\\Animations\\%s\\%s.hkx" % (g, c) for g in sorted(family_folders(families) - {"Pistol", "Rifle", "Minigun"})
              for c in ("WPNGrenadeThrow", "WPNMineThrow")]
    for n in FP_LIST + throws:
        parts = n.split("\\")
        name = (parts[-2] + "__" + parts[-1]).lower()
        try:
            (fp / name).write_bytes(f4.read(n))
        except FileNotFoundError:
            if n in FP_LIST:
                raise
            continue
        names.append(name)
    havok_decode(havok, fp / "characterassets__skeleton.hkx", fp, names)
    plug = out / "NVSE" / "Plugins"
    plug.mkdir(parents=True, exist_ok=True)
    for script, tsv in (("stagger_build.py", "NVCombatFPStagger.tsv"), ("throw_build.py", "NVCombatFPThrow.tsv")):
        step(script, [str(fp), str(plug / tsv)] + ([str(families)] if script == "throw_build.py" else []), env)
        say("first person: %s" % tsv)
    say("first person: " + step("use_build.py", [str(fp), str(work / "nv" / "skeleton1st.nif"), str(plug / "NVCombatFPUse.tsv"), "--grip",
                                                     str(work / "nv" / "2hlattackright.kf")], env).strip())
    pose_table(f4, work, plug / "NVCombatFPPose.tsv", havok, fp / "characterassets__skeleton.hkx", env)


def melee_first_person(f4, nv_data, work, out, havok, env):
    """The player's own swings and melee staggers in first person (fp_melee.py)."""
    import fp_melee
    d, nv, names = work / "fpm" / "f4", work / "fpm" / "nv", []
    d.mkdir(parents=True, exist_ok=True)
    nv.mkdir(parents=True, exist_ok=True)
    (d / "skeleton.hkx").write_bytes(f4.read(FP + "\\CharacterAssets\\skeleton.hkx"))
    for g in sorted({f for k in fp_melee.KINDS.values() for f in k[1]}):
        for c in fp_melee.CLIPS:
            try:
                (d / ("%s__%s.hkx" % (g, c))).write_bytes(f4.read(FP + "\\Animations\\%s\\%s.hkx" % (g, c)))
            except FileNotFoundError:
                continue
            names.append("%s__%s.hkx" % (g, c))
    havok_decode(havok, d / "skeleton.hkx", d, names)
    meshes = nv_bsa.BSA(str(Path(nv_data) / "Fallout - Meshes.bsa"))
    for n in meshes.files:
        k = n.replace("\\", "/").lower()
        if k == "meshes/characters/_1stperson/skeleton.nif" or re.fullmatch(r"meshes/characters/_1stperson/(1hm|2hm|h2h)[^/]*\.kf", k):
            (nv / k.rsplit("/", 1)[1]).write_bytes(meshes.read(n))
    say(step("fp_melee.py", [str(d), str(nv), str(out)], env).strip().splitlines()[-1])


def family_folders(families):
    out = set()
    for l in open(families):
        c = l.rstrip("\n").split("\t")
        if not l.startswith("#") and c[0] != "class" and len(c) >= 4 and c[3]:
            out |= {x.split("\\")[-1] for x in c[3].split(",")}
    return out


def pose_table(f4, work, out, havok, skeleton, env):
    """Every weapon class's first-person poses (fp_pose_build.py): its folders' clips, additive ones as they are stored."""
    import fp_pose_build as fb
    from f4add import hint
    d = work / "fppose"
    d.mkdir(parents=True, exist_ok=True)
    families = FAMILIES
    folders = {"Common"} | family_folders(families)
    plain, raw = [], []
    for g in sorted(folders):
        for n in fb.PLAIN + fb.ADD + fb.COMMON:
            for path in ((r"%s\WPN%s.hkx" % (g, n)), (r"%s\%s.hkx" % (g, n))):
                try:
                    data = f4.read("Meshes\\Actors\\Character\\_1stPerson\\Animations\\" + path)
                except FileNotFoundError:
                    continue
                p = d / ("%s__%s.hkx" % (g, n))
                p.write_bytes(data)
                (raw if hint(p) else plain).append(p.name)
                break
    havok_decode(havok, skeleton, d, plain)
    havok_decode(havok, skeleton, d, raw, raw=True)
    say("first person: " + step("fp_pose_build.py", [str(d), str(families), str(out)], env).strip().splitlines()[-1])


def people_sets(a, work, out, havok, env):
    """Enemies' everyday clips, being down on both legs, dodges, throws (enemy_set.py) and cover (cover_set.py)."""
    env = dict(env, HAVOK=str(havok))
    common = ["--skeleton", str(work / "nv" / "skeleton.nif"), "--f4-skeleton", str(work / "tp" / "skeleton.hkx")]
    for script, what in (("enemy_set.py", "enemies, down, dodges, throws"), ("cover_set.py", "cover"), ("player_set.py", "the player from outside")):
        text = step(script, [str(a.f4_data), str(a.nv_data), str(work / "sets"), str(out), "--jobs", str(JOBS), *common], env)
        say("%s: %s" % (what, [l for l in text.splitlines() if " built" in l][-1]))


def deathclaws(f4, a, work, out, havok, env):
    """Fallout 4's deathclaw clips on New Vegas's deathclaw (claw/claw_set.py)."""
    cw = work / "claw"
    n4 = nn = 0
    for arc in f4.arcs:
        for e in arc.entries:
            n = e.name.replace("\\", "/")
            if n.lower().startswith("meshes/actors/deathclaw/") and n.lower().endswith(".hkx"):
                p = cw / "f4" / "Meshes/Actors/Deathclaw" / n[len("meshes/actors/deathclaw/"):]
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(arc.read(e.name))
                n4 += 1
    meshes = nv_bsa.BSA(str(Path(a.nv_data) / "Fallout - Meshes.bsa"))
    for n in meshes.files:
        k = n.replace("\\", "/").lower()
        if k.startswith("meshes/creatures/deathclaw/") and k.endswith((".kf", ".nif")):
            p = cw / "nv" / "Fallout_-_Meshes" / k
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(meshes.read(n))
            nn += 1
    base = cw / "f4" / "Meshes/Actors/Deathclaw"
    for d in sorted({p.parent for p in (base / "Animations").rglob("*.hkx")}):
        havok_decode(havok, base / "CharacterAssets" / "skeleton.hkx", d, [p.name for p in sorted(d.glob("*.hkx"))])
    text = step("claw/claw_set.py", [str(out)], dict(env, CLAW=str(cw)))
    say("deathclaws: %s (from %d files of Fallout 4 and %d of New Vegas)" % (text.strip().splitlines()[-1], n4, nn))


VERSION = "0.1.0"
NEED_FREE = 5 << 30
# On real Windows havok_toolset crashes while it closes (its own threads: SIGABRT 22, 0xc0000005, 0xc0000374) in 2 of 100 runs on one file and 6 of
# 100 on 23 files with the PC busy; all 496 runs measured on 28 Dec 2026 had written the same complete files. Never seen under Wine. A run that
# fails is done again from nothing.
DECODE_TRIES = 8
F4_NEED = "Fallout4 - Animations.ba2"
NV_NEED = "Fallout - Meshes.bsa"


def steam_libraries():
    """Steam's library folders (each holding steamapps\\common), from the registry and libraryfolders.vdf."""
    roots = []
    try:
        import winreg
        for hive, key, val in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"),
                               (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath")):
            try:
                with winreg.OpenKey(hive, key) as k:
                    roots.append(Path(winreg.QueryValueEx(k, val)[0]))
            except OSError:
                pass
    except ImportError:
        pass
    libs = []
    for r in roots:
        libs.append(r)
        vdf = r / "steamapps" / "libraryfolders.vdf"
        if vdf.exists():
            for m in re.finditer(r'"path"\s+"([^"]+)"', vdf.read_text(errors="replace")):
                libs.append(Path(m.group(1).replace("\\\\", "\\")))
    return libs


def find_data(name, need):
    """A game's Data folder: Bethesda's registry key, then GOG's (New Vegas), then each Steam library."""
    cands = []
    try:
        import winreg
        keys = {"f4": [r"SOFTWARE\WOW6432Node\Bethesda Softworks\Fallout4"],
                "nv": [r"SOFTWARE\WOW6432Node\Bethesda Softworks\FalloutNV",
                       r"SOFTWARE\WOW6432Node\GOG.com\Games\1454587428"]}[name]
        for key in keys:
            for val in ("Installed Path", "path"):
                try:
                    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key) as k:
                        cands.append(Path(winreg.QueryValueEx(k, val)[0]))
                except OSError:
                    pass
    except ImportError:
        pass
    folder = {"f4": "Fallout 4", "nv": "Fallout New Vegas"}[name]
    cands += [lib / "steamapps" / "common" / folder for lib in steam_libraries()]
    for c in cands:
        if (c / "Data" / need).exists():
            return c / "Data"
    return None


def main():
    if sys.argv[1:] == ["--serve"]:
        return serve()
    if len(sys.argv) > 2 and sys.argv[1] == "--step":  # the exe running one converter script (step())
        sys.argv = [sys.argv[2] + ".py", *sys.argv[3:]]
        runpy.run_module(sys.argv[0][:-3], run_name="__main__", alter_sys=True)
        return
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--f4-data", help="Fallout 4's Data folder (found by itself on Windows)")
    ap.add_argument("--nv-data", help="New Vegas's Data folder (found by itself on Windows)")
    ap.add_argument("--out", help="where to write the files (default: 'NV Combat Animations' next to the exe)")
    ap.add_argument("--havok", required=not FROZEN,
                    default=str(Path(sys.executable).parent / "havok") if FROZEN else None)
    ap.add_argument("--work")
    ap.add_argument("--first-person", action="store_true", help="only the first-person tables and the item clips")
    ap.add_argument("--pythonpath", action="append", default=[])
    a = ap.parse_args()
    if not a.out:
        base = Path(sys.executable).parent if FROZEN else Path.cwd()
        a.out = str(base / "NV Combat Animations")
    out = Path(a.out)
    try:
        out.mkdir(parents=True, exist_ok=True)
        LOG.append(open(out.parent / (out.name + ".log"), "w", encoding="utf-8", errors="replace"))
    except PermissionError:
        raise SystemExit("Windows doesn't let this program write to %s. Move its folder out of Program Files, to C:\\Mods for one, and run it again." % out.parent)
    say("NV Combat animation builder %s, %d at a time" % (VERSION, JOBS))
    a.f4_data = a.f4_data or find_data("f4", F4_NEED)
    a.nv_data = a.nv_data or find_data("nv", NV_NEED)
    for game, d, need in (("Fallout 4", a.f4_data, F4_NEED), ("New Vegas", a.nv_data, NV_NEED)):
        if not d or not (Path(d) / need).exists():
            raise SystemExit("%s not found%s. Run this again with --%s-data \"...\\Data\" (the folder holding %s)."
                             % (game, " at %s" % d if d else "", "f4" if game == "Fallout 4" else "nv", need))
        say("%s: %s" % (game, d))
    if FROZEN and not (Path(a.havok) / "havok_toolset.exe").exists():
        raise SystemExit("%s is missing. Unpack the whole zip into a folder of its own. %s" % (Path(a.havok) / "havok_toolset.exe", ANTIVIRUS))
    sys.path += a.pythonpath
    work = Path(a.work) if a.work else out.parent / (out.name + ".work")
    if not a.work:
        shutil.rmtree(work, ignore_errors=True)  # what a run that failed left: nothing of it is used again
    if shutil.disk_usage(out).free < NEED_FREE:
        raise SystemExit("not enough free space at %s: this needs about %d GB while it runs." % (out, NEED_FREE >> 30))
    say("into %s" % out)
    say("This takes a while (half an hour to an hour on most PCs). Leave this window open until it says done.")
    paths = [str(HERE), str(HERE / "claw"), *a.pythonpath]
    # PYTHONHASHSEED: tp_build's string table follows a set's order, so without a fixed seed each run writes the same
    # clip with its bone names in another order (same keys, other bytes)
    env = dict(os.environ, PYTHONPATH=os.pathsep.join(paths + [os.environ.get("PYTHONPATH", "")]), PYTHONHASHSEED="0",
               OPENBLAS_NUM_THREADS="1", OMP_NUM_THREADS="1")  # clips run side by side: one thread each
    f4 = F4Anims(a.f4_data)
    if a.first_person:
        nv_files(a.nv_data, work)
        sk = work / "tp" / "skeleton.hkx"
        sk.parent.mkdir(parents=True, exist_ok=True)
        sk.write_bytes(f4.read(r"Meshes\Actors\Character\CharacterAssets\skeleton.hkx"))
        use_clips(f4, work, out, Path(a.havok), env, sk)
        first_person(f4, work, out, Path(a.havok), env)
        melee_first_person(f4, a.nv_data, work, out, Path(a.havok), env)
        shutil.rmtree(work, ignore_errors=True)
        return
    third_person(f4, a.nv_data, work, out, Path(a.havok), env)
    first_person(f4, work, out, Path(a.havok), env)
    melee_first_person(f4, a.nv_data, work, out, Path(a.havok), env)
    people_sets(a, work, out, Path(a.havok), env)
    say(step("shake_keys.py", [str(a.f4_data), str(out / "NVSE" / "Plugins" / "NVCombatShake.tsv")], env).strip())
    say(step("blend_keys.py", [str(out)], env).strip())
    deathclaws(f4, a, work, out, Path(a.havok), env)
    shutil.rmtree(work, ignore_errors=True)
    say("done: %s" % out)
    say("Install that folder as a mod in your mod manager, or copy what's in it into New Vegas's Data folder.")


def pause(text):
    with contextlib.suppress(EOFError):  # started without a keyboard
        input(text)


if __name__ == "__main__":
    for x in (sys.stdout, sys.stderr):
        x.reconfigure(errors="replace")
    plain = FROZEN and len(sys.argv) == 1  # double-clicked: keep the window open to read the result
    try:
        main()
    except SystemExit as e:
        if e.code not in (None, 0):
            say(e.code if isinstance(e.code, str) else "failed (%s)" % e.code)
            say(UNFINISHED)
            if plain:
                pause("Press Enter to close.")
            sys.exit(1)
    except Exception:
        say(traceback.format_exc())
        say(UNFINISHED)
        if plain:
            pause("Something went wrong. Press Enter to close.")
        sys.exit(1)
    if plain:
        pause("Press Enter to close.")
