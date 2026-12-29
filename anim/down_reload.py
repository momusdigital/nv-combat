#!/usr/bin/env python3
"""down_reload.py: reloads and jams for the on-ground set (down\\set), so a person down on both legs reloads where
they lie (13 Dec).

Fallout 4: idle InjuredDownReload (Fallout4.esm 000AF910; conditions LeftMobilityCondition <= 0 and
RightMobilityCondition <= 0) sends InjuredDownReloadStart; WeaponBehavior's InjuredDownReloadState blends the weapon's
ordinary reload (ReloadLoopSM: WPNReload) with the on-ground pose. New Vegas's reload clips key the pelvis, legs and
NonAccum at priority 27, above the on-ground set's aim (25) and idle (10), so the standing reload's legs won and the
person stood up. Here: New Vegas's own reload and jam clips with every block from the spine down taken out
(Bip01, NonAccum, Pelvis, legs, Spine..Spine2): the arms, the gun, the neck and the head reload over the on-ground pose, as
F4's blend weights have it (UpperTorsoOnly; v2/review/ENEMY.md D3).

    down_reload.py NV_DATA OUT [--only 1hp,2hr,...]      (OUT: a Data folder; writes meshes\\characters\\_male\\
                                                          nvcombat\\down\\set\\<group>.kf)
Needs pyffi (enemy_set.py runs it with tp_build's PYTHONPATH).
"""
import argparse
import io
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nv_bsa  # noqa: E402
from pyffi.formats.nif import NifFormat  # noqa: E402

DROP = re.compile(r"^Bip01( NonAccum| Pelvis| Spine\d?|.*(Thigh|Calf|Foot|Toe)\d*)?$")


def name(x):
    return x.decode("latin1") if isinstance(x, bytes) else str(x)


def strip(data):
    d = NifFormat.Data()
    d.read(io.BytesIO(data))
    dropped = kept = 0
    for seq in d.roots:
        if not isinstance(seq, NifFormat.NiControllerSequence):
            continue
        blocks = [cb for cb in seq.controlled_blocks]
        keep = [cb for cb in blocks if not DROP.match(name(cb.node_name))]
        dropped += len(blocks) - len(keep)
        kept += len(keep)
        # pyffi's arrays don't take item assignment: move the kept blocks' fields forward in place, then shorten
        names = [a.name for a in type(blocks[0])._attrs]
        vals = [[getattr(cb, a) for a in names] for cb in keep]
        for dst, v in zip(blocks, vals):
            for a, x in zip(names, v):
                setattr(dst, a, x)
        seq.num_controlled_blocks = len(keep)
        seq.controlled_blocks.update_size()
    out = io.BytesIO()
    d.write(out)
    return out.getvalue(), kept, dropped


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("nv_data")
    ap.add_argument("out")
    ap.add_argument("--only", default="1hp,2hr,2ha,2hh,2hl")
    o = ap.parse_args()
    bsa = nv_bsa.BSA(str(Path(o.nv_data) / "Fallout - Meshes.bsa"))
    od = Path(o.out) / "meshes" / "characters" / "_male" / "nvcombat" / "down" / "set"
    od.mkdir(parents=True, exist_ok=True)
    pat = re.compile(r"^meshes\\characters\\_male\\(%s)(reload|jam)\w*\.kf$" % "|".join(o.only.split(",")))
    n = 0
    for key in sorted(bsa.files):
        k = key.lower().replace("/", "\\")
        if not pat.match(k):
            continue
        data, kept, dropped = strip(bsa.read(key))
        (od / k.split("\\")[-1]).write_bytes(data)
        n += 1
        if n <= 3 or dropped == 0:
            print("%s: kept %d blocks, took out %d" % (k.split("\\")[-1], kept, dropped))
    print("down reloads and jams written: %d" % n)


if __name__ == "__main__":
    main()
