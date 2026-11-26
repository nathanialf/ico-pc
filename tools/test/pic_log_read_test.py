#!/usr/bin/env python3
"""pic_log_read_test.py: the per-picture table, from the C ring to tools/report_read.py.

  python3 -I tools/test/pic_log_read_test.py PIC_LOG_TEST [--write]

PIC_LOG_TEST is the pic_log_test program (port/platform/test/pic_log_test.c).
It writes its constructed table (port/platform/pic_log.c's own output) into
pic_log_read_test/ under the current folder; the reader then reads it as a
bare file, as a player's report folder and inside a report zip, and its
output is compared whole with tools/test/pic_log_read.expected (--write
rewrites it).  The facts it must hold: stage 5's intervals and its four slow
pictures, each named by its own column (the GPU time, the queued time, the
walk) or by the step rule's two holds before it; the pictures with two in
flight; the holds by rule.  Then the explanation's rule on rows made here:
a column under a quarter of the excess explains nothing, a column not
measured is not a candidate, a hold and a column both named, '~' read as
its number.  Prints `pic_log_read_test: ok` or each difference.
"""
import difflib
import importlib.util
import os
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
TOOL = os.path.join(ROOT, "tools", "report_read.py")
EXPECTED = os.path.join(HERE, "pic_log_read.expected")

FACTS = [
    "pictures.txt: 263 rows (260 pictures, 3 held or left out), t 10.000 to 15.455 s; end: 263 "
    "rows, 0 left out (changed while they were read)",
    "  5 play                  200    16.7    16.7    16.7    50.0     50.0          4",
    "  6 scene                  60    33.4    33.4    33.4    33.4     33.4          0",
    "(on_gpu): 0 in 195, 1 in 4, 2 in 1; two or more in flight (on_gpu 1 or more): 5 of the 200 "
    "measured; not measured in 60 (no submit thread, a read the backend could not answer, or not a picture)",
    "held (H) or left out (L), by rule: H step-miss 2, L late-skip 1",
    "pictures slower than 2x their stage's median interval: 4",
    "gpu_ms 45.0 (its stage's median 10.0, +35.0)",
    "queued_ms 31.0 (its stage's median 1.0, +30.0)",
    "walk_ms 33.0 (its stage's median 3.0, +30.0)",
    "held: step-miss x2 before it",
]
FAIL_LINE = "could not be read from this input"

COLS = ("t_s kind stage scene replay frame on_gpu queued_ms cpu_ms interp_ms wait_ms acquire_ms "
        "upload_ms walk_ms bind_ms submit_ms present_ms readback_ms fence_ms gpu_ms vu_tris draws "
        "interval_ms rule").split()


def row(t, kind="P", interval="16.70", gpu="10.00", queued="1.00", walk="3.00", rule="none"):
    v = {c: "1.00" for c in COLS}
    v.update({"t_s": "%.3f" % t, "kind": kind, "stage": "7", "scene": "play", "replay": "1",
              "frame": "1", "on_gpu": "0", "queued_ms": queued, "walk_ms": walk, "gpu_ms": gpu,
              "interval_ms": interval, "rule": rule, "vu_tris": "1", "draws": "1"})
    if kind in ("H", "L"):
        v = {c: "-" for c in COLS}
        v.update({"t_s": "%.3f" % t, "kind": kind, "stage": "7", "scene": "play", "rule": rule})
    return v


def rule_cases(rr):
    bad = 0
    steady = [row(i * 0.0167) for i in range(20)]

    def one(extra, want):
        nonlocal bad
        got = rr.explain_pictures(steady + extra)
        words = [w for _, _, _, _, w in got]
        if words != want:
            bad += 1
            print("pic_log_read_test: explain: got %r, want %r" % (words, want))

    # +4 ms of GPU against +33 ms of interval: under a quarter, explains nothing
    one([row(1.0, interval="50.00", gpu="14.00")],
        ["no column explains it (the most over its median: gpu_ms +4.0)"])
    # at a quarter: named
    one([row(1.0, interval="50.00", gpu="18.33")],
        ["gpu_ms 18.3 (its stage's median 10.0, +8.3)"])
    # the GPU not timed: not a candidate; the walk is
    one([row(1.0, interval="50.00", gpu="-", walk="30.00")],
        ["walk_ms 30.0 (its stage's median 3.0, +27.0)"])
    # an estimated queued time is its number
    one([row(1.0, interval="50.00", queued="~25.00")],
        ["queued_ms 25.0 (its stage's median 1.0, +24.0)"])
    # a hold before it and a column: both; holds counted by rule, most first
    one([row(0.99, kind="H", rule="allowance"), row(0.995, kind="H", rule="step-miss"),
         row(0.996, kind="H", rule="step-miss"), row(1.0, interval="50.00", gpu="40.00")],
        ["gpu_ms 40.0 (its stage's median 10.0, +30.0); held: step-miss x2, allowance x1 "
         "before it"])
    # holds belong to the next picture only; 2x exactly is not slower
    one([row(0.99, kind="L", rule="late-skip"), row(1.0, interval="33.40"),
         row(1.1, interval="50.00", gpu="45.00")],
        ["gpu_ms 45.0 (its stage's median 10.0, +35.0)"])
    return bad


def main():
    args = [a for a in sys.argv[1:] if a != "--write"]
    write = "--write" in sys.argv[1:]
    if len(args) != 1:
        print("usage: pic_log_read_test.py PIC_LOG_TEST [--write]")
        return 2
    if not os.path.isfile(args[0]):
        print("pic_log_read_test: no program %s" % args[0])
        return 1
    work = os.path.join(os.getcwd(), "pic_log_read_test")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    bad = 0
    try:
        table = os.path.join(work, "pictures.txt")
        p = subprocess.run([args[0], table], capture_output=True, text=True)
        if p.returncode != 0 or not os.path.isfile(table):
            print("pic_log_read_test: the C test did not write its table: %s" % p.stdout.strip())
            return 1
        # a folder and a zip holding it, as a report has it
        folder = os.path.join(work, "report")
        os.makedirs(folder)
        shutil.copy(table, os.path.join(folder, "pictures.txt"))
        zpath = os.path.join(work, "report.zip")
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
            z.write(table, "pictures.txt")
        outs = []
        for inp in (table, folder, zpath):
            q = subprocess.run([sys.executable, "-I", TOOL, inp], cwd=work, capture_output=True,
                               text=True)
            if q.returncode != 0 or q.stderr:
                bad += 1
                print("pic_log_read_test: %s: exit %d, stderr: %s" % (inp, q.returncode,
                                                                      q.stderr.strip()))
            # section 8 alone: to the next section's header (later sections read other files)
            sec = q.stdout[q.stdout.find("== 8. pictures"):]
            nxt = sec.find("\n== ", 1)
            if nxt >= 0:
                sec = sec[:nxt + 1]
            outs.append(sec)
            for fact in FACTS:
                if fact not in sec:
                    bad += 1
                    print("pic_log_read_test: %s: missing: %r" % (os.path.basename(inp), fact))
            if FAIL_LINE in q.stdout:
                bad += 1
                print("pic_log_read_test: %s: a section failed on its input" % inp)
        if outs[1] != outs[0] or outs[2] != outs[0]:
            bad += 1
            print("pic_log_read_test: the folder's or the zip's section differs from the file's")
        if write:
            with open(EXPECTED, "w") as f:
                f.write(outs[0])
        with open(EXPECTED) as f:
            exp = f.read()
        if outs[0] != exp:
            bad += 1
            print("pic_log_read_test: the section differs from %s:" % os.path.relpath(EXPECTED,
                                                                                     ROOT))
            for line in difflib.unified_diff(exp.splitlines(), outs[0].splitlines(), "expected",
                                             "output", lineterm="", n=1):
                print("  " + line)
        spec = importlib.util.spec_from_file_location("report_read", TOOL)
        rr = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(rr)
        bad += rule_cases(rr)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if bad:
        print("pic_log_read_test: %d failures" % bad)
        return 1
    print("pic_log_read_test: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
