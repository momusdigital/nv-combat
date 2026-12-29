#!/usr/bin/env python3
"""graph_events: where a Fallout 4 behaviour file sends named events (13 Dec 2026, the kill-force audit).

    graph_events.py FILE.hkx EVENT [EVENT...]     (files extracted from the player's own BA2s; nothing read goes in git)

A Havok 2014 packfile, read as anim/hit_behavior.py reads it (virtual fixups name each object's class, local fixups
point members at strings and array bodies, global fixups point at other objects). Finds each event's index in the
graph's hkbBehaviorGraphStringData eventNames, then every hkbEventProperty with that id inside:
  - hkbStateMachineEventPropertyArray (a state's enter / exit notify events): printed with the state that owns it,
  - hkbClipTriggerArray (an animation's timed triggers): printed with the clip and the trigger time,
  - any other object: the raw place (class, name, offset), so nothing is skipped.
"""
import struct
import sys


def sections(d):
    out = {}
    for tag in (b"__classnames__", b"__types__", b"__data__"):
        i = d.find(tag + b"\0")
        start, lf, gf, vf, ex, im, end = struct.unpack_from("<7I", d, i + 20)
        out[tag.decode().strip("_")] = dict(start=start, lf=lf, gf=gf, vf=vf, ex=ex, end=end)
    return out


def cstr(d, o):
    return d[o:d.index(b"\0", o)].decode(errors="replace")


def main(path, wanted):
    d = open(path, "rb").read()
    S = sections(d)
    cn, da = S["classnames"], S["data"]
    base = da["start"]
    local, glob, objs = {}, {}, {}
    for o in range(base + da["lf"], base + da["gf"], 8):
        src, dst = struct.unpack_from("<ii", d, o)
        if src >= 0:
            local[src] = dst
    for o in range(base + da["gf"], base + da["vf"] - 11, 12):
        src, sec, dst = struct.unpack_from("<iii", d, o)
        if src >= 0:
            glob[src] = dst
    for o in range(base + da["vf"], base + da["ex"] - 11, 12):
        src, sec, nameoff = struct.unpack_from("<iii", d, o)
        if src >= 0:
            objs[src] = cstr(d, cn["start"] + nameoff)
    starts = sorted(objs)
    ends = {o: (starts[i + 1] if i + 1 < len(starts) else da["lf"]) for i, o in enumerate(starts)}
    refs = {}  # object -> the objects whose members point at it
    for src, dst in glob.items():
        owner = max((s for s in starts if s <= src), default=None)
        refs.setdefault(dst, []).append((owner, src - owner if owner is not None else -1))

    def name_of(obj):
        for m in range(obj, ends[obj], 8):
            if m in local:
                try:
                    s = cstr(d, base + local[m])
                except ValueError:
                    continue
                if s and s.isprintable():
                    return s
        return "?"

    def arr(m):  # an hkArray member at m: (body offset, count)
        return local.get(m), struct.unpack_from("<i", d, base + m + 8)[0]

    # event names: the hkbBehaviorGraphStringData's first array of strings
    names = []
    for o in starts:
        if objs[o] == "hkbBehaviorGraphStringData":
            body, n = arr(o + 0x10)
            names = [cstr(d, base + local[body + 8 * k]) if body + 8 * k in local else "?" for k in range(n)]
            break
    ids = {names.index(w): w for w in wanted if w in names}
    for w in wanted:
        print("%s: event %s" % (w, names.index(w) if w in names else "not in this graph"))
    if not ids:
        return

    def states_of(obj):
        out = []
        for owner, off in refs.get(obj, []):
            if owner is not None and objs[owner] == "hkbStateMachineStateInfo":
                sid = struct.unpack_from("<i", d, base + owner + 0x48)[0] if False else None
                out.append("state '%s' (%s)" % (name_of(owner), "enter" if off == 0x28 else "exit" if off == 0x30 else "+%#x" % off))
            elif owner is not None:
                out.append("%s '%s' +%#x" % (objs[owner], name_of(owner), off))
        return out

    for o in starts:
        c = objs[o]
        if c == "hkbStateMachineEventPropertyArray":
            body, n = arr(o + 0x10)
            for k in range(n):
                e = struct.unpack_from("<i", d, base + body + 0x10 * k)[0]
                if e in ids:
                    print("  %-36s %s" % (ids[e], "; ".join(states_of(o)) or "(no owner)"))
        elif c == "hkbClipTriggerArray":
            body, n = arr(o + 0x10)
            for k in range(n):
                t = body + 0x20 * k
                time, e = struct.unpack_from("<fi", d, base + t)[0], struct.unpack_from("<i", d, base + t + 8)[0]
                if e in ids:
                    clips = []
                    for owner, off in refs.get(o, []):
                        if owner is not None and objs[owner] == "hkbClipGenerator":
                            ss = [cstr(d, base + local[m]) for m in range(owner, ends[owner], 8) if m in local]
                            clips.append(" / ".join(s for s in ss[:2] if s.isprintable()))
                    print("  %-36s trigger at %.3f s in clip %s" % (ids[e], time, "; ".join(clips) or "?"))
    # everything else: any 16-byte-aligned int equal to an id, followed by a payload pointer slot (hkbEventProperty)
    for o in starts:
        c = objs[o]
        if c in ("hkbStateMachineEventPropertyArray", "hkbClipTriggerArray", "hkbBehaviorGraphStringData"):
            continue
        for m in range(o, ends[o] - 8, 4):
            e = struct.unpack_from("<i", d, base + m)[0]
            if e in ids and (m + 8 in local or m + 8 in glob or struct.unpack_from("<q", d, base + m + 8)[0] == 0) \
                    and c.startswith("hkb") and (m - o) % 4 == 0:
                print("  %-36s maybe in %s '%s' +%#x" % (ids[e], c, name_of(o), m - o))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
