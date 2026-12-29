"""Next to every hit reaction and stagger clip, its root motion as <clip>.tsv (t, right, forward in New Vegas units),
read from the clip's own Bip01 track (tp_build --hkx wrote F4's root motion there, scaled by the hip heights; x is
right, y forward). dodge.h's carry moves the actor along it while the clip plays and drops New Vegas's own walk for
those frames, as F4's animation-driven movement does (13 Dec; audit/AUDIT.md "Movement amounts", gap M3: in a fight the
AI's walk kept playing under the clip and 3 of 10 came out 30-55% off). The dodges already have theirs (enemy_set.py).

    clip_tracks.py DATA      DATA: a Data folder holding meshes\\characters\\_male\\nvcombat\\hit\\
"""
import os
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
for pth in (Path(__file__).resolve().parent / "deps",):
    sys.path.insert(0, str(pth))
from pyffi.formats.nif import NifFormat  # noqa: E402
from kfsample import Channel, block_name  # noqa: E402


def track(path, fps=30.0):
    d = NifFormat.Data()
    with open(path, "rb") as f:
        d.read(f)
    seq = d.roots[0]
    for cb in seq.controlled_blocks:
        if block_name(cb) == "Bip01" and cb.interpolator and "Transform" in type(cb.interpolator).__name__:
            ch = Channel(cb.interpolator)
            if not ch.has_translation():
                return None
            n = max(2, int(round((seq.stop_time - seq.start_time) * fps)) + 1)
            ts = np.linspace(seq.start_time, seq.stop_time, n)
            p = np.array([ch.translation(t) for t in ts])[:, :2]
            p -= p[0]
            if np.max(np.linalg.norm(p, axis=1)) < 1.0:
                return None
            return ts - seq.start_time, p
    return None


def main():
    root = Path(sys.argv[1]) / "meshes" / "characters" / "_male" / "nvcombat" / "hit"
    n = 0
    for kf in sorted(root.rglob("*.kf")):
        tr = track(kf)
        tsv = kf.with_suffix(".tsv")
        if tr is None:
            if tsv.exists():
                tsv.unlink()
            continue
        ts, p = tr
        tsv.write_text("".join("%.4f\t%.2f\t%.2f\n" % (t, x, y) for t, (x, y) in zip(ts, p)))
        n += 1
    print("%d tracks written under %s" % (n, root))


if __name__ == "__main__":
    main()
