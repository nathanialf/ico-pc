#!/usr/bin/env python3
"""tools/fixture_draw_states.py: the GS state in force at each screen draw and
post sprite of committed fixtures (.rdfix), read from the files alone (no
build): the lists walked in order with the state carried, each state delta
(TEST, BLEND, ALPHA, ABE, FBA, PABE, COLCLAMP, TEXA, FILTER, WRAP, TEXTURE,
TEXTURE_OFF, COLORMASK, TARGET, SHADE: port/render/rd_internal.h RdCmdType)
applied, each RDC_SCREEN and RDC_POST_STUB printed with the state.  The census
of the per-draw cases of port/render/rd_sprite_straight.c (docs/port/RENDER_PERF_2.md,
"Straight-line entries") is its --summary over every fixture.

  python3 -I tools/fixture_draw_states.py [--lists=10,12] FILE...
      a line a draw: list, command, kind, target and the state
  python3 -I tools/fixture_draw_states.py --summary [--lists=...] FILE...
      the distinct combinations a list and draw kind (the texture id and the
      fixture left out), with their counts
"""
import struct
import sys
import zlib

CMD, VTX, CAMERA, REGION = 40, 28, 148, 8
LISTS = 13

NAMES = ["NOP", "TEST", "BLEND", "ABE", "ZWRITE", "FBA", "PABE", "COLCLAMP", "TEXA", "FILTER",
         "WRAP", "TEXTURE", "TEXTURE_OFF", "UVOFFSET", "COLORMASK", "TARGET", "SCISSOR", "ALPHA",
         "SHADE", "CLEAR", "SCREEN", "EXACT_BLEND", "COPY", "MESH", "SKINNED", "GRID",
         "PARTICLES", "WORLD_PRIMS", "SHADOW_STRIP", "POST_STUB", "SHADOW_RESET",
         "SHADOW_RESOLVE", "AA1", "OVERLAY_TEXT", "UPSCALE_POINT"]
POSTS = ["REDUCTION", "KEEP", "FADE", "LETTERBOX", "BRIGHTNESS", "FILM_NOISE", "AA_DOWN",
         "AA_COMP", "FOG", "SHRES", "BLUR", "COMPFIX", "COPY", "PBLIT", "MBLUR", "DOF", "FLARE",
         "BLOOM", "AURA", "EYEBLUR"]
TARGETS = ["SCENE", "DISPLAY", "SHADOW0", "SHADOW1", "SHADOW2", "WORK0", "WORK1", "WORK2", "WORK3",
           "AA0", "AA1", "FEED128", "DATE_SNAPSHOT", "AURA_WORK", "AURA_TAP", "WORK2_PAD",
           "FEED_HELD", "DISPLAY_HELD", "WORK3_HELD"]  # port/render/rd.h RdTargetId, the id less 1


def state_bytes(ver):
    return 80 if ver == 3 else (84 if ver <= 8 else 88)


def head_bytes(ver):
    return 8 + 16 + 8 + (12 if ver >= 10 else 0) + (REGION if ver >= 12 else 0) + 12 + CAMERA + \
        2 * state_bytes(ver)


def load(path):
    b = open(path, "rb").read()
    o = 8
    fmt, ver = struct.unpack_from("<II", b, o)
    o += 8 + 32 + 8
    notes = []
    (n,) = struct.unpack_from("<I", b, o)
    o += 4
    for _ in range(n):
        (ln,) = struct.unpack_from("<H", b, o)
        o += 2
        notes.append(b[o:o + ln].decode("utf-8", "replace"))
        o += ln
    raw, z = struct.unpack_from("<II", b, o)
    o += 8
    sk = zlib.decompress(b[o:o + z], -15)
    p = head_bytes(ver)
    lists = []
    for _ in range(LISTS):
        (c,) = struct.unpack_from("<I", sk, p)
        p += 4
        lists.append([sk[p + i * CMD:p + (i + 1) * CMD] for i in range(c)])
        p += c * CMD
    return ver, notes, lists


def tname(i):
    if i == 0:
        return "-"
    i -= 1
    return TARGETS[i] if i < len(TARGETS) else "T%d" % i


def walk(path, want):
    ver, notes, lists = load(path)
    st = dict(test=(0, 1, 0, 0, 0), blend=(0, 0, 0), pabe=0, fba=0, colclamp=1, texa=0,
              filt=(1, 1), wrap=(0, 0), tex=0, tfn=0, tcc=0, tme=0, target=0, mask=0, iip=1)
    out = []
    for li, cmds in enumerate(lists):
        for ci, c in enumerate(cmds):
            t = c[0]
            bb = c[1:8]
            u = struct.unpack_from("<4I", c, 16)
            if t == 1:
                st["test"] = tuple(bb[0:5])
            elif t == 2:
                st["blend"] = (bb[0], bb[1], bb[2])
            elif t == 3:
                st["blend"] = (st["blend"][0], st["blend"][1], bb[0])
            elif t == 17:
                st["blend"] = (bb[0], bb[1], st["blend"][2])
            elif t == 5:
                st["fba"] = bb[0]
            elif t == 6:
                st["pabe"] = bb[0]
            elif t == 7:
                st["colclamp"] = bb[0]
            elif t == 8:
                st["texa"] = bb[0]
            elif t == 9:
                st["filt"] = (bb[0], bb[1])
            elif t == 10:
                st["wrap"] = (bb[0], bb[1])
            elif t == 11:
                st["tex"], st["tfn"], st["tcc"], st["tme"] = u[0], bb[0], bb[1], 1
            elif t == 12:
                st["tme"] = 0
            elif t == 14:
                st["mask"] = u[0]
            elif t == 15:
                st["target"] = u[0]
            elif t == 18:
                st["iip"] = bb[0]
            if t in (20, 29):
                kind = "SCREEN" if t == 20 else "POST:" + (POSTS[bb[0]] if bb[0] < len(POSTS) else str(bb[0]))
                if t == 20:
                    kind += "(prim%d n%d)" % (bb[0], u[1])
                if want(li, kind):
                    out.append((li, ci, kind, dict(st)))
    return out


def fmt(li, ci, kind, s):
    return ("L%d #%d %s tgt=%s tex=%x tme=%d tfn=%d tcc=%d filt=%s wrap=%s texa=%d test=%s "
            "blend=%s pabe=%d fba=%d cc=%d mask=%x" % (
                li, ci, kind, tname(s["target"]), s["tex"], s["tme"], s["tfn"], s["tcc"],
                s["filt"], s["wrap"], s["texa"], s["test"], s["blend"], s["pabe"], s["fba"],
                s["colclamp"], s["mask"]))


def main():
    lists_wanted = None
    summary = False
    args = sys.argv[1:]
    while args and args[0].startswith("--"):
        if args[0].startswith("--lists="):
            lists_wanted = set(int(x) for x in args[0][8:].split(","))
        elif args[0] == "--summary":
            summary = True
        else:
            print(__doc__)
            return 2
        args = args[1:]
    counts = {}
    for p in args:
        for li, ci, kind, s in walk(p, lambda li, k: lists_wanted is None or li in lists_wanted):
            if not summary:
                print("%s %s" % (p.split("/")[-1], fmt(li, ci, kind, s)))
                continue
            line = fmt(li, ci, kind.split("(")[0] if kind.startswith("SCREEN(prim6") else kind, s)
            line = " ".join(w for w in line.split(" ") if not w.startswith("#") and
                            not w.startswith("tex="))
            counts[line] = counts.get(line, 0) + 1
    for line, n in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0])):
        print("%6d %s" % (n, line))
    return 0


if __name__ == "__main__":
    sys.exit(main())
