#!/usr/bin/env python3
"""cut_watch_read.py: a release candidate's cut watch's tile means
(logs/cut-watch-tiles.txt in a player's report; port/platform/cut_watch.h
ico_cutw_tiles_write writes it; docs/port/ANDROID_DIAGNOSTICS_CUTS.md "The
report's file").

  cut_watch_read.py FILE              each window with an event: its cut, its
                                      events, and per picture each tile
                                      column's mean step from the picture
                                      before the cut and from the window's
                                      last (largest channel, levels)
  cut_watch_read.py FILE --cut N --grid
                                      cut N's pictures as grids of tile
                                      means (the largest channel's step from
                                      the window's last picture)
  cut_watch_read.py --selftest        this file's own cases

The file: blocks, each beginning with the line "ico cut watch tiles 1";
then "cut ..." (key value pairs), "event ..." lines and "pic I replay R
frame F sw S keep K HEX" lines, HEX the picture's tiles in row order, three
bytes (R, G, B) each in two hex digits.  Python's standard library only.
Exit 0, 1 for a file that does not read, 2 for a bad call.
"""
import sys

HEAD = "ico cut watch tiles 1"


def pairs(words):
    """key value pairs of a line's words after its first"""
    out = {}
    i = 0
    while i + 1 < len(words):
        k = words[i]
        vals = []
        j = i + 1
        while j < len(words) and not words[j].isalpha():
            vals.append(int(words[j]))
            j += 1
        out[k] = vals[0] if len(vals) == 1 else vals
        i = j
    return out


def parse(text):
    """the file's windows: a list of {cut: {...}, events: [...], pics: [...]},
    each pic {i, replay, frame, sw, keep, tiles: [(r, g, b), ...]}"""
    windows = []
    cur = None
    for n, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        if line == HEAD:
            cur = {"cut": {}, "events": [], "pics": []}
            windows.append(cur)
            continue
        if cur is None:
            raise ValueError("line %d: before the first %r" % (n, HEAD))
        words = line.split()
        if words[0] == "cut":
            cur["cut"] = pairs(["no"] + words[1:])
        elif words[0] == "event":
            cur["events"].append(pairs(["index"] + words[1:]))
        elif words[0] == "pic":
            if len(words) != 11:
                raise ValueError("line %d: a pic line of %d words" % (n, len(words)))
            hexes = words[10]
            if len(hexes) % 6 != 0:
                raise ValueError("line %d: %d hex digits, not three bytes a tile" % (n, len(hexes)))
            raw = bytes.fromhex(hexes)
            tiles = [tuple(raw[k:k + 3]) for k in range(0, len(raw), 3)]
            cur["pics"].append({"i": int(words[1]), "replay": int(words[3]),
                                "frame": int(words[5]), "sw": int(words[7]),
                                "keep": int(words[9]), "tiles": tiles})
        else:
            raise ValueError("line %d: an unknown line %r" % (n, words[0]))
    for w in windows:
        gx, gy = w["cut"].get("gx", 0), w["cut"].get("gy", 0)
        for p in w["pics"]:
            if len(p["tiles"]) != gx * gy:
                raise ValueError("cut %s: picture %d holds %d tiles, not %d x %d"
                                 % (w["cut"].get("no"), p["i"], len(p["tiles"]), gx, gy))
    return windows


def step(a, b):
    return max(abs(x - y) for x, y in zip(a, b))


def column_steps(w, pic, ref):
    """each tile column's mean step (largest channel) between two pictures"""
    gx, gy = w["cut"]["gx"], w["cut"]["gy"]
    out = []
    for x in range(gx):
        s = sum(step(pic["tiles"][y * gx + x], ref["tiles"][y * gx + x]) for y in range(gy))
        out.append(s / gy)
    return out


def report(windows, out):
    for w in windows:
        c = w["cut"]
        out.append("cut %s: frame %s, replay %s, stage %s, why %s, switch %s, %d pictures (%s), "
                   "%d events" % (c.get("no"), c.get("frame"), c.get("replay"), c.get("stage"),
                                  c.get("why"), c.get("sw"), len(w["pics"]),
                                  "from the picture before" if c.get("before") else "from its own",
                                  len(w["events"])))
        for e in w["events"]:
            out.append("  event %s: kind %s, columns %s-%s, rows %s-%s, from picture %s for %s, "
                       "levels %s, keep frames %s" % (e.get("index"), e.get("kind"),
                                                      e["columns"][0], e["columns"][1] - 1,
                                                      e["rows"][0], e["rows"][1] - 1,
                                                      e.get("first"), e.get("pictures"),
                                                      e.get("level"), e.get("keep")))
        if not w["pics"]:
            continue
        first, last = w["pics"][0], w["pics"][-1]
        for p in w["pics"]:
            a = column_steps(w, p, first)
            b = column_steps(w, p, last)
            out.append("  pic %3d frame %s keep %s: from the first %s | from the last %s"
                       % (p["i"], p["frame"], p["keep"], " ".join("%3.0f" % v for v in a),
                          " ".join("%3.0f" % v for v in b)))


def grid(windows, no, out):
    for w in windows:
        if w["cut"].get("no") != no:
            continue
        gx, gy = w["cut"]["gx"], w["cut"]["gy"]
        last = w["pics"][-1]
        for p in w["pics"]:
            out.append("pic %d frame %s keep %s (step from the last picture):"
                       % (p["i"], p["frame"], p["keep"]))
            for y in range(gy):
                out.append("  " + " ".join("%3d" % step(p["tiles"][y * gx + x],
                                                        last["tiles"][y * gx + x])
                                           for x in range(gx)))
        return True
    return False


def selftest():
    fails = []
    gx, gy = 4, 2

    def pic(i, val, side=None):
        tiles = []
        for y in range(gy):
            for x in range(gx):
                v = side if side is not None and x >= 2 else val
                tiles += [v, v, v]
        return "pic %d replay %d frame %d sw 0 keep %d %s" % (i, 100 + i, 50 + i, 1 if i == 0 else 0,
                                                              bytes(tiles).hex())
    text = "\n".join([HEAD,
                      "cut 3 frame 50 replay 100 stage 42 scene 1 why 3 sw 0 mixed 0 closed 0 "
                      "gx 4 gy 2 pictures 3 before 1 events 1 whole 0",
                      "event 0 kind 0 columns 2 4 rows 0 2 first 0 pictures 1 replays 101 101 "
                      "frames 51 51 level 100 120 motion 0 keep 0",
                      pic(-1, 10), pic(0, 10, 200), pic(1, 10)]) + "\n"
    ws = parse(text)
    if len(ws) != 1 or len(ws[0]["pics"]) != 3 or len(ws[0]["events"]) != 1:
        fails.append("parse: %r" % ws)
    else:
        c = ws[0]["cut"]
        if c["no"] != 3 or c["gx"] != 4 or c["before"] != 1:
            fails.append("the cut line: %r" % c)
        e = ws[0]["events"][0]
        if e["columns"] != [2, 4] or e["first"] != 0 or e["level"] != [100, 120]:
            fails.append("the event line: %r" % e)
        steps = column_steps(ws[0], ws[0]["pics"][1], ws[0]["pics"][2])
        if steps != [0.0, 0.0, 190.0, 190.0]:
            fails.append("column steps: %r" % steps)
        out = []
        report(ws, out)
        if not out or not out[0].startswith("cut 3: frame 50") or "columns 2-3" not in out[1]:
            fails.append("the report: %r" % out[:2])
        g = []
        if not grid(ws, 3, g) or g[1] != "    0   0   0   0" or g[4] != "    0   0 190 190":
            fails.append("the grid: %r" % g[:5])
    for bad in [text.replace(HEAD + "\n", "", 1), text.replace("pic 1 replay", "pic 1 replay 9 x")]:
        try:
            parse(bad)
            fails.append("a bad file read: %r" % bad[:40])
        except ValueError:
            pass
    for f in fails:
        print("cut_watch_read: selftest FAIL: %s" % f)
    print("cut_watch_read: selftest %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


def main(argv):
    if argv == ["--selftest"]:
        return selftest()
    if not argv or argv[0].startswith("-"):
        print(__doc__)
        return 2
    try:
        with open(argv[0], encoding="ascii") as f:
            windows = parse(f.read())
    except (OSError, ValueError, UnicodeDecodeError) as e:
        print("cut_watch_read: %s: %s" % (argv[0], e))
        return 1
    out = []
    if len(argv) == 4 and argv[1] == "--cut" and argv[3] == "--grid":
        if not grid(windows, int(argv[2]), out):
            print("cut_watch_read: no cut %s in %s" % (argv[2], argv[0]))
            return 1
    elif len(argv) == 1:
        report(windows, out)
    else:
        print(__doc__)
        return 2
    print("\n".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
