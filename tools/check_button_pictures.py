#!/usr/bin/env python3
"""Every bindable control has a button picture or a written reason it has none.

A controller source (bindings.c gp_names, input.h ICO_GP_*) or a game button / action
(bindings.c target_names, input.h ICO_T_*) added without its picture was forgotten twice
(the Extra buttons and the full pulls of the triggers in v0.12.2).  This tool reads

  * the targets: the string initialiser of target_names[ICO_T_COUNT], cross-checked
    against the ICO_T_* enumerators before ICO_T_COUNT (same count, same order);
  * the controller sources: gp_names[ICO_GP_COUNT] minus "none", cross-checked against
    the ICO_GP_* enumerators (the count marker ICO_GP_BUTTONS and ICO_GP_COUNT are not
    sources; comments are stripped first, so a comment line inside the enum that starts
    with an id is not an enumerator);
  * the pictures: port/ui/pad_glyphs.cmake's lists _ui_pad_glyph_sets, each set's
    _ui_pad_glyph_set_<set> (the buttons it has a picture for; a set without its list
    fails) and _ui_pad_glyph_source_pictures (entries dir/file:source_name), and the .svg
    files of port/assets/buttons/ (a listed file that is missing fails, so does a file on
    disk the lists do not name);
  * the embedded tables: port/ui/pad_glyphs.c's s_embedded and s_srcEmbedded, each
    PG_REF(set, button) in them and each PG_AT_*(set) row macro expanded by its #define:
    a file the lists name that no table takes (built in, never read) fails, and so does a
    table entry no list names.

The rule: every cell (set, target) has its file <set>/<target>.svg or a `target` row in
tools/check_button_pictures_allow.txt; every source has a source picture or a `source`
row.  A row for something that has a picture, that names no existing target, source or
set, that is listed twice or that covers a cell another row covers, is stale and fails;
so does a row whose reason is fewer than three words.

  python3 -I tools/check_button_pictures.py --check
  python3 -I tools/check_button_pictures.py --self-test      (the rules on fixed inputs)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BINDINGS_C = "port/input/bindings.c"
INPUT_H = "port/input/input.h"
CMAKE = "port/ui/pad_glyphs.cmake"
PAD_GLYPHS_C = "port/ui/pad_glyphs.c"
# the tables of pad_glyphs.c that take the embedded files
EMBEDDED_TABLES = ("s_embedded", "s_srcEmbedded")
BUTTONS_DIR = "port/assets/buttons"
ALLOW = "tools/check_button_pictures_allow.txt"
MIN_REASON_WORDS = 3
FIX = "add the picture to port/ui/pad_glyphs.cmake or a row with the reason"
# an enumerator whose name differs from its string in target_names
TARGET_ALIASES = {"ach_page": "achievements_page"}
# count markers inside the ICO_GP_ enum: not sources
GP_MARKERS = ("ICO_GP_BUTTONS", "ICO_GP_COUNT")


def strip_comments(text):
    """C comments out, string literals kept (a // inside a string is not a comment)."""
    pat = re.compile(r'"(?:\\.|[^"\\])*"|/\*.*?\*/|//[^\n]*', re.S)
    return pat.sub(lambda m: m.group(0) if m.group(0)[0] == '"' else " ", text)


def string_list(text, name):
    """The strings of `name[...] = { ... };` (comments stripped first)."""
    m = re.search(re.escape(name) + r"\s*\[[^\]]*\]\s*=\s*\{(.*?)\}\s*;", strip_comments(text), re.S)
    if not m:
        raise ValueError(f"no initialiser of {name}")
    return re.findall(r'"((?:\\.|[^"\\])*)"', m.group(1))


def enumerators(text, prefix, count_name):
    """[(name, value)] of the enum that holds count_name, from its first enumerator up to
    and including count_name (comments stripped; `X = Y` takes Y's value)."""
    body = strip_comments(text)
    end = body.index(count_name + "\n") if (count_name + "\n") in body else body.index(count_name)
    start = body.rindex("enum", 0, end)
    block = body[body.index("{", start) + 1:body.index("}", end)]
    out, vals, nxt = [], {}, 0
    for item in block.split(","):
        item = item.strip()
        if not item:
            continue
        m = re.fullmatch(r"(" + prefix + r"\w*)(?:\s*=\s*(\w+))?", item)
        if not m:
            raise ValueError(f"enumerator not understood: {item!r}")
        if m.group(2) is not None:
            v = m.group(2)
            nxt = vals[v] if v in vals else int(v, 0)
        vals[m.group(1)] = nxt
        out.append((m.group(1), nxt))
        nxt += 1
        if m.group(1) == count_name:
            break
    return out


def cmake_list(text, name):
    body = re.sub(r"#[^\n]*", "", text)
    m = re.search(r"set\(\s*" + re.escape(name) + r"\s+(.*?)\)", body, re.S)
    if not m:
        raise ValueError(f"no set({name} ...) in {CMAKE}")
    return m.group(1).split()


def embedded_refs(text):
    """{"set/button"} of pad_glyphs.c's EMBEDDED_TABLES: each PG_REF(set, button) and each
    row macro PG_AT_*(set), expanded by the PG_REF(set, ...) of its #define."""
    body = strip_comments(text)
    macros = {}
    for m in re.finditer(r"#define\s+(PG_AT_\w+)\(\s*set\s*\)((?:[^\n]*\\\n)*[^\n]*)", body):
        macros[m.group(1)] = re.findall(r"PG_REF\(\s*set\s*,\s*(\w+)\s*\)", m.group(2))
    refs = set()
    for name in EMBEDDED_TABLES:
        m = re.search(r"\b" + name + r"\s*(?:\[[^\]]*\]\s*)+=\s*\{(.*?)\}\s*;", body, re.S)
        if not m:
            raise ValueError(f"no initialiser of {name} in {PAD_GLYPHS_C}")
        init = m.group(1)
        for mac, buttons in macros.items():
            for st in re.findall(r"\b" + mac + r"\(\s*(\w+)\s*\)", init):
                refs |= {f"{st}/{b}" for b in buttons}
        refs |= {f"{a}/{b}" for a, b in re.findall(r"\bPG_REF\(\s*(\w+)\s*,\s*(\w+)\s*\)", init)}
    return refs


def parse_allow(text):
    """([(kind, key, reason, lineno)], [errors])"""
    rows, errs = [], []
    for n, line in enumerate(text.splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        f = line.rstrip("\n").split("\t")
        if len(f) != 3 or f[0] not in ("target", "source") or not f[1].strip():
            errs.append(f"{ALLOW}:{n}: not `target<TAB><set or *>/<target><TAB><reason>` or "
                        f"`source<TAB><source><TAB><reason>`")
            continue
        if len(f[2].split()) < MIN_REASON_WORDS:
            errs.append(f"{ALLOW}:{n}: the row for {f[0]} \"{f[1]}\" has no reason (at least "
                        f"{MIN_REASON_WORDS} words)")
            continue
        rows.append((f[0], f[1].strip(), f[2].strip(), n))
    return rows, errs


def check(src):
    """src: {bindings, input_h, cmake, allow: text; exists: set of repo-relative paths;
    svgs: the .svg paths of port/assets/buttons}.  Returns the failure lines."""
    errs = []
    # (1) the targets
    names = string_list(src["bindings"], "target_names")
    enums = [n for n, _ in enumerators(src["input_h"], "ICO_T_", "ICO_T_COUNT")][:-1]
    want = [TARGET_ALIASES.get(e[len("ICO_T_"):].lower(), e[len("ICO_T_"):].lower()) for e in enums]
    if want != names:
        errs.append(f"button pictures: target_names ({len(names)}) and the ICO_T_ enumerators "
                    f"({len(enums)}) differ in count or order: {names} against {want}")
    # (2) the controller sources
    gp = string_list(src["bindings"], "gp_names")
    ge = enumerators(src["input_h"], "ICO_GP_", "ICO_GP_COUNT")
    count = dict(ge)["ICO_GP_COUNT"]
    srcs_enum = [n for n, _ in ge if n not in GP_MARKERS]
    if len(gp) != count or len(srcs_enum) != count:
        errs.append(f"button pictures: gp_names ({len(gp)}) and the ICO_GP_ enumerators "
                    f"({len(srcs_enum)} sources, ICO_GP_COUNT {count}) differ in count")
    if sorted(v for n, v in ge if n not in GP_MARKERS) != list(range(count)):
        errs.append("button pictures: the ICO_GP_ enumerators' values are not 0 .. ICO_GP_COUNT - 1 "
                    "once each (an alias other than ICO_GP_BUTTONS?)")
    sources = [s for s in gp if s != "none"]
    # (3) the pictures
    sets = cmake_list(src["cmake"], "_ui_pad_glyph_sets")
    entries = cmake_list(src["cmake"], "_ui_pad_glyph_source_pictures")
    listed, pieces = [], set()
    for s in sets:
        try:
            buttons = cmake_list(src["cmake"], f"_ui_pad_glyph_set_{s}")
        except ValueError:
            errs.append(f"button pictures: {CMAKE}: the set \"{s}\" has no list "
                        f"_ui_pad_glyph_set_{s} of its buttons")
            continue
        for b in buttons:
            listed.append(f"{s}/{b}")
            pieces.add((s, b))
    for _s, b in pieces:
        if b not in names:
            errs.append(f"button pictures: {CMAKE} names a picture \"{b}\" that is no target")
    src_pic = {}
    for e in entries:
        if ":" not in e:
            errs.append(f"button pictures: {CMAKE}: source picture entry \"{e}\" is not dir/file:source")
            continue
        f, s = e.split(":", 1)
        listed.append(f)
        src_pic[s] = f
        if s not in sources:
            errs.append(f"button pictures: {CMAKE}: the picture {f} is for \"{s}\", which is no "
                        f"controller source")
    for f in listed:
        if f"{BUTTONS_DIR}/{f}.svg" not in src["exists"]:
            errs.append(f"button pictures: {CMAKE} lists {BUTTONS_DIR}/{f}.svg, which is missing")
    for p in sorted(src["svgs"]):
        rel = p[len(BUTTONS_DIR) + 1:-len(".svg")]
        if rel not in listed:
            errs.append(f"button pictures: {p} is named by no list in {CMAKE} (list it there or "
                        f"delete it)")
    # the embedded tables against the lists, both ways
    refs = embedded_refs(src["pad_c"])
    for f in listed:
        if f not in refs:
            errs.append(f"button pictures: {CMAKE} embeds {f}.svg, which no table of "
                        f"{PAD_GLYPHS_C} ({', '.join(EMBEDDED_TABLES)}) takes")
    for f in sorted(refs):
        if f not in listed:
            errs.append(f"button pictures: {PAD_GLYPHS_C} takes {f}.svg, which no list in {CMAKE} "
                        f"embeds")
    # the rows
    rows, rerrs = parse_allow(src["allow"])
    errs += [f"button pictures: {e}" for e in rerrs]
    covered = {}
    seen = set()
    for kind, key, _reason, n in rows:
        if (kind, key) in seen:
            errs.append(f"button pictures: {ALLOW}:{n}: the row for {kind} \"{key}\" is listed twice")
            continue
        seen.add((kind, key))
        if kind == "source":
            if key not in sources:
                errs.append(f"button pictures: {ALLOW}:{n}: stale row: \"{key}\" is no controller "
                            f"source")
            elif key in src_pic:
                errs.append(f"button pictures: {ALLOW}:{n}: stale row: source \"{key}\" has a "
                            f"picture ({src_pic[key]}); remove the row")
            else:
                covered[("source", key)] = n
            continue
        if "/" not in key:
            errs.append(f"button pictures: {ALLOW}:{n}: target row \"{key}\" is not <set or *>/<target>")
            continue
        st, tg = key.split("/", 1)
        if tg not in names:
            errs.append(f"button pictures: {ALLOW}:{n}: stale row: \"{tg}\" is no target")
            continue
        if st != "*" and st not in sets:
            errs.append(f"button pictures: {ALLOW}:{n}: stale row: \"{st}\" is no picture set")
            continue
        for s in (sets if st == "*" else [st]):
            if (s, tg) in pieces:
                errs.append(f"button pictures: {ALLOW}:{n}: stale row: set \"{s}\" has a picture "
                            f"for target \"{tg}\" ({s}/{tg}.svg); remove the row")
            elif ("cell", s, tg) in covered:
                errs.append(f"button pictures: {ALLOW}:{n}: row \"{key}\" covers {s}/{tg}, which "
                            f"line {covered[('cell', s, tg)]} covers already")
            else:
                covered[("cell", s, tg)] = n
    for s in sets:
        for t in names:
            if (s, t) not in pieces and ("cell", s, t) not in covered:
                errs.append(f"button pictures: target \"{t}\" in set \"{s}\" has no picture and no "
                            f"row in {ALLOW} ({FIX})")
    for s in sources:
        if s not in src_pic and ("source", s) not in covered:
            errs.append(f"button pictures: source \"{s}\" has no picture and no row in {ALLOW} ({FIX})")
    return errs


def load():
    def rd(p):
        return (ROOT / p).read_text(encoding="utf-8")
    base = ROOT / BUTTONS_DIR
    svgs = sorted(p.relative_to(ROOT).as_posix() for p in base.rglob("*.svg"))
    return {"bindings": rd(BINDINGS_C), "input_h": rd(INPUT_H), "cmake": rd(CMAKE),
            "allow": rd(ALLOW), "svgs": svgs, "exists": set(svgs), "pad_c": rd(PAD_GLYPHS_C)}


# ---- the self-test: fixed in-memory inputs ------------------------------------------

_BINDINGS = ('static const char *const target_names[ICO_T_COUNT] = {\n'
             '    "l2", "cross", "start", /* the "a//b" shortcut */ "state_save"};\n'
             'static const char *const gp_names[ICO_GP_COUNT] = {\n'
             '    "none", "south", "back", "lefttrigger", "leftx-", "lefttrigger_full"};\n')
_INPUT_H = ("enum {\n    ICO_T_L2,\n    ICO_T_CROSS,\n    /* ICO_T_NOPE is a comment that\n"
            "       ICO_T_BAD) goes on */\n    ICO_T_START,\n    ICO_T_STATE_SAVE,\n    ICO_T_COUNT\n};\n"
            "enum {\n    ICO_GP_NONE = 0,\n    ICO_GP_SOUTH,\n    ICO_GP_BACK,\n    ICO_GP_LTRIGGER,\n"
            "    ICO_GP_BUTTONS, /* count of the value sources */\n    ICO_GP_LX_NEG = ICO_GP_BUTTONS,\n"
            "    /* the full pull\n       ICO_GP_FAKE (a comment) */\n    ICO_GP_LTRIGGER_FULL,\n"
            "    ICO_GP_COUNT\n};\n#define ICO_GP_AXIS_END ICO_GP_LTRIGGER_FULL\n")
_CMAKE = ("# a comment: set(_ui_pad_glyph_sets nope)\nset(_ui_pad_glyph_sets xbox wii)\n"
          "set(_ui_pad_glyph_set_xbox cross l2)\nset(_ui_pad_glyph_set_wii cross)\n"
          "set(_ui_pad_glyph_source_pictures\n    stages/l_full:lefttrigger_full\n)\n")
_ALLOW = ("# comment\ntarget\t*/start\tthe disc draws it as a word\n"
          "target\twii/l2\tthat controller has none\n"
          "target\t*/state_save\ta port shortcut shown as words\n"
          "source\tsouth\tshown through the game button\nsource\tback\tshown through the game button\n"
          "source\tlefttrigger\tshown through the game button\nsource\tleftx-\tstick direction as words\n")
_FILES = ["xbox/cross", "xbox/l2", "wii/cross", "stages/l_full"]
_PAD_C = ("#define PG_REF(set, b) {ui_pad_##set##_##b##_svg, &ui_pad_##set##_##b##_svg_size}\n"
          "#define PG_AT_FACES(set)                \\\n    [0] = PG_REF(set, cross)\n"
          "static const PgSource s_embedded[PG_SETS][PAD_GLYPHS_PIECES] = {\n"
          "    [0] = {PG_AT_FACES(xbox), [6] = PG_REF(xbox, l2)},\n"
          "    /* PG_REF(wii, l2) in a comment */\n    [1] = {PG_AT_FACES(wii)},\n};\n"
          "static const PgSource s_srcEmbedded[PG_SRCS] = {PG_REF(stages, l_full)};\n")


def _base():
    # each set lists its own buttons: wii has no l2 (a row says why)
    s = {"bindings": _BINDINGS, "input_h": _INPUT_H, "cmake": _CMAKE, "allow": _ALLOW,
         "pad_c": _PAD_C}
    svgs = [f"{BUTTONS_DIR}/{f}.svg" for f in _FILES]
    s["svgs"], s["exists"] = svgs, set(svgs)
    return s


def self_test():
    bad = []
    s = _base()
    errs = check(s)
    if errs:
        bad.append(f"the fixed good input fails: {errs}")

    def must_fail(label, mutate, needle):
        t = _base()
        mutate(t)
        got = check(t)
        if not any(needle in e for e in got):
            bad.append(f"{label}: expected a failure with {needle!r}, got {got}")

    must_fail("a new target", lambda t: (
        t.update(bindings=t["bindings"].replace('"state_save"', '"state_save", "newone"')),
        t.update(input_h=t["input_h"].replace("ICO_T_COUNT", "ICO_T_NEWONE,\n    ICO_T_COUNT", 1))),
        'target "newone" in set "xbox" has no picture and no row')
    must_fail("a new source", lambda t: (
        t.update(bindings=t["bindings"].replace('"lefttrigger_full"', '"lefttrigger_full", "misc1"')),
        t.update(input_h=t["input_h"].replace("    ICO_GP_COUNT", "    ICO_GP_MISC1,\n    ICO_GP_COUNT"))),
        'source "misc1" has no picture and no row in tools/check_button_pictures_allow.txt')
    must_fail("a stale row (a picture exists)", lambda t: t.update(
        allow=t["allow"] + "target\txbox/cross\tthe picture is there now\n"), "stale row")
    must_fail("a stale row (a source with a picture)", lambda t: t.update(
        allow=t["allow"] + "source\tlefttrigger_full\tpictured by the source list\n"), "has a picture")
    must_fail("a stale row (no such target)", lambda t: t.update(
        allow=t["allow"] + "target\t*/gone\tthe target was removed\n"), '"gone" is no target')
    must_fail("a stale row (no such source)", lambda t: t.update(
        allow=t["allow"] + "source\tgone\tthe source was removed\n"), '"gone" is no controller source')
    must_fail("a stale row (no such set)", lambda t: t.update(
        allow=t["allow"] + "target\tgone/start\tthe set was removed\n"), '"gone" is no picture set')
    must_fail("a row without a reason", lambda t: t.update(
        allow=t["allow"].replace("the disc draws it as a word", "words")), "has no reason")
    must_fail("a stray svg", lambda t: (t["svgs"].append(f"{BUTTONS_DIR}/xbox/extra.svg"),
                                         t["exists"].add(f"{BUTTONS_DIR}/xbox/extra.svg")),
              "named by no list")
    must_fail("a missing listed file", lambda t: (t["exists"].discard(f"{BUTTONS_DIR}/wii/cross.svg"),
                                                   t["svgs"].remove(f"{BUTTONS_DIR}/wii/cross.svg")),
              "wii/cross.svg, which is missing")
    must_fail("a set without its list", lambda t: t.update(
        cmake=t["cmake"].replace("set(_ui_pad_glyph_set_wii cross)\n", "")),
        'the set "wii" has no list _ui_pad_glyph_set_wii')
    must_fail("a button a set lacks, no row", lambda t: t.update(
        allow=t["allow"].replace("target\twii/l2\tthat controller has none\n", "")),
        'target "l2" in set "wii" has no picture and no row')
    must_fail("a row for a button the set has now", lambda t: (
        t.update(cmake=t["cmake"].replace("_wii cross)", "_wii cross l2)")),
        t["svgs"].append(f"{BUTTONS_DIR}/wii/l2.svg"), t["exists"].add(f"{BUTTONS_DIR}/wii/l2.svg")),
        'set "wii" has a picture for target "l2"')
    must_fail("a listed file no table takes", lambda t: t.update(
        pad_c=t["pad_c"].replace(", [6] = PG_REF(xbox, l2)", "")),
        "embeds xbox/l2.svg, which no table")
    must_fail("a table entry no list embeds", lambda t: t.update(
        pad_c=t["pad_c"].replace("{PG_AT_FACES(wii)}", "{PG_AT_FACES(wii), [6] = PG_REF(wii, l2)}")),
        "takes wii/l2.svg, which no list")
    must_fail("a row macro's set no list embeds", lambda t: t.update(
        pad_c=t["pad_c"].replace("    [1] = {PG_AT_FACES(wii)},\n",
                                 "    [1] = {PG_AT_FACES(wii)},\n    [2] = {PG_AT_FACES(ps)},\n")),
        "takes ps/cross.svg, which no list")
    must_fail("a source picture no table takes", lambda t: t.update(
        pad_c=t["pad_c"].replace("PG_REF(stages, l_full)", "")),
        "embeds stages/l_full.svg, which no table")
    # comments inside the enum: ICO_T_BAD / ICO_GP_FAKE are not read (the good input passes
    # only when they are not), and a real extra enumerator is a count mismatch
    must_fail("an enumerator without a name", lambda t: t.update(
        input_h=t["input_h"].replace("ICO_T_START,", "ICO_T_START,\n    ICO_T_EXTRA,")),
        "differ in count or order")
    for b in bad:
        print(f"button_pictures self-test: {b}", file=sys.stderr)
    print("button_pictures self-test: " + ("FAILED" if bad else "ok"))
    return 1 if bad else 0


def main():
    a = sys.argv[1:]
    if a == ["--self-test"]:
        return self_test()
    if a != ["--check"]:
        print(__doc__, file=sys.stderr)
        return 2
    errs = check(load())
    for e in errs:
        print(e, file=sys.stderr)
    print("button_pictures: " + (f"{len(errs)} failure(s)" if errs else "ok"))
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
