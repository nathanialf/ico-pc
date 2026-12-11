#!/usr/bin/env python3
"""phone_report_test.py: tools/phone_report.py over small made-up runs.

Written into a folder of the current directory (the build folder under
ctest): a run with the bench CSV's old columns (a header row repeated, a
second CSV holding a shorter copy of a frame), a run with the paired columns
whose first room is 9 ms slower and whose native draw's start-up check
failed, a failed run with partial results (a title folder alone, a frame cut
short, no scenes.csv, no compare blocks), a CSV with no header row, an
empty folder, two frames-bench runs (frames.txt) compared frame by frame
by name, and a run's seconds under 30 pictures a second by stage with the
frames of a frames folder that cover them (under), the staircase from a
run's CSV with the floor rows named as port/render/rd_floor.c names them (a
long row name printed whole by rows), and the frame rate over the seconds
the game stepped outside the menu with the settings of the run's
config.toml (a compare at other settings, or settings not known, said in
capitals), and the rate view: per scene of a log's 10 s blocks (the
opening, the title, the horsemen, the first room's letterboxed shot, play
and pause) the pictures shown a second against a target, the bench run's
blocks left out, the settings from the log's window line and config.toml,
the last line's verdict; and the rate view's keep frames apart (blocks made
up in the game's line forms): a block holding a stage load marked beside
UNDER, the full pictures' GPU time from the keep frames' clause, the perf
ranked split or the vertex fit's range, the time-weighted allowed rate, the
scene's two verdicts, the blocks under the target with and without a load
counted apart; the tick split (the blocks' perf ticks lines, a tick's first
pictures and the pictures between ticks, GPU ms and picture ms apart); the
thermal status and headroom per block and per scene
(the game's three line forms, not read as '-'), the run's range, the
comparability line, phone_run.py's run-manifest.txt (STARTED WARM), and
rate-compare's pairs (comparable at one status with the headrooms within
0.1; a status apart, a headroom apart, a status changed, not read, a scene
in one run alone).  Run with python3 -I.
"""
import contextlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(os.path.dirname(HERE), "phone_report.py")
sys.path.insert(0, os.path.dirname(HERE))
import phone_report  # noqa: E402

FAILS = []


def check(cond, what):
    if not cond:
        FAILS.append(what)
        print("FAIL: " + what)


OLD_HEAD = ("frame,kind,number,variant,knock,removed,passes,draws,triangles,picture_ms,picture_q1,"
            "picture_q3,picture_n,gpu_ms,gpu_q1,gpu_q3,gpu_n,wait_ms,delta_ms,delta_lo_ms,"
            "delta_hi_ms,delta_rounds,drift_ms,plan,no_volume,empty_composites,merged,"
            "crack_fills,present_scene,excluded")
NEW_HEAD = OLD_HEAD + (",loaded_mb,stored_mb,area_mpx,d_passes,d_draws,d_loaded_mb,d_stored_mb,"
                       "d_area_mpx,pair_ms,pair_q1_ms,pair_q3_ms,pair_n,pair_lo_ms,pair_hi_ms,"
                       "pair_runs,removes,pinned,families,flags")
# the calibration pass's columns after them (port/platform/bench_plan.c ico_bench_csv_header)
CAL_HEAD = NEW_HEAD + ",cal_ms,cal_q1_ms,cal_q3_ms,cal_n,gpu_mhz,gpu_busy"


def old_row(frame, kind, number, name, passes, pic, q1, q3, n, delta, lo, hi, rounds,
            removed=0, gpu=None):
    return ('%d,%d,%d,"%s",0,%d,%d,100,1000,%.3f,%.3f,%.3f,%d,%.3f,0,0,%d,0,%.3f,%.3f,%.3f,%d,'
            '1.0,lamps,0,0,1,1,0,0' % (frame, kind, number, name, removed, passes, pic, q1, q3, n,
                                       pic if gpu is None else gpu, n, delta, lo, hi, rounds))


def new_row(frame, kind, number, name, passes, pic, q1, q3, n, pair, plo, phi, pn, flags="none",
            delta=0.0, rounds=2, removes=0, gpu=None):
    return (old_row(frame, kind, number, name, passes, pic, q1, q3, n, delta, delta - 0.1,
                    delta + 0.1, rounds, gpu=gpu) +
            ',1,1,1,0,0,0,0,0,%.3f,%.3f,%.3f,%d,%.3f,%.3f,%d,%d,0,scene,%s' % (
                pair, plo, phi, pn, plo, phi, 3 if pn else 0, removes, flags))


def cal_row(row, cal, mhz=-1):
    """a new_row with the calibration's columns: cal ms (None: none timed) and the clock"""
    if cal is None:
        return row + ",0.000,0.000,0.000,0,%d,-1" % mhz
    return row + ",%.3f,%.3f,%.3f,12,%d,-1" % (cal, cal - 0.01, cal + 0.01, mhz)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as fp:
        fp.write(text)


def log_text(version, room_spans, native, size, extra=""):
    lines = [
        "ico_pc: version %s (commit v0.0.0-1-gabc)" % version,
        "rd: native draw: on, held until its start-up check passes (a release candidate's "
        "default): every prelit draw",
        "rd: blend: fixed-function (self-test: ok 1) on SCENE 512x512 at %s texels" % size,
        "rd: display: scene 5.9x2.8 (%s), aspect 2.111" % size,
        native,
        "rd: soft fold: the screen softening applied in the reduction (soft_fold_ps; its own "
        "pass on SCENE not drawn): on (a release candidate's default; start-up check passed: "
        "0 of 10 apart)",
        "rd: one-pass blend: off for the run (check not run: not applicable here: two outputs)",
        "rd: one-pass blend: off (for the run (check not run: not applicable here)), 0 alive",
        "rd: fog fill: self-test failed with a draw after the fog: 256 of 97280 texels differ",
        "rd: pipelines: 14 of the 14 keys created in 3.0 ms (0 failed)",
        "window: thermal in the block: status 0-1 (steady), headroom 0.80-0.85, no zone read",
    ]
    for stage, kind, name, spans in [(1, "scene", "logo", [70.0, 80.0, 75.0, 72.0, 90.0]),
                                     (41, "scene", "op2", [40.0, 41.0]),
                                     (3, "play", "st13b (SACRIFICE)", room_spans),
                                     (3, "pause", "st13b (SACRIFICE)", [70.0])]:
        for s in spans:
            lines.append("window: compare: stage %d %s (%s): 200 pictures (0 keep frames); a "
                         "picture 29k triangles, 273 draws, 24.4 passes, 4.0 breaks; GPU ms a "
                         "picture: span %.1f, before list 0 0.0, list 0 11.0; vertex invocations"
                         % (stage, kind, name, s))
    lines.append("rd: native draw: off (the bench's variant)")  # after the first block
    lines.append(extra)
    return "\n".join(lines) + "\n"


def scenes_text(rows):
    out = ["uptime,stage_no,stage,screen,control,first_room,fps,gpu_ms,main_tick,thermal,"
           "battery_c"]
    tick = 0
    for i, (st, word, ctl, fr, fps, gpu, battery) in enumerate(rows):
        tick += 30
        out.append("%d.0,%d,%s,0,%d,%d,%.1f,%s,%d,0,%s" % (i, st, word, ctl, fr, fps, gpu, tick,
                                                         battery))
    return "\n".join(out) + "\n"


def status_text(version, native):
    return ("seq=10\nversion=%s\ncommit=v0.0.0-1-gabc\npath.native-draw=%s\npath.fog-fill=failed: "
            "failed with a draw after the fog\npath.soft-fold=on\nbattery_c=none\nend=1\n"
            % (version, native))


def make_runs(root):
    # run A: the old columns, a header repeated, a shorter copy of frame lamps#100 in title/
    a = os.path.join(root, "rcA")
    lamps = [old_row(1, 1, 100, "baseline", 20, 80.0, 79.0, 81.0, 400, 0, 0, 0, 0),
             old_row(1, 1, 100, "row win", 20, 76.0, 0, 0, 20, -4.0, -4.5, -3.5, 2),
             old_row(1, 1, 100, "row spans zero", 20, 80.5, 0, 0, 20, 0.5, -0.5, 1.5, 2),
             old_row(1, 1, 100, "row small", 20, 80.5, 0, 0, 20, 1.2, 1.0, 1.4, 2),
             old_row(1, 1, 100, "row knock passes up", 22, 83.0, 0, 0, 20, 3.0, 2.5, 3.5, 2,
                     removed=5),
             old_row(1, 1, 100, "row signs", 20, 77.0, 0, 0, 20, -3.0, -3.5, -2.5, 2)]
    play = [old_row(1, 10, 200, "baseline", 20, 52.0, 51.0, 53.0, 300, 0, 0, 0, 0),
            old_row(1, 10, 200, "row signs", 20, 55.0, 0, 0, 20, 3.0, 2.5, 3.5, 2),
            old_row(1, 10, 200, "row win", 20, 47.0, 0, 0, 20, -5.0, -5.5, -4.5, 2)]
    write(os.path.join(a, "bench-1.csv"), "\n".join([OLD_HEAD] + lamps + [OLD_HEAD] + play) + "\n")
    write(os.path.join(a, "title", "bench-1.csv"), "\n".join([OLD_HEAD] + lamps[:3]) + "\n")
    write(os.path.join(a, "ico-pc.log"),
          log_text("v1-rcA", [53.0, 53.2, 52.8],
                   "rd: native draw: on (start-up check: 16 draws native)", "3040x1440"))
    write(os.path.join(a, "title", "ico-pc.log"), "ico_pc: version v1-rcA (commit x)\n")
    write(os.path.join(a, "scenes.csv"), scenes_text(
        [(1, "opening", 0, 0, 12.0, 80.0, "31.5"), (1, "opening", 0, 0, 14.0, 70.0, "32.0"),
         (3, "play", 1, 1, 18.0, 53.0, "33.0"), (3, "play", 1, 1, 19.0, 52.0, "33.5")]))
    write(os.path.join(a, "status.txt"), status_text("v1-rcA", "on"))
    write(os.path.join(a, "manifest.txt"), "where=by a command\nended=stopped at the bench's "
          "time cap\nframes=2\nframes_timed=2\nheld=0\nvariants=8\nvariants_timed=8\n"
          "seconds=300.1\nend=1\n")
    # run B: the paired columns; the first room 9 ms slower; the native draw off for the run
    b = os.path.join(root, "rcB")
    lamps = [new_row(1, 1, 101, "baseline", 20, 81.0, 80.0, 82.0, 900, 0, 0, 0, 0),
             new_row(1, 1, 101, "row win", 20, 76.0, 0, 0, 12, -4.2, -4.6, -3.8, 12),
             new_row(1, 1, 101, "row spans zero", 20, 81.0, 0, 0, 12, -2.0, -2.5, 0.3, 12,
                     flags="inside_noise"),
             new_row(1, 1, 101, "row small", 20, 82.0, 0, 0, 12, 1.5, 1.2, 1.8, 12,
                     flags="slower", removes=1),
             new_row(1, 1, 101, "row knock passes up", 22, 83.0, 0, 0, 12, 3.1, 2.6, 3.6, 12,
                     flags="passes_up+loaded_up", removes=1),
             new_row(1, 1, 101, "row loss", 20, 90.0, 0, 0, 12, 9.0, 8.5, 9.5, 12),
             new_row(1, 1, 101, "row fallback to delta", 20, 79.0, 0, 0, 20, 0, 0, 0, 0,
                     delta=-2.5, rounds=2),
             new_row(1, 1, 101, "row not timed", 20, 0, 0, 0, 0, 0, 0, 0, 0, rounds=0),
             new_row(1, 1, 101, "row a refresh apart", 20, 97.7, 0, 0, 12, 16.7, 16.5, 16.9,
                     12),
             new_row(1, 1, 101, "row signs", 20, 86.0, 0, 0, 12, 5.0, 4.5, 5.5, 12)]
    write(os.path.join(b, "bench-2.csv"), "\n".join([NEW_HEAD] + lamps) + "\n")
    write(os.path.join(b, "ico-pc.log"),
          log_text("v1-rcB", [62.0, 62.1, 61.9],
                   "rd: native draw: off for the run (start-up check: the gate failed: 81435 of "
                   "4377600 pixels differ)", "3040x1286"))
    write(os.path.join(b, "scenes.csv"), scenes_text(
        [(1, "opening", 0, 0, 12.0, 80.0, "none (not readable)"),
         (3, "play", 1, 1, 16.0, 62.0, "none (not readable)")]))
    write(os.path.join(b, "status.txt"), status_text("v1-rcB", "off"))
    # run C: failed at the title: a title folder alone, a frame cut short, no blocks
    c = os.path.join(root, "rcC")
    write(os.path.join(c, "title", "bench-3.csv"), "\n".join(
        [NEW_HEAD, new_row(1, 1, 102, "baseline", 20, 85.0, 84.0, 86.0, 400, 0, 0, 0, 0),
         new_row(1, 1, 102, "row win", 20, 80.0, 0, 0, 12, -5.0, -5.5, -4.5, 12)]) + "\n")
    write(os.path.join(c, "title", "ico-pc.log"),
          "ico_pc: version v1-rcC (commit v0.0.0-2-gdef)\n"
          "rd: native draw: on (start-up check: 16 draws native)\n")
    write(os.path.join(c, "title", "status.txt"), status_text("v1-rcC", "on"))
    # a CSV with no header row (the old columns), and an empty folder
    write(os.path.join(root, "loose", "bench-0.csv"), "\n".join(
        [old_row(1, 8, 300, "baseline", 20, 50.0, 49.0, 51.0, 100, 0, 0, 0, 0),
         old_row(1, 8, 300, "row loss", 20, 56.0, 0, 0, 20, 6.0, 5.5, 6.5, 2)]) + "\n")
    os.makedirs(os.path.join(root, "empty"), exist_ok=True)
    # an extra log named for run C, larger than its own (--logs)
    write(os.path.join(root, "extra-logs", "phone-rcC.log"),
          log_text("v1-rcC", [], "rd: native draw: on (start-up check: 16 draws native)",
                   "3040x1440"))


def run(argv):
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
        code = phone_report.main(argv)
    return code, out.getvalue()


def row(frame, name):
    return next(e for e in frame["rows"] if e["name"] == name)


def floor_names():
    """the floor family's row names, from the renderer's own table
    (port/render/rd_floor.c)"""
    import re
    with open(os.path.join(os.path.dirname(os.path.dirname(HERE)), "port", "render",
                           "rd_floor.c")) as fp:
        return re.findall(r'"(floor [A-E][^"]*)"', fp.read())


def case_stair(root, d):
    """the staircase from a run's CSV: each stage the baseline plus its floor
    row (the row names the renderer's own), a stage not timed `-`; a long
    row name printed whole by rows"""
    names = floor_names()
    for col, head in phone_report.STAIR:
        hits = [n for n in names if n.startswith(head)]
        check(len(hits) == 1, "stair: %r names one row of rd_floor.c: %s" % (head, hits))
    by = {col: next((n for n in names if n.startswith(head)), head)
          for col, head in phone_report.STAIR}
    deltas = {"present": -46.0, "passes": -43.0, "+world": -35.0, "+shadows": -20.0,
              "+lists 4-6": -10.0, "+crack fill": -8.0, "+glow": -2.0, "+softening": -0.5}
    rows = [new_row(1, 8, 500, "baseline", 20, 50.0, 49.0, 51.5, 200, 0, 0, 0, 0)]
    for col, v in deltas.items():
        rows.append(new_row(1, 8, 500, by[col], 20, 50.0 + v, 0, 0, 12, v, v - 0.4, v + 0.4, 12))
    long_name = ("the scene without dual-source blending, the one-pass blend, alpha drop and "
                 "fast build on, list 0's draws through the lean entries and the screen draws' "
                 "own pass (the end of this name is what tells it apart)")
    rows.append(new_row(1, 8, 500, long_name, 20, 60.0, 0, 0, 12, 10.0, 9.5, 10.5, 12))
    rows.append(new_row(1, 10, 600, "baseline", 20, 40.0, 39.0, 41.0, 200, 0, 0, 0, 0))
    rows.append(new_row(1, 10, 600, "row with no floor", 20, 41.0, 0, 0, 12, 1.0, 0.5, 1.5, 12))
    s = os.path.join(root, "stair")
    write(os.path.join(s, "bench-1.csv"), "\n".join([NEW_HEAD] + rows) + "\n")
    write(os.path.join(s, "config.toml"), "version = 1\n[video]\npreset = \"enhanced\"\n"
          "effect_motion_blur = false\neffect_softening = false\n")
    code, text = run(d + ["stair", "stair"])
    line = next((ln for ln in text.splitlines() if ln.startswith("room3#500")), "")
    check(code == 0 and line.split() == ["room3#500", "4.0", "7.0", "15.0", "30.0", "40.0",
                                         "42.0", "48.0", "-", "49.5", "50.0", "2.50"],
          "stair: each stage the baseline plus its row, the aura not timed: %r" % text)
    check("settings: preset enhanced, motion blur off, screen softening off (config.toml)" in text
          and "effects#600" not in text,
          "stair: the settings said; a frame with no floor row left out: %r" % text)
    code, js = run(d + ["--json", "stair", "stair"])
    j = json.loads(js) if code == 0 else {}
    check(j.get("columns", [])[-1:] == ["all"] and j["frames"][0]["stages"]["+aura"] is None,
          "stair --json")
    code, text = run(d + ["rows", "stair"])
    check(code == 0 and long_name in text, "rows: a long row name printed whole")


def case_gpu_delta(root, d):
    """rows: each row's GPU delta beside its picture-time delta, so a
    baseline whose picture time a CPU-side stall moved (the phone's lamps
    frame: picture 71.3 ms, GPU 40.7 ms) does not read as a GPU saving"""
    rows = [new_row(1, 8, 415, "baseline", 20, 71.3, 70.6, 72.1, 200, 0, 0, 0, 0, gpu=40.7),
            new_row(1, 8, 415, "row a stall moved", 20, 40.4, 0, 0, 12, -30.9, -31.0, -30.6, 12,
                    gpu=40.5),
            new_row(1, 8, 415, "row the GPU saves", 20, 66.0, 0, 0, 12, -5.3, -5.6, -5.0, 12,
                    gpu=35.4)]
    s = os.path.join(root, "gpudelta")
    write(os.path.join(s, "bench-1.csv"), "\n".join([NEW_HEAD] + rows) + "\n")
    code, js = run(d + ["--json", "rows", "gpudelta"])
    j = json.loads(js) if code == 0 else {"frames": []}
    fr = j["frames"][0] if j["frames"] else {"rows": [], "baseline": {}}
    stall = next((e for e in fr["rows"] if e["name"] == "row a stall moved"), {})
    saves = next((e for e in fr["rows"] if e["name"] == "row the GPU saves"), {})
    check(abs((fr["baseline"].get("gpu") or 0) - 40.7) < 1e-6,
          "rows --json: the baseline's GPU ms: %r" % fr["baseline"])
    check(abs((stall.get("gpu_delta") or 9) + 0.2) < 1e-6 and stall.get("value") == -30.9,
          "rows --json: the stalled row's GPU delta -0.2 beside its picture -30.9: %r" % stall)
    check(abs((saves.get("gpu_delta") or 0) + 5.3) < 1e-6,
          "rows --json: the GPU-saving row's GPU delta -5.3: %r" % saves)
    code, text = run(d + ["rows", "gpudelta"])
    lines = text.splitlines()
    head = next((ln for ln in lines if "picture ms" in ln), "")
    stall_line = next((ln for ln in lines if ln.endswith("row a stall moved")), "")
    check(code == 0 and "GPU ms" in head and "baseline 71.30 ms picture time" in text and
          "GPU 40.70 ms" in text and stall_line.split()[:1] == ["-30.90"] and
          "-0.20" in stall_line.split(),
          "rows: the picture ms and GPU ms columns, both labelled: %r" % text)


def case_rate(root, d):
    """the frame rate over the seconds the game stepped outside the menu,
    the settings from the pulled config.toml, and a compare at different
    settings said in capitals"""
    def scenes(rows):
        out = ["uptime,stage_no,stage,screen,control,first_room,fps,gpu_ms,main_tick,thermal,"
               "battery_c"]
        for i, (st, word, fps, tick) in enumerate(rows):
            out.append("%d.0,%d,%s,0,0,0,%.1f,30.0,%d,0,none" % (i, st, word, fps, tick))
        return "\n".join(out) + "\n"

    a = os.path.join(root, "rateA")
    # the first row (no step seen), a menu second and a second whose tick
    # stood still are left out: 6 seconds counted
    write(os.path.join(a, "scenes.csv"), scenes(
        [(1, "opening", 10.0, 30), (1, "opening", 30.0, 60), (1, "opening", 18.0, 90),
         (1, "menu", 5.0, 120), (1, "title", 12.0, 120), (41, "scene", 29.5, 150),
         (41, "scene", 29.0, 180), (42, "scene", 30.0, 210), (42, "scene", 15.0, 240)]))
    write(os.path.join(a, "config.toml"), "[video]\npreset = \"enhanced\"\n"
          "effect_motion_blur = false # a comment\neffect_softening = false\n")
    write(os.path.join(a, "status.txt"), "seq=1\nversion=v1-rateA\nend=1\n")
    code, text = run(d + ["summary", "rateA"])
    check(code == 0 and "settings: preset enhanced, motion blur off, screen softening off "
          "(config.toml)" in text and
          "frame rate (the 6 seconds the game stepped, the menu left out): mean 25.2, median "
          "29.2 pictures a second; 50.0 % of the seconds at or above 29.5, 33.3 % under 20"
          in text and
          "seconds under 29.5 a stage: 1 1/2 (lowest 18.0), 41 1/2 (lowest 29.0), 42 1/2 "
          "(lowest 15.0)" in text, "summary: the frame rate and the settings: %r" % text)
    code, text = run(d + ["summary", "rateA", "--threshold", "29"])
    check("66.7 % of the seconds at or above 29.0" in text and "41 0/2" in text,
          "summary --threshold 29: %r" % text)
    b = os.path.join(root, "rateB")
    write(os.path.join(b, "scenes.csv"), scenes(
        [(1, "opening", 20.0, 30), (1, "opening", 30.0, 60), (41, "scene", 30.0, 90)]))
    # the keys absent (a commented line is not a key): the game's defaults
    # (motion blur and softening on, the Original preset)
    write(os.path.join(b, "config.toml"), "[video]\n# effect_motion_blur = false\n")
    write(os.path.join(b, "status.txt"), "seq=1\nversion=v1-rateB\nend=1\n")
    code, text = run(d + ["compare", "rateA", "rateB"])
    check(code == 0 and "NOT THE SAME SETTINGS: preset enhanced against original, motion blur "
          "off against on, screen softening off against on" in text and
          "B rateB: settings: preset original, motion blur on, screen softening on "
          "(config.toml)" in text and
          "A rateA: frame rate (the 6 seconds" in text and
          "B rateB: frame rate (the 2 seconds" in text and
          "overall: rateB against rateA" in text and
          "; NOT THE SAME SETTINGS (preset enhanced against original" in text and
          "frame rate median 29.2 -> 30.0, at or above 29.5 50.0 -> 100.0 %" in text,
          "compare: both runs' settings and rates, the difference in capitals: %r" % text)
    write(os.path.join(b, "config.toml"), "[video]\npreset = \"enhanced\"\n"
          "effect_motion_blur = false\neffect_softening = false\n")
    code, text = run(d + ["compare", "rateA", "rateB"])
    check(code == 0 and "NOT THE SAME SETTINGS" not in text,
          "compare at the same settings: no warning: %r" % text)
    os.remove(os.path.join(b, "config.toml"))
    code, text = run(d + ["compare", "rateA", "rateB"])
    check("NOT THE SAME SETTINGS: preset not known, motion blur not known, screen softening not "
          "known" in text, "compare: a run whose settings are not known is said: %r" % text)


WINDOW_LINE = ("window: 3040x1440 pixels fullscreen, Vulkan on Adreno (TM) 640, %s preset "
               "(resolution %s, aspect auto, texture filter original, full height, framerate %s), "
               "window mode fullscreen, vsync %s, texture pack on, dump textures off, model pack "
               "on, dump models off, depth D32_SFLOAT_S8_UINT, motion blur %s")


def block(scene, shown, gpu=None, cpu=None, allow=None, framerate="60"):
    """one 10 s block as the game writes it: the presents line
    (window_host.c) and, with a scene, the perf scene line
    (rd_perf_rank.c, its rate clause from pic_log.c)"""
    n = int(round(shown * 10))
    out = ["window: %d presents, 0 movie presents and 300 game frames (300 frame numbers) in "
           "10.0 s: %.1f presented fps, 30.0 game fps; 900 vsyncs (90.0 Hz simulated), 0 resyncs "
           "dropping 0 ms; skipped 0 presents (late 0, slow 0); longest replay on the render "
           "thread alone 20.1 ms of %d, 0 over their interval; 0 steps over 8.0 ms; framerate %s, "
           "present fifo, display 90.00 Hz (0.500 presents a refresh), window 3040x1440; step "
           "late max 1.2 ms; pump max 3.0 ms; " % (n, shown, n, framerate)]
    if scene is not None:
        line = ("window: perf scene: %s, %d pictures (0 keep frames): %.1f of 60.0 fps (the game "
                "30.0 of 30.0), GPU-bound" % (scene, n, shown))
        if gpu is not None:
            line += "; the GPU's work %.1f ms a picture" % gpu
        if cpu is not None:
            line += ("; the render thread's own CPU %.1f ms (walk 9.2, submit 1.7, uploads 2.0, "
                     "binds 0.4, interpolation 0.0), its waits for the GPU 27.5 ms" % cpu)
        if allow is not None:
            line += ("; rate: shown %.1f a second, the pictures' times allow %.1f (1000 / max(G "
                     "%.1f ms, C %.1f ms)), the rate in force 60.0: 90 %% of the lower"
                     % (shown, allow, gpu, cpu))
        out.append(line)
    return out


def case_scene_rate(root, d):
    """rate: per scene of the log's 10 s blocks in the run's order, the mean
    and lowest shown, GPU / CPU / allow, the blocks under the target; the
    bench run's blocks and the one after it left out; the first room's
    letterboxed shot, play and pause named; a loading screen and a block
    without a scene line not judged; the settings from the log's window line
    and config.toml; the last line's verdict; a frame rate or display change
    in the run said in capitals"""
    s = os.path.join(root, "srate")
    lines = ["ico_pc: version v1-srate (commit v0.0.0-1-gabc)",
             WINDOW_LINE % ("Enhanced", "2x", "60", "on", "off")]
    lines += block("stage 1 scene (lamps)", 46.0, 20.0, 12.0, 50.0)
    lines += block("stage 1 scene (lamps)", 47.0, 21.0, 13.0, 47.6)
    lines += block("title", 50.0, 15.0, 10.0, 66.7)
    lines.append("window: bench: starts at the title: 2 frames, present mode fifo; the screen "
                 "held at most 120 s")
    lines += block("title", 10.0, 15.0, 10.0, 66.7)
    lines.append("window: bench: ended (done) after 30.0 s: 2 of 2 frames, 40 of 40 variants")
    lines += block("title", 12.0, 15.0, 10.0, 66.7)
    lines += block("stage 41 scene (horsemen)", 44.0, 22.0, 14.0, 45.5)
    lines += block("stage 41 scene (horsemen)", 48.0, 20.0, 15.0, 50.0)
    lines += block("stage 46 loading", 0.0)
    lines += block(None, 30.0)
    lines += block("stage 3 scene (room)", 45.0, 21.5, 12.0, 46.5)
    lines += block("stage 3 play", 40.0, 24.0, 16.0, 41.7)
    lines += block("stage 3 play", 42.0, 23.0, 15.0, 43.5)
    lines += block("stage 3 play", 41.0, 23.5, 17.0, 42.6)
    lines += block("stage 3 pause", 60.0, 12.0, 8.0, None)
    lines += block("stage 3 pause", 59.0, 12.5, 8.5, None)
    write(os.path.join(s, "ico-pc.log"), "\n".join(lines) + "\n")
    write(os.path.join(s, "config.toml"), "[video]\npreset = \"enhanced\"\nvsync = false\n"
          "effect_softening = false\n")
    code, text = run(d + ["rate", "srate"])
    rows = {m.group(1): m.group(2).split() for m in
            (re.match(r"^((?:stage|title)\S*(?: \S+)*?) {2,}(\d+ .*)$", ln)
             for ln in text.splitlines()) if m}
    check(code == 0 and "settings: preset enhanced (log), resolution 2x (log), frame rate 60 "
          "(log), vsync on (log), motion blur off (log), screen softening off (config.toml)"
          in text, "rate: the settings, the log's line over config.toml's vsync: %r" % text)
    check("2 blocks left out: inside one of the 1 bench runs or the block after one" in text and
          rows.get("title", [])[:3] == ["1", "50.0", "50.0"],
          "rate: the bench's block and the one after it left out: %r" % text)
    # therm and headroom "-": no thermal line in these blocks
    check(rows.get("stage 1 scene (lamps)") == ["2", "46.5", "46.0", "20.5", "21.0", "12.5",
                                                "13.0", "48.8", "47.6", "-", "-", "0", "0%"],
          "rate: the opening's mean, lowest, GPU, CPU, allow: %s" % rows.get(
              "stage 1 scene (lamps)"))
    check(rows.get("stage 41 scene (horsemen)", [])[:3] == ["2", "46.0", "44.0"] and
          rows.get("stage 41 scene (horsemen)", [])[-2:] == ["1", "50%"],
          "rate: a scene whose mean holds with a block under: %s" % rows)
    check(rows.get("stage 3 scene (room): first room letterboxed", [])[:3] == ["1", "45.0",
                                                                              "45.0"] and
          rows.get("stage 3 play: first room in play", [])[:3] == ["3", "41.0", "40.0"] and
          rows.get("stage 3 play: first room in play", [])[-2:] == ["3", "100%"] and
          rows.get("stage 3 pause: paused", [])[:3] == ["2", "59.5", "59.0"] and
          rows.get("stage 3 pause: paused", [])[7:9] == ["-", "-"],
          "rate: the first room's shot, play and pause apart, a block without the rate "
          "clause '-': %s" % rows)
    check("(not judged: loading)" in text and "(not judged: no scene line)" in text,
          "rate: a loading screen and a block without a scene line printed, not judged: %r"
          % text)
    last = text.strip().splitlines()[-1]
    check(last == "NOT every scene at or above 45.0: stage 41 scene (horsemen); stage 3 play: "
          "first room in play; blocks under 45.0 in judged scenes: 0 holding a stage load, 4 "
          "without one", "rate: the last line names the scenes not holding: %r" % last)
    code, text = run(d + ["rate", "srate", "--target", "40"])
    check(text.strip().splitlines()[-1] == "every scene at or above 40.0: all 6 judged scenes "
          "average 40.0 or more with no block under it; blocks under 40.0 in judged scenes: 0 "
          "holding a stage load, 0 without one", "rate --target 40: %r" % text)
    code, js = run(d + ["--json", "rate", "srate"])
    j = json.loads(js) if code == 0 else {}
    check(j.get("not_holding") == ["stage 41 scene (horsemen)",
                                   "stage 3 play: first room in play"] and
          j.get("left_out") == 2 and j.get("every_scene_holds") is False and
          [x["kind"] for x in j.get("scenes", [])] == ["scene", "title", "scene", "loading",
                                                       None, "scene", "play", "pause"],
          "rate --json: %s" % js[:400])
    # settings from config.toml alone (no window line); a frame rate change in
    # the blocks and a display change said in capitals
    s2 = os.path.join(root, "srate2")
    lines = ["ico_pc: version v1-srate2 (commit v0.0.0-1-gabc)"]
    lines += block("stage 3 play", 50.0, 18.0, 10.0, 55.6, framerate="uncapped")
    lines.append("window: display changed: framerate uncapped -> 60; the present allowance (not "
                 "held) and GPU times start again")
    lines += block("stage 3 play", 46.0, 18.0, 10.0, 55.6)
    write(os.path.join(s2, "ico-pc.log"), "\n".join(lines) + "\n")
    write(os.path.join(s2, "config.toml"), "[video]\npreset = \"enhanced\"\nresolution = \"2x\"\n"
          "framerate = \"uncapped\"\n")
    code, text = run(d + ["rate", "srate2"])
    check(code == 0 and "settings: preset enhanced (config.toml), resolution 2x (config.toml), "
          "frame rate uncapped (config.toml), vsync on (config.toml lacks it: the default), "
          "motion blur on (config.toml lacks it: the default), screen softening on (config.toml "
          "lacks it: the default)" in text and
          "THE FRAME RATE CHANGED in the run (the blocks' framerate: uncapped, 60)" in text and
          "SETTINGS CHANGED in the run: framerate uncapped -> 60" in text and
          text.strip().splitlines()[-1].startswith("every scene at or above 45.0: all 1 judged"),
          "rate: config.toml's settings, the changes in capitals: %r" % text)
    # no log: refused
    s3 = os.path.join(root, "srate3")
    write(os.path.join(s3, "status.txt"), "seq=1\nversion=v1\nend=1\n")
    code, text = run(d + ["rate", "srate3"])
    check(code == 1, "rate without a log: exit 1 (%d)" % code)
    # the script itself under python3 -I (report_read.py found beside it)
    p = subprocess.run([sys.executable, "-I", TOOL, "--dir", root, "rate", "srate"],
                       capture_output=True, text=True)
    check(p.returncode == 0 and p.stdout.strip().splitlines()[-1].startswith(
        "NOT every scene at or above 45.0"), "rate: the script under python3 -I: %r %r"
          % (p.stdout[-300:], p.stderr[-300:]))


def ticks_line(scene, first, between, no_alpha=0):
    """a block's perf ticks line (port/render/rd_perf_tick.c) from each
    side's (pictures, GPU mean, GPU median, timed, picture mean, picture
    median, with one); None for a side's GPU or picture part: not timed / no
    picture time"""
    def side(v):
        n, g, gm, gn, p, pm, pn = v
        gpu = ("GPU work %.1f ms a picture, median %.2f ms, %d timed" % (g, gm, gn)
               if g is not None else "GPU work not timed")
        pic = ("picture time %.1f ms, median %.2f ms, %d with one" % (p, pm, pn)
               if p is not None else "no picture time")
        return "%d (%s; %s)" % (n, gpu, pic)
    return ("window: perf ticks: %s: a tick's first pictures %s, the pictures between ticks %s; "
            "%d shown with no alpha (keep frames, a tick's picture with none between) left out; "
            "GPU work: the GPU span less the display wait (the scene line's G); picture time: "
            "from the picture's replay start to the next shown picture's"
            % (scene, side(first), side(between), no_alpha))


def case_rate_ticks(root, d):
    """rate: the tick split per scene from the blocks' perf ticks lines (the
    game's form, rd_perf_tick_test's words): each side's pictures summed, the
    GPU ms mean weighted by the timed count and the median of the blocks'
    medians, the picture ms the same over the pictures with one, the
    pictures with no alpha summed; a scene with no line '-'; the JSON's
    figures"""
    s = os.path.join(root, "rticks")
    lines = ["ico_pc: version v1-rticks (commit v0.0.0-1-gabc)",
             WINDOW_LINE % ("Enhanced", "2x", "60", "on", "off")]
    lines += block("stage 1 scene (lamps)", 33.0, 30.0, 12.0, 33.3)
    lines.append(ticks_line("stage 1 scene (lamps)", (200, 33.0, 33.05, 200, 34.0, 33.95, 199),
                            (130, 25.0, 25.05, 100, 22.0, 22.05, 130), 2))
    lines += block("stage 1 scene (lamps)", 34.0, 29.0, 12.0, 34.5)
    lines.append(ticks_line("stage 1 scene (lamps)", (200, 30.0, 30.05, 100, 31.0, 30.95, 201),
                            (140, 22.0, 22.05, 140, 20.0, 19.95, 140)))
    lines += block("title", 30.0, 15.0, 10.0, 66.7)
    lines += block("stage 3 play", 45.0, 20.0, 10.0, 50.0)
    lines.append(ticks_line("stage 3 play", (300, None, None, 0, 25.0, 25.05, 300),
                            (150, None, None, 0, None, None, 0)))
    write(os.path.join(s, "ico-pc.log"), "\n".join(lines) + "\n")
    write(os.path.join(s, "run-manifest.txt"), "plan=new-game-through\nlabel=rticks\n"
          "api=opengles\napi_expected=opengles\nend=1\n")
    code, text = run(d + ["rate", "rticks"])
    check("Graphics API at the start: opengles (phone_run.py's run-manifest.txt; expected: "
          "opengles)" in text, "rate ticks: the run's API from run-manifest.txt: %r" % text[:900])
    at = text.find("-- a tick's first pictures and the pictures between ticks")
    sec = text[at:].split("\n\n", 1)[0].splitlines() if at >= 0 else []
    rows = {ln[2:].split("  ", 1)[0]: ln.split() for ln in sec[2:] if ln.startswith("  ")}
    lamps = rows.get("stage 1 scene (lamps)", [])
    # first: 400 pictures; GPU (33 x 200 + 30 x 100) / 300 = 32.0, medians
    # 33.05 and 30.05: 31.55; picture (34 x 199 + 31 x 201) / 400 = 32.49
    # between: 270; GPU (25 x 100 + 22 x 140) / 240 = 23.25, median 23.55;
    # picture (22 x 130 + 20 x 140) / 270 = 20.96, median 21.00
    check(code == 0 and lamps[-15:] == ["2", "|", "400", "32.0", "31.55", "32.5", "32.45", "|",
                                        "270", "23.2", "23.55", "21.0", "21.00", "|", "2"],
          "rate ticks: the lamps' two blocks summed and weighted: %s" % lamps)
    check(rows.get("title", [])[-6:] == ["-", "|", "no", "perf", "ticks", "line"],
          "rate ticks: a scene without the line: %s" % rows.get("title"))
    play = rows.get("stage 3 play: first room in play", [])
    check(play[-15:] == ["1", "|", "300", "-", "-", "25.0", "25.05", "|", "150", "-", "-", "-",
                         "-", "|", "0"],
          "rate ticks: a side not timed and one with no picture time '-': %s" % play)
    check("GPU work, the timed pictures' GPU span less the display wait" in text and
          "picture time on the game's clock" in text,
          "rate ticks: the legend names GPU ms and picture ms: %r" % text[at:at + 2000])
    code, js = run(d + ["--json", "rate", "rticks"])
    j = json.loads(js) if code == 0 else {}
    t = (j.get("scenes") or [{}])[0].get("ticks") or {}
    check(t.get("blocks") == 2 and t.get("no_alpha") == 2 and
          t.get("first", {}).get("n") == 400 and t.get("first", {}).get("gpu_n") == 300 and
          abs((t.get("first", {}).get("gpu") or 0) - 32.0) < 1e-9 and
          abs((t.get("between", {}).get("pic") or 0) - 5660.0 / 270) < 1e-9,
          "rate ticks --json: %s" % t)


def keep_block(scene, shown, keep, gpu, median, worst, allow, bound="GPU-bound", clause=None,
               more=()):
    """a 10 s block with keep frames in the game's forms: the presents line,
    the perf scene line (rd_perf_rank.c) with its rate clause (pic_log.c
    pic_rate_clause, C 10.0 ms) and, where given, the keep frames' clause
    (pic_keep_clause), then more lines of the block (perf ranked, perf
    rates); numbers made up for the test"""
    out = block(None, shown)
    n = int(round(shown * 10))
    line = ("window: perf scene: %s, %d pictures (%d keep frames): %.1f of 90.0 fps (the game "
            "30.0 of 30.0), %s; the GPU's work %.1f ms a picture of the %.1f ms between "
            "presents; the render thread's own CPU 10.0 ms (walk 5.0, uploads 1.0, binds 0.1, "
            "interpolation 3.0), its waits for the GPU 0.0 ms; GPU a picture: span %.1f ms, "
            "display wait 0.2, before list 0 0.1, VU pre-pass 0.8, present 0.7; the pictures' "
            "GPU work median %.1f ms, worst %.0f ms; rate: shown %.1f a second, the pictures' "
            "times allow %.1f (1000 / max(G %.1f ms, C 10.0 ms)), the rate in force 60.0: %.0f "
            "%% of the lower" % (scene, n, keep, shown, bound, gpu, 1000.0 / shown, gpu, median,
                                 worst, shown, allow, gpu, 100.0 * shown / min(allow, 60.0)))
    out.append(line + (clause or ""))
    out.extend(more)
    return out


def case_rate_keep(root, d):
    """rate: the keep frames apart (a stage load's held picture): the blocks
    holding a load marked beside UNDER, the full pictures' GPU time from the
    keep frames' clause, the perf ranked split or the vertex fit (a range),
    the time-weighted allowed rate, the two verdicts a scene apart, the
    blocks under the target with and without a load counted apart, and the
    target's verdict not changed by a load"""
    s = os.path.join(root, "kload")
    req = ("ico_pc: [512.399 s, vsync 11403, tick 5697, #43 fn libmain.so+0x10] stage switch "
           "request: stage %d, fade in 0.5 out 4, cmd 1, by thread #43 fn libmain.so+0x10")
    entered = ("game: stage: tick 5751, stage %d \"cut\"; entered from 42 \"before\" 52 ticks "
               "after it began; Ico at (0, 0, 0); in the room before falls 0, downs 0, Shadows "
               "killed 0, captures 0; values of tick 2828")
    lines = ["ico_pc: version v1-kload (commit v0.0.0-1-gabc)",
             WINDOW_LINE % ("Enhanced", "window", "60", "on", "off")]
    # 1: play, no keep frame, before any load
    lines += keep_block("stage 3 play", 50.0, 0, 19.0, 18.5, 25, 52.6)
    # 2: the load's request inside its 10 s: a load block, under 45
    lines.append(req % 43)
    lines += keep_block("stage 42 scene (before)", 44.0, 0, 21.0, 21.5, 30, 47.6)
    # 3: the stage entered inside its 10 s, the keep frames' clause: 100 keep
    # frames of 5.0 ms and 300 pictures drawn anew of 25.0 ms (G 20.0); time
    # weighted: 100 at 60 a second (1.67 s), 8.33 s at 1000 / 25 = 40:
    # 433.3 pictures, 43.3 a second, 40.0 of it 0.92
    lines.append(entered % 43)
    lines += keep_block("stage 43 scene (cut)", 40.0, 100, 20.0, 24.5, 40, 50.0,
                        clause="; keep frames: 100 of the 400 timed pictures, their GPU work 5.0 "
                        "ms a picture; the pictures drawn anew 25.0 ms a picture (median 24.5 "
                        "ms)")
    lines += keep_block("stage 43 scene (cut)", 47.0, 0, 21.0, 20.5, 28, 47.6)
    # 4: an older build's block: the vertex fit over the 400 pictures without
    # keep frames bounds their mean on the line between 0 and 30k
    # invocations, 22.0 to 22.6 ms (narrowed by G and the worst picture)
    lines += keep_block("stage 45 scene (hall)", 41.0, 10, 22.0, 22.5, 30, 45.5, more=[
        "window: perf rates (this device, from the block's own pictures): the DATE snapshots "
        "and passes with no draw 0.06 ms a pass + 0.11 ms a MB loaded or stored (R^2 0.71, 32 "
        "pieces); copies 0.10 ms a MB (7.1 MB in 0.7 ms); the GPU's work 22.0 ms + 0.020 ms a "
        "thousand vertex invocations (R^2 0.30, 400 pictures without keep frames, 10.0k to "
        "30.0k invocations; not used for an estimate); the estimates use the byte-bound "
        "passes' fit (0.11 ms a MB)"])
    # 5: the perf ranked line's split (bound by waits elsewhere): 369 drawn
    # anew of 23.2 ms, 41 keep frames of 1.2 ms
    lines += keep_block("stage 3 pause", 41.0, 41, 21.0, 22.5, 30, 47.6,
                        bound="bound by waits elsewhere", more=[
                            "window: perf ranked: stage 3 pause: 41.0 of 90.0 fps (the game 30.0 "
                            "of 30.0), bound by waits elsewhere (the GPU's work 21.0 ms: the "
                            "pictures drawn anew 23.2 ms, the keep frames 1.2 ms; the render "
                            "thread's CPU 10.0 ms, the game step's 4.0 ms, of the 24.4 ms "
                            "between presents): 1. list 0 6.0 ms measured"])
    # 6: the fit without spread gives the drawn anew pictures' mean
    lines += keep_block("stage 3 pause", 40.0, 4, 23.8, 24.5, 30, 42.0, more=[
        "window: perf rates (this device, from the block's own pictures): copies under 0.5 MB; "
        "the GPU's work against the vertex invocations: not enough spread (10.0k to 10.5k "
        "invocations a picture over 396 pictures without keep frames: the line's base would be "
        "off by 300.0 ms, against 24.0 ms of work a picture)"])
    write(os.path.join(s, "ico-pc.log"), "\n".join(lines) + "\n")
    code, text = run(d + ["rate", "kload"])
    rows = {}
    for ln in text.splitlines():
        m = re.match(r"^ +(\d+) +(\d+\.\d) (.*)$", ln)
        if m:
            # the thermal status and headroom after UNDER and load ("-": no
            # thermal line in these blocks) taken out
            toks = m.group(3).split()
            i = next(j for j, t in enumerate(toks) if t not in ("UNDER", "load"))
            check(toks[i:i + 2] == ["-", "-"], "rate keep: no thermal figures: %s" % toks)
            rows[int(m.group(1))] = (float(m.group(2)), toks[:i] + toks[i + 2:])
    blocks = sorted(rows)
    check(code == 0 and len(blocks) == 7, "rate keep: seven blocks listed: %r" % text)
    if len(blocks) != 7:
        return
    b = [rows[k][1] for k in blocks]
    check(b[0][:1] == ["500"] and "load" not in b[0] and "UNDER" not in b[0],
          "rate keep: play before any load, not under, not a load: %s" % b[0])
    check(b[1][:2] == ["UNDER", "load"], "rate keep: the request inside the block's 10 s marks "
          "it a load, beside UNDER: %s" % b[1])
    check(b[2][:5] == ["UNDER", "load", "400", "25%", "20.0"] and
          b[2][5:12] == ["25.0", "24.5", "5.0", "line", "50.0", "43.3", "0.92"],
          "rate keep: the keep frames' clause, the time-weighted allowed 43.3 and 0.92 of it: "
          "%s" % b[2])
    check(b[3][:1] == ["470"], "rate keep: the stage entered before this block's 10 s: not a "
          "load: %s" % b[3])
    check(b[4][:2] == ["UNDER", "410"] and b[4][4:6] == ["22.0-22.6", "-"] and
          b[4][7:9] == ["fit", "bound"] and b[4][10:] == ["44.5-45.7", "0.90-0.92", "?"],
          "rate keep: the fit's range, a ratio straddling 0.9 marked '?': %s" % b[4])
    check(b[5][4:7] == ["23.2", "-", "1.2"] and b[5][7] == "split" and
          b[5][9:11] == ["44.3", "0.93"], "rate keep: the perf ranked line's split: %s" % b[5])
    check(b[6][4] == "24.0" and b[6][7:9] == ["fit", "mean"],
          "rate keep: the fit's own mean without spread: %s" % b[6])
    verdicts = [ln for ln in text.splitlines() if ln.startswith("  ") and "full pictures' GPU"
                in ln]
    v43 = [ln for ln in verdicts if "stage 43 scene" in ln]
    v45 = [ln for ln in verdicts if "stage 45 scene" in ln]
    check(v43 and "full pictures' GPU 22.6 ms: OVER it (1 of 2 blocks over)" in v43[0] and
          "at or above 0.9 (0 blocks under 0.9); 1 blocks under 45.0 (1 holding a stage load)"
          in v43[0], "rate keep: the scene's two verdicts apart, its block under 45 kept: %s"
          % v43)
    check(v45 and "22.0-22.6 ms: NOT DECIDED by the log" in v45[0] and
          "shown 0.90-0.92 of the time-weighted 44.5-45.7: NOT DECIDED by the log" in v45[0],
          "rate keep: a range across the bar not decided: %s" % v45)
    last = text.strip().splitlines()[-1]
    check(last == "NOT every scene at or above 45.0: stage 42 scene (before); stage 43 scene "
          "(cut); stage 45 scene (hall); stage 3 pause: paused; blocks under 45.0 in judged "
          "scenes: 2 holding a stage load, 3 without one",
          "rate keep: a load does not make a scene hold; the blocks under counted apart: %r"
          % last)
    code, js = run(d + ["--json", "rate", "kload"])
    j = json.loads(js) if code == 0 else {}
    sc = {x["scene"]: x for x in j.get("scenes", [])}
    r43 = sc.get("stage 43 scene (cut)", {}).get("rows", [{}])
    check(j.get("under_load") == 2 and j.get("under_no_load") == 3 and j.get("loads") == 1 and
          r43[0].get("load") is True and r43[0].get("source") == "line" and
          r43[0].get("full") == [25.0, 25.0] and r43[0].get("keep") == 100,
          "rate keep --json: %s" % js[:600])
    # a request without its stage's entered line (the start's first stage):
    # the block holding the request alone is a load
    s2 = os.path.join(root, "kload2")
    lines = ["ico_pc: version v1-kload2 (commit v0.0.0-1-gabc)", req % 1]
    lines += keep_block("title", 46.0, 0, 20.0, 20.5, 25, 50.0)
    lines += keep_block("title", 47.0, 0, 20.0, 20.5, 25, 50.0)
    write(os.path.join(s2, "ico-pc.log"), "\n".join(lines) + "\n")
    code, text = run(d + ["--json", "rate", "kload2"])
    j = json.loads(text) if code == 0 else {}
    rs = [r.get("load") for x in j.get("scenes", []) for r in x.get("rows", [])]
    check(rs == [True, False], "rate keep: a request never entered marks its own block: %s" % rs)

TH_BLOCK = ("window: thermal in the block: status %s, headroom %s, no zone read; cores 0-3 "
            "1478-1786 MHz of 1786; cores 4-6 710-1805 MHz, allowed 2419-2419 MHz of 2419; core "
            "7 826-2842 MHz, allowed 2842-2842 MHz of 2842; the allowed most changed: no")
TH_WHERE = ("window: where: phone: thermal (status/headroom/hottest zone C/clusters' clock:"
            "allowed most MHz) %s/%s/-/1478:-,710:2419,1056:2842; battery -896 mA; memory 317 MB "
            "available, pressure not readable; stalls: 0")
TH_ONCE = ("window: thermal: headroom %s (1.0 is the throttling point), status %s (%s) (asked "
           "0.1 s before on the log thread)")


def thermal_log(version, scenes):
    """a log of 10 s blocks, each (scene, shown, gpu, thermal lines): the
    thermal lines in the game's forms (thermal_read.c's block line, the where
    line's token, window_thermal.c's once line)"""
    lines = ["ico_pc: version %s (commit v0.0.0-1-gabc)" % version,
             WINDOW_LINE % ("Enhanced", "window", "60", "on", "off")]
    for scene, shown, gpu, th in scenes:
        lines += block(scene, shown, gpu, 10.0, 1000.0 / gpu)
        lines += th
    return "\n".join(lines) + "\n"


def case_rate_thermal(root, d):
    """rate: each block's and scene's thermal status and headroom (the block
    line, else the where line's token, else the once line; a status not
    read), the run's range in the header, the comparability line (status 0,
    1, 2 or more, changed); rate-compare: two runs' scenes side by side,
    comparable only at one status with the headrooms' means within 0.1;
    phone_run.py's run-manifest.txt said (STARTED WARM)"""
    a = os.path.join(root, "thermA")
    write(os.path.join(a, "ico-pc.log"), thermal_log("v1-thA", [
        ("stage 41 scene (horsemen)", 46.0, 20.0, [TH_BLOCK % ("0-0 (steady)", "0.50-0.52")]),
        ("stage 41 scene (horsemen)", 45.0, 21.0, [TH_BLOCK % ("0-0 (steady)", "0.53-0.55")]),
        ("stage 42 scene (boat)", 40.0, 24.0, [TH_BLOCK % ("0-1 (changed)", "0.70-0.76")]),
        ("stage 43 scene (hall)", 42.0, 22.0, [TH_WHERE % ("1", "0.80")]),
        ("stage 45 scene (hall)", 44.0, 21.0, [TH_ONCE % ("0.85", "LIGHT", "1")]),
        ("stage 40 scene (deja)", 38.0, 25.4, [TH_BLOCK % ("1-1 (steady)", "0.88-0.91")]),
        ("stage 3 play", 49.0, 19.7, [TH_BLOCK % ("not read", "not read")])]))
    write(os.path.join(a, "run-manifest.txt"),
          "plan=new-game-through\ncool_gate=gave up after 1200 s: status 1, headroom 0.72 "
          "(dumpsys thermalservice)\nstarted_warm=1\nthermal_start=status 1, headroom 0.72\n"
          "thermal_end=status 2, headroom 0.93\nend=1\n")
    b = os.path.join(root, "thermB")
    write(os.path.join(b, "ico-pc.log"), thermal_log("v1-thB", [
        ("stage 41 scene (horsemen)", 46.5, 20.0, [TH_BLOCK % ("0-0 (steady)", "0.58-0.60")]),
        ("stage 42 scene (boat)", 41.0, 24.0, [TH_BLOCK % ("1-1 (steady)", "0.80-0.82")]),
        ("stage 43 scene (hall)", 42.0, 22.0, [TH_BLOCK % ("1-1 (steady)", "0.95-0.95")]),
        ("stage 45 scene (hall)", 43.0, 21.5, [TH_BLOCK % ("1-1 (steady)", "0.86-0.88")]),
        ("stage 40 scene (deja)", 29.2, 33.4, [TH_BLOCK % ("3-3 (steady)", "0.96-1.00")]),
        ("stage 3 play", 49.0, 19.7, [TH_BLOCK % ("2-2 (steady)", "0.93-0.95")]),
        ("stage 3 pause", 40.0, 23.0, [TH_BLOCK % ("2-2 (steady)", "0.93-0.95")])]))
    code, text = run(d + ["rate", "thermA"])
    rows = {m.group(1): m.group(2).split() for m in
            (re.match(r"^((?:stage|title)\S*(?: \S+)*?) {2,}(\d+ .*)$", ln)
             for ln in text.splitlines()) if m}
    therm = {k: v[9:11] for k, v in rows.items()}
    check(code == 0 and therm.get("stage 41 scene (horsemen)") == ["0", "0.50-0.55"] and
          therm.get("stage 42 scene (boat)") == ["0-1", "0.70-0.76"] and
          therm.get("stage 43 scene (hall)") == ["1", "0.80"] and
          therm.get("stage 45 scene (hall)") == ["1", "0.85"] and
          therm.get("stage 3 play: first room in play") == ["-", "-"],
          "rate thermal: each scene's status and headroom from the block line, the where "
          "token and the once line; not read as '-': %s" % therm)
    check("thermal over the run: status 0-1, headroom 0.50-0.91 (" in text,
          "rate thermal: the run's range in the header: %r" % text)
    check("comparable only at one thermal state: at status 0: stage 41 scene (horsemen); at "
          "status 1: stage 43 scene (hall), stage 45 scene (hall), stage 40 scene (deja); status "
          "changed 0-1: stage 42 scene (boat); thermal not read: stage 3 play: first room in "
          "play" in text, "rate thermal: the comparability line: %r" % text)
    check("STARTED WARM: the cool-down gate (phone_run.py's run-manifest.txt): gave up after "
          "1200 s: status 1, headroom 0.72 (dumpsys thermalservice); at the start status 1, "
          "headroom 0.72; at the end status 2, headroom 0.93" in text,
          "rate thermal: the run manifest's gate said: %r" % text)
    blk = [ln.split() for ln in text.splitlines() if re.match(r"^ +\d+ +\d+\.\d ", ln)]
    check(len(blk) == 7 and blk[0][2:4] == ["0", "0.50-0.52"] and
          blk[3][3:5] == ["1", "0.80"], "rate thermal: per block: %s" % blk)
    code, js = run(d + ["--json", "rate", "thermA"])
    j = json.loads(js)
    check(j["thermal_status"] == [0, 1] and j["thermal_groups"]["0"] ==
          ["stage 41 scene (horsemen)"], "rate thermal --json: %s" % js[:300])
    code, text = run(d + ["rate-compare", "thermA", "thermB"])
    v = {}
    for ln in text.splitlines():
        m = re.match(r"^(stage .*?) +A .*\| B .*?  (comparable|not comparable.*|only in .*)$", ln)
        if m:
            v[m.group(1)] = m.group(2)
    check(code == 0 and v.get("stage 41 scene (horsemen)") == "comparable" and
          v.get("stage 42 scene (boat)") == "not comparable (thermal): the status changed in "
          "the scene (0-1, 1)" and
          v.get("stage 43 scene (hall)") == "not comparable (thermal): headroom 0.80 against "
          "0.95" and v.get("stage 45 scene (hall)") == "comparable" and
          v.get("stage 40 scene (deja)") == "not comparable (thermal): status 1 against 3" and
          v.get("stage 3 play: first room in play") == "not comparable (thermal not read)" and
          v.get("stage 3 pause: paused") == "only in B",
          "rate-compare: each pair's verdict: %s / %r" % (v, text))
    check("2 of 6 scenes in both runs comparable at one thermal state: a difference in the "
          "others may be the phone's heat, not the code" in text and
          "A STARTED WARM: the cool-down gate: gave up after 1200 s" in text,
          "rate-compare: the count and the gate: %r" % text)
    deja = [ln for ln in text.splitlines() if ln.startswith("stage 40 scene (deja)")]
    check(deja and re.search(r"A +38\.0 +25\.4 +25\.4 +1 0\.88-0\.91 \| B +29\.2 +33\.4 +33\.4 "
                             r"+3 0\.96-1\.00", deja[0]),
          "rate-compare: fps, GPU and thermal side by side: %s" % deja)
    code, _ = run(d + ["rate-compare", "thermA", "nosuch"])
    check(code == 1, "rate-compare: a run not found exits 1")


def case_calibration(root, d):
    """rows: the calibration pass's time a row (the cal ms column), and a line a frame with the
    largest and smallest of its rows and the baseline and their ratio; the GPU clock's range
    where the app read it; a frame without the columns says none was timed"""
    rows = [cal_row(new_row(1, 8, 415, "baseline", 20, 71.3, 70.6, 72.1, 200, 0, 0, 0, 0,
                            gpu=40.7), 1.000, 585),
            cal_row(new_row(1, 8, 415, "the glow not drawn (priced)", 20, 71.0, 0, 0, 12, -0.3,
                            -0.6, 0.1, 12, gpu=40.4), 1.500, 427),
            cal_row(new_row(1, 8, 415, "one extra pass break", 20, 76.8, 0, 0, 12, 5.5, 5.0,
                            6.0, 12, gpu=46.2), 0.980, 585),
            cal_row(new_row(1, 8, 415, "row not timed", 20, 0, 0, 0, 0, 0, 0, 0, 0, rounds=0),
                    None)]
    s = os.path.join(root, "calib")
    write(os.path.join(s, "bench-1.csv"), "\n".join([CAL_HEAD] + rows) + "\n")
    # a second frame from a build before the columns
    write(os.path.join(s, "bench-2.csv"), "\n".join(
        [NEW_HEAD, new_row(1, 10, 600, "baseline", 20, 40.0, 39.0, 41.0, 200, 0, 0, 0, 0),
         new_row(1, 10, 600, "row old", 20, 41.0, 0, 0, 12, 1.0, 0.5, 1.5, 12)]) + "\n")
    code, js = run(d + ["--json", "rows", "calib"])
    j = json.loads(js) if code == 0 else {"frames": []}
    fr = {f["number"]: f for f in j["frames"]}
    c = fr.get(415, {}).get("calibration", {})
    check(abs((c.get("ratio") or 0) - 1.5 / 0.98) < 1e-6 and c.get("hi_row") ==
          "the glow not drawn (priced)" and c.get("lo_row") == "one extra pass break" and
          c.get("n") == 3 and c.get("mhz") == [427, 585],
          "rows --json: the calibration's largest, smallest, ratio and clock range: %r" % c)
    glow = next((e for e in fr.get(415, {}).get("rows", []) if e["name"].startswith("the glow")),
                {})
    check(glow.get("cal") == 1.5 and glow.get("mhz") == 427,
          "rows --json: a row's calibration time and clock: %r" % glow)
    check(fr.get(600, {}).get("calibration", {}).get("ratio", 0) is None,
          "rows --json: no calibration in a frame without the columns: %r" % fr.get(600))
    code, text = run(d + ["rows", "calib"])
    lines = text.splitlines()
    head = next((ln for ln in lines if "picture ms" in ln), "")
    glow_line = next((ln for ln in lines if ln.endswith("the glow not drawn (priced)")), "")
    check(code == 0 and "cal ms" in head and "1.500" in glow_line.split() and
          "calibration: largest 1.500 ms (the glow not drawn (priced)), smallest 0.980 ms (one "
          "extra pass break): ratio 1.53 over 3 rows with the baseline, the baseline 1.000 ms "
          "(IQR 0.990-1.010); GPU clock 427-585 MHz" in text and
          "calibration: none timed (a build before the calibration pass, or it was off)" in text,
          "rows: the cal ms column and the calibration line a frame: %r" % text)


PO_LINE = ("%d timed replays, the span's median %.2f ms; each piece: its median GPU ms (its share "
           "of the span), draws, MB colour loaded/stored, depth loaded/stored, cleared: 1 uploads "
           "none 0x0 0.10 (0 %%) 0 draws; 2 list 0 SCENE 3042x1440 %.2f (30 %%) 143 draws c "
           "0.0/16.7 d 0.0/20.9 clr 37.6; 3 glow WORK0 408x128 0.40 (1 %%) 1 draws c 0.2/0.2 d "
           "0.0/0.0 clr 0.0; 4 glow WORK0 408x128 0.60 (2 %%) 1 draws c 0.2/0.2 d 0.0/0.0 clr "
           "0.0 in 2 of 4; 5 present window 3040x1440 1.20 (4 %%) 4 draws c 0.0/16.7 d 0.0/0.0 "
           "clr 16.7; the medians summed 9.30 ms")


def case_passes(root, d):
    """passes: per scene, every piece in order from the window's passes-in-order lines (the
    median of the blocks' medians, like pieces kept apart by their rank, bytes, share of the
    span), a scene of an older build from its top passes and classes, and per bench frame its
    passes-in-order line or, from an older build, the baseline's traffic without times"""
    s = os.path.join(root, "passes")
    lines = ["ico_pc: version v1-passes (commit v0.0.0-1-gabc)"]
    for span, l0 in ((30.0, 8.0), (34.0, 10.0), (32.0, 9.0)):
        lines += block("stage 1 scene (lamps)", 30.0, span, 12.0)
        lines.append("window: GPU passes in order: " + PO_LINE % (4, span, l0))
    lines += block("stage 40 scene (deja)", 40.0, 25.0, 12.0)
    lines.append("window: perf classes a picture (37 timed replays): list 3 7.54 ms: 3.6 passes, "
                 "18 draws, 6 binds, colour 10.0/10.0 MB, depth 9.5/0.0 MB loaded/stored, 0.0 MB "
                 "cleared, 2.62 Mpx, copies 0.0 MB; after DATE snapshots 3042x1440 (the last "
                 "seen; the piece before was full size in 0 of 58); fog 7.06 ms: 0.5 passes, 13 "
                 "draws, 4 binds, colour 7.7/7.7 MB, depth 7.7/0.0 MB loaded/stored, 0.0 MB "
                 "cleared, 2.01 Mpx (2 of 13 classes; all 39.10 ms)")
    lines.append("window: GPU top passes: list 3 SCENE 3042x1440 0.6 passes 15 draws 7.47 ms after "
                 "DATE snapshot SCENE 3042x1440 (the last seen; the piece before was full size in "
                 "0 of 21), fog SCENE 3042x1440 0.5 passes 13 draws 7.06 ms (2 of 20.1 passes a "
                 "replay, 37 timed replays; passes under 0.05 ms: 6.1 a replay, 0.14 ms)")
    lines.append("window: bench: starts by a command: 2 frames, present mode mailbox")
    lines.append("window: bench: frame 1 of 2: the lamps (frame 1150, 2224 commands, 7271 KB): 35 "
                 "variants")
    lines.append("window: bench: frame 1 | baseline | 20 passes, 183 draws, 22369 triangles | "
                 "picture 40.0 ms (39.0-41.0, n 400) | GPU 38.68 ms (38.0-39.0) | wait 1.0 ms")
    lines.append("window: bench: frame 1 | passes in order (the baseline's replays timed piece by "
                 "piece, one every 250 ms): " + PO_LINE % (4, 38.5, 12.0))
    lines.append("window: bench: frame 2 of 2: the boat (frame 4435, 2000 commands, 7000 KB): 30 "
                 "variants")
    lines.append("window: bench: frame 2 | baseline | 21 passes, 200 draws, 20000 triangles | "
                 "picture 30.0 ms (29.0-31.0, n 400) | GPU 27.50 ms (27.0-28.0) | wait 1.0 ms")
    lines.append("window: bench: frame 2 | traffic a picture by piece (the baseline, one replay; "
                 "MB loaded/stored, colour then depth, as the RHI counted each pass's load and "
                 "store ops): 1 uploads none 0; 2 list 0 SCENE colour 0.0/16.7 depth 0.0/20.9; 3 "
                 "snapshot SCENE colour 0.0/0.0 depth 0.0/0.0 copied 0.1; all: loaded 0.0")
    lines.append("window: bench: ended (done) after 30.0 s: 2 of 2 frames")
    write(os.path.join(s, "ico-pc.log"), "\n".join(lines) + "\n")
    code, js = run(d + ["--json", "passes", "passes"])
    j = json.loads(js) if code == 0 else {"scenes": [], "frames": []}
    sc = {x["scene"]: x for x in j["scenes"]}
    lamps = sc.get("stage 1 scene (lamps)", {})
    pcs = lamps.get("pieces", [])
    check(lamps.get("source") == "passes in order" and lamps.get("replays") == 12 and
          lamps.get("span") == 32.0 and len(pcs) == 5,
          "passes --json: the lamps' table from three blocks: %r" % lamps)
    check(len(pcs) == 5 and pcs[1]["label"] == "list 0" and pcs[1]["ms"] == 9.0 and
          abs(pcs[1]["share"] - 100.0 * 9.0 / 32.0) < 1e-6 and pcs[1]["d_store"] == 20.9 and
          pcs[2]["ms"] == 0.4 and pcs[3]["ms"] == 0.6 and pcs[2]["label"] == "glow",
          "passes --json: list 0's median of the blocks' medians, the two WORK0 passes apart: %r"
          % pcs)
    check([p["label"] for p in lamps.get("largest", [])][:2] == ["list 0", "present"],
          "passes --json: the lamps' largest pieces: %r" % lamps.get("largest"))
    deja = sc.get("stage 40 scene (deja)", {})
    check(deja.get("source") == "top passes" and [p["ms"] for p in deja.get("pieces", [])] ==
          [7.47, 7.06] and deja.get("passes_a_replay") == 20.1 and
          [c["label"] for c in deja.get("classes", [])] == ["list 3", "fog"] and
          deja["classes"][0]["d_load"] == 9.5,
          "passes --json: an older build's scene from its top passes and classes: %r" % deja)
    fr = {f["frame"]: f for f in j["frames"]}
    f1_ = fr.get(1, {})
    check(f1_.get("name") == "the lamps" and f1_.get("gpu") == 38.68 and f1_.get("order") and
          f1_["order"]["pieces"][1]["ms"] == 12.0 and f1_["order"]["span"] == 38.5,
          "passes --json: the bench frame's passes in order: %r" % f1_)
    f2_ = fr.get(2, {})
    check(f2_.get("order") is None and len(f2_.get("traffic", [])) == 3 and
          f2_["traffic"][1]["d_store"] == 20.9 and f2_["traffic"][2]["copied"] == 0.1,
          "passes --json: an older bench frame's traffic without times: %r" % f2_)
    code, text = run(d + ["passes", "passes"])
    check(code == 0 and "stage 1 scene (lamps): 3 blocks, 12 timed replays, span median 32.00 ms"
          in text and "bench run 1 frame 2: the boat (frame 4435), baseline GPU 27.50 ms" in text
          and "no times by pass (a build before the passes-in-order line)" in text and
          "the five most expensive pieces a block (this build logs no full table; 20.1 passes "
          "a replay)" in text, "passes: the text view: %r" % text)


def main():
    base = os.path.abspath("phone_report_test.d")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    root = tempfile.mkdtemp(dir=base)
    make_runs(root)
    d = ["--dir", root]

    # ---- summary
    code, text = run(d + ["summary", "rcA"])
    check(code == 0, "summary rcA exits 0")
    check("first room in play: 53.0 ms" in text, "summary: the first room's median block")
    check("start-up checks ran at 3040x1440" in text, "summary: the checks' size")
    check("native draw: log on; status on" in text, "summary: native draw on, log and status")
    check("one-pass blend: log not applicable" in text,
          "summary: a later plain off does not hide off for the run")
    check("rd: fog fill: self-test failed" in text, "summary: a start-up failed line listed")
    check("(0 failed)" not in text, "summary: '0 failed' is not a failure")
    check("battery 31.5 to 33.5 C" in text, "summary: battery from scenes.csv")
    check("headroom 0.80 to 0.85" in text, "summary: thermal headroom from the log")
    code, js = run(d + ["--json", "summary", "rcA"])
    s = json.loads(js)
    st = {(g["stage"], g["kind"]): g for g in s["stages_log"]}
    check(st[(1, "scene")]["median"] == 75.0 and st[(1, "scene")]["n"] == 5,
          "summary json: stage 1's blocks")
    check(st[(41, "scene")]["spread"] == 1.0, "summary json: two blocks' spread is their range")
    sc = {(g["stage"], g["kind"]): g for g in s["stages_scenes"]}
    check(sc[(1, "opening")]["n"] == 1, "summary json: the first sample (no step seen) left out")
    check(s["paths"]["native draw"]["log"]["state"] == "on", "summary json: native draw on")
    check(s["paths"]["fog fill"]["status"]["state"] == "failed", "summary json: status fog fill")
    check(s["paths"]["soft fold"]["log"]["state"] == "on" and
          s["paths"]["soft fold"]["status"]["state"] == "on",
          "summary json: the log's long name joined with the status's")
    check(s["manifests"][0]["ended"].startswith("stopped"), "summary json: the manifest")

    # ---- rows (old columns; frame lamps#100 kept from the longer copy)
    code, js = run(d + ["--json", "rows", "rcA"])
    r = json.loads(js)
    fr = {f["kind"]: f for f in r["frames"]}
    lam = fr["lamps"]
    check(len(lam["rows"]) == 5, "rows: the longer copy of a frame kept")
    check(lam["layout"] == "old" and lam["baseline"]["spread"] == 2.0, "rows: old layout")
    check(row(lam, "row win")["verdict"] == "WIN", "rows old: WIN")
    check(row(lam, "row spans zero")["verdict"] == "INSIDE NOISE", "rows old: spans zero")
    check(row(lam, "row small")["verdict"] == "INSIDE NOISE", "rows old: under the spread")
    check(row(lam, "row knock passes up")["verdict"] == "SUSPECT" and
          "passes_up" in row(lam, "row knock passes up")["flags"], "rows old: passes up")
    check(row(lam, "row signs")["agree"].startswith("DIFFER"), "rows: signs differ across frames")
    check(row(lam, "row win")["agree"] == "agree - 2/2", "rows: signs agree across frames")
    check([e["name"] for e in lam["rows"]][:2] == ["row win", "row knock passes up"],
          "rows: sorted by size")
    code, text = run(d + ["rows", "rcA", "--kind", "play3", "--top", "1"])
    check("play3#200" in text and "lamps#100" not in text and text.count("row ") == 1,
          "rows: --kind and --top")

    # ---- rows (paired columns)
    code, js = run(d + ["--json", "rows", "rcB"])
    lam = json.loads(js)["frames"][0]
    check(lam["layout"] == "paired", "rows: paired layout")
    check(row(lam, "row win")["source"] == "paired" and row(lam, "row win")["value"] == -4.2,
          "rows paired: the paired median read")
    check(row(lam, "row spans zero")["verdict"] == "INSIDE NOISE", "rows paired: spans zero")
    check(row(lam, "row small")["verdict"] == "INSIDE NOISE",
          "rows paired: the device's slower under the baseline's spread is noise")
    check(row(lam, "row knock passes up")["verdict"] == "SUSPECT", "rows paired: flags")
    check(row(lam, "row loss")["verdict"] == "LOSS", "rows paired: LOSS")
    fb = row(lam, "row fallback to delta")
    check(fb["source"] == "delta" and fb["value"] == -2.5 and fb["verdict"] == "WIN",
          "rows paired: the old delta where the pair is empty")
    check("row not timed" in lam["untimed"] and
          all(e["name"] != "row not timed" for e in lam["rows"]),
          "rows paired: a row not timed")
    check(row(lam, "row a refresh apart")["refresh"], "rows: a refresh apart noted")

    # ---- a failed run with partial results
    code, text = run(d + ["summary", "rcC"])
    check(code == 0 and "first room in play: not reached" in text, "partial: summary")
    check("missing: csv" not in text and "scenes" in text.split("missing:")[1].split("\n")[0],
          "partial: the missing files named")
    code, text = run(d + ["--logs", os.path.join(root, "extra-logs"), "summary", "rcC"])
    check("phone-rcC.log" in text and "stage" in text, "partial: --logs takes the larger log")

    # ---- compare
    code, js = run(d + ["--json", "compare", "rcA", "rcB"])
    c = json.loads(js)
    play = next(x for x in c["stages"] if x["stage"] == 3 and x["kind"] == "play")
    check(play["change"]["word"] == "slower" and abs(play["change"]["delta"] - 9.0) < 1e-6,
          "compare: the first room's +9 ms is slower beyond its noise")
    one = next(x for x in c["stages"] if x["stage"] == 1)
    check(one["change"]["word"] == "unchanged", "compare: inside the blocks' spread")
    check(c["overall"] == "slower", "compare: overall slower")
    check("stage 3 play +9.0" in c["line"], "compare: the line names the scene")
    nd = [p for p in c["paths"] if p["path"] == "native draw"]
    check(any(p["source"] == "log" and p["b"] == "failed (off for the run)" for p in nd) and
          any(p["source"] == "status" and p["b"] == "off" for p in nd),
          "compare: the native draw's start-up state changed")
    check("native draw failed (off for the run)" in c["line"], "compare: paths in the line")
    check("ran at 3040x1440 and 3040x1286" in c["line"], "compare: the checks' sizes differ")
    v = {x["name"]: x for x in c["verdicts"]}
    check("row loss" not in v, "compare: a row of one run alone is not a change")
    check("row knock passes up" not in v and "row small" not in v,
          "compare: an unchanged verdict not listed")
    check(v.get("row signs", {}).get("a") == "WIN" and v["row signs"]["b"] == "LOSS",
          "compare: a verdict changed")
    bl = next(x for x in c["baselines"] if x["kind"] == "lamps")
    check(bl["change"]["word"] == "unchanged" and bl["numbers"] == [100, 101],
          "compare: the baseline's change inside its spread")
    code, text = run(d + ["compare", "rcA", "rcC"])
    check("rcC never reached the first room in play" in text, "compare: a partial run said")

    # ---- history
    code, js = run(d + ["--json", "history"])
    h = json.loads(js)
    labels = [x["label"] for x in h["runs"]]
    check(labels == ["loose", "rcA", "rcB", "rcC"], "history: the runs with files, in order")
    hb = h["runs"][2]
    check(hb["first_room_play"] == 62.0 and hb["lamps_baseline"]["ms"] == 81.0,
          "history: the first room and the lamps baseline")
    check(any(p.startswith("native draw: failed") for p in hb["paths_off"]),
          "history: the native draw off for the run")
    check(h["runs"][1]["slowest"]["stage"] == 1, "history: the slowest stage (pause left out)")
    check(h["runs"][3]["first_room_play"] is None and "scenes" in h["runs"][3]["missing"],
          "history: the partial run")
    code, text = run(d + ["history"])
    check(code == 0 and "rcB" in text and "native draw: failed" in text, "history: text")

    # ---- the no-header CSV, the bad calls
    code, js = run(["--json", "rows", os.path.join(root, "loose", "bench-0.csv")])
    f = json.loads(js)["frames"][0]
    check(f["kind"] == "room3" and row(f, "row loss")["verdict"] == "LOSS",
          "rows: a CSV with no header row")
    check(run(d + ["summary", "empty"])[0] == 1, "an empty run: exit 1")
    check(run(d + ["summary", "nothing-here"])[0] == 1, "a missing run: exit 1")
    check(run(d + ["bogus"])[0] == 2, "a bad call: exit 2")
    check(run([])[0] == 2, "no command: exit 2")

    # ---- two frames-bench runs (frames.txt): two frames of one kind and number
    # (bench-file of a build that gives a file frame number 0) told apart by
    # name, the same bytes; the baselines' change and each row's spread
    def frames_run(label, base1, base2, r1, r2, sha2="b" * 64):
        rd = os.path.join(root, label)
        lines = []
        for name, sha, b, r in (("room3-shot.rddump", "a" * 64, base1, r1),
                                ("horsemen-41.rddump", sha2, base2, r2)):
            text = NEW_HEAD + "\n" + "\n".join([
                new_row(1, 8, 0, "baseline", 30, b, b - 1.0, b + 1.0, 96, 0.0, 0.0, 0.0, 0),
                new_row(1, 8, 0, "the motion blur off", 29, b - 5, b - 6, b - 4, 48, r[0],
                        r[0] - 0.5, r[0] + 0.5, 12),
                new_row(1, 8, 0, "the softening not drawn", 29, b - 4, b - 5, b - 3, 48, r[1],
                        r[1] - 0.5, r[1] + 0.5, 12)]) + "\n"
            write(os.path.join(rd, "frames", name[:-7] + ".csv"), text)
            lines.append("name=%s\tkind=room3\tnumber=0\tsha256=%s\tcsv=frames/%s.csv\t"
                         "holds=the motion blur (2)" % (name, sha, name[:-7]))
        write(os.path.join(rd, "frames.txt"), "\n".join(lines) + "\n")
        # the process's whole CSV beside it, not read for a frames run
        write(os.path.join(rd, "bench-1.csv"), NEW_HEAD + "\n" + new_row(
            1, 8, 0, "baseline", 30, 99.0, 98.0, 100.0, 96, 0.0, 0.0, 0.0, 0) + "\n")

    frames_run("fbA", 50.0, 60.0, (-5.0, -4.0), (-6.0, -3.0))
    frames_run("fbB", 50.5, 59.0, (-5.5, -4.2), (-3.0, -3.1))
    code, data = run(d + ["--json", "compare", "fbA", "fbB"])
    cd = json.loads(data) if code == 0 else {}
    bases = {b["kind"]: b for b in cd.get("baselines", [])}
    check(code == 0 and cd.get("named") and
          set(bases) == {"room3-shot.rddump", "horsemen-41.rddump"},
          "compare: two frames-bench runs matched by name, not by kind (%s)" % list(bases))
    check(abs(bases.get("room3-shot.rddump", {}).get("change", {}).get("delta", 0) - 0.5) < 1e-6
          and abs(bases.get("horsemen-41.rddump", {}).get("change", {}).get("delta", 0) + 1.0)
          < 1e-6, "compare: each frame's baseline change")
    rp = cd.get("repeat") or {}
    fr = {f["name"]: f for f in rp.get("frames", [])}
    h = fr.get("horsemen-41.rddump", {})
    check(h.get("rows") == 2 and abs(h.get("max", 0) - 3.0) < 1e-6 and
          h.get("max_row") == "the motion blur off" and abs(h.get("median", 0) - 1.55) < 1e-6,
          "compare: a frame's rows' spread between the runs (%s)" % h)
    check(rp.get("rows") == 4 and abs(rp.get("rows_max", 0) - 3.0) < 1e-6 and
          abs(rp.get("baseline_max", 0) - 1.0) < 1e-6,
          "compare: the spread over every frame (%s)" % {k: rp.get(k) for k in
                                                         ("rows", "rows_max", "baseline_max")})
    code, text = run(d + ["compare", "fbA", "fbB"])
    check(code == 0 and "per frame (the same file in both runs)" in text and
          "each row between the two runs" in text and
          "the same frames: baselines moved |B - A| median 0.75 ms, at most 1.00 ms over 2 "
          "frames" in text, "compare: the frames' sections and the overall words")
    frames_run("fbC", 50.0, 60.0, (-5.0, -4.0), (-6.0, -3.0), sha2="c" * 64)
    code, text = run(d + ["compare", "fbA", "fbC"])
    check(code == 0 and "(NOT the same bytes)" in text, "compare: another file under one name said")
    code, text = run(d + ["rows", "fbA"])
    check(code == 0 and "-- horsemen-41.rddump as room3#0" in text, "rows: a frame by its name")

    # ---- under: a run's seconds under 30 by stage, covered by a frames folder
    u = os.path.join(root, "under")
    write(os.path.join(u, "scenes.csv"),
          "uptime,stage_no,stage,screen,control,first_room,fps,gpu_ms,main_tick,thermal,"
          "battery_c\n"
          "1.0,1,opening,55,0,0,0.0,none,0,0,none\n"
          "2.0,1,opening,55,0,0,18.5,54.70,1000,0,none\n"
          "3.0,1,opening,55,0,0,31.0,30.00,1030,0,none\n"
          "4.0,1,title,50,0,0,30.0,25.00,1030,0,none\n"
          "5.0,42,scene,55,0,0,24.0,41.10,4428,0,none\n"
          "6.0,42,scene,55,0,0,23.5,41.70,4458,0,none\n"
          "7.0,40,scene,55,0,0,17.4,57.37,11714,0,none\n"
          "8.0,40,scene,55,0,0,30.6,33.35,11744,0,none\n")
    write(os.path.join(u, "frames", "manifest.tsv"),
          "name\tkind\tstage\tnumber\teffects\tbytes\tsha256\tbuild\tcommit\tsettings\t"
          "source\ttick\tgpu_ms\n"
          "worst-40-11720.rddump\tdeja\t40\t11719\tx\t1\ts\tb\tc\tst\tsrc\t11720\t57.40\n"
          "effects-4450.rddump\teffects\t42\t4450\tx\t1\ts\tb\tc\tst\tsrc\t\t\n"
          "worst-41-4450.rddump\tboat\t41\t4450\tx\t1\ts\tb\tc\tst\tsrc\t4450\t\n")
    code, text = run(d + ["under", u, "--frames", os.path.join(u, "frames")])
    check(code == 0 and "stage 1   1 of 2 seconds under; GPU 54.7-54.7 ms, the worst at Main tick "
          "1000; 0 of them covered" in text and
          "stage 42  2 of 2 seconds under; GPU 41.1-41.7 ms, the worst at Main tick 4458; 1 of "
          "them covered" in text and
          "stage 40  1 of 2 seconds under" in text and
          "overall: 4 of 6 seconds under 30.0; 2 of them covered" in text,
          "under: the seconds under 30 by stage, a second whose tick stood still left out: %s"
          % text)
    lines = text.splitlines()
    check(any(ln.split()[:4] == ["2.0", "1000", "18.5", "54.70"] and "NOT COVERED" in ln
              for ln in lines) and
          any(ln.split()[:2] == ["6.0", "4458"] and ln.endswith("effects-4450.rddump")
              for ln in lines) and
          any(ln.split()[:2] == ["5.0", "4428"] and "NOT COVERED" in ln for ln in lines) and
          any(ln.split()[:2] == ["7.0", "11714"] and ln.endswith("worst-40-11720.rddump")
              for ln in lines),
          "under: each second's tick, fps, GPU ms and its covering frame (the manifest's tick, "
          "else its number; another stage's frame does not cover): %s" % text)
    code, text = run(d + ["--json", "under", u, "--fps", "20"])
    j = json.loads(text) if code == 0 else {}
    check(j.get("under") == 2 and [len(g["under"]) for g in j.get("stages", [])] == [1, 0, 1],
          "under --fps 20: two seconds (%s)" % j.get("under"))
    code, text = run(d + ["under", u, "--near", "0", "--frames", os.path.join(u, "frames")])
    check(code == 0 and "overall: 4 of 6 seconds under 30.0; 1 of them covered" in text,
          "under --near 0: a frame 6 ticks after its second covers it no more")

    case_stair(root, d)
    case_gpu_delta(root, d)
    case_calibration(root, d)
    case_passes(root, d)
    case_rate(root, d)
    case_scene_rate(root, d)
    case_rate_keep(root, d)
    case_rate_ticks(root, d)
    case_rate_thermal(root, d)

    # ---- the script itself, as run by hand
    p = subprocess.run([sys.executable, "-I", TOOL, "--dir", root, "compare", "rcA", "rcB"],
                       capture_output=True, text=True)
    check(p.returncode == 0 and "overall: rcB against rcA: slower" in p.stdout,
          "the script under python3 -I")

    shutil.rmtree(base, ignore_errors=True)
    if FAILS:
        print("phone_report_test: %d failed" % len(FAILS))
        return 1
    print("phone_report_test: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
