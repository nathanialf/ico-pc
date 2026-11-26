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

The phone case's run before also carries the split lines in its last block
(the VU pre-pass's end at the compute stage, the shadow levels by pass, the
stores by target: section 9); check_split reads two blocks' lines directly
(the weighting by timed replays, a block with none that ended before).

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
    ("tickrate", ["tickrate.log"],
     ["tick rate: vsync 59.9 Hz simulated (the median of 4 10 s blocks' presents lines)"]),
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
        elif a in ("phone", "appimage_end.log", "odd.log", "tickrate.log"):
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


def main():
    write = "--write" in sys.argv[1:]
    work = os.path.join(os.getcwd(), "report_read_test")
    os.makedirs(work, exist_ok=True)
    bad = check_hands() + check_split()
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
