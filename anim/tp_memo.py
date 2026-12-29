#!/usr/bin/env python3
"""tp_memo.py: what tp_build.py reads again for every clip, kept while a worker lives (build_all.py serve): New Vegas's skeleton, the clips
the holds and the aim pitch are measured in, Fallout 4's ready poses. Half of a clip's time went into reading them. Only for what is read and
never changed: the template a clip is written into is read fresh each time."""
import functools
import os

from pyffi.formats.nif import NifFormat

from build_lefthand import Rig
from tp_glbclip import Clip


def _by_file(make, size):
    kept = functools.lru_cache(size)(lambda path, when: make(path))
    return lambda path: kept(str(path), os.stat(path).st_mtime_ns)


def _sequence(path):
    d = NifFormat.Data()
    with open(path, "rb") as f:
        d.read(f)
    return d.roots[0]


rig = _by_file(Rig, 2)
sequence = _by_file(_sequence, 32)
f4_start = _by_file(lambda path: Clip(path).world(0), 32)  # the world pose of a Fallout 4 clip's first moment
