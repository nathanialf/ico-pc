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
      the European lines in less height: fit_scale), the edge its words are
      set from where not the item's (al), its layout and place on the
      screen (lay, px, py) and its room there (x0, x1, y0, y1: see "the rooms"
      below), as the C rows of menu_text_discs.c; with OUT_DIR,
      OUT_DIR/<slug>_pairs_NN.png: each European English rectangle beside the
      disc's, two texels a texel, to check every pair by eye.  The 2001
      discs (aug6, jun26) take the USA disc's decisions (SAME_AS) with their
      own rectangles and sheets; each row says its score against the USA
      disc's row of the same number; the Asian disc (cn) takes the
      Japanese disc's the same way; EXCLUDE drops a disc's rows whose
      words differ (the June demo's 400KB, the Asian disc's "natural sound
      effects")

  python3 -I tools/menu_text_rows.py marks BASEROM
      port/ui/test/menu_text_marks.h on stdout: for the six discs, the
      boxes each row's room on the screen was measured against (the
      pictures beside it, the panel around it), which menu_text_test holds
      the rows' strips to
  python3 -I tools/menu_text_rows.py check BASEROM
      the committed tables (port/ui/menu_text_discs.c) against what the
      table command gives for each disc, and the committed marks against
      the marks command: exit 1 on a difference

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
    """(items, rows): items [(u, v, w, h, str, align, x)], x the English
    anchor (the lettering's left edge, centre or right edge); rows {row: item}"""
    src = open(MENU_TEXT_C, encoding="utf-8").read()
    ib = src[src.index("const UiMenuTextItem ui_menu_text_items[] = {"):]
    ib = ib[:ib.index("\n};")]
    items = [(int(a), int(b), int(c), int(d), s, al, float(x)) for a, b, c, d, s, al, x in
             re.findall(r"\{(\d+), (\d+), (\d+), (\d+), (UI_STR_MT_\w+), (UI_ALIGN_\w+), \w+, "
                        r"\{[^}]*\}, \{(-?[\d.]+)f", ib)]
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


# ------------------------------------------------------------ the rooms
#
# Where a row's words may go on the screen.  A translation's word is longer
# than the disc's own, and the port letters a single sprite's words in the
# European rectangle moved to the sprite (menu_text.c buildDisc): room the
# European screen has and this disc's screen may not.  The room of a row is
# measured here from the disc's own layout, in screen units (a texel is a
# pixel of the 640-pixel line, a field line down), and the strip is cut to it.
#
#   beside   another row of the same layout on the same lines, its ink left
#            or right of this row's: the words keep a clearance from it.
#            On the side the words are anchored (a left-aligned word and the
#            button picture before it): the gap the European screen leaves
#            between the same two (its English ink) or the gap the disc's
#            own words leave, the larger.  On a side the words grow to: from
#            another lettered row the smaller of those two gaps, shared half
#            each about the middle of the disc's gap (two choices side by
#            side keep the distance the disc's own words or the European
#            ones have); from a picture (a button picture, an arrow) the
#            gap the European rectangle leaves to the same picture or the
#            disc's own gap, the smaller, and MIN_GAP where the European
#            screen has no such picture.
#   inside   a row of the same layout that is not lettered and whose sprite
#            holds this one (the card screens' panel around a prompt): the
#            words keep the margin the European panel leaves around its
#            widest lettered rectangle (panel_margins).
#   host     the save preview's rows are a layout of their own drawn over
#            the card screens' panel, whose texels hold the stg and time
#            labels: the panel's light texels beside the row count as a
#            picture beside it, the panel as the sprite that holds it.
#   picture  the 640 pixels of the line.
#
# A row whose words would start closer to the picture before them than the
# clearance has its lettering moved (dx) to keep it.
#
# The room's rows (rows_room): the sprite's field lines and the free ones
# above and below, where menu_font.c sets a word in two lines that one line
# of the room would put under the readable floor.

SCREEN_W = 640
ALIGN = {"UI_ALIGN_LEFT": 0, "UI_ALIGN_CENTER": 1, "UI_ALIGN_RIGHT": 2}
# a layout drawn over another's panel: the procedure of the layout whose
# first sprite holding the row is that panel (the same sprite on every card
# screen)
HOSTS = {"la_mc_preview_info": "la_mc_load_file_select"}
# the spread, texels, within which the rows that take turns at one place
# share an edge (their alignment there)
FAMILY_TOL = 3
MARK_BESIDE, MARK_INSIDE, MARK_OVER = 0, 1, 2
# the clearance from a picture the European screen does not have beside the
# row, texels (the European screens' button pictures stand 4 and more from
# their words), and the gap two lettered rows share where the European
# screen does not have them side by side (a capital's height and a little)
MIN_GAP = 4
WORD_GAP = 16
# the clearance, field lines, of a room's rows from a picture above or below
# the sprite (MIN_GAP on the screen: a field line is two of its lines)
LINE_GAP = MIN_GAP // 2


def screen_rect(disc, i):
    """(x0, y0, x1, y1) of a row's sprite on the screen"""
    r = disc.rows[i]
    w = r["dw"] or r["w"]
    x0 = (SCREEN_W - w) / 2.0 if r["cx"] else float(r["x"])
    return x0, float(r["y"]), x0 + w, r["y"] + (r["dh"] or 2 * r["h"]) / 2.0


def screen_ink(disc, i, english=False):
    """the ink box of a row's sprite on the screen, or None (a fill, an empty
    rectangle); english: the European row's English sheet"""
    cache = disc.__dict__.setdefault("_ink", {})
    if (i, english) not in cache:
        r = disc.rows[i]
        box = None
        if r["w"] > 2 and r["h"] > 2:
            sh = disc.sheet(english_sheet(r["sheet"]) if english else r["sheet"])
            box = ink_box(crop(sh, r["u"], r["v"], r["w"], r["h"])) if sh else None
        if box:
            x0, y0, x1, y1 = screen_rect(disc, i)
            kx, ky = (x1 - x0) / r["w"], (y1 - y0) / r["h"]
            box = (x0 + box[0] * kx, y0 + box[1] * ky, x0 + box[2] * kx, y0 + box[3] * ky)
        cache[(i, english)] = box
    return cache[(i, english)]


def host_panel(disc, i):
    """(row, rect) of the sprite a hosted row is drawn over (HOSTS), or None"""
    _li, proc = disc.layout_of(i)
    me, rect = screen_ink(disc, i), screen_rect(disc, i)
    host = [(f, l) for _n, f, l, p in disc.layouts if p == HOSTS.get(proc)]
    if not host or not me:
        return None
    for j in range(*host[0]):
        g = screen_rect(disc, j)
        if (disc.rows[j]["w"] > 2 and g[0] <= rect[0] and g[2] >= rect[2] and g[1] <= me[1] and
                g[3] >= me[3]):
            return j, g
    return None


def host_art(disc, i):
    """the ink boxes (screen) of the host panel's light texels left and right
    of row i, on its ink's lines: [] for a row of a layout without a host"""
    host = host_panel(disc, i)
    if not host:
        return []
    me, rect = screen_ink(disc, i), screen_rect(disc, i)
    r, g = disc.rows[host[0]], host[1]
    c = crop(disc.sheet(r["sheet"]), r["u"], r["v"], r["w"], r["h"])
    y0, y1 = int(me[1] - g[1]), int(math.ceil(me[3] - g[1]))
    light = [x for x in range(r["w"])
             if any(c[y][x][3] >= 40 and max(c[y][x][:3]) >= 128 for y in range(y0, y1))]
    out = []
    for cols in ([x for x in light if g[0] + x < me[0]], [x for x in light if g[0] + x >= rect[2]]):
        if cols:
            out.append((g[0] + cols[0], me[1], g[0] + cols[-1] + 1, me[3]))
    return out


def beside(disc, i, lettered=(), english=False):
    """{"left" / "right": (gap, box, row, lettered), "in": (box, row)}: the
    nearest ink beside row i's on its lines in its layout (and its host's
    art), and the sprite of the layout that holds it"""
    li, _proc = disc.layout_of(i)
    me, rect = screen_ink(disc, i, english), screen_rect(disc, i)
    out = {}
    if not me:
        return out
    _n, first, last, _p = disc.layouts[li]
    others = [(j, screen_ink(disc, j, english)) for j in range(first, last) if j != i]
    others += [(-1, box) for box in host_art(disc, i)]
    for j, o in others:
        if not o or o[3] <= me[1] or o[1] >= me[3]:
            continue
        if o[2] <= me[0]:
            side, gap = "left", me[0] - o[2]
        elif o[0] >= me[2]:
            side, gap = "right", o[0] - me[2]
        else:
            g = screen_rect(disc, j) if j >= 0 else None
            if (g and j not in lettered and g[0] <= rect[0] and g[2] >= rect[2] and
                    (g[2] - g[0] > rect[2] - rect[0] or g[3] - g[1] > rect[3] - rect[1]) and
                    "in" not in out):
                out["in"] = (g, j)
            continue  # the rows that take turns at this place
        if side not in out or gap < out[side][0]:
            out[side] = (gap, o, j, j in lettered)
    host = host_panel(disc, i)
    if host and "in" not in out:
        out["in"] = (host[1], host[0])
    return out


def family_align(disc, decided, items, table, t):
    """the alignment of row t's words: its item's, or the edge the rows that
    take turns at its place share when they do not share the item's (the
    save preview's place names: centred in the European rectangle, set from
    the left beside the stg label on the other discs)"""
    it = items[table[decided[t][0]]]
    r = disc.rows[t]
    lay = disc.layout_of(t)[0]
    fam = [screen_ink(disc, j) for j, (p, split) in decided.items()
           if not split and disc.layout_of(j)[0] == lay and items[table[p]][5] == it[5] and
           (disc.rows[j]["x"], disc.rows[j]["y"], disc.rows[j]["cx"]) == (r["x"], r["y"], r["cx"])]
    fam = [b for b in fam if b]
    if len(fam) < 3:
        return it[5]
    spread = {
        "UI_ALIGN_LEFT": max(b[0] for b in fam) - min(b[0] for b in fam),
        "UI_ALIGN_CENTER": max(b[0] + b[2] for b in fam) / 2.0 - min(b[0] + b[2] for b in fam) / 2.0,
        "UI_ALIGN_RIGHT": max(b[2] for b in fam) - min(b[2] for b in fam),
    }
    if spread[it[5]] <= FAMILY_TOL:
        return it[5]
    for al in ("UI_ALIGN_LEFT", "UI_ALIGN_RIGHT", "UI_ALIGN_CENTER"):
        if spread[al] <= FAMILY_TOL:
            return al
    return it[5]


def panel_key(disc, j):
    r = disc.rows[j]
    return english_sheet(r["sheet"]), r["u"], r["v"], r["w"], r["h"]


def panel_margins(pal):
    """{a European panel (sheet and rectangle): the least margin, texels, it
    leaves around the rectangle of any lettered row it holds} (the card
    screens' panel: 22 at each side of its widest prompts)"""
    cache = pal.__dict__.setdefault("_margins", {})
    if not cache:
        table = set(european_table()[1])
        for prow in sorted(table):
            b = beside(pal, prow, table, True)
            if "in" in b:
                g, er, key = b["in"][0], screen_rect(pal, prow), panel_key(pal, b["in"][1])
                m = int(math.floor(max(0.0, min(er[0] - g[0], g[2] - er[2]))))
                cache[key] = min(cache.get(key, m), m)
    return cache


def room(pal, disc, lettered, t, prow, align):
    """(x0, x1, push, marks): the screen pixels row t's words may take, how
    far its lettering moves to keep the clearance on its anchored side, and
    the boxes the room was measured against [(kind, x0, y0, x1, y1, c)]"""
    me = screen_ink(disc, t)
    lo, hi, push, marks = 0.0, float(SCREEN_W), 0.0, []
    if not me:
        return 0, SCREEN_W, 0.0, marks, 0, 0
    ns, es = beside(disc, t, lettered), beside(pal, prow, set(european_table()[1]), True)
    er = screen_rect(pal, prow)
    for side, sign in (("left", 1.0), ("right", -1.0)):
        if side not in ns:
            continue
        gap, box, _j, is_lettered = ns[side]
        anchored = align == ("UI_ALIGN_LEFT" if side == "left" else "UI_ALIGN_RIGHT")
        if anchored:
            c = max(gap, es[side][0]) if side in es else gap
        elif is_lettered:
            c = min(gap, es[side][0] if side in es else WORD_GAP)
        elif side in es:
            eb = es[side][1]
            c = min(gap, max(0.0, er[0] - eb[2] if side == "left" else eb[0] - er[2]))
        else:
            c = min(gap, MIN_GAP)
        c = float(math.floor(c))
        edge = box[2] if side == "left" else box[0]
        own = me[0] if side == "left" else me[2]
        if is_lettered:
            limit = (edge + own) / 2.0 + sign * c / 2.0
        else:
            limit = edge + sign * c
            marks.append((MARK_BESIDE, box[0], box[1], box[2], box[3], c))
        if anchored and sign * (limit - own) > 0:
            push = limit - own
        if side == "left":
            lo = max(lo, limit)
        else:
            hi = min(hi, limit)
    m = 0.0
    if "in" in ns:
        g = ns["in"][0]
        m = float(panel_margins(pal).get(panel_key(pal, es["in"][1]), 0)) if "in" in es else 0.0
        lo, hi = max(lo, g[0] + m), min(hi, g[2] - m)
        marks.append((MARK_INSIDE, g[0], g[1], g[2], g[3], m))
    x0, x1 = int(math.ceil(lo - 1e-6)), int(math.floor(hi + 1e-6))
    y0, y1, over = rows_room(disc, lettered, t, x0, x1, ns.get("in"), m if "in" in ns else 0.0)
    return x0, x1, push, marks + over, y0, y1


def rows_room(disc, lettered, t, x0, x1, holder, margin):
    """(y0, y1, marks): the field lines row t's words may take in the columns
    x0 .. x1: its sprite's and the free ones above and below, at most the
    sprite's height each way, to
      - the ink of a picture of its layout above or below in those columns,
        and the light texels of its host's panel there, LINE_GAP clear;
      - half of the way to a lettered row of its layout above or below;
      - the sprite that holds it (holder), margin pixels of the screen
        inside its top and bottom (the margin of the room's sides);
      - the picture's 224 lines.
    The sprite's own rows are always the row's."""
    rect = screen_rect(disc, t)
    h = rect[3] - rect[1]
    lo, hi, marks = max(0.0, rect[1] - h), min(224.0, rect[3] + h), []
    li, _proc = disc.layout_of(t)
    _n, first, last, _p = disc.layouts[li]
    for j in range(first, last):
        g = screen_rect(disc, j)
        if j == t or (holder and j == holder[1]):
            continue
        if g[0] < rect[2] and g[2] > rect[0] and g[1] < rect[3] and g[3] > rect[1]:
            continue  # the rows that take turns at this place, a sprite across it
        if j in lettered:
            if g[3] <= rect[1]:
                lo = max(lo, (g[3] + rect[1]) / 2.0)
            elif g[1] >= rect[3]:
                hi = min(hi, (g[1] + rect[3]) / 2.0)
            continue
        o = screen_ink(disc, j)
        if not o or o[0] >= x1 or o[2] <= x0:
            continue
        if o[3] <= rect[1] and o[3] + LINE_GAP > lo:
            lo = o[3] + LINE_GAP
            marks.append((MARK_OVER, o[0], o[1], o[2], o[3], LINE_GAP))
        elif o[1] >= rect[3] and o[1] - LINE_GAP < hi:
            hi = o[1] - LINE_GAP
            marks.append((MARK_OVER, o[0], o[1], o[2], o[3], LINE_GAP))
    host = host_panel(disc, t)
    if host:
        r, g = disc.rows[host[0]], host[1]
        c = crop(disc.sheet(r["sheet"]), r["u"], r["v"], r["w"], r["h"])
        cols = range(max(0, int(x0 - g[0])), min(r["w"], int(math.ceil(x1 - g[0]))))
        light = [y for y in range(r["h"])
                 if any(c[y][x][3] >= 40 and max(c[y][x][:3]) >= 128 for x in cols)]
        above = [y for y in light if g[1] + y < rect[1]]
        below = [y for y in light if g[1] + y >= rect[3]]
        if above and g[1] + above[-1] + 1 + LINE_GAP > lo:
            lo = g[1] + above[-1] + 1 + LINE_GAP
            marks.append((MARK_OVER, x0, g[1] + above[-1], x1, g[1] + above[-1] + 1, LINE_GAP))
        if below and g[1] + below[0] - LINE_GAP < hi:
            hi = g[1] + below[0] - LINE_GAP
            marks.append((MARK_OVER, x0, g[1] + below[0], x1, g[1] + below[0] + 1, LINE_GAP))
    if holder:
        g = holder[0]
        lo, hi = max(lo, g[1] + margin / 2.0), min(hi, g[3] - margin / 2.0)
    y0, y1 = min(int(rect[1]), int(math.ceil(lo - 1e-6))), max(int(math.ceil(rect[3])),
                                                               int(math.floor(hi + 1e-6)))
    # the marks the room stopped at (a nearer one replaced a farther)
    marks = [k for k in marks if k[4] + k[5] <= y0 + 1e-6 or k[2] - k[5] >= y1 - 1e-6]
    return y0, y1, marks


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
    around the sprite, cut to the row's room (room)"""
    box = ink_box(es)
    if not box:
        return 1.0
    ink = float(box[2] - box[0])
    if room >= ink * 2.0 / 3.0:
        return 1.0
    return math.floor(room / ink * 1000.0) / 1000.0


@functools.lru_cache(maxsize=None)
def fixed_words():
    """the UI_STR_MT_* ids no community translation changes (the digits, the
    colon, a name left as it is): their words are never longer than the
    sheet's, so they need no room and take none from a neighbour"""
    lits = []
    for name in STRINGS:
        src = open(os.path.join(ROOT, "port", "ui", name), encoding="utf-8").read()
        lits.append(dict(re.findall(r'\[(UI_STR_MT_\w+)\]\s*=\s*((?:"(?:[^"\\]|\\.)*"\s*)+)', src)))
    norm = lambda v: re.sub(r'"\s*"', "", v.strip())  # noqa: E731
    return {sid for sid, v in lits[0].items()
            if all(sid not in t or norm(t[sid]) == norm(v) for t in lits[1:])}


@functools.lru_cache(maxsize=None)
def line_counts_en():
    src = open(os.path.join(ROOT, "port", "ui", STRINGS[0]), encoding="utf-8").read()
    return {sid: lits.count("\\n") + 1 for sid, lits in
            re.findall(r'\[(UI_STR_MT_\w+)\]\s*=\s*((?:"(?:[^"\\]|\\.)*"\s*)+)', src)}


def table_rows(pal, disc):
    """([(C row text, comment)], [(row, European row, English strip, disc strip)],
    [(row, kind, x0, y0, x1, y1, c)]) of a disc's decided rows: the table's
    lines, the pairs to look at and the boxes the rooms were measured against"""
    items, table = european_table()
    slug = disc.slug
    base = SAME_AS.get(slug)
    ref = Disc(base, BASEROM) if base else None
    decided = MAP[base or slug]
    found, pairs, marks = [], [], []
    for t in sorted(decided):
        prow, split = decided[t]
        it = items[table[prow]]
        r = disc.rows[t]
        if t in EXCLUDE.get(slug, {}):
            found.append((t, "row %d (%s) left out: the sheet says \"%s\"" % (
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
        # the words' alignment: the item's, or the edge the rows taking turns
        # at this place share (a sprite of its own whose words a translation
        # changes; the digits stay as they are)
        align = it[5] if split or it[4] in fixed_words() else \
            family_align(disc, decided, items, table, t)
        dx, dy = shift(it, es, align, ds)
        if align != it[5]:
            # the item's anchor is its own alignment's: to the disc's edge
            box = ink_box(ds)
            if box:
                dx = {"UI_ALIGN_LEFT": box[0], "UI_ALIGN_RIGHT": box[2],
                      "UI_ALIGN_CENTER": (box[0] + box[2]) / 2.0}[align] - it[6]
        sx, sy, sw, shh = split or (0, 0, 0, 0)
        k = fit_scale(it, shh or r["h"])
        kw = fit_width(es, sw or r["w"])
        if kw < WIDTH_FLOOR:
            found.append((t, "row %d (%s) left out: %s, its words %.2f times their size" % (
                t, it[4][10:], "the English ink wider than the rectangle", kw)))
            continue
        k = min(k, kw)
        if k < 1.0:
            # the lettering set k times its size about the rectangle's top:
            # its ink's middle k times as far down, then moved to the disc's
            box = ink_box(es)
            dy += (1.0 - k) * (box[1] + box[3]) / 2.0 if box else 0.0
        found.append((t, dict(prow=prow, split=split, it=it, align=align, dx=dx, dy=dy, k=k,
                              comment="%s (European %d) %.2f%s" % (it[4][10:], prow, sc, note))))
        pairs.append((t, prow, es, ds))
    # the rooms: a sprite of its own against its layout (the rows lettered as
    # sprites of their own share a gap; every other row is a picture)
    lettered = {t for t, f in found if isinstance(f, dict) and not f["split"] and
                f["it"][4] not in fixed_words()}
    rooms = {}
    while True:
        # a row whose room holds its English words only below WIDTH_FLOOR of
        # their size keeps the disc's own words, and is a picture to the rest
        rooms = {t: room(pal, disc, lettered, t, f["prow"], f["align"])
                 for t, f in found if t in lettered}
        small = {}
        for t, f in found:
            box = ink_box(next(es for q, _p, es, _d in pairs if q == t)) if t in lettered else None
            if box and rooms[t][1] - rooms[t][0] < WIDTH_FLOOR * (box[2] - box[0]):
                small[t] = float(rooms[t][1] - rooms[t][0]) / (box[2] - box[0])
        if not small:
            break
        lettered -= set(small)
        found = [(t, "row %d (%s) left out: %s, its words %.2f times their size" % (
            t, f["it"][4][10:], "the English ink wider than its room on the screen", small[t]))
            if t in small else (t, f) for t, f in found]
        pairs = [p for p in pairs if p[0] not in small]
    lines = []
    for t, f in found:
        if not isinstance(f, dict):
            lines.append((None, f))
            continue
        r, it = disc.rows[t], f["it"]
        rect = screen_rect(disc, t)
        al, x0, x1, y0, y1, dx = -1, 0, 0, 0, 0, f["dx"]
        if t in lettered:
            x0, x1, push, ms, y0, y1 = rooms[t]
            dx += push
            al = ALIGN[f["align"]] if f["align"] != it[5] else -1
            marks += [(t, kind, int(math.floor(a)), int(math.floor(b)), int(math.ceil(c)),
                       int(math.ceil(d)), int(m)) for kind, a, b, c, d, m in ms]
        sx, sy, sw, shh = f["split"] or (0, 0, 0, 0)
        lines.append((
            "{%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %.1ff, %.1ff, %.3ff, %d, %d, %d, %d, %d, %d, "
            "%d, %d}," % (
                t, table[f["prow"]], r["u"], r["v"], r["w"], r["h"], sx, sy, sw, shh, dx, f["dy"],
                f["k"], al, disc.layout_of(t)[0], int(math.floor(rect[0])), int(rect[1]), x0, x1,
                y0, y1),
            f["comment"]))
    return lines, pairs, marks


def cmd_table(pal, disc, out):
    _items, table = european_table()
    slug = disc.slug
    lines, pairs, _marks = table_rows(pal, disc)
    say("/* {row, item, u, v, w, h, sx, sy, sw, sh, dx, dy, k, al, lay, px, py, x0, x1, y0, y1}: %s */" % slug)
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


MARKS_HEAD = """/*
 * port/ui/test/menu_text_marks.h
 *
 * What the rooms of the other discs' menu words were measured against
 * (menu_text_discs.c, the x0 and x1 of a row): written by
 * tools/menu_text_rows.py marks BASEROM, checked by its check command,
 * from the discs' layouts and sheets (nothing of a disc is kept here but
 * these boxes).  menu_text_test's testRooms holds every row's strip to
 * them, so the test needs no disc.
 *
 * A mark belongs to a table row.  MT_MARK_BESIDE: the ink of a picture on
 * the row's lines (a button picture, an arrow, a row the translations do
 * not change, the stg label of the save preview's panel), screen pixels
 * and field lines; the row's strip stays c pixels clear of it.
 * MT_MARK_INSIDE: the sprite that holds the row (the card screens' panel);
 * the strip stays c pixels inside its left and right edges, and where it
 * is higher than the row's sprite, c pixels of the screen (c / 2 field
 * lines) inside its top and bottom.  MT_MARK_OVER: the ink of a picture
 * above or below the row in its room's columns (the save preview's time
 * under the place name, the panel's tab and rule there); the strip's rows
 * stay c field lines clear of it.
 */
#ifndef PORT_UI_TEST_MENU_TEXT_MARKS_H
#define PORT_UI_TEST_MENU_TEXT_MARKS_H

enum { MT_MARK_BESIDE = 0, MT_MARK_INSIDE = 1, MT_MARK_OVER = 2 };

typedef struct MtMark {
    short row;            /* the disc's texProperty index (a row of its table) */
    short kind;           /* MT_MARK_* */
    short x0, y0, x1, y1; /* the box on the screen */
    short c;              /* the clearance, pixels (MT_MARK_OVER: field lines) */
} MtMark;

/* clang-format off */
"""
MARKS_H = os.path.join(ROOT, "port", "ui", "test", "menu_text_marks.h")
DISC_ORDER = ("ntsc", "aug6", "jun26", "jpn", "kor", "cn")


def marks_text(pal):
    """the text of MARKS_H from the discs, or None without one of them"""
    out = [MARKS_HEAD]
    for slug in DISC_ORDER:
        try:
            disc = Disc(slug, BASEROM)
        except FileNotFoundError:
            return None
        marks = table_rows(pal, disc)[2]
        out.append("static const MtMark kMarks_%s[] = {\n" % slug)
        out += ["    {%d, %d, %d, %d, %d, %d, %d},\n" % m for m in marks]
        out.append("};\n")
    out.append("/* clang-format on */\n\n#endif /* PORT_UI_TEST_MENU_TEXT_MARKS_H */\n")
    return "".join(out)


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
        committed = [re.sub(r"\s+", " ", c) for c in committed]
        if committed != want:
            bad += 1
            say("%s: the committed rows differ from the disc's (%d committed, %d from the disc)" % (
                slug, len(committed), len(want)))
            for a, b in zip(committed, want):
                if a != b:
                    say("  committed %s\n  disc      %s" % (a, b))
        else:
            say("%s: %d rows, as the disc" % (slug, len(want)))
    text = marks_text(pal)
    if text is None:
        say("marks: skipped: no disc")
    elif not os.path.isfile(MARKS_H) or open(MARKS_H, encoding="utf-8").read() != text:
        bad += 1
        say("marks: %s differs from the discs' (write it with the marks command)" % MARKS_H)
    else:
        say("marks: %d lines, as the discs" % text.count("\n"))
    return 1 if bad else 0


BASEROM = None


def main(argv):
    global BASEROM
    if len(argv) == 2 and argv[0] in ("check", "marks"):
        BASEROM = argv[1]
        try:
            pal = Disc("pal", BASEROM)
        except FileNotFoundError as e:
            print("skipped: no disc (%s)" % e)
            return 0
        if argv[0] == "check":
            return cmd_check(pal)
        text = marks_text(pal)
        if text is None:
            print("skipped: no disc")
            return 0
        sys.stdout.write(text)
        return 0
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
