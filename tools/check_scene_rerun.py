#!/usr/bin/env python3
"""The start-up checks' gate: a check drawn at SCENE's own size runs again at a new one.

The renderer's start-up checks (port/render/rd_start_checks.h) run at the
SCENE size of the start (the title's).  When SCENE is made at a new size
(a resolution or window change, Original to Enhanced), rd_fog_path.c
rd__fog_scene_remade runs again only the checks of its list kSceneRerun;
every other unit keeps the start's verdict.  A check whose verdict holds at
one size and scale only (a case at SCENE's own size, a fit, a window chosen
by the steps, a table, a gate measured within a level) must be in that list,
or its unit draws in play at a scale its device check never drew.  This gate
fails when

  1. a check of the table (rd_start_checks.c kChecks) whose function reads
     SCENE's target (RD_TARGET_SCENE in its body) is neither in kSceneRerun
     nor in NOT_SCALED below with the reason its verdict holds at any size;
  2. an entry of NOT_SCALED is also in kSceneRerun, names no check of the
     table, or names one whose function no longer reads SCENE (a stale row);
  3. kSceneRerun is not in the table's order (rd__checks_round_end counts a
     check begun after a later one as out of order) or names an unknown check.

    python3 -I tools/check_scene_rerun.py [REPO]
    python3 -I tools/check_scene_rerun.py --selftest
"""

import re
import sys
from pathlib import Path

# the checks that draw at SCENE's size whose verdict holds at every size and
# scale: the reason, one line each
NOT_SCALED = {
    "RD_CHECK_DATE": "the DATE path's verdict, a property of the device, once a renderer",
    "RD_CHECK_FX_LOCAL": "whether the device offers the effects' local read",
    "RD_CHECK_VOLUME_FS": "the volumes' stencil entry: integer stencil writes, no coordinate arithmetic",
    "RD_CHECK_COMP_SPEC": "the composites' entry: the reference's statements, its texel reads at "
    "integer texel coordinates",
    "RD_CHECK_STENCIL_CUT": "the stencil outside the shadow window: a path choice, the rectangle "
    "the CPU's at every size",
    "RD_CHECK_FOG_EARLY": "the fog's same draws moved into SCENE's pass: no arithmetic changes",
    "RD_CHECK_MBLUR_PASS": "off in a release candidate and a release (the bench's alone)",
    "RD_CHECK_AURA_MOVE": "off in a release candidate and a release (the bench's alone)",
    "RD_CHECK_MBLUR_LOCAL": "the motion blur's own statements read through the local read",
    "RD_CHECK_VU_EARLY": "the twins differ from their entries by the early depth test alone",
    "RD_CHECK_ONEPASS_SCREEN": "the blender's arithmetic on a pair, the same at every size",
    "RD_CHECK_SHEET_ADD": "the device's rounding of a blend term on flat bands, and a bound "
    "summed per 64-GS-pixel cell: GS coordinates, no scale in either",
    "RD_CHECK_AURA_BAND": "the paste's own entries over fewer rows, their destination a copy of "
    "SCENE's rows at their own place: no arithmetic changes",
}

# the checks run at a new SCENE size that rd_fog_path.c brackets itself
BRACKETED = {"RD_CHECK_FOG", "RD_CHECK_MSAA_SHADOW"}


def table(start_checks_c):
    """(the RdCheckId order, {id: its function or None}) from kChecks"""
    order, fns = [], {}
    for m in re.finditer(
        r"\[(RD_CHECK_\w+)\]\s*=\s*\{\s*(?:\"[^\"]*\"|\w+)\s*,\s*(?:NULL|\w+)\s*,\s*(NULL|\w+)\s*,",
        start_checks_c,
    ):
        order.append(m.group(1))
        fns[m.group(1)] = None if m.group(2) == "NULL" else m.group(2)
    return order, fns


def enum_order(start_checks_h):
    """the RdCheckId enumerators in their order"""
    m = re.search(r"typedef enum RdCheckId \{(.*?)\} RdCheckId;", start_checks_h, re.S)
    if not m:
        return []
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    return [n for n in re.findall(r"\b(RD_CHECK_\w+)\b", body) if n != "RD_CHECK_COUNT"]


def bodies(sources):
    """{function: its body} for every `bool f(void)` defined at file scope"""
    out = {}
    for text in sources:
        for m in re.finditer(r"^bool (\w+)\(void\)\n\{\n(.*?)^\}\n", text, re.S | re.M):
            out[m.group(1)] = m.group(2)
    return out


def rerun_list(fog_path_c):
    m = re.search(r"static const RdCheckId kSceneRerun\[\] = \{(.*?)\};", fog_path_c, re.S)
    if not m:
        return None
    return re.findall(r"\b(RD_CHECK_\w+)\b", m.group(1))


def check(start_checks_h, start_checks_c, fog_path_c, sources, not_scaled=None):
    """the findings, one line each"""
    not_scaled = NOT_SCALED if not_scaled is None else not_scaled
    found = []
    order = enum_order(start_checks_h)
    _, fns = table(start_checks_c)
    body = bodies(sources)
    rerun = rerun_list(fog_path_c)
    if not order:
        return ["rd_start_checks.h: no RdCheckId enum"]
    if rerun is None:
        return ["rd_fog_path.c: no kSceneRerun list"]
    pos = {n: i for i, n in enumerate(order)}
    last = -1
    for n in rerun:
        if n not in pos:
            found.append(f"kSceneRerun names {n}, no check of the table")
            continue
        if pos[n] < last:
            found.append(f"kSceneRerun: {n} after a later check of the table (out of order)")
        last = max(last, pos[n])
        if n not in BRACKETED and fns.get(n) is None:
            found.append(f"kSceneRerun names {n}, which has no function in the table")
    scene = set()
    for n, fn in fns.items():
        if fn is not None and "RD_TARGET_SCENE" in body.get(fn, ""):
            scene.add(n)
    for n in sorted(scene, key=lambda x: pos.get(x, 1 << 30)):
        if n not in rerun and n not in not_scaled:
            found.append(
                f"{n} ({fns[n]}) draws at SCENE's size but is not run again at a new one: add it "
                "to rd_fog_path.c kSceneRerun, or to NOT_SCALED here with why its verdict holds "
                "at every size"
            )
    for n in sorted(not_scaled):
        if n in rerun:
            found.append(f"NOT_SCALED names {n}, which kSceneRerun runs again: one or the other")
        elif n not in fns:
            found.append(f"NOT_SCALED names {n}, no check of the table (a stale row)")
        elif n not in scene:
            found.append(f"NOT_SCALED names {n}, whose function no longer reads SCENE (a stale row)")
    return found


def selftest():
    h = "typedef enum RdCheckId {\n    RD_CHECK_A,\n    RD_CHECK_B, /* x */\n    RD_CHECK_C,\n    RD_CHECK_COUNT\n} RdCheckId;\n"
    c = (
        '    [RD_CHECK_A] = {"a", NULL, fa, NULL, false},\n'
        '    [RD_CHECK_B] = {"b", NULL, fb, "b", false},\n'
        '    [RD_CHECK_C] = {"c", NULL, fc, NULL, true},\n'
    )
    src = [
        "bool fa(void)\n{\n    return rd_target(RD_TARGET_SCENE).id != 0;\n}\n",
        "bool fb(void)\n{\n    return true;\n}\n",
        "bool fc(void)\n{\n    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);\n    return t;\n}\n",
    ]
    ok = "static const RdCheckId kSceneRerun[] = {\n    RD_CHECK_A, RD_CHECK_C,\n};\n"
    fails = 0
    if check(h, c, ok, src, {}) != []:
        print("selftest: a list holding every SCENE-sized check was refused")
        fails += 1
    missing = "static const RdCheckId kSceneRerun[] = {\n    RD_CHECK_A,\n};\n"
    got = check(h, c, missing, src, {})
    if len(got) != 1 or "RD_CHECK_C" not in got[0]:
        print(f"selftest: a SCENE-sized check left out was not found: {got}")
        fails += 1
    if check(h, c, missing, src, {"RD_CHECK_C": "a reason"}) != []:
        print("selftest: a check with its reason in NOT_SCALED was refused")
        fails += 1
    swapped = "static const RdCheckId kSceneRerun[] = {\n    RD_CHECK_C, RD_CHECK_A,\n};\n"
    got = check(h, c, swapped, src, {})
    if not any("out of order" in g for g in got):
        print(f"selftest: a list out of the table's order was not found: {got}")
        fails += 1
    got = check(h, c, ok, src, {"RD_CHECK_B": "stale"})
    if not any("no longer reads SCENE" in g for g in got):
        print(f"selftest: a stale NOT_SCALED row was not found: {got}")
        fails += 1
    got = check(h, c, ok, src, {"RD_CHECK_A": "both"})
    if not any("one or the other" in g for g in got):
        print(f"selftest: a row in both lists was not found: {got}")
        fails += 1
    print("check_scene_rerun selftest: " + ("ok" if fails == 0 else f"{fails} failures"))
    return 1 if fails else 0


def main(argv):
    if len(argv) > 1 and argv[1] == "--selftest":
        return selftest()
    root = Path(argv[1]) if len(argv) > 1 else Path(__file__).resolve().parent.parent
    render = root / "port" / "render"
    try:
        h = (render / "rd_start_checks.h").read_text()
        c = (render / "rd_start_checks.c").read_text()
        f = (render / "rd_fog_path.c").read_text()
        sources = [p.read_text() for p in sorted(render.glob("*.c"))]
    except OSError as e:
        print(f"check_scene_rerun: {e}")
        return 2
    found = check(h, c, f, sources)
    for line in found:
        print(f"check_scene_rerun: {line}")
    print(f"check_scene_rerun: {len(found)} problems")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
