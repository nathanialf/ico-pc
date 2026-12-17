#!/usr/bin/env python3
"""check_rc_text.py: the rc-only tooling stays out of every release.

The release candidates' tooling (CMake ICO_RC_TOOLS, Gradle icoRcTools;
docs/BUILDING.md, "Release candidate tools") is compiled for a package
label ending in -rc<N> and for nothing else. Its mark is the English text of
the Main row it adds, "Share a bug report" (port/ui/strings_en.c
UI_STR_OPT_SHARE_REPORT). The package scripts (tools/package_*.sh) take
their switch from here and check what they built with it:

    check_rc_text.py --cmake-flag LABEL     prints -DICO_RC_TOOLS=ON or =OFF
    check_rc_text.py --gradle-flag LABEL    prints -PicoRcTools=true or =false
    check_rc_text.py --label LABEL FILE...  an rc label: every FILE holds the
                                            text; any other label (or ""):
                                            no FILE holds it
    check_rc_text.py [--headless] --expect present|absent FILE...
                                            --headless: the program has no
                                            renderer (CMake ICO_HEADLESS), so
                                            NATIVE_ON_MARK is not asked of it
    check_rc_text.py --diag present|absent FILE...
                                            issue 179's test build's marks
                                            (DIAG_MARKS) in every FILE, or in
                                            none (tools/package_android.sh:
                                            present in its diag179 variant
                                            alone)
    check_rc_text.py --dry present|absent FILE...
                                            the dry run's loss steps' marks
                                            (DRY_MARKS): present in the
                                            diag179-dry variant alone
    check_rc_text.py --asan present|absent FILE...
                                            the AddressSanitizer build's marks
                                            (ASAN_MARKS in a file's bytes, an
                                            APK entry named wrap.sh or the
                                            sanitizer's runtime): in every
                                            FILE of the asan variant
                                            (tools/package_android.sh
                                            ICO_PKG_VARIANT=asan), in none of
                                            any other package
    check_rc_text.py --selftest             this file's own cases, and the
                                            package scripts, CMakeLists.txt
                                            and app/build.gradle using it

A FILE that is a zip (an APK, an IPA, a zip) is read entry by entry, each
inflated; any other file is read as bytes. "Holds" is the text in UTF-8,
or, for the absent check, in UTF-16 (either byte order) too. The absent
check also looks for the rc bench's line marks (BENCH_MARKS: the window's
"window: bench: " lines, port/platform/window_bench.c, and the tables'
"bench: frame ", port/platform/bench_plan.c), which only an rc build's
Android program holds, so they are not asked for by the present check, the
native draw's old release candidate default's start line (NATIVE_MARKS,
port/render/rd_native.c: in no build since the native draw is on in a
release too), the flicker watch's and its cut watch's line marks (FLICK_MARKS:
port/render/rd_live_flick.c, port/platform/window_live.c; a release program
links neither: ico_render is a static library and only the rc window and
rd_replay_tool turn the watch on), the remote's line marks and its system log
tag (REMOTE_MARKS: port/platform/window_remote.c, remote_status.h; the
channel a host drives an rc build through over adb, docs/port/
ANDROID_REMOTE.md), the rc bench's rows that price this release's units
(BENCH_ROW_MARKS: port/render/rd_bench.c, which a release program does not
link; the selftest checks each mark is in rd_bench.c and in no other source a
release links, and that none of those calls rd_bench.c), the words a unit's
start line gives for a release candidate's own default (RC_WORDS_MARKS:
port/render/rd_rc_words.h RD_RC_DEFAULT_WORDS, the native draw's; the
selftest checks they are inside #if ICO_RC_TOOLS alone), and
issue 179's test build's marks (DIAG_MARKS, port/platform/window_diag179.c),
which only that rc variant holds. Both checks (absent and present) also
ask every FILE for the native draw's release start line (NATIVE_ON_MARK:
the native draw is on by default in a release and a release candidate
alike, the owner's ruling of 2026-12-02, so a program without that line
lacks the release's default), except a headless program (--headless: no
renderer is linked, so no renderer's line is in it); the selftest checks the sources of the
units the rulings of 2026-12-02, 2026-12-05 and 2026-12-12 turned on in a release (RELEASE_ON_UNITS) give their
release words outside any #if ICO_RC_TOOLS and their default macros 1 in
every build. The rc bench's hooks a release links by
design, dormant, are a written list (DORMANT_HOOKS: the floor and adreno rows,
the cost splits, the pinned rows' skips, the live check's held targets, the
RHI's draw gate), each switch checked to be called from the bench's sources
alone. Exit 0 when
the check passes, 1 when it fails (each file named), 2 for a bad call.
"""
import os
import re
import subprocess
import sys
import tempfile
import zipfile

TEXT = "Share a bug report"
BENCH_MARKS = ["window: bench: ", "bench: frame "]
DIAG_MARKS = ["window: diag179: "]
# the owner's dry-run variant's loss steps (ICO_DIAG179_DRYLOSS)
DRY_MARKS = ["window: diag179: dry run: "]
# the AddressSanitizer test build (docs/port/ANDROID_DIAGNOSTICS_ASAN.md, "The
# AddressSanitizer build"): an instrumented library calls the runtime's
# start, and the APK carries the runtime and the wrap script that preloads it
ASAN_MARKS = ["__asan_init", "libclang_rt.asan-"]
ASAN_ENTRY = re.compile(r"(^|/)(wrap\.sh|libclang_rt\.asan-[^/]*\.so)$")
# the native draw's old release candidate default's start line (port/render/rd_native.c before
# the owner's ruling of 2026-12-02 put the native draw on in a release): in no build now, still
# refused in a release's program
NATIVE_MARKS = ["native draw: on: release candidate default"]
# the native draw's start line in every build (port/render/rd_native.c RD_NATIVE_DRAW_DEFAULT,
# on in a release and a release candidate alike): every program checked holds it
NATIVE_ON_MARK = "native draw: on: the build's default, on in a release (no test word"
# the units on in a release by the owner's rulings of 2026-12-02, 2026-12-05 and 2026-12-12, not all of them
# byte-exact, each held to its own gate by its start-up check: (source, its default macro's source and line, the
# release words its start line gives); the selftest checks the words are outside any #if
# ICO_RC_TOOLS, the macro 1 in every build and no candidate-only words in the source
RELEASE_ON_WORDS = "the build's default, on in a release"
RELEASE_ON_UNITS = [
    ("port/render/rd_native.c", "port/render/rd_native.c", "#define RD_NATIVE_DRAW_DEFAULT 1"),
    ("port/render/rd_native_share.c", "port/render/rd_native_share.c",
     "#define RD_NATIVE_SHARE_DEFAULT 1"),
    ("port/render/rd_vtx_pos.c", "port/render/rd_vtx_pos.c", "#define RD_VTX_POS_DEFAULT 1"),
    ("port/render/rd_turn_all.c", "port/render/rd_turn_all.h", "#define RD_TURN_ALL_DEFAULT 1"),
    ("port/render/rd_soft_fold.c", "port/render/rd_soft_fold.h", "#define RD_SOFT_FOLD_DEFAULT 1"),
    ("port/render/rd_aa0_pairs.c", "port/render/rd_aa0_pairs.h", "#define RD_AA0_PAIRS_DEFAULT 1"),
    ("port/render/rd_sprite_straight.c", "port/render/rd_sprite_straight.h",
     "#define RD_SSTR_FADES_DEFAULT 1"),
    # the owner's word of 2026-12-05: four units on in a release candidate alone until then (the
    # fog's depth read in place rides fog early and has no default of its own)
    ("port/render/rd_fog_early.c", "port/render/rd_fog_early.h", "#define RD_FOG_EARLY_DEFAULT 1"),
    ("port/render/rd_glow_cleanup.c", "port/render/rd_glow_cleanup.h",
     "#define RD_GLOW_CLEANUP_DEFAULT 1"),
    ("port/render/rd_clear_due.c", "port/render/rd_clear_due.c", "#define RD_CLEAR_DUE_DEFAULT 1"),
    ("port/render/rd_sheet_add.c", "port/render/rd_sheet_add.h", "#define RD_SHEET_ADD_DEFAULT 1"),
    # the shadow volumes' shared side quads in their exact form (only the pairs whose two quads are
    # the same two primitives): exact, so on in every build behind its self-test; the earlier
    # form (every shared pair, not exact) is a bench row and a test word alone
    ("port/render/rd_volume_pairs.c", "port/render/rd_volume_pairs.h",
     "#define RD_VOLUME_PAIRS_DEFAULT 1"),
    # the owner's ruling for lamps of 2026-12-12 ("ship what is proven"): five exact units on in a
    # release candidate alone until then, each behind its start-up self-test, which refuses it
    # where the device draws its form apart (the shadow count's clip has no self-test: it stays)
    ("port/render/rd_vu_early.c", "port/render/rd_vu_early.h", "#define RD_VU_EARLY_DEFAULT 1"),
    ("port/render/rd_shadow_rects.c", "port/render/rd_shadow_rects.h",
     "#define RD_SHADOW_RECTS_DEFAULT 1"),
    ("port/render/rd_date_area.c", "port/render/rd_date_area.h", "#define RD_DATE_AREA_DEFAULT 1"),
    ("port/render/rd_depth_alone.c", "port/render/rd_depth_alone.h",
     "#define RD_DEPTH_ALONE_DEFAULT 1"),
    ("port/render/rd_tail_depth.c", "port/render/rd_tail_depth.h",
     "#define RD_TAIL_DEPTH_DEFAULT 1"),
]
# the flicker watch's lines and its cut watch's (port/render/rd_live_flick.c,
# port/platform/window_live.c, port/render/rd_bench_live.c), which only an rc
# build holds
FLICK_MARKS = ["flicker watch: ", "cut watch: "]
# the remote's lines and its system log tag (port/platform/window_remote.c,
# remote_status.h ICO_REMOTE_LOG_TAG), which only an rc build's Android
# program holds
REMOTE_MARKS = ["window: remote: ", "IcoRemote"]
# the rc bench's rows that price this release's units (port/render/rd_bench.c, which no
# release program links: nothing outside the bench and the tools calls it), one a unit:
# each the row's own text, held by rd_bench.c alone (the selftest checks the sources)
# the rc bench's hooks a release program links by design, dormant (written exception list):
# ico_render is one static library for the program and rd_replay_tool, whose host tests drive
# the bench in builds without ICO_RC_TOOLS, so these sources are in it and the program's own
# code calls their reads (each a test of a state that starts off: one load and branch a list
# or a draw). What turns them on is called from the bench's sources alone (rd_bench.c,
# rd_bench_run.c: never linked into a release program) or from the hook's own file; the
# selftest checks every call of each switch is in those files. (switch, the files that may
# call it, the hook's source)
DORMANT_HOOKS = [
    ("rd__floor_force", ("rd_bench.c", "rd_floor.c"), "port/render/rd_floor.c"),
    ("rd__floor_apply", ("rd_bench.c", "rd_floor.c"), "port/render/rd_floor.c"),
    ("rd__adreno_force", ("rd_bench.c", "rd_adreno_rows.c"), "port/render/rd_adreno_rows.c"),
    ("rd__cost_split_force", ("rd_bench.c", "rd_cost_split.c"), "port/render/rd_cost_split.c"),
    ("rd__cost_traffic_arm", ("rd_bench_run.c", "rd_cost_split.c"), "port/render/rd_cost_split.c"),
    ("rd__post_cost_force", ("rd_bench.c", "rd_post_cost.c"), "port/render/rd_post_cost.c"),
    ("rd__aura_cost_force", ("rd_bench.c", "rd_aura_cost.c"), "port/render/rd_aura_cost.c"),
    ("rd__bench_skip_set", ("rd_bench.c", "rd_bench_skip.c", "rd_floor.c"),
     "port/render/rd_bench_skip.c"),
    ("rd_live_held_take", ("rd_bench_run.c", "rd_live_held.c"), "port/render/rd_live_held.c"),
    ("rhi_bench_draw_gate", ("rd_floor.c", "rhi_backend.c"), "port/rhi/rhi_backend.c"),
    ("rd__zhide_arm", ("rd_zhide_model.c", "rd_zhide.c"), "port/render/rd_zhide.c"),
    ("rd__vis_bench_row", ("rd_bench.c", "rd_vis.c"), "port/render/rd_vis.c"),
    ("rd__upload_tex_first_set", ("rd_replay_tool.c", "rd_upload.c"), "port/render/rd_upload.c"),
]
# a unit's start line naming a release candidate's own default (port/render/rd_rc_words.h
# RD_RC_DEFAULT_WORDS and the native draw's words, inside #if ICO_RC_TOOLS alone: the selftest
# checks the sources), which a release's program never holds
RC_WORDS_MARKS = ["a release candidate's default"]
BENCH_ROW_MARKS = [
    "the shadow count's box from the volumes' vertices",
    "the shadow count by shadow_count_ps (not its fixed window",
    "the glow's WORK2 into WORK0 in one pass (not two",
    "the glow's rows pass over every row of WORK2",
    "the aura's AURA_WORK into WORK0 by fx_frame_ps",
    "the pause menu's textured draws by sprite_ps, font_sheet_ps",
    "the additive and subtractive VU passes by vu_np_ps and vu_ps",
    "the early twins vu_early_*_ps off",
    "lists 4-6's zero work drawn",
    "the shadow count and composites over the volumes' box (not once",
    "the shadow composites drawn whole on the snapshot path",
    "the depth copies with their stencil",
    "the last step's dead Z writes drawn",
    "the softening's SCENE into AA0 in one pass by its form's entry",
    "the aura's SCENE into ROWBOX by fx_aura_rows_ps (not its fixed taps",
    "the glow's paste's inside by fx_paste_straight_ps (not its lean entry",
    "the motion blur's inside by fx_mblur_lean_ps (not its table's entry",
    "the motion blur's DISPLAY by four loads in its other entry",
    "the fog in its own pass (not inside SCENE's pass)",
    "the present with its turn pass (not turned in one pass)",
    "the aura at the shadow break and its paste in the open pass",
    "its paste by fx_aura_lerp_ps (its own entry",
    "the fog by a copy of the depth (not read in place)",
    "the shadow volumes drawn whole (not their closed groups under the depth bounds)",
    "wholly hidden by depth left out",
    "list 0: the Hi-Z test on (tile profile)",
]
RC_LABEL = re.compile(r"-rc[0-9]+$")
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def is_rc(label):
    return bool(RC_LABEL.search(label or ""))


def needles(utf16):
    """TEXT (the present check), and with utf16 (the absent check) its
    UTF-16 forms and the bench's marks too"""
    out = [TEXT.encode("utf-8")]
    if utf16:
        out += [TEXT.encode("utf-16-le"), TEXT.encode("utf-16-be")]
        out += [m.encode("utf-8") for m in
                BENCH_MARKS + DIAG_MARKS + NATIVE_MARKS + FLICK_MARKS + REMOTE_MARKS +
                BENCH_ROW_MARKS + RC_WORDS_MARKS]
    return out


def hits(path, utf16, keys=None):
    """The places in path that hold the text (or keys): [path] or
    [path!entry, ...]."""
    found = []
    keys = needles(utf16) if keys is None else keys
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as z:
            for info in z.infolist():
                if info.is_dir():
                    continue
                data = z.read(info)
                if any(k in data for k in keys):
                    found.append("%s!%s" % (path, info.filename))
        return found
    with open(path, "rb") as f:
        data = f.read()
    return [path] if any(k in data for k in keys) else []


def check(expect, files, renderer=True):
    """renderer False: the program links no renderer (a headless build), so the
    native draw's start line is not asked of it"""
    bad = 0
    for path in files:
        if not os.path.isfile(path):
            print("check_rc_text: no file %s" % path)
            bad += 1
            continue
        h = hits(path, utf16=expect == "absent")
        if renderer and not hits(path, False, [NATIVE_ON_MARK.encode("utf-8")]):
            print("check_rc_text: FAIL: %s lacks the native draw's start line \"%s\": the "
                  "native draw is on by default in a release and a release candidate alike"
                  % (path, NATIVE_ON_MARK))
            bad += 1
            continue
        if expect == "absent" and h:
            for where in h:
                print("check_rc_text: FAIL: %s holds \"%s\" or a bench line's mark (%s): the "
                      "rc-only tooling is in a build that is not a release candidate's"
                      % (where, TEXT,
                         ", ".join('"%s"' % m for m in
                                   BENCH_MARKS + NATIVE_MARKS + FLICK_MARKS + REMOTE_MARKS +
                                   BENCH_ROW_MARKS + RC_WORDS_MARKS)))
            bad += 1
        elif expect == "present" and not h:
            print("check_rc_text: FAIL: %s lacks \"%s\": an rc package without its rc "
                  "tooling (ICO_RC_TOOLS not on)" % (path, TEXT))
            bad += 1
        else:
            print("check_rc_text: %s: \"%s\" %s" % (path, TEXT, expect))
    return 1 if bad else 0


def check_diag(expect, files, marks=None, what="issue 179's test build"):
    """issue 179's test build's marks in every file (present) or in none"""
    marks = DIAG_MARKS if marks is None else marks
    keys = [m.encode("utf-8") for m in marks]
    bad = 0
    for path in files:
        if not os.path.isfile(path):
            print("check_rc_text: no file %s" % path)
            bad += 1
            continue
        h = hits(path, False, keys)
        if expect == "absent" and h:
            for where in h:
                print("check_rc_text: FAIL: %s holds %s (%s) in a package "
                      "that is not that variant" % (where, what, ", ".join('"%s"' % m for m in marks)))
            bad += 1
        elif expect == "present" and not h:
            print("check_rc_text: FAIL: %s lacks %s's marks: the variant without its switch"
                  % (path, what))
            bad += 1
        else:
            print("check_rc_text: %s: %s %s" % (path, what, expect))
    return 1 if bad else 0


def asan_hits(path):
    """the places in path that hold an ASAN_MARKS mark, and in a zip the
    entries named wrap.sh or the sanitizer's runtime"""
    found = hits(path, False, [m.encode("utf-8") for m in ASAN_MARKS])
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as z:
            found += ["%s!%s" % (path, n) for n in z.namelist()
                      if ASAN_ENTRY.search(n) and "%s!%s" % (path, n) not in found]
    return found


def check_asan(expect, files):
    """the AddressSanitizer build's marks in every file (present) or in
    none (absent): such a package is never a release's or an ordinary rc's"""
    bad = 0
    for path in files:
        if not os.path.isfile(path):
            print("check_rc_text: no file %s" % path)
            bad += 1
            continue
        h = asan_hits(path)
        if expect == "absent" and h:
            for where in h:
                print("check_rc_text: FAIL: %s holds the AddressSanitizer build's marks "
                      "(%s, wrap.sh, the sanitizer's runtime) in a package that is not that "
                      "variant" % (where, ", ".join('"%s"' % m for m in ASAN_MARKS)))
            bad += 1
        elif expect == "present" and not h:
            print("check_rc_text: FAIL: %s lacks the AddressSanitizer build's marks: the "
                  "variant without its switch" % path)
            bad += 1
        else:
            print("check_rc_text: %s: the AddressSanitizer build %s" % (path, expect))
    return 1 if bad else 0


def code_lines(text):
    """(line number, text) of text with its /* */ comments blanked (string
    and character literals kept, so a "/*" inside one is no comment)."""
    out, i, n, mode = [], 0, len(text), None
    while i < n:
        c = text[i]
        if mode is None:
            if text.startswith("/*", i):
                end = text.find("*/", i + 2)
                end = n if end < 0 else end + 2
                out.append("".join("\n" if ch == "\n" else " " for ch in text[i:end]))
                i = end
                continue
            if c in "\"'":
                mode = c
        elif c == "\\":
            out.append(text[i:i + 2])
            i += 2
            continue
        elif c == mode or c == "\n":
            mode = None
        out.append(c)
        i += 1
    return list(enumerate("".join(out).split("\n"), 1))


def rc_outside(text, pattern, all_code, macro="ICO_RC_TOOLS"):
    """The line numbers of the C text's lines matching pattern that are not
    inside an #if naming macro (ICO_RC_TOOLS; without "!" or "||"; its #elif and
    #else parts are outside). all_code: every code line but the directives
    and the file's own header's #include."""
    stack, bad = [], []
    for ln, line in code_lines(text):
        m = re.match(r"\s*#\s*(\w+)(.*)", line)
        if m:
            kw, cond = m.group(1), m.group(2)
            if kw in ("if", "ifdef", "ifndef"):
                stack.append(kw == "if" and re.search(r"\b%s\b" % macro, cond) is not None
                             and "!" not in cond and "||" not in cond)
            elif kw in ("elif", "else") and stack:
                stack[-1] = False
            elif kw == "endif" and stack:
                stack.pop()
            continue
        if not line.strip() or (all_code and not stack and
                                re.match(r'\s*#\s*include\s+"window_(capture|bench|diag179|remote|held)\.h"',
                                         line)):
            continue
        if re.search(pattern, line) and not any(stack):
            bad.append(ln)
    return bad


def cmake_outside_rc(text, names, strict=True):
    """strict: the line numbers naming one of names outside an
    if(ICO_RC_TOOLS AND ANDROID) block (its else part outside), except a
    test program's add_executable(<name>_test ...) line; not strict: the
    lines naming them inside such a block."""
    stack, bad, inside = [], [], []
    for ln, line in enumerate(text.split("\n"), 1):
        code = line.split("#", 1)[0]
        if re.match(r"\s*if\s*\(", code):
            stack.append(re.match(r"\s*if\s*\(\s*ICO_RC_TOOLS\s+AND\s+ANDROID\s*\)", code)
                         is not None)
        elif re.match(r"\s*(else|elseif)\s*\(", code) and stack:
            stack[-1] = False
        elif re.match(r"\s*endif\s*\(", code) and stack:
            stack.pop()
        if not any(re.search(r"(^|[\s/])%s\b" % re.escape(nm), code) for nm in names):
            continue
        if any(stack):
            inside.append(ln)
        elif not re.match(r"\s*add_executable\(\w+_test\s", code):
            bad.append(ln)
    return bad if strict else inside


def selftest():
    fails = []

    def ok(cond, what):
        if not cond:
            fails.append(what)

    for label, want in [("v0.8.5-rc1", True), ("v0.8.5-rc12", True), ("v0.8.2-rc0", True),
                        ("v0.8.5", False), ("v0.8.5-rc", False), ("test-rc1-x", False),
                        ("", False), (None, False), ("v0.4.4-handprobe", False)]:
        ok(is_rc(label) == want, "is_rc(%r) is %s" % (label, not want))
    with tempfile.TemporaryDirectory() as d:
        def put(name, data):
            p = os.path.join(d, name)
            with open(p, "wb") as f:
                f.write(data)
            return p

        on = NATIVE_ON_MARK.encode() + b", no device-table row on this GPU)\0"
        plain = put("plain.bin", b"\x7fELF" + b"\0" * 64 + b"Save a picture for a bug report\0" +
                    on)
        marked = put("marked.bin", b"\x7fELF" + b"\0" * 64 + TEXT.encode() + b"\0" + on)
        bare = put("bare.bin", b"\x7fELF" + b"\0" * 64 + b"Save a picture for a bug report\0")
        bench = put("bench.bin", b"\x7fELF" + b"\0" * 64 + b"window: bench: on (a release\0" + on)
        tables = put("tables.bin", b"\x7fELF" + b"\0" * 64 + b"bench: frame %d of %d\0" + on)
        native = put("native.bin", b"\x7fELF" + b"\0" * 64 +
                     b"native draw: on: release candidate default (no test word\0" + on)
        remote = put("remote.bin", b"\x7fELF" + b"\0" * 64 + b"window: remote: on (a release\0" + on)
        rtag = put("rtag.bin", b"\x7fELF" + b"\0" * 64 + b"IcoRemote\0seq=%llu stage=%s\0" + on)
        wide = put("wide.bin", b"\0" * 16 + TEXT.encode("utf-16-le") + b"\0\0" + on)
        zin = os.path.join(d, "marked.apk")
        with zipfile.ZipFile(zin, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("classes.dex", b"dex\n035\0" + b"x" * 100)
            z.writestr("lib/arm64-v8a/libmain.so", b"\x7fELF" + b"y" * 4000 + TEXT.encode() + on)
        zout = os.path.join(d, "plain.apk")
        with zipfile.ZipFile(zout, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("classes.dex", b"dex\n035\0" + b"x" * 100)
            z.writestr("lib/arm64-v8a/libmain.so", b"\x7fELF" + b"y" * 4000 + on)
            z.writestr("resources.arsc", "Share a bug".encode("utf-16-le"))
        zwide = os.path.join(d, "wide.apk")
        with zipfile.ZipFile(zwide, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("resources.arsc", TEXT.encode("utf-16-le"))
            z.writestr("lib/arm64-v8a/libmain.so", b"\x7fELF" + on)
        ok(hits(plain, True) == [], "a file without the text")
        ok(hits(bench, True) == [bench] and hits(tables, True) == [tables],
           "the bench's marks are looked for in the absent check")
        ok(hits(bench, False) == [] and hits(tables, False) == [],
           "the present check asks for the row's text alone")
        ok(check("absent", [bench]) == 1 and check("absent", [tables]) == 1,
           "absent fails on the bench's marks")
        ok(hits(native, True) == [native] and hits(native, False) == [] and
           check("absent", [native]) == 1,
           "absent fails on the native draw's release candidate default")
        ok(hits(remote, True) == [remote] and hits(rtag, True) == [rtag] and
           hits(remote, False) == [] and check("absent", [remote]) == 1 and
           check("absent", [rtag]) == 1,
           "absent fails on the remote's line mark and its system log tag")
        ok(hits(marked, False) == [marked], "a file with the text")
        ok(hits(wide, True) == [wide] and hits(wide, False) == [],
           "UTF-16 is looked for in the absent check alone")
        ok(hits(zin, False) == [zin + "!lib/arm64-v8a/libmain.so"], "an inflated zip entry")
        ok(hits(zout, True) == [], "a zip without the text")
        ok(hits(zwide, True) == [zwide + "!resources.arsc"], "a UTF-16 zip entry")
        ok(check("absent", [plain, zout]) == 0, "absent passes on the plain files")
        ok(check("absent", [plain, marked]) == 1, "absent fails on a marked file")
        ok(check("absent", [zwide]) == 1, "absent fails on a UTF-16 entry")
        ok(check("present", [marked, zin]) == 0, "present passes on the marked files")
        ok(check("present", [plain]) == 1, "present fails on a plain file")
        ok(check("absent", [os.path.join(d, "missing")]) == 1, "a missing file fails")
        ok(check("absent", [bare]) == 1 and check("present", [bare]) == 1,
           "a program without the native draw's release start line fails both checks")
        ok(check("absent", [bare], renderer=False) == 0 and
           check("absent", [marked], renderer=False) == 1,
           "a headless program is not asked for the native draw's line, the rest still is")
        ok(hits(plain, True) == [] and hits(zout, True) == [],
           "the native draw's release start line is no rc mark")
        me = os.path.abspath(__file__)
        for args, rc in [(["--label", "v0.8.5", plain], 0), (["--label", "v0.8.5", marked], 1),
                         (["--label", "v0.8.5-rc2", marked], 0),
                         (["--label", "v0.8.5-rc2", plain], 1), (["--label", "", marked], 1)]:
            r = subprocess.run([sys.executable, "-I", me] + args, capture_output=True)
            ok(r.returncode == rc, "%s exits %d (%d)" % (args[:2], rc, r.returncode))
    for flag, label, want in [("--cmake-flag", "v0.8.5-rc1", "-DICO_RC_TOOLS=ON"),
                              ("--cmake-flag", "v0.8.5", "-DICO_RC_TOOLS=OFF"),
                              ("--cmake-flag", "", "-DICO_RC_TOOLS=OFF"),
                              ("--gradle-flag", "v0.8.5-rc3", "-PicoRcTools=true"),
                              ("--gradle-flag", "v0.8.5", "-PicoRcTools=false")]:
        r = subprocess.run([sys.executable, "-I", os.path.abspath(__file__), flag, label],
                           capture_output=True, text=True)
        ok(r.returncode == 0 and r.stdout.strip() == want, "%s %r prints %s (%r)"
           % (flag, label, want, r.stdout.strip()))

    # the row's English text is this file's mark
    def read(rel):
        with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
            return f.read()

    # the shaders' sources are text inside a Windows program (Direct3D 11
    # compiles them at run time), comments and all: none holds a mark the
    # absent check refuses (v0.12.0's Windows package was refused for
    # blit.hlsl's comment on flick_tiles_ps, which held FLICK_MARKS[0])
    sdir = os.path.join(ROOT, "port", "shaders")
    for name in sorted(os.listdir(sdir)):
        if name.endswith((".hlsl", ".hlsli")):
            with open(os.path.join(sdir, name), "rb") as f:
                body = f.read()
            held = [k.decode("utf-8", "replace") for k in needles(True) if k in body]
            ok(held == [], "port/shaders/%s holds %r, which a release's Windows program "
               "would hold with it" % (name, held))

    en = read("port/ui/strings_en.c")
    m = re.search(r'\[UI_STR_OPT_SHARE_REPORT\]\s*=\s*"([^"]*)"', en)
    ok(m is not None and m.group(1) == TEXT,
       "strings_en.c's UI_STR_OPT_SHARE_REPORT is \"%s\"" % TEXT)
    ok(re.search(r"#if ICO_RC_TOOLS\s*\n\s*\[UI_STR_OPT_SHARE_REPORT\]", en) is not None,
       "strings_en.c's row text is inside #if ICO_RC_TOOLS")
    # the switch is off unless asked for, and asked for by the label alone
    cm = read("CMakeLists.txt")
    ok(re.search(r"if\(ICO_HEADLESS\)\s*set\(_ico_rc_headless --headless\)", cm) is not None and
       "${_ico_rc_headless} --expect ${_ico_rc_expect}" in cm,
       "CMakeLists.txt: rc_tools_binary passes --headless for a headless ico_pc (no renderer, "
       "no native draw's line)")
    ok(re.search(r'option\(ICO_RC_TOOLS "[^"]*" OFF\)', cm) is not None,
       "CMakeLists.txt: option(ICO_RC_TOOLS ... OFF)")
    ok('MATCHES "-rc[0-9]+$"' in cm, "CMakeLists.txt refuses ICO_RC_TOOLS with a release label")
    gr = read("android/app/build.gradle")
    ok("findProperty('icoRcTools') ?: 'false'" in gr, "build.gradle: icoRcTools false by default")
    ok("/.*-rc[0-9]+/" in gr, "build.gradle refuses icoRcTools with a release label")
    ok('android:enabled="${icoRcTools}"' in read("android/app/src/main/AndroidManifest.xml"),
       "the manifest's report provider is enabled by icoRcTools alone")
    for script, flag in [("package_linux.sh", "--cmake-flag"), ("package_win.sh", "--cmake-flag"),
                         ("package_macos.sh", "--cmake-flag"), ("package_ios.sh", "--cmake-flag"),
                         ("package_android.sh", "--gradle-flag")]:
        s = read("tools/" + script)
        ok("check_rc_text.py" in s and flag in s and "--label" in s,
           "tools/%s takes %s from check_rc_text.py and checks its program with --label"
           % (script, flag))
        ok(re.search(r"ICO_RC_TOOLS=(ON|1)|icoRcTools=true", s) is None,
           "tools/%s never turns the rc tooling on by itself" % script)
    # the frames of the opening an rc build saves by itself
    # (port/platform/window_capture.h) and the bench that measures kept
    # frames (port/platform/window_bench.h): compiled on Android with
    # ICO_RC_TOOLS on alone, every call in window_host.c inside the #if
    for part in ("capture", "bench", "remote"):
        pat_call = r"\bwindow_%s_\w+\s*\(" % part
        for rel, pat in [("port/platform/window_host.c", pat_call),
                         ("port/platform/window_%s.h" % part, pat_call),
                         ("port/platform/window_%s.c" % part, r"\S")]:
            text = read(rel)
            seen = [ln for ln, _ in code_lines(text) if re.search(pat, _)]
            outside = rc_outside(text, pat, rel.endswith(".c") and "window_host" not in rel)
            ok(seen != [], "%s names window_%s" % (rel, part))
            ok(outside == [], "%s: lines %s outside #if ICO_RC_TOOLS" % (rel, outside))
    rc_sources = ("window_capture.c", "capture_trigger.c", "window_bench.c", "bench_plan.c",
                  "bench_rows.c", "bench_pic.c", "rd_bench_run.c", "window_live.c", "bench_live.c",
                  "rd_bench_live.c", "rd_bench_why.c", "window_diag179.c", "diag179_plan.c",
                  "window_remote.c", "remote_cmd.c", "remote_status.c", "rd_rc_paths.c",
                  "window_held.c", "bench_held.c", "remote_touch.c", "window_blind.c",
                  "blind_ab.c")
    for rel in ["CMakeLists.txt", "port/platform/CMakeLists.txt", "port/input/CMakeLists.txt"]:
        bad = cmake_outside_rc(read(rel), rc_sources)
        ok(bad == [], "%s: the rc tooling's sources outside if(ICO_RC_TOOLS AND ANDROID) at %s"
           % (rel, bad))
    for name in ("window_capture.c", "window_bench.c", "bench_plan.c", "bench_rows.c",
                 "bench_pic.c", "rd_bench_run.c", "window_live.c", "bench_live.c",
                 "rd_bench_live.c", "rd_bench_why.c", "window_remote.c", "remote_cmd.c",
                 "remote_status.c", "rd_rc_paths.c", "diag179_plan.c", "window_held.c",
                 "bench_held.c", "remote_touch.c", "window_blind.c", "blind_ab.c"):
        ok(cmake_outside_rc(read("CMakeLists.txt"), (name,), strict=False) != [],
           "CMakeLists.txt adds %s (inside the rc block)" % name)
    # the remote (window_remote.h): window_bench.c's call of it and the rc
    # paths' reader wholly inside #if ICO_RC_TOOLS; the menu cursor's reader
    # it shares with issue 179's test build compiled for these two alone; no
    # broadcast receiver or service in the manifest (the channel is a file in
    # the app's own folder: no component is exported for it)
    for rel, pat in [("port/platform/window_bench.c", r"\bwindow_remote_\w+\s*\("),
                     ("port/render/rd_rc_paths.c", r"\S")]:
        text = read(rel)
        if rel.endswith("rd_rc_paths.c"):
            # the reader's own file: listed in the rc block (above); its
            # code is the renderer's plain reads
            ok(re.search(r"\brd_rc_path\b", text) is not None, "%s defines rd_rc_path" % rel)
            continue
        seen = [ln for ln, _ in code_lines(text) if re.search(pat, _)]
        ok(seen != [], "%s names window_remote" % rel)
        ok(rc_outside(text, pat, False) == [], "%s: window_remote calls outside #if ICO_RC_TOOLS"
           % rel)
    # the remote's fingers (port/input/remote_touch.h): input_sdl.c's entry for
    # them, its touch screen reader and its include of remote_touch.h, and
    # their declarations in input_sdl.h, inside #if ICO_RC_TOOLS (the source
    # itself is listed in the rc block above)
    for rel in ("port/input/input_sdl.c", "port/input/input_sdl.h"):
        text = read(rel)
        pat = (r"\bico_input_sdl_remote_\w+|\bIcoRemoteTouchNow\b|remote_touch\.h|"
               r"\bico_remote_finger")
        seen = [ln for ln, _ in code_lines(text) if re.search(pat, _)]
        ok(seen != [], "%s names the remote's fingers" % rel)
        ok(rc_outside(text, pat, False) == [],
           "%s: the remote's fingers outside #if ICO_RC_TOOLS at %s" % (rel, rc_outside(text, pat,
                                                                                     False)))
    # the blind test (window_blind.h, port/render/rd_blind.h): the window's
    # side and its header wholly inside #if ICO_RC_TOOLS, the renderer's
    # switches and their declarations too, and the remote's calls of it
    for rel, pat, whole in [("port/platform/window_blind.c", r"\S", True),
                            ("port/platform/window_blind.h", r"\bwindow_blind_\w+\s*\(", False),
                            ("port/platform/window_remote.c", r"\bwindow_blind_\w+\s*\(", False),
                            ("port/render/rd_blind.h", r"\brd_\w+_blind_set\b", False),
                            ("port/render/rd_glow_hold.c", r"\brd_glow_blind_set\b|\bblindArm\b",
                             False)]:
        text = read(rel)
        seen = [ln for ln, _ in code_lines(text) if re.search(pat, _)]
        ok(seen != [], "%s names the blind test" % rel)
        ok(rc_outside(text, pat, whole) == [],
           "%s: the blind test outside #if ICO_RC_TOOLS at %s" % (rel, rc_outside(text, pat, whole)))
    # the held frames (window_held.h): its header and source wholly inside
    # #if ICO_RC_TOOLS, and its calls from the bench and the remote
    for rel, pat in [("port/platform/window_held.h", r"\bwindow_held_\w+\s*\("),
                     ("port/platform/window_held.c", r"\S"),
                     ("port/platform/window_bench.c", r"\bwindow_held_\w+\s*\("),
                     ("port/platform/window_remote.c", r"\bwindow_held_\w+\s*\(")]:
        text = read(rel)
        seen = [ln for ln, _ in code_lines(text) if re.search(pat, _)]
        ok(seen != [], "%s names window_held" % rel)
        ok(rc_outside(text, pat, rel.endswith("window_held.c")) == [],
           "%s: window_held lines outside #if ICO_RC_TOOLS" % rel)
    um = read("port/ui/ui_mouse.c")
    ok(re.search(r"#if ICO_DIAG179 \|\| \(defined\(ICO_RC_TOOLS\) && ICO_RC_TOOLS && "
                 r"defined\(__ANDROID__\)\)\s*\nint ui_mouse_d179_menu", um) is not None,
       "ui_mouse.c: ui_mouse_d179_menu for issue 179's test build and an rc Android build alone")
    man = read("android/app/src/main/AndroidManifest.xml")
    ok("<receiver" not in man and "<service" not in man,
       "AndroidManifest.xml declares no receiver or service (the remote is a file channel)")
    ok(read("port/platform/remote_status.h").count('#define ICO_REMOTE_LOG_TAG "IcoRemote"') == 1
       and "window: remote: " in read("port/platform/window_remote.c"),
       "REMOTE_MARKS are the remote's own tag and line mark")
    # issue 179's test build: off unless asked for, an rc variant alone, every
    # call and its whole source inside #if ICO_DIAG179
    cm = read("CMakeLists.txt")
    ok(re.search(r'option\(ICO_DIAG179 "[^"]*" OFF\)', cm) is not None,
       "CMakeLists.txt: option(ICO_DIAG179 ... OFF)")
    ok(re.search(r"if\(NOT ICO_RC_TOOLS OR NOT ANDROID\)\s*\n\s*message\(FATAL_ERROR", cm)
       is not None, "CMakeLists.txt refuses ICO_DIAG179 outside an Android rc")
    ok(cmake_outside_rc(cm, ("window_diag179.c",), strict=False) != [],
       "CMakeLists.txt adds window_diag179.c (inside the rc block)")
    ok("findProperty('icoDiag179') ?: 'false'" in gr and "icoDiag179 && !icoRcTools" in gr,
       "build.gradle: icoDiag179 false by default, refused without icoRcTools")
    ok('option(ICO_DIAG179_HOST_TEST' in cm and 'NOT "${ICO_VERSION_LABEL}" STREQUAL ""' in cm,
       "CMakeLists.txt: ICO_DIAG179_HOST_TEST refused with a version label")
    for script in ("package_linux.sh", "package_win.sh", "package_macos.sh", "package_ios.sh",
                   "package_android.sh", "package_common_lib.sh"):
        ok("ICO_DIAG179_HOST_TEST" not in read("tools/" + script),
           "tools/%s never names ICO_DIAG179_HOST_TEST" % script)
    m = re.search(r"if \(icoDiag179\) \{\s*java\.srcDirs \+= 'src/diag179/java'\s*\}", gr)
    ok(m is not None and gr.count("src/diag179") == 1,
       "build.gradle adds src/diag179/java (DiagRestart) with icoDiag179 alone")
    pa = read("tools/package_android.sh")
    ok("--diag" in pa and "ICO_PKG_VARIANT" in pa and 'diag_flag="-PicoDiag179=false"' in pa,
       "tools/package_android.sh checks the test build's marks and passes it off by default")
    ok("--dry" in pa and 'dry_flag="-PicoDiag179Dry=false"' in pa,
       "tools/package_android.sh checks the dry run's marks and passes it off by default")
    ok("findProperty('icoDiag179Dry') ?: 'false'" in gr and "icoDiag179Dry && !icoDiag179" in gr,
       "build.gradle: icoDiag179Dry false by default, refused without icoDiag179")
    for rel, pat in [("port/platform/window_bench.c", r"\bwindow_diag179_\w+\s*\("),
                     ("port/platform/window_switch.c", r"\bwindow_diag179_\w+\s*\("),
                     ("port/platform/window_diag179.c", r"\S"),
                     ("port/rhi/vk/vk_device.c", r"\bvkr_d179_robust_pick\b")]:
        text = read(rel)
        seen = [ln for ln, _ in code_lines(text) if re.search(pat, _)]
        outside = rc_outside(text, pat, rel.endswith("window_diag179.c"), "ICO_DIAG179")
        ok(seen != [], "%s names the test build" % rel)
        ok(outside == [], "%s: lines %s outside #if ICO_DIAG179" % (rel, outside))
    sample = ("#include \"a.h\"\n#if ICO_RC_TOOLS && defined(__ANDROID__)\nint f(void);\n"
              "#else\nint g(void);\n#endif\n/* f(\n */ int h; \"/*\" ;\n#if !ICO_RC_TOOLS\n"
              "int k;\n#endif\n")
    ok(rc_outside(sample, r"\bint\b", False) == [5, 8, 10], "rc_outside's own case %s"
       % rc_outside(sample, r"\bint\b", False))
    cm = ("if(ICO_RC_TOOLS AND ANDROID)\n  x window_capture.c\nelse()\n  window_capture.c\n"
          "endif()\nadd_executable(capture_trigger_test t.c capture_trigger.c)\n"
          "add_executable(bench_plan_test t.c bench_plan.c)\n")
    ok(cmake_outside_rc(cm, ("window_capture.c", "capture_trigger.c", "bench_plan.c")) == [4],
       "cmake_outside_rc's own case %s" % cmake_outside_rc(cm, ("window_capture.c",
                                                                "capture_trigger.c",
                                                                "bench_plan.c")))
    # the switch read by value everywhere: a bare #ifdef ICO_RC_TOOLS (or #if defined(...)
    # alone) is true where a header defined it 0 (eight headers do, for builds without it), so
    # it is refused; #ifndef ICO_RC_TOOLS only as such a header's default (#define ... 0 next)
    bare = []
    for top, dirs, names in os.walk(os.path.join(ROOT, "port")):
        for nm in names:
            if not nm.endswith((".c", ".h", ".cpp", ".m", ".mm")):
                continue
            path = os.path.join(top, nm)
            with open(path, encoding="utf-8", errors="replace") as f:
                lines = f.read().split("\n")
            for i, ln in enumerate(lines):
                if re.match(r"\s*#\s*(ifdef\s+ICO_RC_TOOLS\b|(el)?if\s+defined\s*\(?\s*ICO_RC_TOOLS"
                            r"\s*\)?\s*(//.*|/\*.*)?$)", ln):
                    bare.append("%s:%d" % (os.path.relpath(path, ROOT), i + 1))
                elif re.match(r"\s*#\s*ifndef\s+ICO_RC_TOOLS\b", ln) and not (
                        i + 1 < len(lines) and
                        re.match(r"\s*#\s*define\s+ICO_RC_TOOLS\s+0\b", lines[i + 1])):
                    bare.append("%s:%d" % (os.path.relpath(path, ROOT), i + 1))
    ok(bare == [], "ICO_RC_TOOLS tested by its definition alone (use #if defined(ICO_RC_TOOLS) "
       "&& ICO_RC_TOOLS): %s" % bare)
    # the bench rows' marks: each in rd_bench.c's code, in no other source a release program
    # links (port/: every .c but rd_bench.c, the rc tooling's sources, the tests and the tools),
    # and rd_bench.c itself called from none of them; a binary holding one fails --label
    bench_src = read("port/render/rd_bench.c")
    # (rd_diag179_tool.c: rd_replay_tool's alone, port/render/rd_bench.cmake)
    rc_only = set(rc_sources) | {"rd_bench.c", "rd_bench_fx.c", "rd_nodual_bench.c",
                                 "rd_zhide_model.c",
                                 "rd_bench_undo.c", "window_diag179.c", "rd_diag179_tool.c"}
    linked = {}
    for top, dirs, names in os.walk(os.path.join(ROOT, "port")):
        dirs[:] = [x for x in dirs if x not in ("test", "tools")]
        for nm in names:
            if nm.endswith(".c") and nm not in rc_only:
                with open(os.path.join(top, nm), encoding="utf-8", errors="replace") as f:
                    linked[os.path.relpath(os.path.join(top, nm), ROOT)] = f.read()
    for mark in BENCH_ROW_MARKS:
        ok(mark in bench_src, "rd_bench.c holds the bench row mark %r" % mark)
        where = [rel for rel, text in linked.items() if mark in text]
        ok(where == [], "the bench row mark %r is in a source a release links: %s" % (mark, where))
    # the dormant hooks: each switch defined in its source and called from nowhere else a
    # release links but the files listed
    for fn, allowed, src in DORMANT_HOOKS:
        ok(re.search(r"\b%s\s*\(" % fn, read(src)) is not None, "%s defines %s" % (src, fn))
        callers = sorted(rel for rel, text in linked.items()
                         if os.path.basename(rel) not in allowed and
                         re.search(r"\b%s\s*\(" % fn, "\n".join(t for _, t in code_lines(text))))
        ok(callers == [], "%s (a dormant hook's switch) called from %s" % (fn, callers))
    # the release candidate's default's words: a string holding them only inside #if
    # ICO_RC_TOOLS in the sources a release links
    for rel, text in linked.items():
        out = rc_outside(text, r'"[^"\n]*a release candidate\'s default', False)
        ok(out == [], "%s: a release candidate's default's words outside #if ICO_RC_TOOLS at %s"
           % (rel, out))
    ok("a release candidate's default" in read("port/render/rd_rc_words.h"),
       "rd_rc_words.h defines RD_RC_DEFAULT_WORDS")
    # the units the owner's ruling of 2026-12-02 turned on in a release: their release words
    # reachable in a release (outside any #if ICO_RC_TOOLS), their default macros 1 in every
    # build, no candidate-only words or rc-only default left in their sources
    for src, mrel, macro in RELEASE_ON_UNITS:
        text, mtext = read(src), read(mrel)
        if src.endswith("rd_sprite_straight.c"):
            words = []  # (the fades cases' default: no start line of its own)
        else:
            ok(rc_outside(text, re.escape(RELEASE_ON_WORDS), False) != [],
               "%s: its start line's release words \"%s\" outside #if ICO_RC_TOOLS"
               % (src, RELEASE_ON_WORDS))
        name = macro.split()[1]
        ok(re.search(r"^%s\b" % re.escape(macro), mtext, re.M) is not None and
           len(re.findall(r"#\s*define\s+%s\b" % re.escape(name), mtext)) == 1,
           "%s: %s, once, in every build" % (mrel, macro))
        for t in (text, mtext):
            ok("ICO_RC_TOOLS" not in "\n".join(c for _, c in code_lines(t)),
               "%s: an rc-only arm in a unit on in a release" % src)
            ok("RD_RC_DEFAULT_WORDS" not in t and "release candidate default" not in t,
               "%s: a candidate's default's words in a unit on in a release" % src)
    ok(NATIVE_ON_MARK in read("port/render/rd_native.c").replace('"\n            "', ""),
       "rd_native.c's start line holds NATIVE_ON_MARK")
    bench_fns = set(re.findall(r"^[A-Za-z_][\w \*]*?\b(rd_bench_\w+|rd__bench_\w+)\(",
                               bench_src, re.M))
    ok(len(bench_fns) > 5, "rd_bench.c's functions found (%d)" % len(bench_fns))
    for rel, text in linked.items():
        if rel.endswith(("rd_bench_skip.c", "rd_bench_pipes.c", "rd_bench_live.c")):
            continue
        calls = sorted(fn for fn in bench_fns if re.search(r"\b%s\s*\(" % fn, text))
        ok(calls == [], "%s calls rd_bench.c (%s): its rows would reach a release" % (rel, calls))
    with tempfile.TemporaryDirectory() as d:
        rowbin = os.path.join(d, "rows.bin")
        with open(rowbin, "wb") as f:
            f.write(b"\x7fELF" + b"\0" * 64 + BENCH_ROW_MARKS[0].encode() + b" (not\0" +
                    NATIVE_ON_MARK.encode() + b"\0")
        ok(hits(rowbin, True) == [rowbin] and hits(rowbin, False) == [] and
           check("absent", [rowbin]) == 1, "absent fails on a bench row's mark")
        # the AddressSanitizer build: its marks by content and by entry name
        plain, inst, wrap = (os.path.join(d, n) for n in ("plain.apk", "inst.apk", "wrap.apk"))
        with zipfile.ZipFile(plain, "w") as z:
            z.writestr("lib/arm64-v8a/libmain.so", b"\x7fELF plain")
        with zipfile.ZipFile(inst, "w") as z:
            z.writestr("lib/arm64-v8a/libmain.so", b"\x7fELF __asan_init\0")
        with zipfile.ZipFile(wrap, "w") as z:
            z.writestr("lib/arm64-v8a/wrap.sh", b"#!/system/bin/sh\n")
        ok(check_asan("absent", [plain]) == 0 and check_asan("present", [plain]) == 1,
           "a plain APK holds no AddressSanitizer mark")
        ok(check_asan("absent", [inst]) == 1 and check_asan("present", [inst]) == 0,
           "an instrumented library is the AddressSanitizer build's")
        ok(check_asan("absent", [wrap]) == 1, "a wrap.sh entry is the AddressSanitizer build's")
    # the package script checks every package for them, the variant for presence
    pa = read("tools/package_android.sh")
    ok('asan_expect="absent"' in pa and '--asan "$asan_expect"' in pa,
       "package_android.sh checks the AddressSanitizer marks in every package")
    gr = read("android/app/build.gradle")
    ok("debuggable = icoAsan" in gr and "src/asan/resources" in gr,
       "build.gradle makes the app debuggable and adds wrap.sh with icoAsan alone")
    for f in fails:
        print("check_rc_text: selftest FAIL: %s" % f)
    print("check_rc_text: selftest %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


def main(argv):
    if argv[:1] == ["--selftest"] and len(argv) == 1:
        return selftest()
    if len(argv) == 2 and argv[0] == "--cmake-flag":
        print("-DICO_RC_TOOLS=%s" % ("ON" if is_rc(argv[1]) else "OFF"))
        return 0
    if len(argv) == 2 and argv[0] == "--gradle-flag":
        print("-PicoRcTools=%s" % ("true" if is_rc(argv[1]) else "false"))
        return 0
    if len(argv) >= 3 and argv[0] == "--label":
        return check("present" if is_rc(argv[1]) else "absent", argv[2:])
    if len(argv) >= 3 and argv[0] == "--expect" and argv[1] in ("present", "absent"):
        return check(argv[1], argv[2:])
    if len(argv) >= 4 and argv[:2] == ["--headless", "--expect"] and \
            argv[2] in ("present", "absent"):
        return check(argv[2], argv[3:], renderer=False)
    if len(argv) >= 3 and argv[0] == "--diag" and argv[1] in ("present", "absent"):
        return check_diag(argv[1], argv[2:])
    if len(argv) >= 3 and argv[0] == "--asan" and argv[1] in ("present", "absent"):
        return check_asan(argv[1], argv[2:])
    if len(argv) >= 3 and argv[0] == "--dry" and argv[1] in ("present", "absent"):
        return check_diag(argv[1], argv[2:], DRY_MARKS, "issue 179's dry run")
    print(__doc__.strip().split("\n\n")[1], file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
