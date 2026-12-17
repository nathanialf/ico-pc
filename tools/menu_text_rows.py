#!/usr/bin/env python3
"""tools/menu_text_rows.py: the game's menu word rows of a disc, against the
European disc's menu text table (port/ui/menu_text.c).

The game draws every menu word as a sprite from a pre-rendered sheet; a
texProperty row names the sheet and the texel rectangle.  The port letters
the European disc's word rows itself (menu_text.c: an item per rectangle,
its string and where the lettering sits).  The other discs draw the same
screens from their own sheets and rows: menu_text_discs.c lists, per disc,
which of its rows shows which European item, the rectangle, and where the
lettering moves to in it.  This tool reads the discs to list their rows,
propose those tables and print them as committed (the tables need no disc at
build or test time).

  python3 -I tools/menu_text_rows.py rows BASEROM SLUG
      every texProperty row of the disc: row, sheet, texel rectangle,
      display position (dispX, dispY, dispW, dispH, centerX), the layout
      it belongs to and its procedure, and the ink's box in the rectangle
  python3 -I tools/menu_text_rows.py sheets BASEROM SLUG OUT_DIR
      every sheet the rows name, decoded to OUT_DIR/<sheet>.png over a grey
      checker (the texels' alpha shown), for reading rows by eye
  python3 -I tools/menu_text_rows.py propose BASEROM SLUG
      for each row of the European table, the disc's row the layouts align
      it with (the k-th layout of a procedure on one disc is the k-th on the
      other; a layout of as many rows pairs them in order, one of unequal
      rows by display position): a proposal only, to be checked by eye
  python3 -I tools/menu_text_rows.py table BASEROM SLUG [OUT_DIR]
      the decided rows of the disc (MAP below), each with the pixel score of
      its lettering against the European English rectangle's, the shift of
      the lettering and its scale k (below 1 where the disc's strip holds
      the European lines in less height: fit_scale), as the C rows of
      menu_text_discs.c; with OUT_DIR,
      OUT_DIR/<slug>_pairs_NN.png: each European English rectangle beside the
      disc's, two texels a texel, to check every pair by eye.  The 2001
      discs (aug6, jun26) take the USA disc's decisions (SAME_AS) with their
      own rectangles and sheets; each row says its score against the USA
      disc's row of the same number; the Asian disc (cn) takes the
      Japanese disc's the same way; EXCLUDE drops a disc's rows whose
      words differ (the June demo's 400KB, the Asian disc's "natural sound
      effects")

  python3 -I tools/menu_text_rows.py check BASEROM
      the committed tables (port/ui/menu_text_discs.c) against what the
      table command gives for each disc: exit 1 on a difference

BASEROM is the folder of the disc images (baserom/<image>.iso, the image
names of port/data/discs.c); SLUG one of config/regions.txt.  Without the
disc image (or the European one, which every command but rows and sheets
reads too) the tool prints "skipped: no disc" and exits 0.  It never runs
the game.

The score is the correlation of the two letterings' alpha, each scaled to
its ink box (1.0 the same picture; the 2001 discs' typeface is not the
European one, so the same word scores about 0.5 to 0.9 and a different one
lower): a hint, each pair was also checked by eye on the pairs picture.
Across scripts (the Japanese, Korean and Asian discs) it says nothing: those
pairs were made by screen and position and the sheets read for meaning.
"""
import functools
import math
import os
import re
import struct
import sys
import zlib

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import content_table_check as ctc  # noqa: E402
import unused_content_audit as uca  # noqa: E402

ROOT = ctc.ROOT
MENU_TEXT_C = os.path.join(ROOT, "port", "ui", "menu_text.c")
MENU_TEXT_DISCS_C = os.path.join(ROOT, "port", "ui", "menu_text_discs.c")
EN = 0  # UiLang UI_LANG_EN

# The decided rows: disc row -> (European row, split).  The European row
# names the item (its string, ink, alignment and English geometry) and the
# English rectangle the lettering is placed against.  split is None, or
# (sx, sy, sw, sh) when the disc draws one sentence from several sprites:
# the sprite's texels sit at (sx, sy) in a strip of sw x sh texels that the
# sprites share (the USA disc's memory card prompts break a line over two
# 192-texel sprites side by side, or over two rows one above the other).
def _ntsc():
    m = {
        # the boot's memory card prompts: the free space one is two rows,
        # one above the other (3 shows the first line, 4 the rest)
        1: (38, None), 2: (39, None),
        3: (40, (0, 0, 256, 75)), 4: (40, (0, 30, 256, 75)),
        5: (41, None), 6: (42, None),
        # vibration at the start: On / Off are the European Activate / Deactivate
        7: (43, None), 8: (44, None), 9: (45, None),
        # the title: Load is the European Continue
        14: (49, None), 15: (50, None), 16: (51, None),
        # the slot select: the sentence is two 192-texel sprites side by side
        145: (181, None), 147: (183, None),
        149: (185, (0, 0, 384, 15)), 150: (185, (192, 0, 384, 15)),
        151: (186, None), 152: (187, None),
        156: (191, None), 158: (193, None),
        160: (195, (0, 0, 384, 15)), 161: (195, (190, 0, 384, 15)),
        165: (200, None), 166: (201, None), 170: (205, None), 171: (206, None),
        179: (210, None), 180: (211, None),
        183: (214, None), 184: (215, None), 187: (218, None), 188: (219, None),
        189: (220, None), 193: (224, None), 194: (225, None),
        198: (229, None), 199: (230, None), 200: (231, None),
        204: (235, None), 206: (237, None),
        208: (239, (0, 0, 384, 15)), 209: (239, (190, 0, 384, 15)),
        211: (242, None), 213: (244, None), 217: (248, None), 218: (249, None),
        222: (253, None), 223: (254, None), 227: (258, None), 228: (259, None),
        230: (261, None), 233: (264, None), 234: (265, None),
        238: (269, None), 239: (270, None), 240: (271, None),
        244: (275, None), 245: (276, None), 249: (280, None), 250: (281, None),
        254: (285, None), 255: (286, None), 259: (290, None), 260: (291, None),
        # the pause menu: Exit is the European Back
        263: (294, None), 264: (295, None), 265: (296, None),
        # Options: the USA disc's has Sound, Vibration, Key Config,
        # Brightness and Exit (no film effect, hold type or players)
        268: (299, None), 269: (308, None), 272: (311, None), 273: (312, None),
        274: (313, None), 277: (316, None), 278: (317, None), 279: (323, None),
        280: (324, None), 281: (332, None),
        # Key Config: Key Config is the European Button Configuration
        284: (335, None), 285: (336, None), 286: (337, None), 287: (338, None),
        288: (339, None), 289: (340, None), 290: (341, None), 339: (390, None),
        340: (391, None),
        # Brightness: the hint is two sprites side by side (361, then 362 at
        # 256 texels on); Bright is the European Light
        343: (394, None), 361: (413, (0, 0, 320, 20)), 362: (413, (256, 0, 320, 20)),
        363: (414, None), 364: (415, None), 365: (416, None), 367: (418, None),
        372: (423, None), 373: (424, None), 374: (425, None),
        377: (428, None), 378: (429, None), 379: (430, None),
    }
    # the file select's slot numbers and the save preview: the same layouts,
    # the European rows 35 on (the European preview's cleared-game mark, row
    # 136, has no row here: the locations 36 on)
    for p in range(52, 74):
        m[p - 35] = (p, None)
    for p in range(74, 136):
        m[p - 35] = (p, None)
    for p in (140, 142, 145, 146, 147, 149, 151, 153, 155, 156, 159, 160, 163, 173, 174, 175):
        m[p - 36] = (p, None)
    return m


def _jpn():
    """the Japanese disc's rows (and the Asian disc's: the same tex-property
    table over Chinese sheets).  Paired by screen and position and read by
    eye: the sheets letter Japanese, so the score says nothing"""
    m = {
        # the boot's memory card prompts: no card (row 1) and the free space
        # one (rows 6 .. 10) over two lines of two sprites each: "to save
        # this game's data 360KB or more free space is needed" (rows 2 .. 5,
        # 7 .. 10; the European words add "Do you want to start?"); the
        # free space screen is one strip from its first row on (rows 6 ..
        # 10, the European NO_SPACE_START), the no card screen's second
        # part a 384 x 30 strip (the European three lines set smaller: k)
        1: (38, None),
        2: (39, (0, 0, 384, 30)), 3: (39, (256, 0, 384, 30)),
        4: (39, (0, 15, 384, 30)), 5: (39, (128, 15, 384, 30)),
        6: (40, (64, 0, 384, 60)), 7: (40, (0, 30, 384, 60)), 8: (40, (256, 30, 384, 60)),
        9: (40, (0, 45, 384, 60)), 10: (40, (128, 45, 384, 60)),
        # "start as it is" / "check again": the European Yes / No
        11: (41, None), 12: (42, None),
        # vibration at the start: on / off
        13: (43, None), 14: (44, None), 15: (45, None),
        # the title: "from the continuation", "from the beginning"
        20: (49, None), 21: (50, None), 22: (51, None),
        # the slot select: "select the memory card (PS2) to access" over two
        # 192-texel sprites; "slot 1", "slot 2"; "decide" is OK, "back"
        152: (181, None), 154: (183, None),
        156: (185, (0, 0, 384, 15)), 157: (185, (192, 0, 384, 15)),
        158: (186, None), 159: (187, None),
        163: (191, None), 165: (193, None),
        167: (195, (0, 0, 384, 15)), 168: (195, (190, 0, 384, 15)),
        172: (200, None), 173: (201, None), 177: (205, None), 178: (206, None),
        186: (210, None), 187: (211, None),
        190: (214, None), 191: (215, None), 194: (218, None), 195: (219, None),
        196: (220, None), 201: (224, None), 202: (225, None),
        206: (229, None), 207: (230, None), 208: (231, None),
        212: (235, None), 214: (237, None),
        216: (239, (0, 0, 384, 15)), 217: (239, (190, 0, 384, 15)),
        219: (242, None), 221: (244, None), 225: (248, None), 226: (249, None),
        230: (253, None), 231: (254, None), 235: (258, None), 236: (259, None),
        238: (261, None), 241: (264, None), 242: (265, None),
        246: (269, None), 247: (270, None), 248: (271, None),
        252: (275, None), 253: (276, None), 257: (280, None), 258: (281, None),
        262: (285, None), 263: (286, None), 267: (290, None), 268: (291, None),
        # the pause menu: Options, back, end game
        271: (294, None), 272: (295, None), 273: (296, None),
        # Options: "noise level" is the European Film Effect, "hand-holding
        # setting" Hold Type, "key config" Button Configuration,
        # "brightness adjustment" Brightness, "number of players" Players,
        # "one" / "two" the European 1 / 2
        276: (299, None), 277: (300, None),
        280: (303, None), 281: (304, None), 282: (305, None), 283: (306, None),
        284: (307, None), 285: (308, None), 288: (311, None), 289: (312, None),
        290: (313, None), 293: (316, None), 294: (317, None), 295: (318, None),
        298: (321, None), 299: (322, None), 300: (323, None), 301: (324, None),
        302: (325, None), 305: (328, None), 306: (329, None), 309: (332, None),
        # key config: "get off" is the European Release, "reset" Default
        312: (335, None), 313: (336, None), 314: (337, None), 315: (338, None),
        316: (339, None), 317: (340, None), 318: (341, None),
        367: (390, None), 368: (391, None),
        # brightness: "adjust the brightness with the direction keys left and
        # right" over two sprites (256 + 64 texels); dark, bright, decide, reset
        371: (394, None), 389: (413, (0, 0, 320, 20)), 390: (413, (256, 0, 320, 20)),
        391: (414, None), 392: (415, None), 393: (416, None), 395: (418, None),
        400: (423, None), 401: (424, None), 402: (425, None),
        405: (428, None), 406: (429, None), 407: (430, None),
    }
    # the file select's slot numbers and the save preview: the same layouts,
    # the European rows 29 on (the locations too, which the Japanese sheets
    # name all; the table has items for the European disc's named ones)
    for p in list(range(52, 136)) + [140, 142, 145, 146, 147, 149, 151, 153, 155, 156, 159,
                                     160, 163, 173, 174, 175]:
        m[p - 29] = (p, None)
    return m


def _kor():
    """the Korean disc's rows: the Japanese program's screens with its own
    tex-property table, six rows fewer from the boot's Yes on (the boot's
    prompts are single sprites)"""
    m = {
        1: (38, None), 2: (39, None),
        # "the Memory Card (PS2)'s free space is insufficient" (3) above the
        # 360KB lines (4): one strip, as the USA disc's
        3: (40, (0, 0, 256, 75)), 4: (40, (0, 30, 256, 75)),
    }
    for t, v in _jpn().items():
        if t >= 11:
            m[t - 6] = v
    # the brightness hint is one sprite here ("adjust the brightness left and
    # right with the direction keys"); 383 is a ruler mark
    del m[389 - 6]
    m[390 - 6] = (413, None)
    return m


MAP = {
    "ntsc": _ntsc(),
    "jpn": _jpn(),
    "kor": _kor(),
}
# the 2001 discs take the USA disc's rows (the same numbers and screens), the
# Asian disc the Japanese disc's (its tex-property table, Chinese sheets)
SAME_AS = {"aug6": "ntsc", "jun26": "ntsc", "cn": "jpn"}
# rows a disc leaves out of its base's: the June demo's sheets ask for
# 400KB where the European words (and so the translations) say 360KB
EXCLUDE = {
    "jun26": {2: "At least 400KB is needed", 3: "with row 4: At least 400KB is needed",
              4: "At least 400KB is needed", 199: "(Need 400KB or more)"},
    # the Asian disc's Options name the noise level "natural sound effects"
    # (the Japanese and Korean sheets: "noise level"): not the item's words
    "cn": {277: "natural sound effects, not noise level"},
}


def say(msg):
    print(msg)


# ------------------------------------------------------------------ discs

class Disc:
    def __init__(self, slug, baserom):
        row = uca.disc_row(slug)
        path = os.path.join(baserom, row["image"] + ".iso")
        if not os.path.isfile(path):
            raise FileNotFoundError(path)
        self.slug = slug
        self.img = uca.Img(slug, path)
        self.rec = "%s_LtProperty" % slug
        self.names = [t.split(b"\0")[0].decode("latin-1") for t in self.img.rows("texFile")]
        self.rows = [self._row(i, r) for i, r in enumerate(self.img.rows("texProperty"))]
        self.layouts = self._layouts()
        self._sheets = {}
        self._packs = None

    def _row(self, i, blob):
        g = lambda k: self.img.get(self.rec, blob, k)  # noqa: E731
        fno = g("texFileNo")
        sheet = self.names[fno] if 0 <= fno < len(self.names) else "?%d" % fno
        return dict(row=i, sheet=sheet, u=g("texU"), v=g("texV"), w=g("texW"), h=g("texH"),
                    x=g("dispX"), y=g("dispY"), dw=g("dispW"), dh=g("dispH"), cx=g("centerX"))

    def _layouts(self):
        syms = {}
        path = os.path.join(ROOT, "config", "symbol_addrs.%s.txt" % self.slug)
        for line in open(path, encoding="utf-8"):
            m = re.match(r"\s*(\w+)\s*=\s*0x([0-9A-Fa-f]+)", line)
            if m:
                syms[int(m.group(2), 16)] = m.group(1)
        out = []
        for i, r in enumerate(self.img.rows("texLayout")):
            first, last = struct.unpack_from("<ii", r, 0)
            proc = struct.unpack_from("<I", r, 0x20)[0]
            out.append((i, first, last, syms.get(proc, "%#x" % proc) if proc else "-"))
        return out

    def layout_of(self, row):
        for i, first, last, proc in self.layouts:
            if first <= row < last:
                return i, proc
        return -1, "-"

    def sheet(self, name):
        """(w, h, [[(r, g, b, a)]]) of a sheet, or None."""
        if name in self._sheets:
            return self._sheets[name]
        if self._packs is None:
            order = sorted(self.img.packs().items(),
                           key=lambda kv: (kv[0] not in ("COMMON.DF", "STGTTL.DF"), kv[0]))
            self._packs = [(pk, {m[0] for m in mem}) for pk, mem in order]
            self._data = {}
        got = None
        for pk, members in self._packs:
            if name in members:
                if pk not in self._data:
                    self._data[pk] = self.img.pack_data(pk)
                data = self._data[pk].get(os.path.normpath(name))
                if data and data[:4] == b"TIM2":
                    got = tim2(data)
                    break
        self._sheets[name] = got
        return got


def english_sheet(name):
    """the European English sheet of a European row's sheet (the rows name
    the French one; the game picks by language)"""
    return re.sub(r"menu_PAL_(FR|GR|IT|SP)/", "menu_PAL_EG/", name)


def tim2(data):
    """the first picture of a TIM2 file: (w, h, rows of (r, g, b, a))"""
    at = 16
    _total, clut_size, img_size, hdr, colors, _fmt, _mip, clut_type, img_type, w, h = \
        struct.unpack_from("<IIIHHBBBBHH", data, at)
    img = data[at + hdr:at + hdr + img_size]
    clut = data[at + hdr + img_size:at + hdr + img_size + clut_size]

    def colour(i):
        if clut_type & 0x3F == 3:
            return tuple(clut[i * 4:i * 4 + 4])
        v = struct.unpack_from("<H", clut, i * 2)[0]
        return ((v & 31) << 3, (v >> 5 & 31) << 3, (v >> 10 & 31) << 3, 128 if v & 0x8000 else 0)

    pal = [colour(i) for i in range(colors)] if img_type in (4, 5) else []
    if img_type == 5 and not clut_type & 0x80:  # CSM1: entries 8..15 and 16..23 of each 32 swapped
        pal = [pal[(i & ~31) | ((i & 31) ^ (24 if 8 <= (i & 31) < 24 else 0))] for i in range(len(pal))]
    px = []
    for y in range(h):
        if img_type == 5:
            px.append([pal[b] for b in img[y * w:(y + 1) * w]])
        elif img_type == 4:
            row = []
            for x in range(w):
                b = img[(y * w + x) // 2]
                row.append(pal[b >> 4 if x & 1 else b & 15])
            px.append(row)
        elif img_type == 3:
            px.append([tuple(img[(y * w + x) * 4:(y * w + x) * 4 + 4]) for x in range(w)])
        else:
            return None
    return w, h, px


def crop(sheet, u, v, w, h):
    """alpha (0..128) and colour of a rectangle; texels off the sheet wrap (the
    GS repeats)"""
    sw, sh, px = sheet
    return [[px[(v + y) % sh][(u + x) % sw] for x in range(w)] for y in range(h)]


def ink_box(c, thr=40):
    """the box (x0, y0, x1, y1) of the texels with alpha >= thr, or None"""
    ys = [y for y, r in enumerate(c) if any(p[3] >= thr for p in r)]
    if not ys:
        return None
    xs = [x for x in range(len(c[0])) if any(c[y][x][3] >= thr for y in range(len(c)))]
    return xs[0], ys[0], xs[-1] + 1, ys[-1] + 1


def score(a, b):
    """the correlation of two letterings' alpha, each scaled to its ink box"""
    ba, bb = ink_box(a), ink_box(b)
    if not ba or not bb:
        return 0.0
    N, M = 96, 24

    def sample(c, box):
        x0, y0, x1, y1 = box
        out = []
        for j in range(M):
            for i in range(N):
                x = x0 + (i + 0.5) * (x1 - x0) / N
                y = y0 + (j + 0.5) * (y1 - y0) / M
                out.append(c[min(int(y), len(c) - 1)][min(int(x), len(c[0]) - 1)][3])
        return out
    sa, sb = sample(a, ba), sample(b, bb)
    ma, mb = sum(sa) / len(sa), sum(sb) / len(sb)
    num = sum((p - ma) * (q - mb) for p, q in zip(sa, sb))
    da = sum((p - ma) ** 2 for p in sa) ** 0.5
    db = sum((q - mb) ** 2 for q in sb) ** 0.5
    return num / (da * db) if da and db else 0.0


# --------------------------------------------------- the European table

def european_table():
    """(items, rows): items [(u, v, w, h, str, align)], rows {row: item}"""
    src = open(MENU_TEXT_C, encoding="utf-8").read()
    ib = src[src.index("const UiMenuTextItem ui_menu_text_items[] = {"):]
    ib = ib[:ib.index("\n};")]
    items = [(int(a), int(b), int(c), int(d), s, al) for a, b, c, d, s, al in
             re.findall(r"\{(\d+), (\d+), (\d+), (\d+), (UI_STR_MT_\w+), (UI_ALIGN_\w+)", ib)]
    rb = src[src.index("const UiMenuTextRow ui_menu_text_rows[] = {"):]
    rb = rb[:rb.index("};")]
    rows = {int(r): int(i) for r, i in re.findall(r"\{(\d+), (\d+)\}", rb)}
    return items, rows


# ------------------------------------------------------------ alignment

def align_layouts(pal, disc):
    """[(European layout, disc layout)] by procedure, in order"""
    import difflib
    ka = [p for _i, _f, _l, p in pal.layouts]
    kb = [p for _i, _f, _l, p in disc.layouts]
    sm = difflib.SequenceMatcher(None, ka, kb, autojunk=False)
    out = []
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal" or (tag == "replace" and i2 - i1 == j2 - j1):
            out += list(zip(range(i1, i2), range(j1, j2)))
    return out


def propose(pal, disc):
    """{European row: (disc row, how)}"""
    import difflib
    out = {}
    for i, j in align_layouts(pal, disc):
        _a, f1, l1, _p = pal.layouts[i]
        _b, f2, l2, _q = disc.layouts[j]
        A, B = list(range(f1, l1)), list(range(f2, l2))
        if len(A) == len(B):
            for p, t in zip(A, B):
                out.setdefault(p, (t, "layout %d = %d" % (i, j)))
            continue
        # unequal rows: by display position, then the nearest of the rest
        key = lambda r: (r["y"], r["dh"], r["cx"])  # noqa: E731
        sm = difflib.SequenceMatcher(None, [key(pal.rows[p]) for p in A],
                                     [key(disc.rows[t]) for t in B], autojunk=False)
        for tag, i1, i2, j1, j2 in sm.get_opcodes():
            if tag == "equal" or (tag == "replace" and i2 - i1 == j2 - j1):
                for p, t in zip(A[i1:i2], B[j1:j2]):
                    out.setdefault(p, (t, "layout %d ~ %d (position)" % (i, j)))
    return out


# --------------------------------------------------------------- output

def strip_of(disc, decided, row, split):
    """the lettering a disc row shows, in its strip (several sprites' texels
    composed when split)"""
    rows = disc.rows
    if not split:
        r = rows[row]
        sh = disc.sheet(r["sheet"])
        return crop(sh, r["u"], r["v"], r["w"], r["h"]) if sh else None
    _sx, _sy, sw, shh = split
    canvas = [[(0, 0, 0, 0)] * sw for _ in range(shh)]
    for t, (p, sp) in decided.items():
        if sp and sp[2:] == split[2:] and p == decided[row][0]:
            r = rows[t]
            sh = disc.sheet(r["sheet"])
            c = crop(sh, r["u"], r["v"], r["w"], r["h"])
            for y in range(r["h"]):
                for x in range(r["w"]):
                    if 0 <= sp[1] + y < shh and 0 <= sp[0] + x < sw:
                        canvas[sp[1] + y][sp[0] + x] = c[y][x]
    return canvas


def shift(eu, es, align, dis):
    """(dx, dy): the European lettering moved to where the disc's sits"""
    a, b = ink_box(es), ink_box(dis)
    if not a or not b:
        return 0.0, 0.0
    if align == "UI_ALIGN_LEFT":
        dx = b[0] - a[0]
    elif align == "UI_ALIGN_RIGHT":
        dx = b[2] - a[2]
    else:
        dx = (b[0] + b[2]) / 2.0 - (a[0] + a[2]) / 2.0
    dy = (b[1] + b[3]) / 2.0 - (a[1] + a[3]) / 2.0
    return dx, dy


DIGITS = {
    "0": "111101101101111", "1": "010110010010111", "2": "111001111100111",
    "3": "111001111001111", "4": "101101111001001", "5": "111100111001111",
    "6": "111100111101111", "7": "111001001001001", "8": "111101111101111",
    "9": "111101111001111", " ": "000000000000000", "-": "000000111000000",
}


def label(canvas, x, y, text, col=(255, 255, 0)):
    for k, ch in enumerate(text):
        bits = DIGITS.get(ch, DIGITS[" "])
        for j in range(5):
            for i in range(3):
                if bits[j * 3 + i] == "1":
                    for yy in range(2):
                        for xx in range(2):
                            py, px = y + j * 2 + yy, x + k * 8 + i * 2 + xx
                            if 0 <= py < len(canvas) and 0 <= px < len(canvas[0]):
                                canvas[py][px] = col


def blit(canvas, x0, y0, c, k=2):
    for y, r in enumerate(c):
        for x, p in enumerate(r):
            a = min(p[3], 128) / 128.0
            for yy in range(k):
                for xx in range(k):
                    py, px = y0 + y * k + yy, x0 + x * k + xx
                    if 0 <= py < len(canvas) and 0 <= px < len(canvas[0]):
                        bg = canvas[py][px]
                        canvas[py][px] = tuple(int(p[i] * a + bg[i] * (1 - a)) for i in range(3))


def save(path, canvas):
    ctc.save_png(path, len(canvas[0]), len(canvas), [bytes(v for p in r for v in p) for r in canvas])


def checker(w, h):
    return [[(110, 110, 110) if ((x // 8 + y // 8) & 1) else (140, 140, 140) for x in range(w)]
            for y in range(h)]


# ------------------------------------------------------------- commands

def cmd_rows(disc):
    for r in disc.rows:
        lay, proc = disc.layout_of(r["row"])
        sh = disc.sheet(r["sheet"]) if r["w"] > 1 and r["h"] > 1 else None
        box = ink_box(crop(sh, r["u"], r["v"], r["w"], r["h"])) if sh else None
        say("%3d %-40s %3d,%3d %3dx%3d  disp %3d,%3d %3dx%3d c%d  layout %2d %-34s ink %s" % (
            r["row"], r["sheet"], r["u"], r["v"], r["w"], r["h"], r["x"], r["y"], r["dw"], r["dh"],
            r["cx"], lay, proc, "%d,%d..%d,%d" % box if box else "-"))


def cmd_sheets(disc, out):
    os.makedirs(out, exist_ok=True)
    for name in sorted({r["sheet"] for r in disc.rows}):
        sh = disc.sheet(name)
        if not sh:
            say("%s: not on the disc as a TIM2 picture" % name)
            continue
        w, h, px = sh
        canvas = checker(w, h)
        blit(canvas, 0, 0, px, 1)
        path = os.path.join(out, "%s_%s.png" % (disc.slug, name.replace("/", "_")))
        save(path, canvas)
        say("%s %dx%d" % (path, w, h))


def cmd_propose(pal, disc):
    items, table = european_table()
    prop = propose(pal, disc)
    for row in sorted(table):
        it = items[table[row]]
        e = pal.rows[row]
        if row not in prop:
            say("%3d %-30s -> none" % (row, it[4]))
            continue
        t, how = prop[row]
        r = disc.rows[t]
        es = pal.sheet(english_sheet(e["sheet"]))
        ds = disc.sheet(r["sheet"])
        sc = score(crop(es, it[0], it[1], it[2], it[3]),
                   crop(ds, r["u"], r["v"], r["w"], r["h"])) if es and ds else 0.0
        say("%3d %-30s -> %3d %s %d,%d %dx%d  score %.2f  (%s)" % (
            row, it[4], t, r["sheet"], r["u"], r["v"], r["w"], r["h"], sc, how))


STRINGS = ("strings_en.c", "strings_ru_bobttz.c", "strings_ru_cobra838.c", "strings_pt_br.c")


@functools.lru_cache(maxsize=None)
def line_counts():
    """{UI_STR_MT_* id: the most lines English or a community translation
    gives it} (the languages a disc other than the European one shows)"""
    out = {}
    for name in STRINGS:
        src = open(os.path.join(ROOT, "port", "ui", name), encoding="utf-8").read()
        for sid, lits in re.findall(r'\[(UI_STR_MT_\w+)\]\s*=\s*((?:"(?:[^"\\]|\\.)*"\s*)+)',
                                    src):
            n = lits.count("\\n") + 1
            out[sid] = max(out.get(sid, 1), n)
    return out


def fit_scale(it, room):
    """k: the item's lettering set smaller when the disc's strip (room
    texels high) holds fewer of its lines than the European rectangle does:
    its height per line, the European rectangle's, times the most lines a
    language gives the words, against room (1 for one line: a single line's
    em fits any of these rectangles)"""
    lines = line_counts().get(it[4], 1)
    if lines < 2:
        return 1.0
    eu_lines = max(1, line_counts_en().get(it[4], 1))
    need = it[3] * lines / float(eu_lines)
    return min(1.0, round(room / need, 3))


# the least k a row's width may ask for; a row whose English would be
# smaller than this is left out (its disc's own word stays)
WIDTH_FLOOR = 0.45


def fit_width(es, room):
    """k: 1, or the lettering set smaller where its English line (the ink of
    the European rectangle es) fits room texels only below two thirds of its
    size (menu_font.c rasterItem sets a long line down to 60 %, no further;
    the 2001 and Asian discs' Off, Button Configuration and memory card slot
    words): the size at which it fits, which leaves a translation's longer
    line rasterItem's 60 % again.  A row that fits at two thirds or more is
    left to rasterItem, as on the European disc.  On a row that is a sprite
    of its own the port uses k for the capital middle only: menu_text.c
    buildDisc letters it at the European size in the European rectangle
    around the sprite"""
    box = ink_box(es)
    if not box:
        return 1.0
    ink = float(box[2] - box[0])
    if room >= ink * 2.0 / 3.0:
        return 1.0
    return math.floor(room / ink * 1000.0) / 1000.0


@functools.lru_cache(maxsize=None)
def line_counts_en():
    src = open(os.path.join(ROOT, "port", "ui", STRINGS[0]), encoding="utf-8").read()
    return {sid: lits.count("\\n") + 1 for sid, lits in
            re.findall(r'\[(UI_STR_MT_\w+)\]\s*=\s*((?:"(?:[^"\\]|\\.)*"\s*)+)', src)}


def table_rows(pal, disc):
    """([(C row text, comment)], [(row, European row, English strip, disc strip)])
    of a disc's decided rows"""
    items, table = european_table()
    slug = disc.slug
    base = SAME_AS.get(slug)
    ref = Disc(base, BASEROM) if base else None
    decided = MAP[base or slug]
    lines, pairs = [], []
    for t in sorted(decided):
        prow, split = decided[t]
        it = items[table[prow]]
        r = disc.rows[t]
        if t in EXCLUDE.get(slug, {}):
            lines.append((None, "row %d (%s) left out: the sheet says \"%s\"" % (
                t, it[4][10:], EXCLUDE[slug][t])))
            continue
        e = pal.rows[prow]
        es = crop(pal.sheet(english_sheet(e["sheet"])), it[0], it[1], it[2], it[3])
        ds = strip_of(disc, decided, t, split)
        sc = score(es, ds)
        note = ""
        if ref:
            # the 2001 discs: the USA disc's row of the same number, its texels
            # against these (1.00 the same; their sheets were redrawn a little)
            q = ref.rows[t]
            same = (q["sheet"], q["u"], q["v"], q["w"], q["h"]) == \
                (r["sheet"], r["u"], r["v"], r["w"], r["h"])
            note = ", %s %s%.2f" % ("USA" if base == "ntsc" else "Japanese",
                                    "" if same else "(another rectangle) ",
                                    score(strip_of(ref, decided, t, split), ds))
        dx, dy = shift(it, es, it[5], ds)
        sx, sy, sw, shh = split or (0, 0, 0, 0)
        k = fit_scale(it, shh or r["h"])
        kw = fit_width(es, sw or r["w"])
        if kw < WIDTH_FLOOR:
            lines.append((None, "row %d (%s) left out: %s, its words %.2f times their size" % (
                t, it[4][10:], "the English ink wider than the rectangle", kw)))
            continue
        k = min(k, kw)
        if k < 1.0:
            # the lettering set k times its size about the rectangle's top:
            # its ink's middle k times as far down, then moved to the disc's
            box = ink_box(es)
            dy += (1.0 - k) * (box[1] + box[3]) / 2.0 if box else 0.0
        lines.append(("{%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %.1ff, %.1ff, %.3ff}," % (
            t, table[prow], r["u"], r["v"], r["w"], r["h"], sx, sy, sw, shh, dx, dy, k),
            "%s (European %d) %.2f%s" % (it[4][10:], prow, sc, note)))
        pairs.append((t, prow, es, ds))
    return lines, pairs


def cmd_table(pal, disc, out):
    _items, table = european_table()
    slug = disc.slug
    lines, pairs = table_rows(pal, disc)
    say("/* {row, item, u, v, w, h, sx, sy, sw, sh, dx, dy, k}: %s */" % slug)
    for row, comment in lines:
        say("    %s /* %s */" % (row, comment) if row else "/* %s */" % comment)
    if out:
        os.makedirs(out, exist_ok=True)
        seen, pages, page, used = set(), [], [], 0
        for t, prow, es, ds in pairs:
            key = (table[prow], str(ds))
            if key in seen:
                continue  # the same rectangle and item again (Yes / No, Back on many screens)
            seen.add(key)
            h = 2 * max(len(es), len(ds)) + 8
            if page and used + h > 900:
                pages.append(page)
                page, used = [], 0
            page.append((t, prow, es, ds))
            used += h
        if page:
            pages.append(page)
        for n, page in enumerate(pages):
            W = 40 + 2 * max(len(es[0]) for _t, _p, es, _d in page) + 16 + 2 * max(
                len(ds[0]) for _t, _p, _e, ds in page)
            H = sum(2 * max(len(es), len(ds)) + 8 for _t, _p, es, ds in page) + 4
            canvas = checker(W, H)
            y, xr = 4, 40 + 2 * max(len(es[0]) for _t, _p, es, _d in page) + 16
            for t, prow, es, ds in page:
                label(canvas, 0, y, "%d" % t)
                label(canvas, 0, y + 12, "%d" % prow, (0, 255, 255))
                blit(canvas, 40, y, es)
                blit(canvas, xr, y, ds)
                y += 2 * max(len(es), len(ds)) + 8
            path = os.path.join(out, "%s_pairs_%02d.png" % (slug, n))
            save(path, canvas)
            say("/* %s */" % path)


def cmd_check(pal):
    """the committed tables (MENU_TEXT_DISCS_C) against the discs"""
    src = open(MENU_TEXT_DISCS_C, encoding="utf-8").read()
    bad = 0
    for slug in sorted(set(MAP) | set(SAME_AS)):
        m = re.search(r"ui_menu_text_rows_%s\[\] = \{(.*?)\n\};" % slug, src, re.S)
        if not m:
            say("%s: no table in %s" % (slug, MENU_TEXT_DISCS_C))
            bad += 1
            continue
        committed = re.findall(r"^\s*(\{[-\d., f]*\},)", m.group(1), re.M)
        try:
            disc = Disc(slug, BASEROM)
        except FileNotFoundError as e:
            say("%s: skipped: no disc (%s)" % (slug, e))
            continue
        want = [row for row, _c in table_rows(pal, disc)[0] if row]
        if committed != want:
            bad += 1
            say("%s: the committed rows differ from the disc's (%d committed, %d from the disc)" % (
                slug, len(committed), len(want)))
            for a, b in zip(committed, want):
                if a != b:
                    say("  committed %s\n  disc      %s" % (a, b))
        else:
            say("%s: %d rows, as the disc" % (slug, len(want)))
    return 1 if bad else 0


BASEROM = None


def main(argv):
    global BASEROM
    if len(argv) == 2 and argv[0] == "check":
        BASEROM = argv[1]
        try:
            pal = Disc("pal", BASEROM)
        except FileNotFoundError as e:
            print("skipped: no disc (%s)" % e)
            return 0
        return cmd_check(pal)
    if len(argv) < 3 or argv[0] not in ("rows", "sheets", "propose", "table"):
        print(__doc__)
        return 2
    cmd, BASEROM, slug = argv[0], argv[1], argv[2]
    try:
        disc = Disc(slug, BASEROM)
        pal = Disc("pal", BASEROM) if cmd in ("propose", "table") else None
    except FileNotFoundError as e:
        print("skipped: no disc (%s)" % e)
        return 0
    if cmd == "rows":
        cmd_rows(disc)
    elif cmd == "sheets":
        if len(argv) < 4:
            print(__doc__)
            return 2
        cmd_sheets(disc, argv[3])
    elif cmd == "propose":
        cmd_propose(pal, disc)
    else:
        if (SAME_AS.get(slug) or slug) not in MAP:
            print("menu_text_rows: no decided rows for %s" % slug)
            return 1
        cmd_table(pal, disc, argv[3] if len(argv) > 3 else None)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
