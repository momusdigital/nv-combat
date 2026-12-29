#!/usr/bin/env python3
"""player_set.py: the player's own body, seen from outside, with Fallout 4's clips (26 Dec 2026).

    player_set.py F4_DATA NV_DATA WORK OUT [--only 1hp,2hr,...] [--sets body,sights,relaxed,sprint,limp,melee,land,jump] [--jobs 8]

Made like the enemies' (enemy_set.py), from the folders Fallout 4 gives the player (Weapon\\<grip>\\Player, then <grip>, Player and the
shared set) and at the speeds plugin/movement.h moves the player by. All of it goes under characters\\_male\\nvcombat\\player\\, which nothing
plays by itself: plugin/playeranim.h gives the player the folders that fit the moment.
    body, bat        the stance, the aim, shots, walks, runs, turns, sneaking, jumps (bat: 2hm for the weapons bat_weapons.py names)
    sights           the gun at the eye: the aim and the shots while the player aims
    relaxed          the gun held low after a while without a shot
    sprint, bat_sprint, limp_left, limp_right, bat_limp_left, bat_limp_right
    melee\\<kind>, melee\\<kind>_sprint    the swings of anim/fp_melee.py from outside, their keys at the first-person clips' times
    land\\<grip>      a hard landing
New Vegas's own stay: reloads, drawing, holstering and switching (the creator's word, 26 Dec), its special and directional blows, blocking."""
import argparse
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import enemy_set as es  # noqa: E402

SETS = "body,sights,relaxed,sprint,limp,melee,land,jump"
SPRINT = 500.0
# plugin/movement.h's tables (Fallout4.esm MOVT): walk, run, run backward
GUN, BIG, SHOULDER = es.speeds(100.76, 359.54, 270.0), es.speeds(100.76, 300.0, 270.0), es.speeds(100.76, 330.0, 270.0)
MELEE, SNEAK = es.speeds(90.0, 350.87, 235.71), es.speeds(90.0, 205.0, 205.0)
SPEED = {"1hp": GUN, "2hr": GUN, "2ha": GUN, "2hh": BIG, "2hl": SHOULDER}
SNEAK_GUN = {"forward": "sneakwpnwalkforwardready", "backward": "sneakwpnwalkbackwardready", "left": "sneakwpnwalkleftready",
             "right": "sneakwpnwalkrightready", "fastforward": "sneakwpnrunforwardready", "fastbackward": "sneakwpnrunbackpedalready",
             "fastleft": "sneakwpnrunleftready", "fastright": "sneakwpnrunrightready"}
SNEAK_MELEE = {g: "sneak" + c for g, c in es.MELEE_LOCO.items()}
SPECIAL = ("equip", "unequip", "holster")
# the melee kinds of fp_melee.py: New Vegas's type, Fallout 4's folders from outside, how the hands hold it
KINDS = {"1hm": ("1hm", ["1HM"], "one"), "short": ("1hm", ["1HMShort", "1HM"], "one"), "2hm": ("2hm", ["2HMWide", "2HM"], "two"),
         "bat": ("2hm", ["2HM"], "two"), "h2h": ("h2h", ["H2H"], "bare"), "fist": ("h2h", ["PowerFist", "H2H"], "bare"),
         "claw": ("h2h", ["DeathClawGauntlet", "H2H"], "bare")}
FP_FOLDER = {"1hm": "1HM", "short": "1HMShort", "2hm": "2HMWide", "bat": "2HM", "h2h": "H2H", "fist": "PowerFist", "claw": "DeathClawGauntlet"}
RIGHT, LEFT = ["attackright", "attack3", "attack5", "attack7"], ["attackleft", "attack4", "attack6", "attack8"]
HOLD = {"1HMShort": "one", "PowerFist": "bare", "DeathClawGauntlet": "bare"}


def hold_args(glb, out, base=es.hold_args):
    f = glb.parent.name.split("_")[0]
    return ["--hold", HOLD[f]] + [str(x) for x in es.HOLD_REF] if f in HOLD else base(glb, out)


class Player:
    def __init__(self, src, out):
        self.src, self.root, self.jobs, self.keys = src, Path(out) / "meshes" / "characters" / "_male" / "nvcombat" / "player", [], {}
        self.joins = {}

    def gun(self, p, clip):
        f = "" if es.GRIPS[p] == "root" else "Weapon\\" + es.GRIPS[p]
        s = self.src
        return (s.f4_clip((f + "\\" if f else "") + "Player", clip, f, root=False) or s.f4_clip("Player", clip, root=True))

    def melee(self, folders, clip):
        f, todo = None, list(folders)
        while todo:
            f = todo.pop(0)
            hkx = self.src.f4_clip(f, clip, root=False)
            if hkx:
                return hkx
            if not todo and f in es.MELEE_NEXT:
                todo.append(es.MELEE_NEXT[f])
        return None

    def template(self, q, g, sneak=False):
        s = "sneak" if sneak else ""
        return self.src.nv_kf(s + q + g) or (self.src.nv_kf(s + "mt" + g) if g == "idle" or g in es.LOCO or g.startswith(("turn", "jump")) else None)

    def add(self, folder, name, hkx, tpl, args):
        if hkx and tpl:
            self.jobs.append((self.root / folder / (name + ".kf"), hkx.with_suffix(".glb"), hkx, tpl, ["--keep"] + args))

    def options(self, q, o, sneak=""):
        a = []
        if o.get("length"):
            a += ["--match-length"]
        if o.get("speed"):
            a += ["--speed", "%.1f" % o["speed"]]
        if "delta" in o:
            x, y = (self.src.nv_kf(sneak + q + v) for v in o["delta"])
            if x and y:
                a += ["--pitch-from", str(x), str(y)]
        return a

    # ---- guns
    def gun_body(self, p):
        for g, clip, o in es.groups(p):
            if g in SPECIAL:
                continue
            if g in SPEED[p]:
                o = {"speed": SPEED[p][g]}
            self.add("body", p + g, self.gun(p, clip), self.template(p, g), self.options(p, o))
            # sneaking: Fallout 4's own clips for the same groups (it has no sighted ones: the plain ones)
            if g.startswith(("turn", "attackspin")):
                continue
            c = SNEAK_GUN.get(g) or {"wpnidleready": "sneakwpnidleready", "wpnidlesighted": "sneakwpnidleready", "wpnfiresingleready": "sneakwpnfiresingleready",
                                     "wpnfiresinglesighted": "sneakwpnfiresingleready"}.get(clip, "sneakwpnfireautoready")
            if g in SNEAK:
                o = {"speed": SNEAK[g]}
            self.add("body", "sneak" + p + g, self.gun(p, c), self.template(p, g, True), self.options(p, o, "sneak"))

    def gun_sights(self, p):
        """The groups without sights, with Fallout 4's sighted clips: New Vegas plays those from outside, aiming or not."""
        for g, clip, o in es.groups(p):
            if "sighted" in clip and g.startswith(("aimis", "attack")) and "is" in g:
                plain = g.replace("is", "", 1)
                if "delta" in o:
                    o = dict(o, delta=tuple(x.replace("is", "") for x in o["delta"]))
                self.add("sights", p + plain, self.gun(p, clip), self.template(p, plain), self.options(p, o))
        self.add("sights", p + "idle", self.gun(p, "wpnidlesighted"), self.template(p, "idle"), [])

    def gun_relaxed(self, p):
        for g, clip, o in es.relaxed_groups():
            if g in SPEED[p]:
                o = {"speed": SPEED[p][g]}
            self.add("relaxed", p + g, self.gun(p, clip), self.template(p, g), self.options(p, o))

    # ---- melee weapons and bare hands
    def melee_body(self, p):
        q, own, folder = es.nvp(p), "bat" if p == "bat" else "body", [es.MELEE_SET[p]]
        for g, clip, o in es.melee_standing(q, lambda n: self.src.nv_kf(n) is not None):
            if g in SPECIAL or g.startswith("attack") or g == "recoil":
                continue
            if g in MELEE:
                o = {"speed": MELEE[g]}
            self.add(own, q + g, self.melee(folder, clip), self.template(q, g), self.options(q, o))
            if g.startswith("turn"):
                continue
            c = SNEAK_MELEE.get(g, "sneakidle")
            if g in SNEAK:
                o = {"speed": SNEAK[g]}
            self.add(own, "sneak" + q + g, self.melee(folder, c), self.template(q, g, True), self.options(q, o, "sneak"))

    def melee_blows(self, kind):
        import fp_melee
        import tp_hkxref
        q, folders, _ = KINDS[kind]
        for sprint in (False, True):
            for groups, c3, c1 in ((RIGHT, "attackstandinga", "AttackA"), (LEFT, "attackstandingb", "AttackB"), (["attackpower"], "attackstandingpower", "AttackPowerStanding")):
                if sprint:
                    c3, c1 = "attacksprinting", "AttackSprinting"
                hkx, fp = self.melee(folders, c3), self.first_person(kind, c1)
                if not hkx or not fp:
                    continue
                ev, nxt = fp_melee.f4_marks(fp)
                stop = max(tp_hkxref.events(str(hkx)).get("attackStop", 0.0), nxt)
                for g in groups:
                    for v in ("", "_a", "_b"):
                        out = "melee/" + kind + ("_sprint" if sprint else "")
                        tpl = self.src.nv_kf(q + g + v)
                        if tpl:
                            self.add(out, q + g + v, hkx, tpl, ["--stop", "%.4f" % stop])
                            self.keys[self.jobs[-1][0]] = (tpl, ev, nxt)
                            for d in ("up", "down"):  # New Vegas's own difference for a blow aimed high or low
                                t2, a, b = self.src.nv_kf(q + g + d + v), self.src.nv_kf(q + "aim"), self.src.nv_kf(q + "aim" + d)
                                if t2 and a and b:
                                    self.add(out, q + g + d + v, hkx, t2, ["--stop", "%.4f" % stop, "--pitch-from", str(a), str(b)])
                                    self.keys[self.jobs[-1][0]] = (t2, ev, nxt)
        self.add("melee/" + kind, q + "recoil", self.melee(folders, "recoilright"), self.src.nv_kf(q + "recoil"), [])

    def first_person(self, kind, clip):
        d = self.src.work / "f4fp"
        d.mkdir(parents=True, exist_ok=True)
        for f in (FP_FOLDER[kind], "H2H" if KINDS[kind][0] == "h2h" else "1HM"):
            p = d / ("%s__%s.hkx" % (f, clip))
            b = None if p.exists() else self.src.f4_read(r"Meshes\Actors\Character\_1stPerson\Animations\%s\%s.hkx" % (f, clip))
            if b:
                p.write_bytes(b)
            if p.exists():
                return p
        return None

    # ---- both
    def sprint(self, p):
        q = es.nvp(p)
        hkx = self.gun(p, "wpnsprint") if p in es.GRIPS else self.melee([es.MELEE_SET[p]], "sprintforward")
        self.add("bat_sprint" if p == "bat" else "sprint", q + "fastforward", hkx, self.template(q, "fastforward"), ["--speed", "%.1f" % SPRINT])

    def limp(self, p):
        """As the enemies' (enemy_set.py), at the player's speeds. A crippled leg halves the input (0x140f44b50, movement.h): full stick is
        Fallout 4's walking speed, so New Vegas's fast groups get the limping walk too."""
        melee, q = p in es.MELEE_SET, es.nvp(p)
        f0 = es.MELEE_SET[p] if melee else "Weapon\\" + ("Rifle" if es.GRIPS[p] == "root" else es.GRIPS[p])
        for side in ("Left", "Right"):
            loco = es.MELEE_LOCO if melee else es.LOCO
            for g in loco:
                slow = g.replace("fast", "")
                clip, f, hkx = loco[slow], f0, None
                while hkx is None and f:
                    hkx = self.src.f4_clip(f + "\\Injured\\" + side, clip, root=False)
                    f = es.MELEE_NEXT.get(f) if melee else "Weapon\\Rifle" if f != "Weapon\\Rifle" else None
                speed = (MELEE if melee else SPEED[p])[slow]
                self.add(("bat_" if p == "bat" else "") + "limp_" + side.lower(), q + g, hkx, self.template(q, g), ["--speed", "%.1f" % speed])

    def jump(self, p):
        """New Vegas has two groups for a jump, in the air and coming down: Fallout 4's take-off with its fall after it (join), then its landing.
        Both the same way whichever direction the player moves in, as Fallout 4 has them."""
        melee, q, own = p in es.MELEE_SET, es.nvp(p), "bat" if p == "bat" else "body"
        for d in ("", "forward", "backward", "left", "right"):
            f4 = "jumprun" if d else "jumpinplace"
            up, fall, land = (self.melee([es.MELEE_SET[p]], c) if melee else self.gun(p, "wpn" + c) for c in (f4, f4 + "fall", f4 + "land"))
            for s in ("", "sneak"):
                t1, t2 = (self.template(q, g + d, bool(s)) or self.template(q, g + d) for g in ("jumploop", "jumpland"))
                self.add(own, s + q + "jumpland" + d, land, t2, [])
                self.add("_fall", own + s + q + d, fall, t1, [])
                self.add(own, s + q + "jumploop" + d, up, t1, [])
                if fall and up and t1:
                    self.joins[self.jobs[-1][0]] = self.jobs[-2][0]

    def land(self, p):
        grip = es.MELEE_SET[p] if p in es.MELEE_SET else es.GRIPS[p]
        for clip, wpn in (("JumpImpactLand", "wpnjumpimpactland"), ("JumpRunImpactLand", "wpnjumprunimpactland")):
            hkx = self.melee([es.MELEE_SET[p]], clip.lower()) if p in es.MELEE_SET else self.gun(p, wpn)
            if hkx:
                self.jobs.append((self.root / "land" / grip / (clip + ".kf"), hkx.with_suffix(".glb"), hkx, self.src.nv_kf("mtidle"),
                                  ["--name", "SpecialIdle_nvcPlayer%s%s" % (clip, grip), "--priority", "120", "--in-place"]))


AIR, BRIDGE = 3.5, 0.12  # seconds in the air a clip covers; the move into the fall's first pose, and from its last (it is no loop)


def join(out, fall):
    """The falling clip after the take-off, again and again up to AIR. Bip01 stays where it starts, as in New Vegas's clips: the jump moves him."""
    from pyffi.formats.nif import NifFormat
    import tp_build as tb

    def load(p):
        d = NifFormat.Data()
        with open(p, "rb") as f:
            d.read(f)
        return d

    def keys(ip):
        d, q, t = ip.data, ip.rotation, ip.translation
        r = [(k.time, (k.value.w, k.value.x, k.value.y, k.value.z)) for k in d.quaternion_keys] if d and d.num_rotation_keys else [(0.0, (q.w, q.x, q.y, q.z))]
        v = [(k.time, (k.value.x, k.value.y, k.value.z)) for k in d.translations.keys] if d and d.translations.num_keys else [(0.0, (t.x, t.y, t.z))]
        return r, v

    def then(a, b, T, L):
        """keys a up to T, then b (L long) after the bridge, repeated"""
        if abs(a[0][1][0]) > 1e30 or abs(b[0][1][0]) > 1e30 or (len(a) == 1 and len(b) == 1 and max(abs(x - y) for x, y in zip(a[0][1], b[0][1])) < 1e-4):
            return a
        o = a + ([(T, a[-1][1])] if a[-1][0] < T - 1e-4 else [])
        n = 0
        while T + n * L < AIR:
            for t, v in b if len(b) > 1 else [(BRIDGE, b[0][1])]:
                if BRIDGE <= t <= L:
                    if len(v) == 4 and sum(x * y for x, y in zip(v, o[-1][1])) < 0:
                        v = tuple(-x for x in v)
                    o.append((T + n * L + t, v))
            n += 1
        return o
    d, f = load(out), load(fall).roots[0]
    s = d.roots[0]
    T, L = s.stop_time, f.stop_time - 0.07  # without its last two frames: the heavy grip's forearm turns 120 degrees in one of them
    other = {tb.block_name(b): b.interpolator for b in f.controlled_blocks}
    for b in s.controlled_blocks:
        n = tb.block_name(b)
        if n not in other:
            continue
        (r, v), (r2, v2) = keys(b.interpolator), keys(other[n])
        r, v, ip = then(r, r2, T, L), then(v, v2, T, L), b.interpolator
        if n in ("Bip01", b"Bip01"):
            v = [(t, v[0][1]) for t, _ in v]
        if len(r) > 1:
            ip.data.rotation_type, ip.data.num_rotation_keys = 1, len(r)
            ip.data.quaternion_keys.update_size()
            for k, (t, q) in zip(ip.data.quaternion_keys, r):
                k.time = t
                k.value.w, k.value.x, k.value.y, k.value.z = q
        if len(v) > 1:
            ip.data.translations.num_keys, ip.data.translations.interpolation = len(v), 1
            ip.data.translations.keys.update_size()
            for k, (t, x) in zip(ip.data.translations.keys, v):
                k.time = t
                k.value.x, k.value.y, k.value.z = x
    n = 1
    while T + n * L < AIR:
        n += 1
    s.stop_time = T + n * L
    s.text_keys.text_keys[len(s.text_keys.text_keys) - 1].time = s.stop_time
    with open(out, "wb") as h:
        d.write(h)


def set_keys(out, tpl, ev, nxt):
    """The blow's marks at the first-person clip's times (the two games run both views at once): from New Vegas's own keys, unmoved."""
    import fp_melee
    from pyffi.formats.nif import NifFormat

    def load(p):
        d = NifFormat.Data()
        with open(p, "rb") as f:
            d.read(f)
        return d
    own, d = load(tpl).roots[0], load(out)
    s = d.roots[0]
    rows = fp_melee.blow_keys(ev, nxt)([(k.time, bytes(k.value)) for k in own.text_keys.text_keys], own.stop_time, s.stop_time)
    rows.sort(key=lambda r: r[0])
    tk = s.text_keys
    tk.num_text_keys = len(rows)
    tk.text_keys.update_size()
    for k, (t, v) in zip(tk.text_keys, rows):
        k.time, k.value = t, v
    with open(out, "wb") as f:
        d.write(f)


def main():
    ap = argparse.ArgumentParser()
    for a in ("f4_data", "nv_data", "work", "out"):
        ap.add_argument(a)
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--only", default=",".join(list(es.GRIPS) + list(es.MELEE_SET)))
    ap.add_argument("--sets", default=SETS)
    ap.add_argument("--skeleton", default=str(Path.home() / "nvc-anim" / "nv" / "skeleton.nif"))
    ap.add_argument("--f4-skeleton", default=str(Path.home() / "nvc-anim" / "hkx" / "skeleton.hkx"))
    o = ap.parse_args()
    es.OUT, es.hold_args = o.out, hold_args
    src = es.Sources(o.f4_data, o.nv_data, o.work)
    P, only, sets = Player(src, o.out), o.only.split(","), o.sets.split(",")
    for p in only:
        gun = p in es.GRIPS
        if "body" in sets:
            P.gun_body(p) if gun else P.melee_body(p)
        for s, f in (("sights", P.gun_sights), ("relaxed", P.gun_relaxed)):
            if gun and s in sets:
                f(p)
        for s, f in (("sprint", P.sprint), ("limp", P.limp), ("land", P.land), ("jump", P.jump)):
            if s in sets:
                f(p)
    if "melee" in sets:
        for k, (q, _, _) in KINDS.items():
            if (k if k in es.MELEE_SET else q) in only:
                P.melee_blows(k)
    es.references(src)
    es.decode(o.work, o.f4_skeleton)
    missing = sorted({j[1].name for j in P.jobs if not j[1].exists()})
    if missing:
        print("not decoded:", " ".join(missing))
    jobs = [j for j in P.jobs if j[1].exists()]
    for out in P.joins:
        out.unlink(missing_ok=True)  # joined once only
    # the same clip on the same frame, asked for twice (a blow's _a and _b, a plain and a sighted shot while sneaking): made once
    first, twins = {}, []
    for j in jobs:
        k = (str(j[2]), str(j[3]), tuple(j[4]))
        if k in first:
            twins.append((first[k], j[0]))
        else:
            first[k] = j[0]
    ok = 0
    with ThreadPoolExecutor(o.jobs) as ex:
        todo = [j for j in jobs if first[(str(j[2]), str(j[3]), tuple(j[4]))] == j[0]]
        for out, good, last in ex.map(lambda j: es.run(j, o.skeleton), todo):
            ok += good
            if not good:
                print("FAILED", out.name, last)
    for a, b in twins:
        b.parent.mkdir(parents=True, exist_ok=True)
        if a.exists():
            shutil.copyfile(a, b)
            ok += 1
    for out, (tpl, ev, nxt) in P.keys.items():
        if out.exists():
            set_keys(out, tpl, ev, nxt)
    for out, fall in P.joins.items():
        if out.exists() and fall.exists():
            join(out, fall)
    shutil.rmtree(P.root / "_fall", ignore_errors=True)
    print("the player: %d of %d built" % (ok, len(jobs)))
    if ok != len(jobs):
        raise SystemExit("%d clips failed" % (len(jobs) - ok))


if __name__ == "__main__":
    main()
