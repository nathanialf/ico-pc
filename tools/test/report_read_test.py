#!/usr/bin/env python3
"""report_read_test.py: tools/report_read.py over its fixtures (tools/test/report_read/).

Each case runs the tool as a player's report would be read (python -I, from
another folder) and compares its whole output with the case's .expected file,
so a change of a line form the tool reads, or of the tool's tables, fails
here.  The cases:

  phone         a report folder: a log in the per-second form with a flat
                and an erratic stretch, a CPU-gap block, stalls, a gameplay
                line; then a start that lost the device inside the
                discard-free twins' start-up self-test; last-run files, mark
                files and a form whose disc the log contradicts
  deck          the same kind of report packed into a zip at test time: two
                runs in the older form (10 s blocks only, no per-second
                lines), the stage 22 block at 42.5 of 60 a second, both runs
                ending SIGBUS after the run's end began; the form's disc
                contradicted, its platform and version agreeing
  appimage_end  a bare log: the AppImage's unreadable end with the quit's
                kind, and the `game:` journal lines
  odd           a bare log of unknown and cut lines: nothing crashes, every
                section says what it could not find
  tickrate      a bare log of four 10 s blocks and no perf line, the first
                with resyncs (57.7 Hz): the tick rate is the blocks' median
  pacing        a bare log of two 10 s blocks at 26.5 ms a picture on a 90 Hz
                mailbox at Frame rate 60: the first in the older form (30.0
                shown where the times allow 37.7, the allowance's refusals
                and the idle asks not idle by the deadline), the second with
                the balance's halvings and the steps late by the wake alone
                (section 4's held column)
  units         a bare log in a release's form from a phone without
                dual-source blending: section 13 names the device table's
                line, the two-pass blend, each unit's last start-up verdict
                (not a line in play), its 10 s lines (the native draw's
                written by the render thread, the one-pass present's verdict
                under `present:`), the native draw's measured blend
                rounding (not its verdict), the VU line's one-pass clause
                and the two-pass draws a picture
  glc           a bare log of a switch to OpenGL whose compile was held
                (section 14): the compile thread on its own window, the
                start-up shaders' compiled-in lines with the compile
                thread's CPU against the wall time, a compile given up on
                for no progress, its return (linked) and its thread's end,
                then a second switch whose modules after the start were
                waited for, and the summaries
  breaks        a bare log of two 10 s costs lines from a phone: one of a
                build before the breaks' names, one with them: section 15
                prints each reason's names averaged over the blocks and the
                breaks the older line left unnamed

The phone case's run before also carries the split lines in its last block
(the VU pre-pass's end at the compute stage, the shadow levels by pass, the
stores by target: section 9); check_split reads two blocks' lines directly
(the weighting by timed replays, a block with none that ended before);
check_gap reads three blocks' gap lines directly (section 11: two summed,
one not known).

Besides the exact comparison, each case names the facts it must hold (the
path RAN, not a silent fallback), and no output may hold a section's
failure line.  The zip is written to report_read_test/ under the current
folder (ctest runs this in the build folder) and removed after.

  python3 -I tools/test/report_read_test.py            check
  python3 -I tools/test/report_read_test.py --write    rewrite the .expected files

Prints `report_read_test: ok` and exits 0, or names each difference and
exits 1.
"""
import difflib
import os
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
TOOL = os.path.join(ROOT, "tools", "report_read.py")
FIX = os.path.join(HERE, "report_read")

CASES = [
    ("phone", ["phone", "--form-disc", "ntsc", "--form-platform", "android", "--form-gpu",
               "Mali-G52"],
     ["MISMATCH: the form says disc 'ntsc', ico-pc-previous.log says disc SCES-50760",
      "end (its own lines): device lost (line 27)",
      "running then: the start-up self-test of the discard-free twins (`trying them` at line 22",
      "    48-52k             2       39.0 / 39.2 / 39.4        0 %           62",
      "    68-72k             6     69.2 / 108.2 / 148.3      100 %          242",
      "stage 3 play (st13b (SACRIFICE))     19.0 25.0 in force     12.0 own    30.0 work    33.3"
      "    25.0      6.0 <0.9",
      "  compact-mark.txt: failed v0.11.16",
      "  list 0                            2      113.5      122.5            3.3",
      "one piece grew 3, a core wait over 100 ms 1, memory under the floor 1, none of these 1",
      "ico-pc-previous.log: the 10 s lines' hand-overs to the GPU (1 blocks): 0 in 185, 1 in 5, 2 in "
      "0; two or more in flight (1 or 2 before it) in 5 of 190; 180 waited for the picture "
      "before's GPU end first, 4.1 ms on average",
      "  the VU pre-pass's record ended before the picture before ended: 12 of 190 replays in 1 "
      "blocks (by 1.50 ms on average where it did)",
      "  the shadow levels a picture (1 blocks, 19 timed replays, 19 with the levels; GPU ms): "
      "SHADOW0 step 1.20, tent 2.24; SHADOW1 step 0.31, tent 0.35; SHADOW2 step 0.08, tent 0.09; "
      "all 4.27 ms in 6.0 passes",
      "the largest first): list 0 SCENE 9.7/12.2, list 3 SCENE 9.7/9.7, before list 0 15.5/0.0, "
      "reduction DISPLAY 9.7/0.0; all 86.9/22.2 MB",
      "ico-pc.log: not found: no split lines"]),
    ("deck", ["@deck.zip", "--form-disc", "pal", "--form-platform", "steam deck",
              "--form-version", "0.11.14", "--all-blocks"],
     ["MISMATCH: the form says disc 'pal', ico-pc.log says disc SCUS-97113",
      "form platform 'steam deck' against ico-pc.log: agrees",
      "form version '0.11.14' against ico-pc.log: agrees",
      "end (its own lines): crash: SIGBUS (0x7) at 0x7fd32cbb02c0 (line 42)",
      "at exit: after the run's end began (line 36: `window: performance profile (the run's end`)",
      "end (its own lines): crash: SIGBUS (0x7) at 0x7fbaa7bb02c0 (line 24)",
      "end (ico-pc.log's start lines): crash (signal 7)",
      "stage 22 play (st02a (WATERFALL))    42.5 60.0 in force     16.6 own    15.8 work    60.2"
      "    60.0     17.5 <0.9",
      "ico-pc.log: not found: no `window: per second` lines"]),
    ("appimage_end", ["appimage_end.log"],
     ["end (its own lines): closed: the AppImage's files could not be read at the very end",
      "the quit (line 16): the title's Quit to desktop",
      "  game: capture: 2",
      "    12-16k             3          9.0 / 9.0 / 9.1        0 %           22", "tick rate: the game's rate 25.0 a second"]),
    ("odd", ["odd.log"],
     ["end (its own lines): the watchdog (line 16)",
      "odd.log: not found: no `game:` or `gameplay:` lines",
      "disc: not found"]),
    ("pacing", ["pacing.log", "--all-blocks"],
     ["  3          10.0 stage 3 play (st13b (SACRIFICE))     30.0 60.0 framerate     11.7 own    "
      "26.5 work    37.7    37.7      7.7 <0.9 refused 313, not idle 283",
      "     -0.5      refused 93, not idle 469, halved 0, wake 598 (at most 0.21 ms)"]),
    ("tickrate", ["tickrate.log"],
     ["tick rate: vsync 59.9 Hz simulated (the median of 4 10 s blocks' presents lines)"]),
    ("breaks", ["breaks.log"],
     # SCENE's breaks (section 15): a block of a build without the names counted as unnamed,
     # each part's names averaged over both blocks
     ["breaks.log: 2 blocks (1 with the names), 4.2 breaks a picture",
      "  again          1.2 a picture,   25.1 MB",
      "    begun again: another depth 0.30, the same state past its area 0.20",
      "    after:       the aura's row sums 0.50, the aura's buffer 0.50",
      "    unnamed:     0.70 a picture (blocks of a build without the names)"]),
    ("units", ["units.log"],
     ["  dual-source blending: no (no dualSrcBlend: blending takes the two-pass fallback)",
      "  start-up checks: 857.4 ms in all (line 22)",
      "  vu pm                off (no dual-source blending: the two-pass passes keep vu... none",
      "  count straight       on (self-test passed: 4608 texels of the count the same a... 2, "
      "the last (line 43): 240 of 240 shadow counts by a fixed window (240 by "
      "shadow_count_straight3_ps, 0 by _4_ps, 0 by _5_ps, 0 by _6_ps), 0 by shadow_count_ps (0 "
      "off, 0 scale, 0 form, 0 pipeline)",
      # the units on in a release by the owner's ruling of 2026-12-02: the native draw's verdict
      # (not its parts' lines) and its render thread's 10 s line, the one-pass present's verdict
      # under its `present:` prefix
      "  native draw          on (start-up check: 16 draws native, 4 in the marks form,... 1, "
      "the last (line 36): on: 3120 draws of mesh commands over 60 replays from the meshes' own "
      "streams: 120000 triangles submitted",
      "  turn all             on (self-test passed: 6 cases, at most 0 of 0 pixels diff... 1, "
      "the last (line 37): 600 presents drawn turned in one pass (0 with the box blit scaled, 0 "
      "with the overlay), 0 kept the turn pass",
      "  aa0 pairs            on (self-test passed: 3840 of 256x256 texels of AA0 diffe... none",
      # the five exact units on in a release by the owner's ruling for lamps of 2026-12-12: each
      # verdict from its last state word on (not its first ask's "asked, held"), a refusal kept
      "  vu early             off (no dual-source blending: the premultiplied entries a... none",
      "  shadow rects         on (self-test passed: SCENE the same bytes over 1160640 t... none",
      "  date area            on (self-test passed: 3840 texels of a 96x40 R8 snapshot ... 1, "
      "the last (line 44): 92 of 98 DATE snapshots over their area, not loaded",
      "  depth alone          off for the run (self-test failed at texel 17, 17 0, the ... none",
      "  tail depth           on (self-test passed: 1160640 texels the same at 1612x720... none",
      # the native draw's measured blend rounding and the order cases' bounds in it (its start-up
      # check, port/render/rd_native_round.h), not taken as its verdict
      "  the native draw's blend rounding (line 15): the blend rounds to nearest in both replays "
      "(each: 36 samples, 19 a level above the GS's floor, the exact halves 2 down and 3 up): the "
      "blend order case's bound 49, the order case's 193",
      "  the native draw's order bounds (line 17): the reference's replay to nearest, the native "
      "draw's to nearest; the bounds held: the blend order case 49 (the GS arithmetic's 48), the "
      "order case 193 (192); under the GS arithmetic's bounds alone the check would have passed",
      "  the VU line's one-pass clause in 2 blocks, the last (line 41): one-pass blend (outside "
      "code 36): 90 pairs a picture in one pass (0 of code 36), 3900 triangles, 0 code 36 "
      "commands unfused, 0 of the pairs native draws' (0 triangles) (29 pairs kept two-pass a "
      "picture: not proven 29)",
      "  two-pass blend: draws drawn twice a picture in 2 blocks: min 29.0, median 30.1, max "
      "31.1"]),
    ("glc", ["glc.log"],
     ["  compile thread (line 6): shaders: compiled on a thread of their own (a context of the "
      "same share group, on a hidden 1x1 window of its own)",
      "  compiled lines: 3 (start-up shaders 3), 16.7 s in all, the compile thread's CPU 14.0 s "
      "of it",
      "  vu_skin_vs                      14.210    13.902     98 9",
      "  vu_prelit_merge_vs               2.310         -      - 10",
      "  given up on (line 13): shader sprite_world_vs: no progress for 30.0 s",
      "  the abandoned compile returned (line 16): the abandoned compile of sprite_world_vs "
      "returned after 50.0 s (the compile thread's CPU 0.0 s of it): linked",
      "  its thread ended (line 17): the compile thread left in the compile of sprite_world_vs "
      "has ended",
      "  pipelines that waited for a module after the start: 2, 4.04 s in all, the longest "
      "vu_lit_spec_vs 3.20 s",
      "sprite_world_vs given up on, 110 not tried after it"]),
]
FAIL_LINE = "could not be read from this input"


def run_case(name, args, work):
    argv = []
    for a in args:
        if a.startswith("@"):
            zpath = os.path.join(work, "deck-report.zip")
            src = os.path.join(FIX, "deck")
            with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
                for f in sorted(os.listdir(src)):
                    z.write(os.path.join(src, f), f)
            argv.append(zpath)
        elif a in ("phone", "appimage_end.log", "odd.log", "pacing.log", "tickrate.log",
                   "units.log", "glc.log", "breaks.log"):
            argv.append(os.path.join(FIX, a))
        else:
            argv.append(a)
    p = subprocess.run([sys.executable, "-I", TOOL] + argv, cwd=work, capture_output=True,
                       text=True)
    return p.returncode, p.stdout, p.stderr


def check_hands():
    """the hand-over clause's fourth count (rd_submit_queue.c rd__sq_hand_text: only where some
    were not known) summed apart, and the line without it read as before"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402 (the tool itself, its reader of the clause)
    text = ("window: game thread: x; submit thread: y; the pictures on the GPU at each hand-over "
            "to it: 0 in 1, 1 in 0, 2 in 0; 0 waited for the picture before's GPU end first, 0.0 "
            "ms on average; 199 not known (a read of the pictures before that the backend could "
            "not answer)\n"
            "window: game thread: x; submit thread: y; the pictures on the GPU at each hand-over "
            "to it: 0 in 3, 1 in 2, 2 in 0; 2 waited for the picture before's GPU end first, 4.0 "
            "ms on average\n")
    got = report_read.hand_counts(text)
    want = (2, [4, 2, 0, 199], 2, 8.0)
    if got != want:
        print("report_read_test: hand_counts %r, want %r" % (got, want))
        return 1
    return 0


def check_wake():
    """the presents line's wake part: the measured allowance and where it came from read where the
    line has it, the line without it (a build before the measure) read as before"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import types
    import report_read  # noqa: E402
    new = ("; presents paced to 0.6 a step (lowest not held, 93 refused, 0 drops, 0 climbs, probes "
           "held 0, failed 0; the balance halved by 2 steps late, 598 steps past their due time by the "
           "wake alone (at most 1.42 ms), the wake allowance 1.45 ms (the second latest of the "
           "last 64 sleeps' wakes)); GPU span 26.5 ms")
    old = ("; presents paced to 0.6 a step (lowest not held, 93 refused, 0 drops, 0 climbs, climbs "
           "refused 0; the balance halved by 0 steps late, 598 steps past their due time by the "
           "wake alone (at most 0.21 ms)); GPU span 26.5 ms")
    got = []
    for text in (new, old):
        m = report_read.R_BUDGET_HALVED.search(text)
        if not m:
            print("report_read_test: wake: no match in %r" % text)
            return 1
        b = types.SimpleNamespace(refused=None, not_idle=None, halved=int(m.group(1)),
                                  wake_only=int(m.group(2)), wake_max=m.group(3),
                                  wake_allow=m.group(4), wake_from=m.group(5))
        got.append(report_read.held_text(b))
    want = ["halved 2, wake 598 (at most 1.42 ms, allowance 1.45 ms: the second latest of the last "
            "64 sleeps' wakes)", "halved 0, wake 598 (at most 0.21 ms)"]
    if got != want:
        print("report_read_test: wake: %r, want %r" % (got, want))
        return 1
    return 0


def check_split():
    """section 9 over two blocks: the counts summed, the lead and the levels weighted by each
    block's own (the replays that ended before, the timed replays)"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    text = ("window: 100 presents, 0 movie presents and 100 game frames (100 frame numbers) in "
            "10.0 s: 10.0 presented fps, 10.0 game fps; 600 vsyncs (60.0 Hz simulated)\n"
            "window: VU pre-pass: the record of 0 of 100 replays ended before the one before "
            "ended (its end stamped at the compute stage; a driver that writes that stamp at the "
            "pipeline's end reads 0 of 100)\n"
            "window: shadow levels a picture (10 timed replays, 10 with the levels; GPU ms, each "
            "pass timed apart): SHADOW0 step 1.00 ms, tent 2.00 ms; SHADOW1 step 0.00 ms, tent "
            "0.00 ms; SHADOW2 step 0.00 ms, tent 0.00 ms; all 3.00 ms in 6.0 passes\n"
            "window: 100 presents, 0 movie presents and 100 game frames (100 frame numbers) in "
            "10.0 s: 10.0 presented fps, 10.0 game fps; 600 vsyncs (60.0 Hz simulated)\n"
            "window: VU pre-pass: the record of 30 of 100 replays ended before the one before "
            "ended (its end stamped at the compute stage, by 2.00 ms on average where it did; a "
            "driver that writes that stamp at the pipeline's end reads 0 of 100)\n"
            "window: shadow levels a picture (30 timed replays, 30 with the levels; GPU ms, each "
            "pass timed apart): SHADOW0 step 3.00 ms, tent 2.00 ms; SHADOW1 step 0.00 ms, tent "
            "0.00 ms; SHADOW2 step 0.00 ms, tent 0.00 ms; all 5.00 ms in 6.0 passes\n")
    out = report_read.section_split([report_read.Log("two.log", text)])
    want = ["  the VU pre-pass's record ended before the picture before ended: 30 of 200 replays "
            "in 2 blocks (by 2.00 ms on average where it did)",
            "  the shadow levels a picture (2 blocks, 40 timed replays, 40 with the levels; GPU "
            "ms): SHADOW0 step 2.50, tent 2.00; SHADOW1 step 0.00, tent 0.00; SHADOW2 step 0.00, "
            "tent 0.00; all 4.50 ms in 6.0 passes",
            "  the stores by target: not found (no `window: stores a picture by target` line)"]
    if out[2:] != want:
        print("report_read_test: section_split %r, want %r" % (out[2:], want))
        return 1
    return 0


def check_gap():
    """section 11 over three blocks: two with the gap in numbers summed (the shortest of the
    blocks' shortest, the range of their medians), one a backend that cannot read an end"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    head = ("window: 100 presents, 0 movie presents and 100 game frames (100 frame numbers) in "
            "10.0 s: 10.0 presented fps, 10.0 game fps; 600 vsyncs (60.0 Hz simulated)\n")

    def gap(pics, wait, read, rec, sub, mesh, short, med, writes):
        return ("window: the gap in numbers (%d pictures; the CPU's monotonic clock: each "
                "picture's first submit call against the end of the picture before as the CPU "
                "saw it, by the frame slot's wait that blocked until it in %d, by the first "
                "counter read that found it done in %d (a bound: at most that read late), not "
                "seen in 0): recorded while the picture before was unfinished %d (of them 1 not "
                "yet handed to the GPU), submitted while it was unfinished %d; written while an "
                "earlier picture that reads the same buffer was unfinished: mesh ranges again %d "
                "of 30 pictures (480 of 1200 KB), textures in place 3 of 4 (64 of 96 KB), the VU "
                "record 0 of %d; from such a write's submission to that picture's end: shortest "
                "%.2f ms, median %.2f ms (%d writes, %d of them against an end seen by a blocked "
                "wait)\n" % (pics, wait, read, rec, sub, mesh, pics, short, med, writes, writes))
    text = (head + gap(600, 590, 8, 598, 560, 12, 0.42, 3.10, 15) + head +
            gap(400, 395, 5, 399, 380, 4, 1.20, 2.50, 7) + head +
            "window: the gap in numbers: not known (300 pictures; the backend cannot read a "
            "submission's end without waiting for it)\n")
    out = report_read.section_gap([report_read.Log("gap.log", text)])
    want = ["gap.log:",
            "  not known in 1 blocks (300 pictures): the backend cannot read a submission's end "
            "without waiting for it",
            "  1000 pictures in 2 blocks; their ends seen by a blocked frame slot's wait 985, by a "
            "counter read 13 (a bound), not seen 0",
            "  recorded while the picture before was unfinished 997 (2 not yet handed over); "
            "submitted while it was unfinished 940",
            "  over an unfinished reader: mesh ranges again 16 of 60 pictures (960 of 2400 KB), "
            "textures in place 6 of 8 (128 of 192 KB), the VU record 0 of 1000",
            "  from such a write's submission to that picture's end: shortest 0.42 ms (of the "
            "blocks' shortest), the blocks' medians 2.50-3.10 ms, 22 writes, 22 against an end "
            "seen by a blocked wait"]
    if out[1:] != want:
        for a, b in zip(out[1:], want):
            if a != b:
                print("report_read_test: section_gap got  %r\n                 want %r" % (a, b))
        print("report_read_test: section_gap %d lines, want %d" % (len(out) - 1, len(want)))
        return 1
    return 0


def check_gap_in_place():
    """the gap line's in-place part (rd_arena_guard.h) read and summed; a block without it
    leaves the section as it was"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    head = ("window: 100 presents, 0 movie presents and 100 game frames (100 frame numbers) in "
            "10.0 s: 10.0 presented fps, 10.0 game fps; 600 vsyncs (60.0 Hz simulated)\n")
    line = ("window: the gap in numbers (60 pictures; the CPU's monotonic clock: each picture's "
            "first submit call against the end of the picture before as the CPU saw it, by the "
            "frame slot's wait that blocked until it in 59, by the first counter read that found "
            "it done in 1 (a bound: at most that read late), not seen in 0): recorded while the "
            "picture before was unfinished 58 (of them 1 not yet handed to the GPU), submitted "
            "while it was unfinished 50; written while an earlier picture that reads the same "
            "buffer was unfinished: mesh ranges again 20 of 30 pictures (600 of 900 KB), "
            "textures in place 0 of 0 (0 of 0 KB), the VU record 0 of 60; from such a write's "
            "submission to that picture's end: no such write with its reader's end seen; mesh "
            "ranges written again in place while an earlier picture that may read them through "
            "the vertex stage was unfinished %d of %d pictures (%d of %d KB)\n")
    text = head + line % (0, 0, 0, 0) + head + line % (3, 5, 60, 100)
    out = report_read.section_gap([report_read.Log("inplace.log", text)])
    want = ("  mesh ranges written again in place over a range a picture not yet past its frame "
            "slot's fence drew: 3 of 5 pictures with an unfinished reader (60 of 100 KB; 0 of 0 "
            "but under the tests' ICO_RD_ARENA_IN_PLACE=1)")
    if want not in out:
        print("report_read_test: section_gap's in-place part: got %r" % out)
        return 1
    return 0


def check_live():
    """section 10's live picture check: a kept picture, its verdict (differing), its why and the
    check's end"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    text = (
        "window: bench: live check: kept picture 1 of at most 4: frame 9001 (stage 43, replay "
        "77), 2364x1080, read 2 pictures later (35.0 ms after its record); 3.10 ms on the render "
        "thread copying it out, 41.0 ms on the game thread for the frame's 8000000 bytes; in "
        "flight: the barrier scopes narrow\n"
        "window: bench: starts at the pause: 0 frames, present mode mailbox; the screen held at "
        "most 150 s (a tap skips the rest)\n"
        "window: bench: live check: 1 picture kept in play, each drawn again quietly (the threads "
        "idle, the GPU drained) and compared with the picture as play drew it (the DISPLAY "
        "target the present scales); at most 40 s\n"
        "window: bench: live 1 of 1: frame 9001 (stage 43, replay 77, 2364x1080): differs from "
        "its quiet redraw: box 100,200-116,216, 256 pixels; in flight: the barrier scopes "
        "narrow\n"
        "window: bench: live 1 | why (which condition gives the live picture, 3 rounds each): "
        "posted right behind a picture still on the GPU: 0 of 3 the live picture; none of them "
        "gives the live picture: the difference needs the live timing\n"
        "window: bench: live check: done: 1 of 1 compared (0 the same, 1 differing), 0 not "
        "compared, 1 differences saved\n")
    out = report_read.section_bench([report_read.Log("live.log", text)])
    want = [
        "live.log:",
        "  live check: kept picture 1 of 4: frame 9001 (stage 43, replay 77), 2364x1080; in "
        "flight: the barrier scopes narrow",
        "  run 1 at the pause (line 2): 0 frames",
        "    live 1 of 1: frame 9001 (stage 43): differs from its quiet redraw: box "
        "100,200-116,216, 256 pixels",
        "      why (live 1, 3 rounds each): posted right behind a picture still on the GPU: 0 of 3 "
        "the live picture; none of them gives the live picture: the difference needs the live "
        "timing",
        "  live check (done): 1 of 1 compared, 0 the same, 1 differing, 0 not compared, 1 "
        "differences saved"]
    if out[1:] != want:
        for a, b in zip(out[1:], want):
            if a != b:
                print("report_read_test: section_bench (live) got  %r\n                 want %r"
                      % (a, b))
        print("report_read_test: section_bench (live) %d lines, want %d" % (len(out) - 1,
                                                                           len(want)))
        return 1
    return 0


def check_bench():
    """section 10 over one run of two frames: the run's start and end, the frames, the baseline
    against itself, each candidate's time (outside or inside) and pictures, a saved difference,
    a priced candidate, and the candidates summed over the frames"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    text = (
        "window: bench: starts at the pause: 2 frames, present mode mailbox; the screen held at "
        "most 150 s (a tap skips the rest)\n"
        "window: bench: frame 1 of 2: the hall cutscene of stage 43 (the statue or a guard "
        "drawn) (frame 9001, 30000 commands, 8000 KB): 6 variants, 2 rounds of 3 warm-up and 10 "
        "timed replays each, a baseline after every 4; present mode mailbox; GPU stamps yes\n"
        "window: bench: frame 1: the picture check: 9 rounds of the baseline and 4 exact "
        "variants, each picture the DISPLAY target 2364x1080 read back after a warm-up replay; "
        "the reference hash 00000000deadbeef\n"
        "window: bench: frame 1 | baseline | the baseline against itself: compared 8, differing 0\n"
        "window: bench: frame 1 | AURA_WORK's clear pended at its first touch (the clear cut on) "
        "| candidate: picture 17.40 ms against the baseline's 18.00 ms (its quartiles "
        "17.80-18.30; -0.60 ms: outside them, every round the same sign), GPU 14.10 ms against "
        "14.70 ms (14.50-14.90; outside) | pictures compared 9, differing 2 (first at repeat 3, "
        "box 100,200-300,400, 5000 pixels; most 6000 pixels)\n"
        "window: bench: frame 1 | AURA_WORK's clear pended at its first touch (the clear cut on) "
        "| why (which condition, 2 differing of 9 as it ran): with the barrier scopes wide (not "
        "the narrow ones): 0 of 6 differ; with the occlusion test on: 2 of 6 differ; the "
        "condition: the barrier scopes wide (not the narrow ones) (it takes the differences to "
        "0)\n"
        "window: bench: frame 1 | AURA_WORK's clear pended at its first touch (the clear cut on) "
        "| the first difference saved in bench-pictures-20261127-100000-1.zip (the frame with "
        "it, both pictures 2364x1080, repeat 3, box 100,200-300,400, 5000 pixels)\n"
        "window: bench: frame 1 | the crack fill off (priced: the picture changes) | candidate: "
        "picture 16.00 ms against the baseline's 18.00 ms (its quartiles 17.80-18.30; -2.00 ms: "
        "outside them, every round the same sign), GPU no stamps | pictures not compared (it "
        "changes the picture by design)\n"
        "window: bench: frame 2 of 2: the paused picture (frame 9500, 20000 commands, 6000 KB): "
        "5 variants, 2 rounds of 3 warm-up and 10 timed replays each, a baseline after every 4; "
        "present mode mailbox; GPU stamps yes\n"
        "window: bench: frame 2: the picture check not run: the bench stopped before it\n"
        "window: bench: frame 2 | AURA_WORK's clear pended at its first touch (the clear cut on) "
        "| candidate: picture 18.10 ms against the baseline's 18.00 ms (its quartiles "
        "17.80-18.30; +0.10 ms: inside them), GPU 14.70 ms against 14.70 ms (14.50-14.90; "
        "inside) | pictures compared 0, differing 0\n"
        "window: bench: ended (done) after 41.0 s: 2 of 2 frames, 9 of 11 variants with a timed "
        "replay, 17 pictures compared and 2 differing, 1 differences saved this run; the tables "
        "in bench-1.csv; every switch put back, the game goes on\n")
    out = report_read.section_bench([report_read.Log("bench.log", text)])
    cut = "AURA_WORK's clear pended at its first touch (the clear cut on)"
    want = [
        "bench.log:",
        "  run 1 at the pause (line 1): 2 frames",
        "    frame 1 of 2: the hall cutscene of stage 43 (the statue or a guard drawn) (frame "
        "9001)",
        "      the baseline against itself: 0 of 8 differ",
        "      %s: -0.60 ms (outside; the baseline 18.00 ms, 17.80-18.30); GPU 14.10 against "
        "14.70 ms (outside); pictures 2 of 9 differ (first at repeat 3, box 100,200-300,400, "
        "5000 pixels)" % cut,
        "      why: %s (2 of 9 differing as it ran): with the barrier scopes wide (not the narrow "
        "ones): 0 of 6 differ; with the occlusion test on: 2 of 6 differ; the condition: the "
        "barrier scopes wide (not the narrow ones) (it takes the differences to 0)" % cut,
        "      saved: %s: bench-pictures-20261127-100000-1.zip" % cut,
        "      the crack fill off (priced: the picture changes): -2.00 ms (outside; the baseline "
        "18.00 ms, 17.80-18.30); priced only",
        "    frame 2 of 2: the paused picture (frame 9500)",
        "      the picture check not run: the bench stopped before it",
        "      %s: +0.10 ms (inside; the baseline 18.00 ms, 17.80-18.30); GPU 14.70 against "
        "14.70 ms (inside); pictures 0 of 0 differ" % cut,
        "  run 1 ended (done) after 41.0 s: 2 of 2 frames, 9 of 11 variants timed, 17 pictures "
        "compared, 2 differing, 1 differences saved",
        "  the candidates over the frames:",
        "    %s: 2 frames, the time outside the baseline's quartiles on 1; pictures 2 of 9 "
        "differ" % cut,
        "    the crack fill off (priced: the picture changes): 1 frames, the time outside the "
        "baseline's quartiles on 1; pictures 0 of 0 differ"]
    if out[1:] != want:
        for a, b in zip(out[1:], want):
            if a != b:
                print("report_read_test: section_bench got  %r\n                 want %r" % (a, b))
        print("report_read_test: section_bench %d lines, want %d" % (len(out) - 1, len(want)))
        return 1
    return 0


def check_live_stages():
    """section 10's live picture check: a kept picture between ticks in a cutscene (its alpha and
    copy in the line's parentheses) and the end line's stages"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    text = (
        "window: bench: live check: kept picture 2 of at most 16: frame 1554 (stage 43, a "
        "cutscene, replay 4815, between ticks at alpha 0.5000 (its blended frame copied on the "
        "render thread in 5.7 ms)), 2364x1080, read 2 pictures later (16.6 ms after its record); "
        "5.35 ms on the render thread copying it out, 0.0 ms on the game thread for the frame's "
        "10041052 bytes; rank 7; held 40 MB of at most 512 MB (the phone's free memory 2853 MB); "
        "in flight: the barrier scopes narrow\n"
        "window: bench: starts at the pause: 0 frames, present mode mailbox; the screen held at "
        "most 150 s (a tap skips the rest)\n"
        "window: bench: live check: done: 1 of 1 compared (1 the same, 0 differing), 0 not "
        "compared, 0 differences saved; stages with a picture checked: 43; seen with none: 44 "
        "(no picture taken there: under 1 s of play in it, or none could be armed)\n")
    out = report_read.section_bench([report_read.Log("live2.log", text)])
    want = [
        "live2.log:",
        "  live check: kept picture 2 of 16: frame 1554 (stage 43, replay 4815), 2364x1080; in "
        "flight: the barrier scopes narrow",
        "  run 1 at the pause (line 2): 0 frames",
        "  live check (done): 1 of 1 compared, 1 the same, 0 differing, 0 not compared, 0 "
        "differences saved; stages with a picture checked: 43; seen with none: 44 (no picture "
        "taken there: under 1 s of play in it, or none could be armed)"]
    if out[1:] != want:
        for a, b in zip(out[1:], want):
            if a != b:
                print("report_read_test: section_bench (live stages) got  %r\n"
                      "                 want %r" % (a, b))
        print("report_read_test: section_bench (live stages) %d lines, want %d" % (
            len(out) - 1, len(want)))
        return 1
    return 0


def check_flick():
    """section 10's flicker watch: its start, an event with its picture kept in the jump, two
    10 s blocks summed (with what the rule left out and the pass's counters and GPU time), a
    stage visit's events, the event's verdict at the check and the end line's events"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    text = (
        "window: flicker watch: on (a release candidate): every presented picture in play "
        "box-averaged on the GPU to tile means\n"
        "window: flicker watch: event 1: frame 4567 (replay 8910, stage 43, a cutscene), tiles "
        "16,6-20,11 of 35x16 (pixels 1080,405-1350,742 of 2364x1080), 20 tiles, a jump of 17 "
        "levels (their own motion at most 0 levels a picture), back after 3 pictures (replay "
        "8913); its jump inside one tick pair (no change of the game's begins there), its return "
        "at a tick's first picture; its picture: kept (replay 8912, in the jump: the picture "
        "shows it) (1 events said so far)\n"
        "window: flicker watch in 10.0 s: 812 pictures watched (35x16 tiles, 2240 bytes read "
        "back a picture, 0.020 ms of the render thread a picture), 3 not watched; 2 jumps (1 "
        "armed, 1 past the bounds), 1 events, 1 pictures kept in the jump, 0 let go, 1 jumps "
        "that did not return, 0 whole-picture changes, 0 things that moved across the tiles; "
        "left out: 4 pictures with a jump on a moving tile, 1 returns not exact; 0 events "
        "shorter than 3 pictures; its pass a picture: 1.0 render passes, 1.0 draws, 2240 bytes "
        "stored, 0 loaded, 35840 texels read; on the GPU 0.031 ms measured (the device's "
        "per-pass timing over 40 timed pictures; the piece before it, reduction 2366x1080, "
        "1.210 ms)\n"
        "window: flicker watch in 10.0 s: 790 pictures watched (35x16 tiles, 2240 bytes read "
        "back a picture, 0.031 ms of the render thread a picture), 0 not watched; 0 jumps (0 "
        "armed, 0 past the bounds), 0 events, 0 pictures kept in the jump, 0 let go, 0 jumps "
        "that did not return, 1 whole-picture changes, 2 things that moved across the tiles; "
        "left out: 2 pictures with a jump on a moving tile, 0 returns not exact; 1 events "
        "shorter than 3 pictures; its pass a picture: 1.0 render passes, 1.0 draws, 2240 bytes "
        "stored, 0 loaded, 35840 texels read (of DISPLAY 700 pictures, of SCENE through the "
        "reduction's steps 90); on the GPU 0.051 ms measured (the device's "
        "per-pass timing over 10 timed pictures; the piece before it, crack fill 2366x1080, "
        "1.000 ms)\n"
        "window: flicker watch: stage 43's visit: 3 events: jumps of 8 to 17 levels, 20 tiles at "
        "most, back after 1 to 3 pictures, their own motion at most 0 levels a picture\n"
        "window: bench: starts at the pause: 0 frames, present mode mailbox; the screen held at "
        "most 150 s (a tap skips the rest)\n"
        "window: bench: live 1 | flicker event: event 1: frame 4567 (replay 8910, stage 43, a "
        "cutscene), tiles 16,6-20,11 of 35x16 (pixels 1080,405-1350,742 of 2364x1080), 20 "
        "tiles, a jump of 17 levels (their own motion at most 0 levels a picture), back after 3 "
        "pictures (replay 8913); its jump inside one tick pair (no change of the game's begins "
        "there), its return at a tick's first picture; its picture: kept (replay 8912, in the "
        "jump: the picture shows it); its picture against its quiet redraw: differs: box "
        "10,20-30,40, 99 pixels (play's timing drew it); the native draw against the reference "
        "path: OUTSIDE the gate in the live picture alone (its quiet redraw holds it: the "
        "difference needs play's timing)\n"
        "window: bench: live check: done: 1 of 1 compared (0 the same, 1 differing), 0 not "
        "compared, 1 differences saved; stages with a picture checked: 43; seen with none: "
        "none; flicker events: 2 seen in play, 1 with a picture kept, 1 with a verdict\n")
    out = report_read.section_bench([report_read.Log("flick.log", text)])
    want = [
        "flick.log:",
        "  flicker watch: on (line 1)",
        "  flicker watch: event 1 (line 2): frame 4567 (stage 43, a cutscene), tiles 16,6-20,11 "
        "of 35x16 (pixels 1080,405-1350,742), 20 tiles, a jump of 17 levels (motion 0), back "
        "after 3 pictures; its jump inside one tick pair (no change of the game's begins there), "
        "its return at a tick's first picture; its picture: kept (replay 8912, in the jump: the "
        "picture shows it)",
        "  flicker watch: stage 43's visit (line 5): 3 events: jumps of 8 to 17 levels, 20 tiles "
        "at most, back after 1 to 3 pictures, their own motion at most 0 levels a picture",
        "  run 1 at the pause (line 6): 0 frames",
        "      live 1: flicker event 1: its picture against its quiet redraw: differs: box "
        "10,20-30,40, 99 pixels (play's timing drew it); the native draw against the reference: "
        "OUTSIDE the gate in the live picture alone (its quiet redraw holds it: the difference "
        "needs play's timing)",
        "  live check (done): 1 of 1 compared, 0 the same, 1 differing, 0 not compared, 1 "
        "differences saved; stages with a picture checked: 43; seen with none: none; flicker "
        "events: 2 seen, 1 kept, 1 with a verdict",
        "  flicker watch: 2 blocks, 1602 pictures watched (35x16 tiles, 2240 bytes read back a "
        "picture, at most 0.031 ms of the render thread a picture), 3 not watched; 2 jumps (1 "
        "armed, 1 past the bounds), 1 events, 1 pictures kept in the jump, 0 let go, 1 jumps "
        "that did not return, 1 whole-picture changes, 2 things that moved; left out: 6 pictures "
        "with a jump on a moving tile, 1 returns not exact; 1 events shorter than the watch's "
        "reach; its pass at most 2240 bytes stored and 35840 texels read a picture (of DISPLAY "
        "700 pictures, of SCENE through the reduction's steps 90); on the GPU "
        "0.035 ms measured a picture over 50 timed pictures (at most 0.051 in a block; the piece "
        "before it 1.168 ms, crack fill 2366x1080)"]
    if out[1:] != want:
        for a, b in zip(out[1:], want):
            if a != b:
                print("report_read_test: section_bench (flicker) got  %r\n"
                      "                 want %r" % (a, b))
        print("report_read_test: section_bench (flicker) %d lines, want %d" % (
            len(out) - 1, len(want)))
        return 1
    return 0


def check_diag():
    """section 12 over a test build's log: its start line, two steps (one lost the device with
    its breadcrumbs), a live configuration and its results lines; and over a report whose
    results file is there (the file's lines first, the log's results not repeated)"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    text = (
        "window: diag179: issue 179's test build: start 2 of the run, the safe settings (every "
        "attempt off, as the second start of v0.11.16); 1 step the last start ended inside "
        "(marked, never run again)\n"
        "window: diag179: step occlusion: done: 7 pictures, 0 of 63 compared pictures differ "
        "(21.0 s)\n"
        "window: diag179: step scopes_narrow: lost the device: lost the device on picture 2 of "
        "7; the graphics chip began pass #4100 (rd: pass 4100 replay 12 frame 40000012) and "
        "finished pass #4099 (rd: pass 4099) last (3.2 s)\n"
        "window: diag179: live: live_orig_one: Frame rate Original, one picture on the graphics "
        "chip at a time ends: 24.9 pictures a second over 15.0 s (374 pictures, 0 of them in "
        "between)\n"
        "window: diag179: result: diag179 results: v0.11.17-rc9; 2 starts\n"
        "window: diag179: result: (a) what loses the device and where:\n")
    rep = report_read.Report("t")
    lg = report_read.Log("ico-pc.log", text)
    out = report_read.section_diag(rep, [lg])
    want = [
        "ico-pc.log:",
        "  the results (the log's own):",
        "    diag179 results: v0.11.17-rc9; 2 starts",
        "    (a) what loses the device and where:",
        "  steps ended in this log: 1 done, 1 lost the device",
        "  lost the device:",
        "    scopes_narrow (line 3): lost the device on picture 2 of 7; the graphics chip began "
        "pass #4100 (rd: pass 4100 replay 12 frame 40000012) and finished pass #4099 (rd: pass "
        "4099) last",
        "  the live configurations:",
        "    live_orig_one (Frame rate Original, one picture on the graphics chip at a time): "
        "24.9 pictures a second over 15.0 s (374 pictures, 0 of them in between)",
        "  issue 179's test build: start 2 of the run, the safe settings (every attempt off, as "
        "the second start of v0.11.16); 1 step the last start ended inside (marked, never run "
        "again)"]
    bad = 0
    if out[1:] != want:
        for a, b in zip(out[1:], want):
            if a != b:
                print("report_read_test: section_diag got  %r\n                want %r" % (a, b))
        print("report_read_test: section_diag %d lines, want %d" % (len(out) - 1, len(want)))
        bad += 1
    rep.files["diag179-results.txt"] = "diag179 results: from the file\n(a) none\n"
    out = report_read.section_diag(rep, [lg])
    if out[1:4] != ["diag179-results.txt:", "  diag179 results: from the file", "  (a) none"] or \
            "  the results (the log's own):" in out:
        print("report_read_test: section_diag with the results file: %r" % out[1:6])
        bad += 1
    return bad


def check_bench_not_window():
    """a bench line and a test build's line are their own lists alone: neither reaches the
    window lines' parser (a lost `continue` once sent every bench line to it)"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    seen = []

    class Counted(report_read.Log):
        def _window(self, n, line, cur):
            seen.append(line)
            return super()._window(n, line, cur)

    lg = Counted("ico-pc.log", "window: bench: frame 1 | baseline | compared 8, differing 0\n"
                 "window: diag179: step occlusion: done: 7 pictures (21.0 s)\n"
                 "window: video driver android\n")
    bad = 0
    if seen != ["window: video driver android"] or len(lg.bench) != 1 or len(lg.diag) != 1:
        print("report_read_test: the window parser saw %r (bench %d, diag %d)" %
              (seen, len(lg.bench), len(lg.diag)))
        bad += 1
    return bad


def check_bench_undo():
    """section 10 over the lamp frames' undoings: each one's line of what it did (the pipelines
    made again, the old arena's places, the held bytes) under its frame"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import report_read  # noqa: E402
    fresh = "the frame's pipelines made again without the driver's cache"
    arena = "the frame's meshes where the old arena placed them (written in place)"
    held = "the live check's held bytes held once more"
    text = (
        "window: bench: frame 1 of 1: a lamps picture without a shadow volume (frame 608, 1710 "
        "commands, 5595 KB): 13 variants, 2 rounds of 3 warm-up and 10 timed replays each, a "
        "baseline after every 4; present mode mailbox; GPU stamps yes\n"
        "window: bench: frame 1 | %s | made again: 23 pipelines (without the driver's cache "
        "asked: 0 made through it, 23 without it; 0 failed, 0 keys past the bound) in 812.4 ms "
        "on the drawing thread (the longest 120.3 ms); binds 410: 398 to a pipeline made again, "
        "12 as they were (12 not the cache's pipeline for their key)\n"
        "window: bench: frame 1 | %s | placed by the old arena's rule: 120 meshes (every retired "
        "span free at once first: 4 spans, 8 KB), 3 in another place than the fix had them (1 in "
        "another chunk); put back where they were after it 120, not 0; written again in its "
        "blocks 0 meshes, 0 in place\n"
        "window: bench: frame 1 | %s | held once more: 80384 KB written of 80384 KB asked (the "
        "bytes the live check holds)\n" % (fresh, arena, held))
    out = report_read.section_bench([report_read.Log("undo.log", text)])
    want = [
        "undo.log:",
        "    frame 1 of 1: a lamps picture without a shadow volume (frame 608)",
        "      %s: made again: 23 pipelines (without the driver's cache asked: 0 made through it, "
        "23 without it; 0 failed, 0 keys past the bound) in 812.4 ms on the drawing thread (the "
        "longest 120.3 ms); binds 410: 398 to a pipeline made again, 12 as they were (12 not the "
        "cache's pipeline for their key)" % fresh,
        "      %s: placed by the old arena's rule: 120 meshes (every retired span free at once "
        "first: 4 spans, 8 KB), 3 in another place than the fix had them (1 in another chunk); "
        "put back where they were after it 120, not 0; written again in its blocks 0 meshes, 0 in "
        "place" % arena,
        "      %s: held once more: 80384 KB written of 80384 KB asked (the bytes the live check "
        "holds)" % held]
    if out[1:] != want:
        for a, b in zip(out[1:], want):
            if a != b:
                print("report_read_test: section_bench (undo) got  %r\n"
                      "                 want %r" % (a, b))
        print("report_read_test: section_bench (undo) %d lines, want %d" % (len(out) - 1,
                                                                             len(want)))
        return 1
    return 0


def main():
    write = "--write" in sys.argv[1:]
    work = os.path.join(os.getcwd(), "report_read_test")
    os.makedirs(work, exist_ok=True)
    bad = (check_hands() + check_wake() + check_split() + check_bench() + check_gap() + check_gap_in_place() +
           check_live() + check_live_stages() + check_flick() + check_diag() +
           check_bench_not_window() + check_bench_undo())
    try:
        for name, args, facts in CASES:
            rc, out, err = run_case(name, args, work)
            exp_path = os.path.join(FIX, name + ".expected")
            if rc != 0 or err:
                print("report_read_test: %s: exit %d, stderr: %s" % (name, rc, err.strip()))
                bad += 1
                continue
            if write:
                with open(exp_path, "w") as f:
                    f.write(out)
            with open(exp_path) as f:
                exp = f.read()
            if out != exp:
                bad += 1
                print("report_read_test: %s: the output differs from %s:" % (
                    name, os.path.relpath(exp_path, ROOT)))
                for line in difflib.unified_diff(exp.splitlines(), out.splitlines(), "expected",
                                                 "output", lineterm="", n=1):
                    print("  " + line)
            for fact in facts:
                if fact not in out:
                    bad += 1
                    print("report_read_test: %s: missing: %r" % (name, fact))
            if FAIL_LINE in out:
                bad += 1
                print("report_read_test: %s: a section failed on its input" % name)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if bad:
        print("report_read_test: %d failures" % bad)
        return 1
    print("report_read_test: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
