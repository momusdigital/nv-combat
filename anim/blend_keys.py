"""blend_keys: how long a person's body takes to move into Fallout 4's clips, written into the clips themselves.

    blend_keys.py DATA_DIR        (the folder holding meshes\\characters\\_male\\nvcombat; build_all.py runs it last)

Fallout 4's behaviour graphs name a transition effect for each state they enter; its time is read with audit/graph_transitions.py
from RaiderRootBehavior.hkx, WeaponBehavior.hkx, MeleeBehavior.hkx and StaggerBehavior.hkx. New Vegas blends a clip in over
max(the last clip's BlendOut, this one's BlendIn) / 30 seconds, 0.2 (fAnimationDefaultBlend) when neither says (BlendAnimation::
FUN_004949a0), and reads both from the lines of a clip's text keys (0x005f3a20). A blend of 0 can't be written (0 means "not said"):
one frame. Flinches keep 0.2: the creator tested and chose how they look.
"""
import re
import sys
from pathlib import Path

from pyffi.formats.nif import NifFormat

HALF, TENTH, FRAME, QUARTER, THIRD = 15, 3, 1, 8, 10  # thirtieths of a second (0.25 s is 7.5: the nearest whole one up)


def rule(rel):
    """(BlendIn, BlendOut) for a clip under nvcombat\\, or None."""
    parts = rel.lower().split("/")
    kind, name = parts[0], parts[-1][:-3]
    if kind == "death":
        return HALF, 0          # DeathTransitionEffect 0.5 s, every death state
    if kind == "hit" and name.startswith("stagger"):
        return (FRAME if name == "staggerbacksmall" else TENTH), 0  # 1Frame; staggerStartTransitionEffect 0.1 s
    if kind == "dodge":
        return QUARTER, QUARTER  # blend_0.25s, in and out
    if kind == "alert":
        return QUARTER, QUARTER  # blend_0.25_ProcessAll: AlertStateStart, ReadyStateStart (GunPlayBehavior)
    if kind == "down" and name == "fall":
        return FRAME, 0         # InstantBlend / instantTransition on hitLegsCritical
    if kind == "down" and name == "getup":
        return FRAME, 0         # it starts in the seat he is in, but the standing clips are already back under it: over 0.2 s he passed through them, soles 6 under the floor
    if kind == "player" and parts[1] == "land":
        return TENTH, 0
    if kind == "player" and parts[1] != "melee":  # player_set.py: the people's times (main)
        if re.search(r"(forward|backward|left|right)$", name) and not re.search("turn|attack|jump", name):
            return (THIRD, THIRD) if re.search("(1hm|2hm|h2h)", name) else (QUARTER, HALF)
        if parts[1] == "relaxed":
            return HALF, QUARTER
    return None


def write(path, blend):
    d = NifFormat.Data()
    with open(path, "rb") as f:
        d.read(f)
    changed = False
    for seq in d.roots:
        if not isinstance(seq, NifFormat.NiControllerSequence) or not seq.text_keys:
            continue
        for k in seq.text_keys.text_keys:
            lines = [l for l in k.value.replace(b"\r", b"").split(b"\n") if l]
            if not lines or lines[0].strip().lower() != b"start":
                continue
            new = [l for l in lines if not l.lower().startswith(b"blend")]
            new += [b"%s: %d" % (n, v) for n, v in zip((b"BlendIn", b"BlendOut"), blend) if v]
            if new != lines:
                k.value = b"\r\n".join(new)
                changed = True
            break
    if changed:
        with open(path, "wb") as f:
            d.write(f)
    return changed


def main():
    top = Path(sys.argv[1]) / "meshes" / "characters" / "_male" / "nvcombat"
    n = c = 0
    for p in sorted(top.rglob("*.kf")):
        b = rule(p.relative_to(top).as_posix())
        if b:
            n += 1
            c += write(p, b)
    # people's sets. Fallout 4 has clips for starting and stopping (Walk_Forward_to_Idle and the like) but no behaviour file names one:
    # a start is a blend of 0.25 s, a stop 0.5 s with a gun (RifleReady_SM moveStart, moveStop), 0.333 s both with a melee weapon
    # (MeleeReadyIdleLocomotion_SM). The relaxed stance: blend_0.50s_ProcessAllSync into it, blend_0.25_ProcessAll out of it.
    for name, moves, poses in (("NVCombatF4Enemy", (QUARTER, HALF), None), ("NVCombatF4EnemyMelee", (THIRD, THIRD), None), ("NVCombatF4EnemyBat", (THIRD, THIRD), None),
                               ("NVCombatF4EnemyBatLimpLeft", (QUARTER, HALF), None), ("NVCombatF4EnemyBatLimpRight", (QUARTER, HALF), None),
                               ("NVCombatF4EnemyLimpLeft", (QUARTER, HALF), None), ("NVCombatF4EnemyLimpRight", (QUARTER, HALF), None),
                               ("NVCombatF4EnemyRelaxed", (QUARTER, HALF), (HALF, QUARTER))):
        for p in sorted((top.parents[2] / "AnimGroupOverride" / name).rglob("*.kf")):
            b = moves if re.search(r"(forward|backward|left|right)$", p.stem) and not re.search("turn|attack", p.stem) else poses
            if b:
                n += 1
                c += write(p, b)
    print("blend times: %d clips, %d changed" % (n, c))


if __name__ == "__main__":
    main()
