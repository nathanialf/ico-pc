#!/usr/bin/env python3
"""tools/phone_report.py: a phone run's files read into decisions.

A run is the folder tools/phone_run.py pulls (`<out>/<label>/`: ico-pc.log,
bench-*.csv, scenes.csv, status.txt, manifest.txt, and the same under
title/, title/N/ and at-failure/), or a single log or bench CSV.  Python's
standard library alone; run with `python3 -I`.

  phone_report.py [--dir DIR] [--logs DIR] [--json] summary RUN [--threshold F]
  phone_report.py [--dir DIR] [--logs DIR] [--json] rows RUN [--kind K] [--top N]
  phone_report.py [--dir DIR] [--logs DIR] [--json] stair RUN [--kind K]
  phone_report.py [--dir DIR] [--logs DIR] [--json] compare RUN_A RUN_B [--threshold F]
  phone_report.py [--dir DIR] [--logs DIR] [--json] history
  phone_report.py [--dir DIR] [--json] under RUN [--fps F] [--frames DIR] [--near T]
  phone_report.py [--dir DIR] [--logs DIR] [--json] rate RUN [--target F]
  phone_report.py [--dir DIR] [--logs DIR] [--json] rate-compare RUN_A RUN_B [--target F]
                  [--near H]
  phone_report.py [--dir DIR] [--json] blind RUN

RUN is a path, or a label looked up under --dir (default $ICO_PHONE_OUT, else
./phone-runs, as phone_run.py writes).  --logs names a folder of extra logs:
a file named `<anything>-<label>.log` or `<label>.log` there is taken as the
run's log where it is larger than the folder's own (a run that failed before
its pull keeps only the title's part of its log).

summary: the settings the run was made at (preset, motion blur, screen
  softening: the run's pulled config.toml, a key it lacks the game's
  default; else the log's `video:` line and a release candidate's bench line
  that says Screen softening is Off, the softening else not known); the
  frame rate over the seconds of scenes.csv in which the game stepped (its
  Main tick moved) outside the menu: the mean and the median, the share of
  seconds at or above --threshold (29.5) and under 20, and each stage's
  seconds under the threshold; per stage, the pictures a second and GPU ms a picture (min, median,
  max) from scenes.csv (the seconds the game stepped: its Main tick moved)
  and from the log's `window: compare: stage` 10 s blocks (span); the first
  room in play (the median of its play blocks); the start-up state of every
  path (`rd: <path>: on|off|off for the run|held|failed ...` lines before the
  first compare block, and status.txt's path.* fields); the picture size the
  start-up checks ran at; every `off for the run` and start-up `failed`
  line; the thermal status, headroom and battery temperature; the bench
  runs' manifests.
stair: each frame's picture built up one stage at a time from the floor
  family's rows (a run made with --rows floor), read from the run's CSVs
  (frames/<name>.csv of a frames-bench run): present | passes | +world
  (lists 0-2) | +shadows (list 3) | +lists 4-6 | +crack fill | +glow (list 7,
  the motion blur) | +aura (lists 8-9) | +softening (list 10's fold) | all
  (the baseline), each the baseline plus its row's paired median, and the
  baseline's IQR; a stage the frame did not time is `-`.
rows: per frame of the bench CSV (header rows repeat; a frame is its kind
  and number, the longest copy of it kept across the run's CSVs), each row's
  paired median and the alternations' range (pair_ms, pair_lo_ms ..
  pair_hi_ms; the old delta_ms and its rounds' delta_lo_ms .. delta_hi_ms
  where the paired columns are absent or empty) in picture time (the
  "picture ms" column: the CPU's wait for the picture, which a stall on the
  CPU side moves), the row's GPU delta beside it (the "GPU ms" column: its
  gpu_ms less the frame baseline's gpu_ms, the device's timestamps around the
  picture's work; `-` where either was not timed), and a verdict (read from
  the picture time):
    SUSPECT       the row's own flags: passes_up, loaded_up, slower (a row
                  that removes work and came out slower), replaced_none,
                  replaced_part (a row that replaces draws replaced none in
                  its timed replays, or in some of them); in a CSV without
                  flags, a row that removes commands (knock or removed above
                  0) with more passes than its baseline or slower outside
                  its range
    INSIDE NOISE  its range spans 0, or |delta| is under the frame's
                  baseline spread (the baseline's picture IQR,
                  picture_q3 - picture_q1)
    WIN / LOSS    the row's picture faster / slower than the baseline's
  and, for a row named on several frames, whether the frames outside the
  noise agree in sign.  The device's `slower` flag under the frame's baseline
  spread is not taken as evidence.  A row within 0.5 ms of one or two 60 Hz
  refreshes is marked "(a refresh apart?)".  Sorted by |delta|.  A row's
  name is printed whole (a cut name cannot be told from its neighbours).
compare: each run's settings and frame rate (as summary), and a line in
  capitals first when the settings differ or are not known in one of them
  (numbers made at different settings are never compared silently); per
  stage the change of the median span, beyond the noise when
  larger than either run's block-to-block spread (the blocks' IQR from 4
  blocks, their range from 2); per frame kind the baseline's change against
  the larger of the two baselines' IQR; the rows whose verdict changed; the
  paths whose start-up state changed; one overall line.  Two frames-bench
  runs (a frames.txt index, tools/phone_run.py) are matched frame by frame by
  name, the same file (a SHA-256 that differs is said), and a section more
  gives each frame's rows' spread between the runs (|B - A|: median, 90th
  percentile, the largest): the instrument's repeatability on identical
  bytes when both runs are of one build.
under: the seconds of the run's scenes.csv the game stepped with fewer than
  --fps (30) pictures, by stage in the run's order: each second's uptime, Main
  tick, pictures and GPU ms, a line a stage with its count of all its
  seconds, its GPU range and the tick of its worst; with --frames DIR (a
  frames folder's manifest.tsv: frames-capture, worst-capture) whether a
  frame of that stage lies inside the second's ticks (from the row before's
  tick, at most 30 ticks back, to its own, widened by --near ticks, 15) and
  which.
rate: per scene of the run's log (the scene the 10 s blocks name: `stage 41
  scene (...)`, `title`, `stage 3 play`, `stage 3 pause`; the first room's
  letterboxed shot, play and pause named), in the run's order: the pictures
  shown a second (the blocks' mean and the lowest block), the GPU's work ms
  a picture (the median and the worst block), the render thread's own CPU
  ms (median, worst), the pictures a second the times allow (the perf scene
  line's rate clause: median, lowest), the blocks under --target (45) and
  their share; the blocks inside a bench run, and the first after one (its
  10 s overlapped the run), left out and counted.  First the settings the
  numbers were made at: preset, resolution, frame rate, vsync and motion
  blur from the log's window line (else the run's config.toml), the screen
  softening from config.toml (else a release candidate's bench line saying
  it is off, else not known), and every mid-run `display changed` line and
  frame rate change in capitals.  Then the keep frames (a held picture:
  during a stage load the game presents the same picture at the rate
  asked, a few ms of GPU each) apart, per scene and per block: the blocks
  holding a stage load (`load`: a `stage switch request` to the stage's
  `game: stage:` line inside the block's 10 s), the keep frames' share,
  the full pictures' own GPU ms (drawn anew, keep frames left out: mean and
  median), the keep frames' GPU ms, and a time-weighted allowed rate (the
  keep frames at the rate asked, the rest of the seconds at the lower of
  the rate asked, 1000 / the full pictures' GPU ms and the rate clause's
  CPU part) with shown against it; the figures from the perf scene line's
  keep frames clause, else the perf ranked line's split, else the perf
  rates line's vertex fit (a range where it bounds the mean only).  A
  block under --target is listed UNDER whatever it holds.  Per judged
  scene: the full pictures' GPU ms against 1000 / --target and shown
  against 0.9 of the time-weighted allowed, each its own verdict.  Last
  one line: every judged scene (kinds scene, title, play, pause) averaging
  --target or more with no block under it, or the list of those that do
  not, and the judged scenes' blocks under --target with a stage load and
  without; a loading screen, a settings page or a block without a perf
  scene line (a movie) is printed, not judged.  The phone's thermal state
  beside the figures: Android's thermal status (0 none, 1 light, 2
  moderate, 3 severe) and headroom (1.0 the throttling point) per block
  and per scene (low-high over its blocks), from the block's `thermal in
  the block:` line (else its where line's thermal token, else its
  `window: thermal:` line); the run's range in the header (every block's,
  the left out too); a line naming the scenes that ran at status 0, at 1,
  at 2 or more, with the status changing, or with none read; and where the
  run's folder holds phone_run.py's run-manifest.txt, its cool-down gate's
  words and the thermal figures at the start and the end (STARTED WARM in
  capitals when the gate gave up), and the Graphics API its start named
  with the one --expect-api asked.  Then, per scene, its shown pictures
  split between a tick's first picture and the pictures between ticks (the
  block's `perf ticks` line, port/render/rd_perf_tick.c; a scene whose
  blocks have none, Original's one picture a tick or a build before the line, shows
  `-`): each side's pictures, GPU ms (GPU work: the timed pictures' GPU span
  less the display wait, the scene line's G; mean weighted by the timed
  count, and the median of the blocks' medians) and picture ms (picture
  time on the game's clock, from a picture's replay start to the next
  shown picture's: mean weighted by the pictures with one, and the median
  of the blocks' medians), and the shown pictures with no alpha (keep
  frames, a tick's picture with none between) left out.  At 45 shown of 30
  ticks a second a picture's mean is (2 first + 1 between) / 3.
rate-compare: two runs' rate views side by side, per scene (by its name,
  A's order then B's own): the blocks' mean shown a second, the median of
  the blocks' GPU ms, the pictures drawn anew's GPU ms, the thermal status
  and headroom; each pair "comparable" only when both ran the scene at one
  thermal status, the same, with the means of the blocks' headrooms within
  --near (0.1), else "not comparable (thermal)" and why; a count last.
  The same scene's GPU time moved by a third between two runs of nearly
  one build at different thermal states: a difference between scenes not
  comparable is not evidence about the code.
blind: the blind test of a run (tools/phone_run.py run blind-ab; its log's
  `window: remote: blind:` lines, the last test in it; RUN a folder, its
  ico-pc.log, or a log): the flips and the owner's inputs counted again
  from the lines (a hit: the first input within 1.5 s after a flip; a
  repeat: another in that window, not counted; a false alarm: any other),
  the chance (flips x 1.5 s / the length, the last window cut at the end),
  the binomial test (the probability of that many hits or more of that many
  inputs by chance alone), the game's own summary compared, and the
  verdict by BLIND_RULE (docs/port/PICTURE_GATE.md, "The verdict"):
  "spotted" when that probability is under 5 %; else "too short" under 40
  flips; else "not spotted".
history: one line a run folder of DIR (one holding status.txt, scenes.csv,
  a bench CSV or ico-pc.log): label, version, commit, the first room in
  play, the lamps frame's baseline, the slowest stage (the pause left out),
  the size the checks ran at, the paths off for the run or failed.

Exit 0, 1 when a run has none of the files, 2 for a bad call.
"""
import argparse
import csv
import json
import math
import os
import re
import statistics
import sys

KINDS = ["lamps-volume", "lamps", "dark", "sun", "pause", "boat", "hall43", "hall45", "room3",
         "effects", "play3", "deja"]
# the bench CSV's first 30 columns (a CSV with no header row has these)
OLD_COLS = ["frame", "kind", "number", "variant", "knock", "removed", "passes", "draws",
            "triangles", "picture_ms", "picture_q1", "picture_q3", "picture_n", "gpu_ms", "gpu_q1",
            "gpu_q3", "gpu_n", "wait_ms", "delta_ms", "delta_lo_ms", "delta_hi_ms",
            "delta_rounds", "drift_ms", "plan", "no_volume", "empty_composites", "merged",
            "crack_fills", "present_scene", "excluded"]
SUSPECT_FLAGS = ("passes_up", "loaded_up", "slower", "replaced_none", "replaced_part")
FIRST_ROOM_STAGE = 3  # the default when scenes.csv names none
REFRESH_MS = 1000.0 / 60.0

COMPARE_RE = re.compile(r"window: compare: stage (\d+) (\w+) \((.*?)\)(?: \(keep frames\))?: "
                        r"(\d+) pictures.*?GPU ms a picture: span ([\d.]+)")
VERSION_RE = re.compile(r"^ico_pc: version (\S+) \(commit ([^)\s]+)\)")
CHECK_SIZE_RE = re.compile(r"on SCENE \d+x\d+ at (\d+x\d+) texels")
DISPLAY_RE = re.compile(r"^rd: display: scene \S+ \((\d+x\d+)\)")
THERMAL_RE = re.compile(r"thermal in the block: status (-?\d+)-(-?\d+).*?headroom "
                        r"([\d.]+)-([\d.]+)")
STRONG = ("off for the run", "failed", "failed (off for the run)", "not applicable")
STATE_WORDS = ("off for the run", "not applicable", "failed", "asked", "held", "off", "on")


def natural(s):
    return [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", s)]


def num(v, default=None):
    try:
        return float(v)
    except (TypeError, ValueError):
        return default


def med(xs):
    return statistics.median(xs) if xs else None


def iqr(xs):
    if len(xs) < 2:
        return None
    if len(xs) < 4:
        return max(xs) - min(xs)
    q = statistics.quantiles(xs, n=4, method="inclusive")
    return q[2] - q[0]


def f1(x, sign=False):
    if x is None:
        return "-"
    return ("%+.1f" if sign else "%.1f") % x


def f3(x):
    return "-" if x is None else "%.3f" % x


def f2(x, sign=False):
    if x is None:
        return "-"
    return ("%+.2f" if sign else "%.2f") % x


# ------------------------------------------------------------------ files


def find_files(path, logs_dir=None, label=None):
    """{kind: [paths]} of a run: a folder walked whole, or one file"""
    out = {"log": [], "csv": [], "scenes": [], "status": [], "manifest": [], "frames": None,
           "config": []}
    if os.path.isfile(path):
        out["csv" if path.endswith(".csv") else "log"].append(path)
        return out
    for dp, dn, fn in os.walk(path):
        dn.sort(key=natural)
        for f in sorted(fn, key=natural):
            p = os.path.join(dp, f)
            if f == "config.toml":
                # the app's settings as the run pulled them (the copies a
                # `phone_run.py set` saved are config-<time>.toml: not these)
                out["config"].append(p)
            elif f.endswith(".log"):
                out["log"].append(p)
            elif f == "scenes.csv":
                out["scenes"].append(p)
            elif f.endswith(".csv") and f.startswith("bench"):
                out["csv"].append(p)
            elif f == "status.txt":
                out["status"].append(p)
            elif f == "manifest.txt":
                out["manifest"].append(p)
    # a frames-bench run (tools/phone_run.py): its frames by name, each
    # frame's rows cut into frames/<name>.csv
    if os.path.isfile(os.path.join(path, "frames.txt")):
        out["frames"] = os.path.join(path, "frames.txt")
    if logs_dir and label and os.path.isdir(logs_dir):
        pat = re.compile(r"(^|[-_])" + re.escape(label) + r"\.log$")
        for f in sorted(os.listdir(logs_dir)):
            if pat.search(f):
                out["log"].append(os.path.join(logs_dir, f))
    return out


def read_kv(path):
    d = {}
    try:
        with open(path, errors="replace") as fp:
            for line in fp:
                k, sep, v = line.rstrip("\n").partition("=")
                if sep:
                    d[k] = v
    except OSError:
        pass
    return d


# ------------------------------------------------------------------ the settings

# the [video] keys that decide what a measurement is made at, and the game's
# value when the file has no line (port/game/video_options.c reads
# video.effect_motion_blur and video.effect_softening with 1, video.preset
# with "original")
SETTING_KEYS = (("preset", "preset", "original"), ("motion blur", "effect_motion_blur", "true"),
                ("screen softening", "effect_softening", "true"))
SOFT_OFF = "Screen softening is Off in Options > Effects"
VIDEO_LINE_RE = re.compile(r"^video: (\w+) preset: .*?\bmotion blur (on|off)\b")


def toml_video(path):
    """a config.toml's [video] keys: {key: value} (quotes taken off); None
    when it cannot be read"""
    out, sect = {}, ""
    try:
        with open(path, errors="replace") as fp:
            for line in fp:
                t = line.strip()
                if t.startswith("["):
                    sect = t.strip("[]").strip()
                    continue
                if sect != "video" or not t or t.startswith("#"):
                    continue
                k, eq, v = t.partition("=")
                if eq:
                    v = v.strip()
                    if v.startswith('"'):
                        v = v[1:].split('"', 1)[0]
                    else:
                        v = v.split("#", 1)[0].strip()
                    out[k.strip()] = v
    except OSError:
        return None
    return out


def run_settings(config_paths, log_path):
    """what a run was made at: {"preset", "motion blur", "screen softening",
    "source", "words"}; from the run's pulled config.toml (a key absent is
    the game's default), else the log's `video:` line (preset and motion
    blur) and a release candidate's bench line saying the softening is Off
    (else the softening not known)"""
    d = {k: None for k, _, _ in SETTING_KEYS}
    src = None
    cfg = None
    for p in config_paths:
        cfg = toml_video(p)
        if cfg is not None:
            src = os.path.basename(p)
            break
    if cfg is not None:
        for name, key, default in SETTING_KEYS:
            v = cfg.get(key, default).lower()
            d[name] = v if name == "preset" else ("on" if v in ("true", "1") else "off")
    elif log_path:
        try:
            with open(log_path, errors="replace") as fp:
                for line in fp:
                    m = VIDEO_LINE_RE.match(line)
                    if m and src is None:
                        d["preset"], d["motion blur"] = m.group(1).lower(), m.group(2)
                        src = "the log's video line"
                    elif SOFT_OFF in line:
                        # a release candidate's bench says why it left the
                        # softening's rows out (window_bench.c)
                        d["screen softening"] = "off"
                    elif line.startswith("window: compare: "):
                        break  # the start-up lines end at the first 10 s block
        except OSError:
            pass
    d["source"] = src
    if src is None:
        d["words"] = "not known (no config.toml in the run, no video line in its log)"
    else:
        d["words"] = "preset %s, motion blur %s, screen softening %s (%s)" % (
            d["preset"] or "not known", d["motion blur"] or "not known",
            d["screen softening"] or "not known", src)
    return d


def settings_differ(sa, sb):
    """the settings two runs differ in, or are not known in: [words]"""
    out = []
    for name, _, _ in SETTING_KEYS:
        a, b = sa.get(name), sb.get(name)
        if a is None or b is None:
            out.append("%s not known" % name)
        elif a != b:
            out.append("%s %s against %s" % (name, a, b))
    return out


# ------------------------------------------------------------------ the log


def path_state(text):
    """(state, reason) of a path's words after its name, or None"""
    t = text.strip()
    low = t.lower()
    for w in STATE_WORDS:
        if low.startswith(w) and (len(low) == len(w) or not low[len(w)].isalnum()):
            break
    else:
        return None
    m = re.search(r"\((.*)\)", t)
    reason = m.group(1) if m else t[len(w):].strip(" :;,")
    head = low[:60]
    if w == "off for the run":
        state = "off for the run"
        if "not applicable" in low:
            state = "not applicable"
        elif "failed" in low:
            state = "failed (off for the run)"
    elif w == "not applicable":
        state = "not applicable"
    elif w == "failed":
        state = "failed"
    elif w in ("asked", "held") or "held until" in head or "until its" in head:
        state = "held"
    elif w == "off":
        state = "failed" if re.search(r"(self-test|check)[^;)]*failed", low) else "off"
    else:
        state = "on"
    return state, reason[:300]


def split_top(s):
    """s split at ': ' outside brackets"""
    parts, depth, cur, i = [], 0, [], 0
    while i < len(s):
        c = s[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth = max(0, depth - 1)
        if depth == 0 and s.startswith(": ", i):
            parts.append("".join(cur))
            cur = []
            i += 2
            continue
        cur.append(c)
        i += 1
    parts.append("".join(cur))
    return parts


def rd_path_line(line):
    """(path, state, reason) of a start-up `rd: <path>: <state> ...` line"""
    if not line.startswith("rd: ") or line.startswith("rd: cost split"):
        return None
    parts = split_top(line[4:].rstrip("\n"))
    if len(parts) < 2:
        return None
    for i in range(1, min(len(parts), 3)):
        st = path_state(": ".join(parts[i:]))
        if st:
            name = parts[0].strip()
            if i == 2:
                name += ": " + parts[1].split(" (")[0].strip()
            return name, st[0], st[1]
    return None


def norm_line(s):
    return re.sub(r"\d+(\.\d+)?", "N", s)


def parse_log(path):
    d = {"path": path, "version": None, "commit": None, "blocks": [], "paths": {},
         "check_size": None, "display_sizes": [], "off_for_run": [], "failed": [],
         "thermal": [], "headroom": [], "lines": 0}
    seen_off, seen_failed = {}, {}
    startup = True
    try:
        fp = open(path, errors="replace")
    except OSError:
        return None
    with fp:
        for line in fp:
            d["lines"] += 1
            line = line.rstrip("\n")
            if d["version"] is None:
                m = VERSION_RE.match(line)
                if m:
                    d["version"], d["commit"] = m.group(1), m.group(2)
            if line.startswith("window: compare: stage"):
                m = COMPARE_RE.search(line)
                if m:
                    startup = False
                    d["blocks"].append({"stage": int(m.group(1)), "kind": m.group(2),
                                        "name": m.group(3), "pictures": int(m.group(4)),
                                        "span": float(m.group(5))})
                continue
            m = DISPLAY_RE.match(line)
            if m and (not d["display_sizes"] or d["display_sizes"][-1] != m.group(1)):
                d["display_sizes"].append(m.group(1))
            if d["check_size"] is None:
                m = CHECK_SIZE_RE.search(line)
                if m:
                    d["check_size"] = m.group(1)
            m = THERMAL_RE.search(line)
            if m:
                d["thermal"] += [int(m.group(1)), int(m.group(2))]
                d["headroom"] += [float(m.group(3)), float(m.group(4))]
            if not (line.startswith("rd: ") or line.startswith("window: ")):
                continue
            if "off for the run" in line:
                k = norm_line(line)
                if k in seen_off:
                    seen_off[k]["count"] += 1
                else:
                    seen_off[k] = {"line": line[:400], "count": 1}
                    d["off_for_run"].append(seen_off[k])
            if startup:
                st = rd_path_line(line)
                if st:
                    was = d["paths"].get(st[0])
                    # a later plain off or held does not hide a verdict said before it
                    # (`off for the run (...)` and then `off (for the run ...), 0 alive`)
                    if not (was and was["state"] in STRONG and st[1] in ("off", "held")):
                        d["paths"][st[0]] = {"state": st[1], "reason": st[2]}
                if re.search(r"(?<!\b0 )\bfailed\b", line) and "off for the run" not in line:
                    k = norm_line(line)
                    if k in seen_failed:
                        seen_failed[k]["count"] += 1
                    else:
                        seen_failed[k] = {"line": line[:400], "count": 1}
                        d["failed"].append(seen_failed[k])
    return d


# ------------------------------------------------------------------ scenes.csv


def parse_scenes(path):
    rows = []
    try:
        with open(path, newline="", errors="replace") as fp:
            for r in csv.DictReader(fp):
                rows.append(r)
    except OSError:
        return None
    out, prev_tick = [], None
    for r in rows:
        tick = num(r.get("main_tick"))
        stepped = prev_tick is not None and tick is not None and tick > prev_tick
        prev_tick = tick if tick is not None else prev_tick
        out.append({"stage_no": int(num(r.get("stage_no"), -1)), "stage": r.get("stage", "?"),
                    "control": r.get("control") == "1", "first_room": r.get("first_room") == "1",
                    "fps": num(r.get("fps")), "gpu_ms": num(r.get("gpu_ms")),
                    "thermal": num(r.get("thermal")), "battery_c": r.get("battery_c", ""),
                    "stepped": stepped, "tick": tick, "uptime": num(r.get("uptime")),
                    "prev_tick": out[-1]["tick"] if out else None})
    return out


# ------------------------------------------------------------------ the bench CSV


def parse_bench(paths):
    """{(kind, number): frame} with each frame's longest copy over the CSVs"""
    frames = {}
    for path in paths:
        try:
            fp = open(path, newline="", errors="replace")
        except OSError:
            continue
        with fp:
            header, cur, key = OLD_COLS, None, None
            for cells in csv.reader(fp):
                if not cells:
                    continue
                if cells[0] == "frame":
                    header, cur, key = cells, None, None
                    continue
                r = dict(zip(header, cells))
                k = (int(num(r.get("kind"), -1)), int(num(r.get("number"), -1)))
                if k != key:
                    cur = {"kind": k[0], "number": k[1], "file": path,
                           "layout": "paired" if "pair_ms" in header else "old", "rows": []}
                    key = k
                    frames.setdefault(("_copies", k), []).append(cur)
                cur["rows"].append(r)
    out = {}
    for k, copies in frames.items():
        out[k[1]] = max(copies, key=lambda c: len(c["rows"]))
    return out


def kind_name(k):
    return KINDS[k] if 0 <= k < len(KINDS) else "kind %d" % k


def cal_of(r):
    """a CSV row's calibration time, median and quartiles (None where none was timed)"""
    if num(r.get("cal_n"), 0) <= 0:
        return None, None, None
    return num(r.get("cal_ms")), num(r.get("cal_q1_ms")), num(r.get("cal_q3_ms"))


def mhz_of(r):
    v = num(r.get("gpu_mhz"))
    return v if v is not None and v > 0 else None


def calibration_data(f):
    """the frame's calibration times over its rows and the baseline: the largest and the
    smallest and their ratio (None where fewer than two were timed)"""
    b = f["baseline"]
    pts = [("baseline", b.get("cal"))] + [(e["name"], e.get("cal")) for e in f["rows"]]
    pts = [(n, v) for n, v in pts if v is not None and v > 0]
    mhz = [v for v in [b.get("mhz")] + [e.get("mhz") for e in f["rows"]] if v is not None]
    if len(pts) < 2:
        return {"n": len(pts), "ratio": None, "mhz": [min(mhz), max(mhz)] if mhz else None}
    hi = max(pts, key=lambda p: p[1])
    lo = min(pts, key=lambda p: p[1])
    return {"n": len(pts), "hi": hi[1], "hi_row": hi[0], "lo": lo[1], "lo_row": lo[0],
            "ratio": hi[1] / lo[1], "base": b.get("cal"), "base_q1": b.get("cal_q1"),
            "base_q3": b.get("cal_q3"), "mhz": [min(mhz), max(mhz)] if mhz else None}


def calibration_line(f):
    c = f.get("calibration") or calibration_data(f)
    clock = ("; GPU clock %.0f-%.0f MHz" % tuple(c["mhz"])) if c.get("mhz") else ""
    if c["ratio"] is None:
        return ("calibration: %s%s" % (
            "timed on one row alone" if c["n"] == 1 else
            "none timed (a build before the calibration pass, or it was off)", clock))
    base = ""
    if c.get("base") is not None:
        base = ", the baseline %s ms (IQR %s-%s)" % (f3(c["base"]), f3(c["base_q1"]),
                                                    f3(c["base_q3"]))
    return ("calibration: largest %s ms (%s), smallest %s ms (%s): ratio %.2f over %d rows "
            "with the baseline%s%s" % (f3(c["hi"]), c["hi_row"], f3(c["lo"]), c["lo_row"],
                                       c["ratio"], c["n"], base, clock))


def analyse_frame(fr):
    rows = fr["rows"]
    base = next((r for r in rows if r.get("variant") == "baseline"), None)
    b = {"ms": None, "spread": None, "passes": None, "n": 0}
    if base is not None and num(base.get("picture_n"), 0) > 0:
        q1, q3 = num(base.get("picture_q1")), num(base.get("picture_q3"))
        b = {"ms": num(base.get("picture_ms")),
             "spread": (q3 - q1) if None not in (q1, q3) else None,
             "passes": num(base.get("passes")), "n": int(num(base.get("picture_n"), 0)),
             "drift": num(base.get("drift_ms"))}
    # the baseline's GPU time (the device's timestamps around the picture's
    # work): each row's GPU delta is read against it, beside the picture-time
    # delta (a stall on the CPU side moves the picture time alone)
    b["gpu"] = num(base.get("gpu_ms")) if base is not None and num(base.get("gpu_n"), 0) > 0 \
        else None
    # the calibration pass (port/render/rd_gpuclock.h): the same fixed work at the end of every
    # replay, timed apart; and the GPU's clock where the app could read it (columns a run
    # before them lacks: None)
    b["cal"], b["cal_q1"], b["cal_q3"] = cal_of(base) if base is not None else (None,) * 3
    b["mhz"] = mhz_of(base) if base is not None else None
    out = []
    for r in rows:
        if r is base:
            continue
        name = r.get("variant", "?")
        e = {"name": name, "value": None, "lo": None, "hi": None, "q1": None, "q3": None,
             "source": None, "flags": [], "verdict": "NOT TIMED", "noise_why": None,
             "gpu_delta": None}
        e["cal"] = cal_of(r)[0]
        e["mhz"] = mhz_of(r)
        g = num(r.get("gpu_ms"))
        if b.get("gpu") is not None and g is not None and num(r.get("gpu_n"), 0) > 0:
            e["gpu_delta"] = g - b["gpu"]
        pn = num(r.get("pair_n"), 0)
        if fr["layout"] == "paired" and pn > 0:
            e["source"] = "paired"
            e["value"] = num(r.get("pair_ms"))
            e["q1"], e["q3"] = num(r.get("pair_q1_ms")), num(r.get("pair_q3_ms"))
            if num(r.get("pair_runs"), 0) >= 2:
                e["lo"], e["hi"] = num(r.get("pair_lo_ms")), num(r.get("pair_hi_ms"))
            else:
                e["lo"], e["hi"] = e["q1"], e["q3"]
        elif num(r.get("picture_n"), 0) > 0 and num(r.get("delta_rounds"), 0) > 0:
            e["source"] = "delta"
            e["value"] = num(r.get("delta_ms"))
            if num(r.get("delta_rounds"), 0) >= 2:
                e["lo"], e["hi"] = num(r.get("delta_lo_ms")), num(r.get("delta_hi_ms"))
        if e["value"] is None:
            out.append(e)
            continue
        v = e["value"]
        flags = r.get("flags")
        if flags is not None and fr["layout"] == "paired":
            e["flags"] = [w for w in flags.split("+") if w in SUSPECT_FLAGS]
        else:
            removing = num(r.get("knock"), 0) > 0 or num(r.get("removed"), 0) > 0
            if removing and b["passes"] is not None and num(r.get("passes"), 0) > b["passes"] + 0.5:
                e["flags"].append("passes_up")
            if removing and v > 0 and e["lo"] is not None and e["lo"] > 0:
                e["flags"].append("slower")
        if e["lo"] is not None and e["hi"] is not None and e["lo"] <= 0 <= e["hi"]:
            e["noise_why"] = "range spans 0"
        elif b["spread"] is not None and abs(v) < b["spread"]:
            e["noise_why"] = "under the baseline's spread %.2f" % b["spread"]
        # a row one display refresh (60 Hz) or two away from its baseline: the replay may
        # have moved by a refresh, not by the row's work (ANDROID_DIAGNOSTICS_BENCH.md)
        e["refresh"] = any(abs(abs(v) - n * REFRESH_MS) <= 0.5 for n in (1, 2))
        if "slower" in e["flags"] and e["noise_why"] and not e["noise_why"].startswith("range"):
            # the device's `slower` reads the row's own range alone; under the frame's
            # baseline spread it is not taken as evidence
            e["flags"].remove("slower")
            e["slower_in_noise"] = True
        if e["flags"]:
            e["verdict"] = "SUSPECT"
        elif e["noise_why"]:
            e["verdict"] = "INSIDE NOISE"
        else:
            e["verdict"] = "WIN" if v < 0 else "LOSS"
        out.append(e)
    return {"kind": kind_name(fr["kind"]), "kind_no": fr["kind"], "number": fr["number"],
            "layout": fr["layout"], "file": fr["file"], "baseline": b, "rows": out}


def read_index(path):
    """a frames-bench run's frames.txt: one frame a line, key=value words
    joined by tabs, in the order run"""
    out = []
    try:
        with open(path, errors="replace") as fp:
            for line in fp:
                d = dict(w.split("=", 1) for w in line.rstrip("\n").split("\t") if "=" in w)
                if d.get("name"):
                    out.append(d)
    except OSError:
        pass
    return out


def frames_of_index(path):
    """a frames-bench run's frames, each from its own rows (frames/<name>.csv),
    named by its file and its SHA-256: two runs' frames are matched by name,
    the same bytes"""
    out = []
    base = os.path.dirname(path)
    for e in read_index(path):
        rel = e.get("csv") or ""
        frames = parse_bench([os.path.join(base, rel)]) if rel else {}
        if not frames:
            continue
        fr = analyse_frame(max(frames.values(), key=lambda c: len(c["rows"])))
        fr["name"] = e["name"]
        fr["sha256"] = e.get("sha256", "")
        fr["holds"] = e.get("holds", "")
        out.append(fr)
    return out


def frame_label(f):
    return f.get("name") or "%s#%d" % (f["kind"], f["number"])


def agreement(frames):
    """{row name: agreement} over the frames that time it"""
    by = {}
    for f in frames:
        for e in f["rows"]:
            if e["value"] is None:
                continue
            a = by.setdefault(e["name"], {"frames": 0, "neg": 0, "pos": 0, "noise": 0})
            a["frames"] += 1
            if e["noise_why"]:
                a["noise"] += 1
            elif e["value"] < 0:
                a["neg"] += 1
            else:
                a["pos"] += 1
    for a in by.values():
        # the frames outside the noise: "agree - 4/6" (4 of the 6 frames timing it, all
        # faster), "DIFFER 1-/2+" (signs differ), "noise 8/8", "one frame"
        if a["frames"] < 2:
            a["word"] = "one frame"
        elif a["neg"] and a["pos"]:
            a["word"] = "DIFFER %d-/%d+ /%d" % (a["neg"], a["pos"], a["frames"])
        elif a["neg"] or a["pos"]:
            a["word"] = "agree %s %d/%d" % ("-" if a["neg"] else "+", a["neg"] + a["pos"],
                                            a["frames"])
        else:
            a["word"] = "noise %d/%d" % (a["frames"], a["frames"])
    return by


# ------------------------------------------------------------------ a run


class Run:
    def __init__(self, path, logs_dir=None, label=None):
        self.path = path
        self.label = label or os.path.basename(os.path.normpath(path))
        files = find_files(path, logs_dir, self.label)
        self.files = files
        logs = [p for p in files["log"] if os.path.isfile(p)]
        self.log = parse_log(max(logs, key=os.path.getsize)) if logs else None
        sc = files["scenes"]
        self.scenes = parse_scenes(max(sc, key=os.path.getsize)) if sc else None
        statuses = [read_kv(p) for p in files["status"]]
        self.status = max(statuses, key=lambda s: num(s.get("seq"), -1)) if statuses else {}
        self.manifests = [dict(read_kv(p), _file=os.path.relpath(p, path)
                               if os.path.isdir(path) else p) for p in files["manifest"]]
        self.named = files["frames"] is not None
        if self.named:
            self.frames = frames_of_index(files["frames"])
        else:
            frames = parse_bench(files["csv"])
            self.frames = [analyse_frame(frames[k])
                           for k in sorted(frames, key=lambda k: (k[0], k[1]))]
        self.agree = agreement(self.frames)
        cfgs = sorted(files["config"], key=lambda p: (p.count(os.sep), p))
        self.settings = run_settings(cfgs, (self.log or {}).get("path"))

    def empty(self):
        return not (self.log or self.scenes or self.status or self.frames)

    def version(self):
        return self.status.get("version") or (self.log or {}).get("version")

    def commit(self):
        return self.status.get("commit") or (self.log or {}).get("commit")

    def first_room_stage(self):
        for r in self.scenes or []:
            if r["first_room"]:
                return r["stage_no"]
        return FIRST_ROOM_STAGE

    def stage_blocks(self):
        groups = {}
        for b in (self.log or {}).get("blocks", []):
            g = groups.setdefault((b["stage"], b["kind"]), {"stage": b["stage"], "kind": b["kind"],
                                                           "name": b["name"], "spans": [],
                                                           "pictures": 0})
            g["spans"].append(b["span"])
            g["pictures"] += b["pictures"]
        out = []
        for k in sorted(groups, key=lambda k: (k[0] != 1, k[0], k[1])):
            g = groups[k]
            s = g.pop("spans")
            g.update(n=len(s), min=min(s), median=med(s), max=max(s), spread=iqr(s))
            out.append(g)
        return out

    def stage_seconds(self):
        groups = {}
        for r in self.scenes or []:
            if not r["stepped"] or not r["fps"] or r["gpu_ms"] is None:
                continue
            g = groups.setdefault((r["stage_no"], r["stage"]), {"fps": [], "gpu": []})
            g["fps"].append(r["fps"])
            g["gpu"].append(r["gpu_ms"])
        out = []
        for k in sorted(groups, key=lambda k: (k[0] != 1, k[0], k[1])):
            g = groups[k]
            out.append({"stage": k[0], "kind": k[1], "n": len(g["fps"]),
                        "fps": [min(g["fps"]), med(g["fps"]), max(g["fps"])],
                        "gpu": [min(g["gpu"]), med(g["gpu"]), max(g["gpu"])],
                        "spread": iqr(g["gpu"])})
        return out

    def first_room_play(self):
        st = self.first_room_stage()
        spans = [b["span"] for b in (self.log or {}).get("blocks", [])
                 if b["stage"] == st and b["kind"] == "play"]
        if spans:
            return {"ms": med(spans), "blocks": len(spans), "source": "log blocks",
                    "spread": iqr(spans)}
        g = [r["gpu_ms"] for r in self.scenes or []
             if r["first_room"] and r["control"] and r["stepped"] and r["gpu_ms"] is not None]
        if g:
            return {"ms": med(g), "blocks": len(g), "source": "scenes.csv seconds",
                    "spread": iqr(g)}
        return None

    def paths(self):
        """{path: {"log": state, "status": state}} (names as the log's, '-' a space)"""
        out = {}
        for k, v in (self.log or {}).get("paths", {}).items():
            out.setdefault(k, {})["log"] = v
        for k, v in self.status.items():
            if not k.startswith("path."):
                continue
            name = k[5:].replace("-", " ")
            if name not in out:
                # the log's name may carry its description (`fog fill: the crack fill ...`)
                longer = [n for n in out if n.startswith(name + ": ") and "status" not in out[n]]
                if len(longer) == 1:
                    out[name] = out.pop(longer[0])
            low = v.lower()
            if low.startswith("on"):
                st = "on"
            elif low.startswith("not applicable"):
                st = "not applicable"
            elif low.startswith("failed"):
                st = "failed"
            elif low.startswith("off"):
                st = "off"
            else:
                st = low.split(" ")[0] or "?"
            out.setdefault(name, {})["status"] = {"state": st, "reason": v}
        return out

    def paths_off(self):
        out = []
        for k, v in sorted(self.paths().items()):
            states = [s["state"] for s in v.values()]
            if any(s.startswith("failed") or s == "off for the run" for s in states):
                out.append("%s: %s" % (k.split(": ")[0], "/".join(sorted(set(states)))))
        return out

    def lamps_baseline(self):
        for want in ("lamps", "lamps-volume"):
            for f in self.frames:
                if f["kind"] == want and f["baseline"]["ms"] is not None:
                    return {"kind": want, "number": f["number"], "ms": f["baseline"]["ms"],
                            "spread": f["baseline"]["spread"]}
        return None

    def slowest_stage(self):
        st = [g for g in self.stage_blocks() if g["kind"] not in ("pause",)]
        if not st:
            return None
        g = max(st, key=lambda g: g["median"])
        return {"stage": g["stage"], "kind": g["kind"], "name": g["name"], "median": g["median"],
                "max": g["max"], "n": g["n"]}


# ------------------------------------------------------------------ the frame rate

RATE_THRESHOLD = 29.5
RATE_LOW = 20.0


def rate_data(run, threshold=RATE_THRESHOLD):
    """the play-through's pictures a second over the seconds of scenes.csv in
    which the game stepped (its Main tick moved since the row before) and
    the stage is not the menu: the mean and the median, the share at or
    above threshold and under RATE_LOW, and the seconds under threshold a
    stage (in the run's order); None without such a second"""
    secs = [r for r in run.scenes or []
            if r["stepped"] and r["stage"] != "menu" and r["fps"] is not None]
    if not secs:
        return None
    fps = [r["fps"] for r in secs]
    stages, order = {}, []
    for r in secs:
        k = r["stage_no"]
        if k not in stages:
            stages[k] = {"stage": k, "seconds": 0, "under": 0, "low": None}
            order.append(k)
        g = stages[k]
        g["seconds"] += 1
        if r["fps"] < threshold:
            g["under"] += 1
        g["low"] = r["fps"] if g["low"] is None else min(g["low"], r["fps"])
    n = len(fps)
    at = sum(1 for x in fps if x >= threshold)
    low = sum(1 for x in fps if x < RATE_LOW)
    return {"seconds": n, "mean": sum(fps) / n, "median": med(fps), "threshold": threshold,
            "at_or_above": at, "at_or_above_share": 100.0 * at / n, "low": RATE_LOW,
            "under_low": low, "under_low_share": 100.0 * low / n,
            "stages": [stages[k] for k in order]}


def rate_lines(rate, settings, label=None):
    """the frame rate and the settings, as summary and compare print them"""
    head = ("%s: " % label) if label else ""
    o = ["%ssettings: %s" % (head, settings["words"])]
    if rate is None:
        o.append("%sframe rate: no second in scenes.csv in which the game stepped" % head)
        return o
    o.append("%sframe rate (the %d seconds the game stepped, the menu left out): mean %.1f, "
             "median %.1f pictures a second; %.1f %% of the seconds at or above %.1f, %.1f %% "
             "under %.0f" % (head, rate["seconds"], rate["mean"], rate["median"],
                             rate["at_or_above_share"], rate["threshold"],
                             rate["under_low_share"], rate["low"]))
    o.append("%sseconds under %.1f a stage: %s" % (
        head, rate["threshold"], ", ".join("%d %d/%d (lowest %.1f)" % (
            g["stage"], g["under"], g["seconds"], g["low"]) for g in rate["stages"])))
    return o


# ------------------------------------------------------------------ the staircase

# the floor family's rows (port/render/rd_floor.c), each the picture built
# up to one more stage: the row whose name begins with the words, timed
# against the frame's baseline (everything); the columns in order
STAIR = (("present", "floor E: "), ("passes", "floor D: "), ("+world", "floor A: lists 0-2"),
         ("+shadows", "floor A with list 3, "), ("+lists 4-6", "floor A with lists 3-6, "),
         ("+crack fill", "floor A with lists 3-6 and the crack fill"),
         ("+glow", "floor A with lists 3-7 "), ("+aura", "floor A with lists 3-9 "),
         ("+softening", "floor A with lists 3-10"))


def stair_data(run, kind=None):
    """each frame's picture built up a stage at a time (ms): the baseline
    plus the floor row's paired median (its delta where the paired columns
    are absent); a stage not timed None; the last column the baseline"""
    out = []
    for f in run.frames:
        if kind and f["kind"] != kind:
            continue
        base = f["baseline"]["ms"]
        cols = {}
        for col, head in STAIR:
            e = next((e for e in f["rows"] if e["name"].startswith(head)), None)
            cols[col] = (base + e["value"]) if (e is not None and e["value"] is not None and
                                               base is not None) else None
        if all(v is None for v in cols.values()):
            continue
        name = frame_label(f)
        out.append({"frame": name[:-7] if name.endswith(".rddump") else name,
                    "kind": f["kind"], "number": f["number"], "stages": cols, "all": base,
                    "spread": f["baseline"]["spread"]})
    return {"label": run.label, "version": run.version(), "settings": run.settings,
            "columns": [c for c, _ in STAIR] + ["all"], "frames": out}


def render_stair(d):
    o = ["== %s: %s; the picture built up a stage at a time, ms a picture (the floor rows "
         "against each frame's baseline, `all`)" % (d["label"], d["version"] or
                                                    "version not known"),
         "settings: %s" % d["settings"]["words"]]
    w = max([13] + [len(f["frame"]) for f in d["frames"]])
    o.append("%-*s" % (w, "frame") + "".join("%12s" % c for c in d["columns"]) + "%8s" % "IQR")
    for f in d["frames"]:
        o.append("%-*s" % (w, f["frame"]) +
                 "".join("%12s" % f1(f["stages"][c]) for c in d["columns"][:-1]) +
                 "%12s" % f1(f["all"]) + "%8s" % f2(f["spread"]))
    if not d["frames"]:
        o.append("(no frame with a floor row: a run made with --rows floor holds them)")
    return "\n".join(o)


# ------------------------------------------------------------------ summary


def summary_data(run, threshold=RATE_THRESHOLD):
    log = run.log or {}
    scenes = run.scenes or []
    bat = [r["battery_c"] for r in scenes if r["battery_c"]]
    bat_num = [num(b) for b in bat if num(b) is not None]
    therm = [r["thermal"] for r in scenes if r["thermal"] is not None]
    return {
        "label": run.label, "path": run.path, "version": run.version(), "commit": run.commit(),
        "files": {k: [os.path.relpath(p, run.path) if os.path.isdir(run.path) else p for p in v]
                  for k, v in run.files.items() if isinstance(v, list)},
        "log": log.get("path"),
        "missing": [k for k in ("log", "csv", "scenes", "status", "manifest")
                    if not run.files[k]],
        "stages_log": run.stage_blocks(), "stages_scenes": run.stage_seconds(),
        "first_room_play": run.first_room_play(), "paths": run.paths(),
        "check_size": log.get("check_size"), "display_sizes": log.get("display_sizes", []),
        "off_for_run": log.get("off_for_run", []), "failed": log.get("failed", []),
        "thermal": {"scenes": [min(therm), max(therm)] if therm else None,
                    "log_status": [min(log["thermal"]), max(log["thermal"])]
                    if log.get("thermal") else None,
                    "log_headroom": [min(log["headroom"]), max(log["headroom"])]
                    if log.get("headroom") else None},
        "battery_c": ([min(bat_num), max(bat_num)] if bat_num
                      else (bat[-1] if bat else run.status.get("battery_c"))),
        "manifests": run.manifests,
        "settings": run.settings, "rate": rate_data(run, threshold),
        "bench_frames": [{"kind": f["kind"], "number": f["number"], "layout": f["layout"],
                          "baseline_ms": f["baseline"]["ms"],
                          "rows": len(f["rows"]),
                          "timed": sum(1 for e in f["rows"] if e["value"] is not None)}
                         for f in run.frames],
    }


def render_summary(d):
    o = []
    o.append("== %s: %s (commit %s)" % (d["label"], d["version"] or "version not known",
                                        d["commit"] or "-"))
    o.append("log: %s" % (d["log"] or "none"))
    if d["missing"]:
        o.append("missing: " + ", ".join(d["missing"]))
    o.extend(rate_lines(d["rate"], d["settings"]))
    fr = d["first_room_play"]
    o.append("first room in play: " + ("%.1f ms GPU a picture (median of %d %s, spread %s)"
                                        % (fr["ms"], fr["blocks"], fr["source"],
                                           f2(fr["spread"])) if fr else "not reached"))
    o.append("start-up checks ran at %s; the display's sizes in order: %s"
             % (d["check_size"] or "not known", ", ".join(d["display_sizes"]) or "none"))
    t = d["thermal"]
    o.append("thermal: status %s (scenes.csv), %s (log blocks), headroom %s; battery %s" % (
        " to ".join("%d" % x for x in t["scenes"]) if t["scenes"] else "-",
        " to ".join("%d" % x for x in t["log_status"]) if t["log_status"] else "-",
        " to ".join("%.2f" % x for x in t["log_headroom"]) if t["log_headroom"] else "-",
        ("%.1f to %.1f C" % tuple(d["battery_c"])) if isinstance(d["battery_c"], list)
        else (d["battery_c"] or "-")))
    o.append("")
    o.append("-- per stage, the log's 10 s blocks (GPU ms a picture, span)")
    o.append("%-6s %-6s %-22s %4s %7s %7s %7s %7s" % ("stage", "kind", "name", "n", "min",
                                                     "median", "max", "IQR"))
    for g in d["stages_log"]:
        o.append("%-6d %-6s %-22s %4d %7.1f %7.1f %7.1f %7s" % (
            g["stage"], g["kind"], g["name"][:22], g["n"], g["min"], g["median"], g["max"],
            f1(g["spread"])))
    if not d["stages_log"]:
        o.append("(no compare blocks)")
    o.append("")
    o.append("-- per stage, scenes.csv (the seconds the game stepped)")
    o.append("%-6s %-8s %4s %17s %20s" % ("stage", "kind", "n", "fps min/med/max",
                                          "GPU ms min/med/max"))
    for g in d["stages_scenes"]:
        o.append("%-6d %-8s %4d %5.1f %5.1f %5.1f %6.1f %6.1f %6.1f" % (
            g["stage"], g["kind"], g["n"], *g["fps"], *g["gpu"]))
    if not d["stages_scenes"]:
        o.append("(no scenes.csv rows)")
    o.append("")
    o.append("-- the paths at start-up (log: the last `rd: <path>:` verdict before the first "
             "block; status: path.*)")
    for k in sorted(d["paths"]):
        v = d["paths"][k]
        parts = []
        for src in ("log", "status"):
            if src in v:
                s = v[src]
                why = s["reason"]
                parts.append("%s %s%s" % (src, s["state"],
                                          (" (" + why[:160] + ")")
                                          if why and s["state"] != "on" and why != s["state"]
                                          else ""))
        o.append("  %s: %s" % (k, "; ".join(parts)))
    o.append("")
    o.append("-- off for the run (%d) and start-up failed (%d)" % (len(d["off_for_run"]),
                                                                    len(d["failed"])))
    for e in d["off_for_run"] + d["failed"]:
        o.append("  %s%s" % (e["line"][:240], " (x%d)" % e["count"] if e["count"] > 1 else ""))
    o.append("")
    o.append("-- bench runs")
    for m in d["manifests"]:
        o.append("  %s: %s, %s, frames %s timed %s held %s, variants %s of %s timed, %s s" % (
            m["_file"], m.get("where", "?"), m.get("ended", "?"), m.get("frames", "?"),
            m.get("frames_timed", "?"), m.get("held", "?"), m.get("variants_timed", "?"),
            m.get("variants", "?"), m.get("seconds", "?")))
    for f in d["bench_frames"]:
        o.append("  frame %s#%d (%s columns): baseline %s ms, %d of %d rows timed" % (
            f["kind"], f["number"], f["layout"], f1(f["baseline_ms"]), f["timed"], f["rows"]))
    if not d["manifests"] and not d["bench_frames"]:
        o.append("  none")
    return "\n".join(o)


# ------------------------------------------------------------------ rows


def rows_data(run, kind=None, top=None):
    frames = []
    for f in run.frames:
        if kind and f["kind"] != kind:
            continue
        rows = [dict(e, agree=run.agree.get(e["name"], {}).get("word", "-")) for e in f["rows"]]
        timed = sorted([e for e in rows if e["value"] is not None],
                       key=lambda e: -abs(e["value"]))
        untimed = [e for e in rows if e["value"] is None]
        counts = {}
        for e in timed:
            counts[e["verdict"]] = counts.get(e["verdict"], 0) + 1
        if top:
            timed = timed[:top]
        frames.append(dict(f, rows=timed, untimed=[e["name"] for e in untimed], counts=counts,
                           calibration=calibration_data(f)))
    return {"label": run.label, "version": run.version(), "frames": frames}


def render_rows(d):
    o = ["== %s: %s" % (d["label"], d["version"] or "version not known")]
    if not d["frames"]:
        o.append("no bench frames")
    for f in d["frames"]:
        b = f["baseline"]
        o.append("")
        o.append("-- %s (%s columns): baseline %s ms picture time (IQR %s, n %d), GPU %s ms; %s; "
                 "%d not timed" % (
            frame_label(f) + (" as %s#%d" % (f["kind"], f["number"]) if f.get("name") else ""),
            f["layout"], f2(b["ms"]), f2(b["spread"]), b["n"], f2(b.get("gpu")),
            ", ".join("%s %d" % kv for kv in sorted(f["counts"].items())) or "no row timed",
            len(f["untimed"])))
        o.append(calibration_line(f))
        o.append("%10s %17s %10s %7s %-12s %-16s %s" % ("picture ms", "range", "GPU ms", "cal ms",
                                                        "verdict", "frames", "row"))
        for e in f["rows"]:
            rng = "%s..%s" % (f2(e["lo"], True), f2(e["hi"], True)) if e["lo"] is not None \
                else "-"
            o.append("%10s %17s %10s %7s %-12s %-16s %s%s" % (
                f2(e["value"], True), rng,
                f2(e["gpu_delta"], True) if e.get("gpu_delta") is not None else "-",
                f3(e.get("cal")),
                e["verdict"], e["agree"], e["name"],
                ((" [" + "+".join(e["flags"]) + "]") if e["flags"] else "")
                + (" (a refresh apart?)" if e.get("refresh") else "")))
    return "\n".join(o)


# ------------------------------------------------------------------ compare


def change(a, b, sa, sb):
    if a is None or b is None:
        return None
    dlt = b - a
    bounds = [s for s in (sa, sb) if s is not None]
    bound = max(bounds) if bounds else None
    if bound is None:
        word = "no bound"
    elif abs(dlt) <= bound:
        word = "unchanged"
    else:
        word = "faster" if dlt < 0 else "slower"
    return {"a": a, "b": b, "delta": dlt, "bound": bound, "word": word}


def compare_data(ra, rb, threshold=RATE_THRESHOLD):
    sa = {(g["stage"], g["kind"]): g for g in ra.stage_blocks()}
    sb = {(g["stage"], g["kind"]): g for g in rb.stage_blocks()}
    stages = []
    for k in sorted(set(sa) | set(sb), key=lambda k: (k[0] != 1, k[0], k[1])):
        ga, gb = sa.get(k), sb.get(k)
        c = change(ga and ga["median"], gb and gb["median"], ga and ga["spread"],
                   gb and gb["spread"])
        stages.append({"stage": k[0], "kind": k[1], "name": (ga or gb)["name"],
                       "n": [ga and ga["n"], gb and gb["n"]],
                       "change": c or {"word": "only in " + (ra.label if ga else rb.label)}})
    # two frames-bench runs: their frames matched by name (the same file;
    # a SHA-256 that differs is said), else by kind (different pictures)
    named = ra.named and rb.named
    key = (lambda f: f["name"]) if named else (lambda f: f["kind"])
    ka = {key(f): f for f in ra.frames}
    kb = {key(f): f for f in rb.frames}
    order = [key(f) for f in ra.frames] + [key(f) for f in rb.frames if key(f) not in ka]
    if not named:
        order = sorted(set(ka) | set(kb), key=lambda k: KINDS.index(k) if k in KINDS else 99)
    bases = []
    for k in order:
        fa, fb = ka.get(k), kb.get(k)
        c = change(fa and fa["baseline"]["ms"], fb and fb["baseline"]["ms"],
                   fa and fa["baseline"]["spread"], fb and fb["baseline"]["spread"])
        bases.append({"kind": k, "numbers": [fa and fa["number"], fb and fb["number"]],
                      "same_bytes": None if not named or not (fa and fb) else
                      fa.get("sha256") == fb.get("sha256"),
                      "change": c or {"word": "not timed in both"}})
    repeat = repeat_data(ka, kb, [k for k in order if k in ka and k in kb]) if named else None
    verdicts = []
    for k in [k for k in order if k in ka and k in kb]:
        ea = {e["name"]: e for e in ka[k]["rows"] if e["value"] is not None}
        eb = {e["name"]: e for e in kb[k]["rows"] if e["value"] is not None}
        for n in sorted(set(ea) & set(eb)):
            if ea[n]["verdict"] != eb[n]["verdict"]:
                verdicts.append({"kind": k, "name": n, "a": ea[n]["verdict"],
                                 "b": eb[n]["verdict"], "a_ms": ea[n]["value"],
                                 "b_ms": eb[n]["value"]})
    pa, pb = ra.paths(), rb.paths()
    paths = []
    for n in sorted(set(pa) | set(pb)):
        for src in ("log", "status"):
            xa = pa.get(n, {}).get(src)
            xb = pb.get(n, {}).get(src)
            if xa is None and xb is None:
                continue
            sta = xa["state"] if xa else "absent"
            stb = xb["state"] if xb else "absent"
            if sta != stb:
                paths.append({"path": n, "source": src, "a": sta, "b": stb,
                              "b_reason": xb["reason"] if xb else ""})
    fa, fb = ra.first_room_play(), rb.first_room_play()
    first = change(fa and fa["ms"], fb and fb["ms"], fa and fa["spread"], fb and fb["spread"])
    counted = [s for s in stages if s["kind"] != "pause" and "delta" in s["change"]]
    faster = [s for s in counted if s["change"]["word"] == "faster"]
    slower = [s for s in counted if s["change"]["word"] == "slower"]

    def names(lst):
        return ", ".join("stage %d %s %+.1f" % (s["stage"], s["kind"], s["change"]["delta"])
                         for s in lst)

    if faster and slower:
        word = "mixed"
    elif faster:
        word = "faster"
    elif slower:
        word = "slower"
    elif counted:
        word = "unchanged"
    else:
        word = "not known (no stage in both runs)"
    parts = ["%s against %s: %s" % (rb.label, ra.label, word)]
    differ = settings_differ(ra.settings, rb.settings)
    if differ:
        # numbers made at different settings are never compared silently
        parts.insert(1, "NOT THE SAME SETTINGS (%s): not a like-for-like "
                        "comparison" % ", ".join(differ))
    rates = [rate_data(ra, threshold), rate_data(rb, threshold)]
    if rates[0] and rates[1]:
        parts.append("frame rate median %.1f -> %.1f, at or above %.1f %.1f -> %.1f %%" % (
            rates[0]["median"], rates[1]["median"], threshold, rates[0]["at_or_above_share"],
            rates[1]["at_or_above_share"]))
    if counted:
        parts.append("%d of %d stages beyond their noise faster%s, %d slower%s" % (
            len(faster), len(counted), (" (" + names(faster) + ")") if faster else "",
            len(slower), (" (" + names(slower) + ")") if slower else ""))
    if first:
        parts.append("first room in play %.1f -> %.1f ms (%+.1f, %s)" % (
            first["a"], first["b"], first["delta"], first["word"]))
    changed = [p for p in paths if p["source"] == "log"] or paths
    if changed:
        parts.append("%d paths changed at start-up (%s)" % (
            len(changed), ", ".join("%s %s" % (p["path"].split(": ")[0], p["b"])
                                    for p in changed)))
    sizes = [(r.log or {}).get("check_size") for r in (ra, rb)]
    if sizes[0] and sizes[1] and sizes[0] != sizes[1]:
        parts.append("the start-up checks ran at %s and %s" % tuple(sizes))
    for r, f in ((ra, fa), (rb, fb)):
        if f is None:
            parts.append("%s never reached the first room in play (a partial run: %s)" % (
                r.label, ", ".join("no " + k for k in ("log", "csv", "scenes", "status")
                                   if not r.files[k]) or "its files end before it"))
    if repeat:
        parts.append(repeat["line"])
    return {"a": ra.label, "b": rb.label, "versions": [ra.version(), rb.version()],
            "check_sizes": [(ra.log or {}).get("check_size"), (rb.log or {}).get("check_size")],
            "stages": stages, "baselines": bases, "verdicts": verdicts, "paths": paths,
            "first_room_play": first, "overall": word, "line": "; ".join(parts), "named": named,
            "repeat": repeat, "settings": [ra.settings, rb.settings], "settings_differ": differ,
            "rates": rates}


def pct(xs, p):
    """the p-th percentile (0..100) of xs, linear between the order
    statistics (type 7); None for none"""
    if not xs:
        return None
    v = sorted(xs)
    at = (len(v) - 1) * p / 100.0
    lo = int(at)
    hi = min(lo + 1, len(v) - 1)
    return v[lo] + (v[hi] - v[lo]) * (at - lo)


def repeat_data(ka, kb, names):
    """two runs on the same frames: per frame its baseline's change and the
    spread of its rows between the runs (|B - A| of each row timed in both:
    the median, the 90th percentile and the largest); then over every frame"""
    frames, all_d, base_d = [], [], []
    for n in names:
        fa, fb = ka[n], kb[n]
        ea = {e["name"]: e for e in fa["rows"] if e["value"] is not None}
        eb = {e["name"]: e for e in fb["rows"] if e["value"] is not None}
        d = sorted(((abs(eb[r]["value"] - ea[r]["value"]), eb[r]["value"] - ea[r]["value"], r)
                    for r in set(ea) & set(eb)), reverse=True)
        a = [x[0] for x in d]
        all_d += a
        ba, bb = fa["baseline"]["ms"], fb["baseline"]["ms"]
        if ba is not None and bb is not None:
            base_d.append(abs(bb - ba))
        frames.append({"name": n, "rows": len(d), "median": pct(a, 50), "p90": pct(a, 90),
                       "max": d[0][1] if d else None, "max_row": d[0][2] if d else None,
                       "largest": [{"row": x[2], "a": ea[x[2]]["value"], "b": eb[x[2]]["value"],
                                    "delta": x[1]} for x in d[:3]]})
    line = "the same frames: baselines moved |B - A| median %s ms, at most %s ms over %d frames;" \
           " rows moved median %s ms, 90th percentile %s ms, at most %s ms over %d rows" % (
               f2(pct(base_d, 50)), f2(max(base_d) if base_d else None), len(base_d),
               f2(pct(all_d, 50)), f2(pct(all_d, 90)), f2(max(all_d) if all_d else None),
               len(all_d))
    return {"frames": frames, "baseline_median": pct(base_d, 50),
            "baseline_max": max(base_d) if base_d else None, "rows_median": pct(all_d, 50),
            "rows_p90": pct(all_d, 90), "rows_max": max(all_d) if all_d else None,
            "rows": len(all_d), "line": line}


def render_compare(d):
    o = ["== %s (%s) against %s (%s)" % (d["b"], d["versions"][1], d["a"], d["versions"][0])]
    o.append("start-up checks at %s and %s" % (d["check_sizes"][0] or "-",
                                               d["check_sizes"][1] or "-"))
    if d["settings_differ"]:
        o.append("NOT THE SAME SETTINGS: %s" % ", ".join(d["settings_differ"]))
    for lab, rate, st in (("A " + d["a"], d["rates"][0], d["settings"][0]),
                          ("B " + d["b"], d["rates"][1], d["settings"][1])):
        o.extend(rate_lines(rate, st, lab))
    o.append("")
    o.append("-- per stage: the median block's GPU ms (span), the noise the larger block IQR")
    o.append("%-6s %-6s %-20s %7s %7s %7s %6s %-10s" % ("stage", "kind", "name", "A", "B",
                                                       "change", "bound", "verdict"))
    for s in d["stages"]:
        c = s["change"]
        if "delta" in c:
            o.append("%-6d %-6s %-20s %7.1f %7.1f %+7.1f %6s %-10s" % (
                s["stage"], s["kind"], s["name"][:20], c["a"], c["b"], c["delta"],
                f1(c["bound"]), c["word"]))
        else:
            o.append("%-6d %-6s %-20s %s" % (s["stage"], s["kind"], s["name"][:20], c["word"]))
    o.append("")
    if d.get("named"):
        o.append("-- per frame (the same file in both runs): the baseline's picture ms, the "
                 "noise the larger baseline IQR")
    else:
        o.append("-- per frame kind: the baseline's picture ms, the noise the larger baseline IQR")
    for b in d["baselines"]:
        c = b["change"]
        nums = "#%s -> #%s" % tuple("-" if n is None else n for n in b["numbers"])
        same = " (NOT the same bytes)" if b.get("same_bytes") is False else ""
        width = 24 if d.get("named") else 13
        if "delta" in c:
            o.append("  %-*s %-15s %7.2f -> %7.2f  %+6.2f (bound %s) %s%s" % (
                width, b["kind"], nums, c["a"], c["b"], c["delta"], f2(c["bound"]), c["word"],
                same))
        else:
            o.append("  %-*s %-15s %s%s" % (width, b["kind"], nums, c["word"], same))
    if d.get("repeat"):
        r = d["repeat"]
        o.append("")
        o.append("-- each row between the two runs, the same frame: |B - A| of its value (ms)")
        o.append("  %-24s %5s %7s %7s %8s  %s" % ("frame", "rows", "median", "p90", "largest",
                                                  "the largest's row"))
        for f in r["frames"]:
            o.append("  %-24s %5d %7s %7s %8s  %s" % (f["name"][:24], f["rows"], f2(f["median"]),
                                                     f2(f["p90"]), f2(f["max"], True),
                                                     f["max_row"] or "-"))
    o.append("")
    o.append("-- rows whose verdict changed (%d)" % len(d["verdicts"]))
    for v in d["verdicts"]:
        o.append("  %-12s %-12s -> %-12s %+7.2f -> %+7.2f  %s" % (
            v["kind"], v["a"], v["b"], v["a_ms"], v["b_ms"], v["name"]))
    o.append("")
    o.append("-- paths whose start-up state changed (%d)" % len(d["paths"]))
    for p in d["paths"]:
        o.append("  %s (%s): %s -> %s%s" % (p["path"], p["source"], p["a"], p["b"],
                                             (" (" + p["b_reason"][:200] + ")")
                                             if p["b_reason"] and p["b"] != "on"
                                             and p["b_reason"] != p["b"] else ""))
    o.append("")
    o.append("overall: " + d["line"])
    return "\n".join(o)


# ------------------------------------------------------------------ history


def history_data(root, logs_dir=None):
    runs = []
    try:
        names = sorted((n for n in os.listdir(root) if os.path.isdir(os.path.join(root, n))),
                       key=natural)
    except OSError:
        names = []
    for n in names:
        r = Run(os.path.join(root, n), logs_dir, n)
        f = r.files
        # a run: what phone_run.py pulls (a folder of other logs is not one)
        if r.empty() or not (f["status"] or f["scenes"] or f["csv"] or
                             any(os.path.basename(p) == "ico-pc.log" for p in f["log"])):
            continue
        fr, lb, sl = r.first_room_play(), r.lamps_baseline(), r.slowest_stage()
        runs.append({"label": n, "version": r.version(), "commit": r.commit(),
                     "first_room_play": fr and fr["ms"], "lamps_baseline": lb,
                     "slowest": sl, "paths_off": r.paths_off(),
                     "check_size": (r.log or {}).get("check_size"),
                     "missing": [k for k in ("log", "csv", "scenes", "status") if not r.files[k]],
                     "log": (r.log or {}).get("path")})
    return {"root": root, "runs": runs}


def render_history(d):
    o = ["%-10s %-15s %-25s %7s %-16s %-26s %-9s %s" % (
        "run", "version", "commit", "room3", "lamps baseline", "slowest stage", "checks",
        "paths off")]
    for r in d["runs"]:
        lb = r["lamps_baseline"]
        sl = r["slowest"]
        o.append("%-10s %-15s %-25s %7s %-16s %-26s %-9s %s%s" % (
            r["label"][:10], (r["version"] or "-")[-15:], (r["commit"] or "-")[:25],
            f1(r["first_room_play"]),
            ("%.1f %s#%d" % (lb["ms"], "l" if lb["kind"] == "lamps" else "lv", lb["number"]))
            if lb else "-",
            ("%d %s %.1f (max %.1f)" % (sl["stage"], sl["kind"], sl["median"], sl["max"]))
            if sl else "-", r["check_size"] or "-",
            "; ".join(r["paths_off"]) or "none",
            ("  [missing: " + ", ".join(r["missing"]) + "]") if r["missing"] else ""))
    if not d["runs"]:
        o.append("(no runs under %s)" % d["root"])
    return "\n".join(o)


# ------------------------------------------------------------------ main


# ------------------------------------------------------------------ under


def frames_manifest(folder):
    """a frames folder's manifest.tsv (tools/phone_run.py: frames-capture,
    worst-capture): (name, stage, tick) a frame, the tick its own column
    where given, else the dump's frame number (a frame's number is the Main
    tick before it in a run without a state load)"""
    path = os.path.join(folder, "manifest.tsv")
    out = []
    with open(path, newline="", errors="replace") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            tick = num(r.get("tick")) if r.get("tick") not in (None, "", "-") else num(
                r.get("number"))
            stage = num(r.get("stage"))
            if tick is None or stage is None:
                continue
            out.append({"name": r.get("name", "?"), "stage": int(stage), "tick": int(tick)})
    return out


def under_data(run, fps, frames_dir=None, near=15):
    """the seconds of the run's scenes.csv the game stepped (its Main tick
    moved) with fewer than fps pictures, by stage in the run's order: each
    second's uptime, Main tick, fps and GPU ms, and the frame of frames_dir
    that covers it (same stage, its tick inside the second's ticks widened by
    near on each side)"""
    frames = frames_manifest(frames_dir) if frames_dir else []
    stages, order = {}, []
    for r in run.scenes or []:
        if not r["stepped"] or r["fps"] is None:
            continue
        k = r["stage_no"]
        if k not in stages:
            stages[k] = {"stage": k, "seconds": 0, "under": []}
            order.append(k)
        g = stages[k]
        g["seconds"] += 1
        if r["fps"] >= fps:
            continue
        # the second's ticks: from the row before's (at most a second, 30
        # ticks, back: a bench run or a load between two rows) to its own
        lo = max(r["prev_tick"] if r["prev_tick"] is not None else r["tick"],
                 r["tick"] - 30) - near
        hi = r["tick"] + near
        cover = [f["name"] for f in frames if f["stage"] == k and lo <= f["tick"] <= hi]
        g["under"].append({"uptime": r["uptime"], "tick": int(r["tick"]), "fps": r["fps"],
                           "gpu_ms": r["gpu_ms"], "frames": cover})
    out = []
    for k in order:
        g = stages[k]
        gpus = [u["gpu_ms"] for u in g["under"] if u["gpu_ms"] is not None]
        g["gpu_lo"] = min(gpus) if gpus else None
        g["gpu_hi"] = max(gpus) if gpus else None
        worst = max(g["under"], key=lambda u: u["gpu_ms"] or 0.0) if g["under"] else None
        g["worst_tick"] = worst["tick"] if worst else None
        g["covered"] = sum(1 for u in g["under"] if u["frames"])
        out.append(g)
    n = sum(g["seconds"] for g in out)
    u = sum(len(g["under"]) for g in out)
    return {"run": run.label, "fps": fps, "frames_dir": frames_dir, "frames": len(frames),
            "near": near, "stages": out, "seconds": n, "under": u,
            "covered": sum(g["covered"] for g in out)}


def render_under(d):
    L = ["== %s: the seconds under %.1f pictures a second (the seconds the game stepped), by "
         "stage%s" % (d["run"], d["fps"], "; frames of %s (%d), a second covered by a frame "
                      "of its stage inside its ticks +-%d" % (d["frames_dir"], d["frames"],
                                                               d["near"])
                      if d["frames_dir"] else "")]
    for g in d["stages"]:
        if not g["under"]:
            L.append("stage %-3d 0 of %d seconds under" % (g["stage"], g["seconds"]))
            continue
        L.append("stage %-3d %d of %d seconds under; GPU %s-%s ms, the worst at Main tick %s%s"
                 % (g["stage"], len(g["under"]), g["seconds"], f1(g["gpu_lo"]), f1(g["gpu_hi"]),
                    g["worst_tick"], "; %d of them covered" % g["covered"]
                    if d["frames_dir"] else ""))
        L.append("  %8s %8s %6s %8s  %s" % ("uptime", "tick", "fps", "gpu_ms",
                                            "frame" if d["frames_dir"] else ""))
        for u in g["under"]:
            L.append("  %8s %8d %6s %8s  %s" % (f1(u["uptime"]), u["tick"], f1(u["fps"]),
                                                f2(u["gpu_ms"]),
                                                ", ".join(u["frames"]) if u["frames"]
                                                else ("NOT COVERED" if d["frames_dir"] else "")))
    L.append("overall: %d of %d seconds under %.1f%s" % (
        d["under"], d["seconds"], d["fps"],
        "; %d of them covered by a frame of %s" % (d["covered"], d["frames_dir"])
        if d["frames_dir"] else ""))
    return "\n".join(L)


# ------------------------------------------------------------------ rate (per scene)

RATE_TARGET = 45.0
# the kinds a scene is judged by (the owner's scenes: the opening's lamps
# and the new game's scenes, the title, play, the pause menu); a loading
# screen, a settings page, a movie (no perf scene line) are listed apart
JUDGED_KINDS = ("scene", "title", "play", "pause")
# the window's settings line (window_host.c, once at the start)
WINDOW_SETTINGS_RE = re.compile(
    r"^window: \d+x\d+ pixels.*?, (\w+) preset \(resolution ([^,]+), aspect [^,]+, texture "
    r"filter [^,]+, \w+ height, framerate ([^)]+)\), window mode [^,]+, vsync (on|off), .*?"
    r"motion blur (\w+)\s*$")
DISPLAY_CHANGED = "window: display changed: "


def rr_module():
    """tools/report_read.py, the reader of the 10 s blocks (beside this file)"""
    here = os.path.dirname(os.path.abspath(__file__))
    if here not in sys.path:
        sys.path.insert(0, here)
    import report_read
    return report_read


def rate_settings(run, text):
    """the run's settings for the rate view: {name: (value, source)} with
    preset, resolution, frame rate, vsync and motion blur from the log's
    window line, else the run's pulled config.toml; the screen softening
    from config.toml (absent: the game's default, on), else a release
    candidate's bench line saying it is off; and the log's mid-run
    `window: display changed:` lines"""
    log = {}
    changes = []
    for line in text.splitlines():
        if not log:
            m = WINDOW_SETTINGS_RE.match(line)
            if m:
                log = {"preset": m.group(1).lower(), "resolution": m.group(2),
                       "frame rate": m.group(3), "vsync": m.group(4),
                       "motion blur": m.group(5)}
        if line.startswith(DISPLAY_CHANGED):
            changes.append(line[len(DISPLAY_CHANGED):].split("; the present allowance")[0])
    cfg, cfg_name = None, None
    for p in sorted(run.files["config"], key=lambda p: (p.count(os.sep), p)):
        cfg = toml_video(p)
        if cfg is not None:
            cfg_name = os.path.basename(p)
            break
    out = {}
    # config.toml's keys and the game's value when the file has none
    # (port/game/video_options.c: vsync 1, effect_* 1, the phone's frame rate 60)
    cfg_keys = {"preset": ("preset", "original"), "resolution": ("resolution", None),
                "frame rate": ("framerate", "60"), "vsync": ("vsync", "true"),
                "motion blur": ("effect_motion_blur", "true"),
                "screen softening": ("effect_softening", "true")}
    for name in ("preset", "resolution", "frame rate", "vsync", "motion blur",
                 "screen softening"):
        if name in log:
            out[name] = (log[name], "log")
            continue
        key, default = cfg_keys[name]
        if cfg is not None and (key in cfg or default is not None):
            v = cfg.get(key, default).lower()
            if name in ("vsync", "motion blur", "screen softening"):
                v = "on" if v in ("true", "1") else "off"
            out[name] = (v, cfg_name if key in cfg else "%s lacks it: the default" % cfg_name)
        elif name == "screen softening" and SOFT_OFF in text:
            out[name] = ("off", "the bench's line")
        else:
            out[name] = (None, "not known")
    return out, changes


def bench_spans(lg):
    """(first line, last line) of each bench run in a report_read Log: from
    `window: bench: starts` to `window: bench: ended (`"""
    spans, at = [], None
    for n, t in lg.bench:
        if t.startswith("starts "):
            at = n
        elif t.startswith("ended (") and at is not None:
            spans.append((at, n))
            at = None
    if at is not None:
        spans.append((at, lg.lines + 1))
    return spans


def scene_label(key, first_room):
    """a scene key's words: the log's own (`stage 3 play`), with the first
    room's three named (letterboxed, in play, paused)"""
    st, kind, name = key
    if kind is None:
        s = ("stage %d" % st if st is not None else "stage ?") + " (no scene line)"
    else:
        # the log's key: `title`, `pause` without a stage
        s = ("stage %d %s" % (st, kind)) if st is not None else kind
    if name:
        s += " (%s)" % name
    if st == first_room:
        s += {"scene": ": first room letterboxed", "play": ": first room in play",
              "pause": ": paused"}.get(kind, "")
    return s


# the 10 s block's figures on the keep frames (a held picture: in a stage
# load the game holds the picture, each present of the rate asked a keep
# frame of a few ms of GPU) and on the pictures drawn anew, from the lines
# after its `N presents` line
R_RB_SCENE = re.compile(r"^window: perf scene: .*?, (\d+) pictures \((\d+) keep frames\): ")
R_RB_GPU = re.compile(r"the GPU's work ([\d.]+) ms a picture")
R_RB_MEDIAN = re.compile(r"the pictures' GPU work median ([\d.]+) ms, worst ([\d.]+) ms( or more)?")
R_RB_INFORCE = re.compile(r", the rate in force ([\d.]+): ")
# the rate clause's CPU part (port/platform/pic_log.c pic_rate_clause)
R_RB_CHAIN = re.compile(r"\(([\d.]+) - S ([\d.]+) ms\) / C ([\d.]+) ms a frame of [\d.]+ ms\)")
R_RB_CMAX = re.compile(r"\(1000 / max\(G [\d.]+ ms, C ([\d.]+) ms\)\)")
R_RB_CONLY = re.compile(r"\(1000 / C ([\d.]+) ms; G not timed\)")
# the keep frames' clause after the rate clause (pic_log.c pic_keep_clause)
R_RB_KEEP = re.compile(r"; keep frames: (\d+) of the (\d+) timed pictures, their GPU work "
                       r"([\d.]+) ms a picture; (?:the pictures drawn anew ([\d.]+) ms a picture "
                       r"\(median ([\d.]+) ms\)|no picture drawn anew timed)")
# the perf ranked line of a block bound by waits elsewhere (rd_perf_rank.c)
R_RB_SPLIT = re.compile(r"the pictures drawn anew ([\d.]+) ms, the keep frames ([\d.]+) ms")
# the perf rates line's vertex fit over the pictures without keep frames
# (rd_perf_rank.c): a least-squares line passes through its points' mean,
# so their mean GPU work lies on the line between 0 and the most
# invocations; without spread the line's text gives that mean itself
R_RB_FIT = re.compile(r"the GPU's work (-?[\d.]+) ms \+ (-?[\d.]+) ms a thousand vertex "
                      r"invocations \(R\^2 -?[\d.]+, (\d+) pictures without keep frames, "
                      r"([\d.]+)k to ([\d.]+)k invocations")
R_RB_NOSPREAD = re.compile(r"over (\d+) pictures without keep frames: the line's base would be "
                           r"off by -?[\d.]+ ms, against ([\d.]+) ms of work a picture\)")
# a stage load: the switch request to the stage entered (the game holds the
# picture between them: StageManager's fbKeep)
R_LOAD_REQ = re.compile(r"^ico_pc: \[[^\]]*\] stage switch request: stage (\d+)")
R_LOAD_DONE = re.compile(r"^game: stage: tick \d+, stage (\d+) ")
# the release's bar: shown at least this share of the time-weighted allowed
RATE_SHARE = 0.9
# the block's tick split line (port/render/rd_perf_tick.c): each side's
# pictures and their parenthesis, the pictures with no alpha
R_TICKS = re.compile(r"^window: perf ticks: .*?: a tick's first pictures (\d+) \(([^)]*)\), "
                     r"the pictures between ticks (\d+) \(([^)]*)\); (\d+) shown with no alpha")
R_TICKS_GPU = re.compile(r"GPU work ([\d.]+) ms a picture, median ([\d.]+) ms, (\d+) timed")
R_TICKS_PIC = re.compile(r"picture time ([\d.]+) ms, median ([\d.]+) ms, (\d+) with one")
TICK_SIDES = ("first", "between")


def load_spans(lines):
    """(first line, last line) of each stage load in the log, 1-based: a
    `stage switch request: stage S` line to the `game: stage: tick N, stage
    S` line of the same stage; a request with no such line before the next
    request (the start's first stage writes none) or the log's end is its
    own line alone"""
    spans, at = [], None
    for n, line in enumerate(lines, 1):
        m = R_LOAD_REQ.match(line)
        if m:
            if at is not None:
                spans.append((at[0], at[0]))
            at = (n, m.group(1))
            continue
        m = R_LOAD_DONE.match(line) if at is not None else None
        if m and m.group(1) == at[1]:
            spans.append((at[0], n))
            at = None
    if at is not None:
        spans.append((at[0], at[0]))
    return spans


def block_keep(lines, first, last):
    """a block's figures on its keep frames and its full pictures (drawn
    anew) from its lines first .. last (1-based: its `N presents` line to
    the line before the next block's): pictures, keep frames, the GPU's
    work a picture over all (G) and the pictures' median, the rate in
    force, the CPU's allowed rate (the rate clause's), the full pictures'
    GPU mean as (low, high) and where it came from, their median, the keep
    frames' GPU mean as (low, high)"""
    d = {"pictures": None, "keep": None, "gpu": None, "median": None, "in_force": None,
         "cpu_allow": None, "full": None, "full_median": None, "keep_gpu": None,
         "source": None, "worst": None, "worst_more": False}
    fit = nospread = split = clause = None
    for line in lines[first - 1:last]:
        if line.startswith("window: perf scene: "):
            m = R_RB_SCENE.match(line)
            if m:
                d["pictures"], d["keep"] = int(m.group(1)), int(m.group(2))
            m = R_RB_GPU.search(line)
            d["gpu"] = float(m.group(1)) if m else None
            m = R_RB_MEDIAN.search(line)
            d["median"] = float(m.group(1)) if m else None
            d["worst"] = float(m.group(2)) if m else None
            d["worst_more"] = bool(m and m.group(3))
            m = R_RB_INFORCE.search(line)
            d["in_force"] = float(m.group(1)) if m else None
            m = R_RB_CHAIN.search(line)
            if m and float(m.group(3)) > 0:
                fr, st, c = float(m.group(1)), float(m.group(2)), float(m.group(3))
                d["cpu_allow"] = (fr - st) / c * 1000.0 / fr
            else:
                m = R_RB_CMAX.search(line) or R_RB_CONLY.search(line)
                if m and float(m.group(1)) > 0:
                    d["cpu_allow"] = 1000.0 / float(m.group(1))
            clause = R_RB_KEEP.search(line) or clause
        elif line.startswith("window: perf ranked: "):
            split = R_RB_SPLIT.search(line) or split
        elif line.startswith("window: perf rates "):
            fit = R_RB_FIT.search(line)
            nospread = R_RB_NOSPREAD.search(line)
    k, n, g = d["keep"], d["pictures"], d["gpu"]
    if k is None or g is None:
        return d
    if clause:
        d["keep_gpu"] = (float(clause.group(3)),) * 2
        if clause.group(4):
            d["full"] = (float(clause.group(4)),) * 2
            d["full_median"] = float(clause.group(5))
        d["source"] = "line"
    elif k == 0:
        d["full"], d["full_median"], d["source"] = (g, g), d["median"], "no keep"
    elif split:
        d["full"] = (float(split.group(1)),) * 2
        d["keep_gpu"] = (float(split.group(2)),) * 2
        d["source"] = "split"
    elif nospread or fit:
        if nospread:
            fn = int(nospread.group(1))
            lo = hi = float(nospread.group(2))
            d["source"] = "fit mean"
        else:
            a, s, fn = float(fit.group(1)), float(fit.group(2)), int(fit.group(3))
            # the fewest invocations printed is the fewest above 0: a picture
            # drawn anew with none (2D alone) would sit at the line's base
            ys = (a, a + s * float(fit.group(4)), a + s * float(fit.group(5)))
            lo, hi = min(ys), max(ys)
            d["source"] = "fit bound"
        # where every picture was timed (the fit's pictures and the keep
        # frames make the block): the keep frames' work is between 0 and the
        # block's worst picture (the top of its 1 ms bin), which bounds the
        # full pictures' mean too, and the keep frames' mean is the block's
        # less the full pictures'; G as printed is within 0.05 ms
        if fn + k == n and fn > 0:
            top = d["worst"] if d["worst"] is not None and not d["worst_more"] else None
            g_lo, g_hi = g - 0.05, g + 0.05
            lo = max(lo, (n * g_lo - k * top) / fn) if top is not None else lo
            hi = min(hi, n * g_hi / fn)
            if lo > hi:  # crossed by the printed figures' rounding
                lo = hi = (lo + hi) / 2.0
            cap = top if top is not None else float("inf")
            d["keep_gpu"] = (min(max((n * g_lo - fn * hi) / k, 0.0), cap),
                             min(max((n * g_hi - fn * lo) / k, 0.0), cap))
        d["full"] = (lo, hi)
    return d


def tick_side(n, text):
    """one side of a perf ticks line: its pictures, the GPU work's mean,
    median and timed count (GPU ms) and the picture time's mean, median and
    count (picture ms); None where the side says it has none"""
    d = {"n": int(n), "gpu": None, "gpu_median": None, "gpu_n": 0, "pic": None,
         "pic_median": None, "pic_n": 0}
    m = R_TICKS_GPU.search(text)
    if m:
        d["gpu"], d["gpu_median"], d["gpu_n"] = float(m.group(1)), float(m.group(2)), \
            int(m.group(3))
    m = R_TICKS_PIC.search(text)
    if m:
        d["pic"], d["pic_median"], d["pic_n"] = float(m.group(1)), float(m.group(2)), \
            int(m.group(3))
    return d


def block_ticks(lines, first, last):
    """a block's perf ticks line from its lines first .. last (1-based, as
    block_keep): {"first": side, "between": side, "no_alpha": n}, None
    without the line"""
    for line in lines[first - 1:last]:
        if line.startswith("window: perf ticks: "):
            m = R_TICKS.match(line)
            if m:
                return {"first": tick_side(m.group(1), m.group(2)),
                        "between": tick_side(m.group(3), m.group(4)),
                        "no_alpha": int(m.group(5))}
    return None


def ticks_scene(rows):
    """a scene's tick split over its blocks' perf ticks lines: per side the
    pictures, the GPU ms mean weighted by the timed count and the median of
    the blocks' medians, the picture ms the same over the pictures with one;
    the pictures with no alpha; None when no block has the line"""
    ts = [r["ticks"] for r in rows if r.get("ticks")]
    if not ts:
        return None
    out = {"blocks": len(ts), "no_alpha": sum(t["no_alpha"] for t in ts)}
    for side in TICK_SIDES:
        xs = [t[side] for t in ts]
        gn = sum(x["gpu_n"] for x in xs if x["gpu"] is not None)
        pn = sum(x["pic_n"] for x in xs if x["pic"] is not None)
        gm = [x["gpu_median"] for x in xs if x["gpu_median"] is not None]
        pm = [x["pic_median"] for x in xs if x["pic_median"] is not None]
        out[side] = {
            "n": sum(x["n"] for x in xs),
            "gpu": sum(x["gpu"] * x["gpu_n"] for x in xs if x["gpu"] is not None) / gn
            if gn else None,
            "gpu_median": med(gm) if gm else None, "gpu_n": gn,
            "pic": sum(x["pic"] * x["pic_n"] for x in xs if x["pic"] is not None) / pn
            if pn else None,
            "pic_median": med(pm) if pm else None, "pic_n": pn}
    return out


def tw_allow(asked, seconds, keep, full, cpu_allow):
    """the pictures a second a block's times allow, weighted by time: its
    keep frames at the rate asked (a held picture is presented at it), the
    rest of its seconds at the lower of the rate asked, 1000 / the full
    pictures' GPU mean and the CPU's allowed rate; (low, high) from the full
    mean's (high, low); None when the rate asked or the full pictures' mean
    is not known"""
    if not asked or not seconds or full is None or keep is None:
        return None
    out = []
    for f in (full[1], full[0]):  # the high time gives the low rate
        fa = min([asked] + ([1000.0 / f] if f > 0 else []) +
                 ([cpu_allow] if cpu_allow else []))
        held = min(keep / asked, seconds)
        out.append((asked * held + (seconds - held) * fa) / seconds)
    return (out[0], out[1])


def rng(v, fmt="%.1f"):
    """a (low, high) pair, one figure where both print alike"""
    if v is None:
        return "-"
    a, b = fmt % v[0], fmt % v[1]
    return a if a == b else "%s-%s" % (a, b)


def share_text(x):
    return "-" if x is None else "%.0f%%" % x


def judge(v, bar, below_good):
    """a (low, high) figure against a bar: 'ok', 'NOT', or 'open' where the
    pair straddles it (the log does not decide)"""
    if v is None:
        return "not known"
    lo, hi = v
    if below_good:
        return "ok" if hi <= bar else ("NOT" if lo > bar else "open")
    return "ok" if lo >= bar else ("NOT" if hi < bar else "open")


# the phone's thermal state in a 10 s block (port/platform/thermal_read.c's
# block line, else the where line's token of the block's last second, else
# the once-a-block line window_thermal.c writes): Android's thermal status
# (0 none, 1 light, 2 moderate, 3 severe ...) and its headroom (1.0 the
# throttling point).  Runs at different states are not comparable: the same
# scene's GPU time moved by a third between two runs of nearly one build
R_TH_BLOCK = re.compile(r"^window: thermal in the block: status (?:(-?\d+)-(-?\d+) \(\w+\)|not "
                        r"read), headroom (?:([\d.]+)-([\d.]+)|not read)")
R_TH_WHERE = re.compile(r"^window: where: phone: thermal \(status/headroom/[^)]*\) (-?\d+|-)/"
                        r"([\d.]+|-)/")
R_TH_ONCE = re.compile(r"^window: thermal:(?: headroom ([\d.]+) \(1\.0 is the throttling "
                       r"point\),?)?(?: status \w+ \((-?\d+)\))?")
# the headroom two runs' scenes may differ by and still be compared
THERMAL_NEAR = 0.1
# phone_run.py's own record of a run (its cool-down gate and the thermal
# figures at the start and the end), beside the game's manifest.txt
RUN_MANIFEST = "run-manifest.txt"


def block_thermal(lines, first, last):
    """a block's thermal status and headroom from its lines first .. last
    (1-based, as block_keep): {"status": (lo, hi) or None, "headroom": (lo,
    hi) or None, "from": "block" | "where" | "once" | None}; the block line
    first (the range over the block's seconds), else the where line's token,
    else the once-a-block line (one second's figures each).  A status under
    0 (not read) is None"""
    d = {"status": None, "headroom": None, "from": None}
    where = once = None
    for line in lines[first - 1:last]:
        if not line.startswith("window: "):
            continue
        m = R_TH_BLOCK.match(line)
        if m:
            if m.group(1) is not None and int(m.group(1)) >= 0:
                d["status"] = (int(m.group(1)), int(m.group(2)))
            if m.group(3) is not None:
                d["headroom"] = (float(m.group(3)), float(m.group(4)))
            d["from"] = "block"
            return d
        where = where or R_TH_WHERE.match(line)
        m = R_TH_ONCE.match(line)
        once = once or (m if m and (m.group(1) or m.group(2)) else None)
    if where:
        s, h = where.group(1), where.group(2)
        d["status"] = (int(s),) * 2 if s != "-" and int(s) >= 0 else None
        d["headroom"] = (float(h),) * 2 if h != "-" else None
        d["from"] = "where"
    elif once:
        h, s = once.group(1), once.group(2)
        d["headroom"] = (float(h),) * 2 if h else None
        d["status"] = (int(s),) * 2 if s and int(s) >= 0 else None
        d["from"] = "once"
    return d


def span(pairs):
    """the (low, high) over (low, high) pairs, None for none"""
    pairs = [p for p in pairs if p is not None]
    return (min(p[0] for p in pairs), max(p[1] for p in pairs)) if pairs else None


def status_text(v):
    if v is None:
        return "-"
    return "%d" % v[0] if v[0] == v[1] else "%d-%d" % v


def thermal_group(status):
    """the comparability line's group of a scene's status range"""
    if status is None:
        return "not read"
    lo, hi = status
    if lo != hi:
        return "changed %d-%d" % (lo, hi)
    return "%d" % lo if lo < 2 else "2+"


def read_run_manifest(run):
    """phone_run.py's run-manifest.txt of the run's folder ({} without one)"""
    if not os.path.isdir(run.path):
        return {}
    return read_kv(os.path.join(run.path, RUN_MANIFEST))


def scene_rate_data(run, target=RATE_TARGET):
    """per scene of the run's log (its 10 s blocks, `window: N presents` and
    `window: perf scene:`, read by tools/report_read.py), in the run's
    order: the pictures shown a second (the blocks' mean, the lowest
    block), GPU ms a picture (median, the worst block), the render thread's
    own CPU ms (median, worst), what the pictures' times allow (median,
    lowest) where the line gives it, the blocks under target and their
    share; the blocks inside a bench run (and the one after it, whose 10 s
    span it overlapped) left out; the settings; None without a log"""
    path = (run.log or {}).get("path")
    if not path:
        return None
    with open(path, errors="replace") as fp:
        text = fp.read()
    rr = rr_module()
    lg = rr.Log(os.path.basename(path), text)
    lines = text.splitlines()
    loads = load_spans(lines)
    settings, changes = rate_settings(run, text)
    spans = bench_spans(lg)
    first_room = run.first_room_stage()
    groups, order, left_out = {}, [], 0
    rates_seen = []
    # the first block after each bench run's end: its 10 s overlapped the run
    after = {next((b.line for b in lg.blocks if b.line > e), None) for _, e in spans}
    keepd = {}
    all_th = []  # every block's thermal figures, the left out too
    for i, b in enumerate(lg.blocks):
        # the block's 10 s: the lines after the block before's presents line
        # up to its own; its figures: its presents line to the next block's
        prev = lg.blocks[i - 1].line if i else 0
        nxt = lg.blocks[i + 1].line - 1 if i + 1 < len(lg.blocks) else len(lines)
        kd = block_keep(lines, b.line, nxt)
        kd["load"] = any(a <= b.line and e > prev for a, e in loads)
        kd["thermal"] = block_thermal(lines, b.line, nxt)
        kd["ticks"] = block_ticks(lines, b.line, nxt)
        all_th.append(kd["thermal"])
        keepd[b.line] = kd
        if b.line in after or any(a < b.line <= e for a, e in spans):
            left_out += 1
            continue
        if b.shown is None:
            continue
        if b.framerate and b.framerate not in rates_seen:
            rates_seen.append(b.framerate)
        k = b.stage_key()
        if k not in groups:
            groups[k] = []
            order.append(k)
        groups[k].append(b)
    bar_ms = 1000.0 / target if target > 0 else None
    scenes = []
    for k in order:
        bs = groups[k]
        shown = [b.shown for b in bs]
        gpu = [b.g_c()[0] for b in bs if b.g_c()[0] is not None]
        cpu = [b.g_c()[2] for b in bs if b.g_c()[2] is not None]
        allow = [b.scene_allow for b in bs if b.scene_allow is not None]
        under = sum(1 for x in shown if x < target)
        judged = k[1] in JUDGED_KINDS
        mean = sum(shown) / len(shown)
        rows = []
        for b in bs:
            kd = keepd[b.line]
            asked = kd["in_force"] or b.rate_in_force()[0]
            secs = b.seconds or 10.0
            tw = tw_allow(asked, secs, kd["keep"], kd["full"], kd["cpu_allow"])
            ratio = (b.shown / tw[1], b.shown / tw[0]) if tw and tw[0] > 0 else None
            th = kd["thermal"]
            rows.append({"line": b.line, "shown": b.shown, "under": b.shown < target,
                         "status": th["status"], "headroom": th["headroom"],
                         "thermal_from": th["from"],
                         "load": kd["load"], "seconds": secs, "asked": asked,
                         "pictures": kd["pictures"], "keep": kd["keep"],
                         "keep_share": 100.0 * kd["keep"] / kd["pictures"]
                         if kd["pictures"] else None,
                         "gpu": kd["gpu"], "full": kd["full"], "full_median": kd["full_median"],
                         "keep_gpu": kd["keep_gpu"], "source": kd["source"],
                         "cpu_allow": kd["cpu_allow"], "allow": b.scene_allow, "tw": tw,
                         "ratio": ratio, "short": judge(ratio, RATE_SHARE, False),
                         "ticks": kd["ticks"]})
        # the scene's: pictures over all its blocks; the full pictures' mean
        # weighted by their count, the time-weighted allowed rate as the
        # pictures all its blocks allowed over their seconds
        full_rows = [r for r in rows if r["full"] and r["pictures"] is not None]
        nf = sum(r["pictures"] - r["keep"] for r in full_rows)
        full = tuple(sum(r["full"][i] * (r["pictures"] - r["keep"]) for r in full_rows) / nf
                     for i in (0, 1)) if nf else None
        fmeds = [r["full_median"] for r in rows if r["full_median"] is not None]
        worst = max(full_rows, key=lambda r: r["full"][1]) if full_rows else None
        all_tw = all(r["tw"] for r in rows)
        secs = sum(r["seconds"] for r in rows)
        tw = (tuple(sum(r["tw"][i] * r["seconds"] for r in rows) / secs for i in (0, 1))
              if all_tw and secs else None)
        shown_n = sum(r["shown"] * r["seconds"] for r in rows)
        ratio = (shown_n / secs / tw[1], shown_n / secs / tw[0]) if tw and tw[0] > 0 else None
        pics = sum(r["pictures"] or 0 for r in rows)
        hmids = [(r["headroom"][0] + r["headroom"][1]) / 2.0 for r in rows if r["headroom"]]
        scenes.append({"status": span(r["status"] for r in rows),
                       "headroom": span(r["headroom"] for r in rows),
                       "headroom_mean": sum(hmids) / len(hmids) if hmids else None,
                       "thermal_blocks": sum(1 for r in rows if r["status"] or r["headroom"]),
                       "scene": scene_label(k, first_room), "stage": k[0], "kind": k[1],
                       "name": k[2], "blocks": len(bs), "mean": mean, "lowest": min(shown),
                       "gpu_median": med(gpu) if gpu else None, "gpu_worst": max(gpu) if gpu
                       else None, "cpu_median": med(cpu) if cpu else None,
                       "cpu_worst": max(cpu) if cpu else None,
                       "allow_median": med(allow) if allow else None,
                       "allow_lowest": min(allow) if allow else None, "under": under,
                       "under_load": sum(1 for r in rows if r["under"] and r["load"]),
                       "loads": sum(1 for r in rows if r["load"]),
                       "under_share": 100.0 * under / len(bs), "judged": judged,
                       "holds": mean >= target and under == 0,
                       "keep_share": 100.0 * sum(r["keep"] or 0 for r in rows) / pics
                       if pics else None,
                       "full": full, "full_median": med(fmeds) if fmeds else None,
                       "full_medians": len(fmeds),
                       "full_worst": worst["full"] if worst else None,
                       "full_over": sum(1 for r in full_rows if judge(r["full"], bar_ms, True)
                                        == "NOT"),
                       "gpu_verdict": judge(full, bar_ms, True) if bar_ms else "not known",
                       "tw": tw, "ratio": ratio,
                       "rate_verdict": judge(ratio, RATE_SHARE, False),
                       "short_blocks": sum(1 for r in rows if r["short"] == "NOT"),
                       "ticks": ticks_scene(rows), "rows": rows})
    missing = [s for s in scenes if s["judged"] and not s["holds"]]
    js = [s for s in scenes if s["judged"]]
    groups = {}
    for x in scenes:
        groups.setdefault(thermal_group(x["status"]), []).append(x["scene"])
    return {"label": run.label, "version": run.version(), "commit": run.commit(), "log": path,
            "target": target, "settings": settings, "changes": changes, "bar_ms": bar_ms,
            "share": RATE_SHARE, "framerates": rates_seen, "left_out": left_out,
            "bench_runs": len(spans), "loads": len(loads),
            "thermal_status": span(t["status"] for t in all_th),
            "thermal_headroom": span(t["headroom"] for t in all_th),
            "thermal_blocks": sum(1 for t in all_th if t["from"]),
            "thermal_groups": groups, "run_manifest": read_run_manifest(run),
            "scenes": scenes, "judged": len(js),
            "not_holding": [s["scene"] for s in missing],
            "under_load": sum(s["under_load"] for s in js),
            "under_no_load": sum(s["under"] - s["under_load"] for s in js),
            "every_scene_holds": bool(scenes) and any(s["judged"] for s in scenes)
            and not missing}


def render_scene_rate(d):
    o = ["== %s: %s (commit %s); pictures shown a second per scene against %s (the log's 10 s "
         "blocks)" % (d["label"], d["version"] or "version not known", d["commit"] or "-",
                      f1(d["target"]))]
    s = d["settings"]
    o.append("settings: " + ", ".join("%s %s (%s)" % (n, v[0] or "not known", v[1])
                                      for n, v in s.items()))
    if len(d["framerates"]) > 1:
        o.append("THE FRAME RATE CHANGED in the run (the blocks' framerate: %s)"
                 % ", ".join(d["framerates"]))
    for c in d["changes"]:
        o.append("SETTINGS CHANGED in the run: %s" % c)
    o.append(thermal_header(d))
    rm = d["run_manifest"]
    if rm.get("cool_gate"):
        o.append("%sthe cool-down gate (phone_run.py's %s): %s; at the start %s; at the end %s"
                 % ("STARTED WARM: " if rm.get("started_warm") == "1" else "", RUN_MANIFEST,
                    rm["cool_gate"], rm.get("thermal_start", "not recorded"),
                    rm.get("thermal_end", "not recorded")))
    if rm.get("api"):
        o.append("Graphics API at the start: %s (phone_run.py's %s; expected: %s)"
                 % (rm["api"], RUN_MANIFEST, rm.get("api_expected", "not recorded")))
    if d["left_out"]:
        o.append("%d blocks left out: inside one of the %d bench runs or the block after one"
                 % (d["left_out"], d["bench_runs"]))
    w = max([20] + [len(x["scene"]) for x in d["scenes"]])  # a scene's name printed whole
    o.append("%-*s %6s %6s %6s %8s %8s %8s %8s %8s %8s %5s %9s %9s" % (
        w, "scene", "blocks", "mean", "lowest", "GPU med", "GPU max", "CPU med", "CPU max",
        "allow md", "allow lo", "therm", "headroom", "under"))
    for x in d["scenes"]:
        o.append("%-*s %6d %6.1f %6.1f %8s %8s %8s %8s %8s %8s %5s %9s %4d %3.0f%%%s" % (
            w, x["scene"], x["blocks"], x["mean"], x["lowest"], f1(x["gpu_median"]),
            f1(x["gpu_worst"]), f1(x["cpu_median"]), f1(x["cpu_worst"]),
            f1(x["allow_median"]), f1(x["allow_lowest"]), status_text(x["status"]),
            rng(x["headroom"], "%.2f"), x["under"], x["under_share"],
            "" if x["judged"] else "  (not judged: %s)" % (x["kind"] or "no scene line")))
    if not d["scenes"]:
        o.append("(no 10 s block in the log)")
    o.append("(mean: the blocks' pictures shown a second; lowest: the lowest block; GPU: the "
             "GPU's work ms a picture; CPU: the render thread's own ms a picture; allow: the "
             "pictures a second the times allow; therm, headroom: Android's thermal status "
             "(0 none, 1 light, 2 moderate, 3 severe) and its headroom (1.0 the throttling "
             "point) over the scene's blocks; under: blocks under %s and their share)"
             % f1(d["target"]))
    o.append(thermal_groups_line(d))
    tgt, bar, share = f1(d["target"]), f1(d["bar_ms"]), "%.1f" % d["share"]
    o.append("")
    o.append("-- the keep frames and the full pictures, per scene (%d stage loads in the log)"
             % d["loads"])
    o.append("  %-*s %6s %6s %5s %6s %11s %7s %11s %11s %11s" % (
        w, "scene", "blocks", "loads", "keep", "mean", "full GPU", "full md", "full max",
        "tw allow", "shown/tw"))
    for x in d["scenes"]:
        o.append("  %-*s %6d %6d %5s %6.1f %11s %7s %11s %11s %11s" % (
            w, x["scene"], x["blocks"], x["loads"], share_text(x["keep_share"]), x["mean"],
            rng(x["full"]), f1(x["full_median"]), rng(x["full_worst"]), rng(x["tw"]),
            rng(x["ratio"], "%.2f")))
    o.append("(loads: blocks holding a stage load, from a `stage switch request` to the stage "
             "entered; keep: the keep frames' share of the pictures; full GPU: the GPU's work "
             "ms a picture drawn anew (keep frames left out), the blocks' means weighted by "
             "their full pictures; full md: the median of the blocks' full-picture medians; "
             "full max: the highest block's; tw allow: the pictures a second the times allow, "
             "weighted by time (the keep frames at the rate asked, the rest at the lower of "
             "the rate asked, 1000 / the full pictures' GPU ms and the CPU's part of the rate "
             "clause); a-b: a range where the log gives the full pictures' mean only between "
             "bounds; - not in the log)")
    o.append("")
    o.append("-- a tick's first pictures and the pictures between ticks, per scene (the blocks' "
             "`perf ticks` lines)")
    o.append("  %-*s %6s | %6s %8s %8s %8s %8s | %6s %8s %8s %8s %8s | %8s" % (
        w, "scene", "blocks", "first", "GPU ms", "GPU md", "pic ms", "pic md", "betw",
        "GPU ms", "GPU md", "pic ms", "pic md", "no alpha"))
    for x in d["scenes"]:
        t = x["ticks"]
        if t is None:
            o.append("  %-*s %6s | %s" % (w, x["scene"], "-", "no perf ticks line"))
            continue
        cells = []
        for side in TICK_SIDES:
            sd = t[side]
            cells.append("%6d %8s %8s %8s %8s" % (sd["n"], f1(sd["gpu"]), f2(sd["gpu_median"]),
                                                   f1(sd["pic"]), f2(sd["pic_median"])))
        o.append("  %-*s %6d | %s | %s | %8d" % (w, x["scene"], t["blocks"], cells[0], cells[1],
                                                 t["no_alpha"]))
    o.append("(first: a tick's first pictures; betw: the pictures between ticks; GPU ms / GPU "
             "md: GPU work, the timed pictures' GPU span less the display wait (the scene line's "
             "G), their mean weighted by the timed count and the median of the blocks' medians; "
             "pic ms / pic md: picture time on the game's clock, from a picture's replay start to "
             "the next shown picture's, the same over the pictures with one (1000 / the mean "
             "over both sides is the shown rate); no alpha: shown pictures left out (keep frames, "
             "a tick's picture with none between); at 45 shown of 30 ticks a second a picture's "
             "mean is (2 first + 1 between) / 3)")
    o.append("")
    o.append("-- per 10 s block (its `N presents` line)")
    o.append("  %7s %6s %-5s %-4s %5s %9s %5s %5s %6s %11s %7s %9s %-9s %6s %11s %10s" % (
        "line", "shown", "<" + tgt, "load", "therm", "headroom", "pics", "keep", "G all", "full GPU", "full md",
        "keep GPU", "from", "allow", "tw allow", "shown/tw"))
    for x in d["scenes"]:
        o.append("  %s:" % x["scene"])
        for r in x["rows"]:
            o.append("  %7d %6.1f %-5s %-4s %5s %9s %5s %5s %6s %11s %7s %9s %-9s %6s %11s %10s" % (
                r["line"], r["shown"], "UNDER" if r["under"] else "", "load" if r["load"] else "",
                status_text(r["status"]), rng(r["headroom"], "%.2f"),
                r["pictures"] if r["pictures"] is not None else "-",
                share_text(r["keep_share"]), f1(r["gpu"]),
                rng(r["full"]), f1(r["full_median"]), rng(r["keep_gpu"]), r["source"] or "-",
                f1(r["allow"]), rng(r["tw"]),
                rng(r["ratio"], "%.2f") + ("" if r["short"] in ("ok", "not known")
                                           else " <" + share if r["short"] == "NOT"
                                           else " ?")))
    o.append("(UNDER: shown under %s, listed whatever else the block holds; G all: the line's "
             "GPU work over every picture, keep frames with the rest; from: where the full "
             "pictures' figures come from: `no keep` the block had none, `line` the keep frames' "
             "clause of the rate line, `split` the perf ranked line's, `fit mean` / `fit bound` "
             "the perf rates line's vertex fit over the pictures without keep frames (its mean, "
             "or on the line between 0 and its most invocations, narrowed by the block's G and "
             "worst picture); keep GPU from the same, "
             "or the block's G less the full pictures'; allow: the rate clause's, over every "
             "picture; <%s: shown under %s of the time-weighted allowed, ?: the range straddles "
             "it)" % (tgt, share, share))
    o.append("")
    o.append("-- per judged scene: the full pictures' GPU time against %s ms (1000 / %s), shown "
             "against %s of the time-weighted allowed" % (bar, tgt, share))
    for x in d["scenes"]:
        if not x["judged"]:
            continue
        words = {"ok": "under it", "NOT": "OVER it", "open": "NOT DECIDED by the log (the "
                 "range straddles it)", "not known": "not known"}
        o.append("  %s: full pictures' GPU %s ms: %s (%d of %d blocks over); shown %s of the "
                 "time-weighted %s: %s (%d blocks under %s); %d blocks under %s (%d holding a "
                 "stage load)" % (
                     x["scene"], rng(x["full"]), words[x["gpu_verdict"]], x["full_over"],
                     x["blocks"], rng(x["ratio"], "%.2f"), rng(x["tw"]),
                     {"ok": "at or above %s" % share, "NOT": "UNDER %s" % share,
                      "open": "NOT DECIDED by the log", "not known": "not known"}[
                          x["rate_verdict"]], x["short_blocks"], share, x["under"], tgt,
                     x["under_load"]))
    counts = ("; blocks under %s in judged scenes: %d holding a stage load, %d without one"
              % (tgt, d["under_load"], d["under_no_load"]))
    if d["every_scene_holds"]:
        o.append("every scene at or above %s: all %d judged scenes average %s or more with no "
                 "block under it" % (tgt, d["judged"], tgt) + counts)
    elif not d["judged"]:
        o.append("no judged scene in the log: nothing at or above %s shown" % tgt)
    else:
        o.append("NOT every scene at or above %s: %s" % (tgt, "; ".join(d["not_holding"]))
                 + counts)
    return "\n".join(o)


def thermal_header(d):
    """the rate view's line on the run's thermal range"""
    st, hr = d["thermal_status"], d["thermal_headroom"]
    if st is None and hr is None:
        return "thermal over the run: not in the log (no thermal line in its 10 s blocks)"
    return ("thermal over the run: status %s, headroom %s (every 10 s block's, the left out "
            "too; status 0 none, 1 light, 2 moderate, 3 severe; headroom 1.0 the throttling "
            "point)" % (status_text(st), rng(hr, "%.2f")))


THERMAL_GROUP_ORDER = ("0", "1", "2+")


def thermal_groups_line(d):
    """which scenes ran at status 0, 1, 2 and more, changed, not read"""
    g = d["thermal_groups"]
    keys = [k for k in THERMAL_GROUP_ORDER if k in g] + sorted(
        k for k in g if k not in THERMAL_GROUP_ORDER)
    words = {"0": "at status 0", "1": "at status 1", "2+": "at status 2 or more",
             "not read": "thermal not read"}
    return ("comparable only at one thermal state: " + "; ".join(
        "%s: %s" % (words.get(k, "status " + k), ", ".join(g[k])) for k in keys)
        if keys else "comparable only at one thermal state: no scene")


def scene_pair(a, b, near=THERMAL_NEAR):
    """two runs' figures of one scene: 'comparable', or why not"""
    if a is None or b is None:
        return "only in %s" % ("A" if b is None else "B")
    sa, sb = a["status"], b["status"]
    if sa is None or sb is None:
        return "not comparable (thermal not read)"
    if sa[0] != sa[1] or sb[0] != sb[1]:
        return "not comparable (thermal): the status changed in the scene (%s, %s)" % (
            status_text(sa), status_text(sb))
    if sa != sb:
        return "not comparable (thermal): status %d against %d" % (sa[0], sb[0])
    ha, hb = a["headroom_mean"], b["headroom_mean"]
    if ha is None or hb is None:
        return "not comparable (thermal): headroom not read"
    if abs(ha - hb) > near + 1e-9:
        return "not comparable (thermal): headroom %.2f against %.2f" % (ha, hb)
    return "comparable"


def rate_compare_data(da, db, near=THERMAL_NEAR):
    """two rate views' scenes side by side (by the scene's name, A's order
    and then B's own), each pair comparable only at one thermal status with
    the headrooms' means within near"""
    sa = {x["scene"]: x for x in da["scenes"]}
    sb = {x["scene"]: x for x in db["scenes"]}
    names = [x["scene"] for x in da["scenes"]] + [x["scene"] for x in db["scenes"]
                                                  if x["scene"] not in sa]
    pairs = []
    for n in names:
        a, b = sa.get(n), sb.get(n)
        pairs.append({"scene": n, "a": a, "b": b, "verdict": scene_pair(a, b, near)})
    both = [p for p in pairs if p["a"] and p["b"]]
    return {"a": da, "b": db, "near": near, "pairs": pairs, "both": len(both),
            "comparable": sum(1 for p in both if p["verdict"] == "comparable")}


def render_rate_compare(d):
    da, db = d["a"], d["b"]
    o = ["== rate-compare: A %s (%s) and B %s (%s): pictures shown a second, the GPU's work ms "
         "a picture and the thermal state per scene" % (
             da["label"], da["version"] or "version not known", db["label"],
             db["version"] or "version not known")]
    for k, x in (("A", da), ("B", db)):
        o.append("%s %s" % (k, thermal_header(x)))
        rm = x["run_manifest"]
        if rm.get("cool_gate"):
            o.append("%s %sthe cool-down gate: %s" % (
                k, "STARTED WARM: " if rm.get("started_warm") == "1" else "", rm["cool_gate"]))
    if any(da["settings"][n][0] != db["settings"][n][0] for n in da["settings"]
           if n in db["settings"]):
        o.append("THE SETTINGS DIFFER: A %s; B %s" % tuple(
            ", ".join("%s %s" % (n, v[0] or "not known") for n, v in x["settings"].items())
            for x in (da, db)))
    w = max([20] + [len(p["scene"]) for p in d["pairs"]])
    head = "%5s %6s %11s %5s %9s"
    o.append(("%-*s A " + head + " | B " + head + "  %s") % (
        (w, "scene") + ("fps", "GPU md", "full GPU", "therm", "headroom") * 2 + ("",)))

    def side(x):
        if x is None:
            return head % ("-", "-", "-", "-", "-")
        return head % ("%.1f" % x["mean"], f1(x["gpu_median"]), rng(x["full"]),
                       status_text(x["status"]), rng(x["headroom"], "%.2f"))

    for p in d["pairs"]:
        o.append("%-*s A %s | B %s  %s" % (w, p["scene"], side(p["a"]), side(p["b"]),
                                          p["verdict"]))
    o.append("(fps: the blocks' mean pictures shown a second; GPU md: the median of the blocks' "
             "GPU work ms a picture; full GPU: the pictures drawn anew (keep frames left out); "
             "therm, headroom: Android's thermal status and headroom over the scene's blocks; "
             "comparable: one status in both, the same, and the headrooms' means within %.2f)"
             % d["near"])
    o.append("%d of %d scenes in both runs comparable at one thermal state%s" % (
        d["comparable"], d["both"], "" if d["comparable"] == d["both"] else
        ": a difference in the others may be the phone's heat, not the code"))
    return "\n".join(o)


# ---------------------------------------------------------------- passes
# the per-pass table of a run (`passes LABEL`): from the window's 10 s lines
# per scene and the rc bench's lines per frame.  The newest lines give every
# piece in the picture's order with its median (port/render/rd_pass_order.h:
# `window: GPU passes in order: ...`, `bench: frame F | passes in order
# ...`); older logs give the five most expensive pieces (`window: GPU top
# passes:`), the classes (`window: perf classes a picture`) and, in the
# bench, the baseline's traffic by piece without times.
R_PO_HEAD = re.compile(r"^(\d+) timed replays, the span's median ([\d.]+) ms")
R_PO_PIECE = re.compile(r"^(\d+) (.+?) (\S+) (\d+(?:-\d+)?)x(\d+(?:-\d+)?) ([\d.]+) \((\d+) %\) (\d+) draws"
                        r"(?: c ([\d.]+)/([\d.]+) d ([\d.]+)/([\d.]+) clr ([\d.]+)"
                        r"(?: copied ([\d.]+))?)?(?: in (\d+) of (\d+))?$")
R_TOP_PIECE = re.compile(r"^(.+?) (\S+) (\d+)x(\d+)(?: ([\d.]+) passes)?(?: (\d+) draws)? "
                         r"([\d.]+) ms")
R_TOP_TAIL = re.compile(r"\((\d+) of ([\d.]+) passes a replay, (\d+) timed replays")
R_CLASS = re.compile(r"^(.+?) ([\d.]+) ms: ([\d.]+) passes, (\d+) draws, \d+ binds, colour "
                     r"([\d.]+)/([\d.]+) MB, depth ([\d.]+)/([\d.]+) MB loaded/stored, "
                     r"([\d.]+) MB cleared")
R_TRAFFIC_PIECE = re.compile(r"^(\d+) (.+?) (\S+) (?:0|colour ([\d.]+)/([\d.]+) depth "
                             r"([\d.]+)/([\d.]+)(?: copied ([\d.]+))?)$")
R_BENCH_NAME = re.compile(r"^frame (\d+) of (\d+): (.+?) \(frame (\d+), \d+ commands")
R_BENCH_BASE = re.compile(r"^frame (\d+) \| baseline \| (\d+) passes.*?\| GPU ([\d.]+) ms")


def split_at(s, sep):
    """s split at sep outside brackets"""
    parts, depth, cur, i = [], 0, [], 0
    while i < len(s):
        c = s[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth = max(0, depth - 1)
        if depth == 0 and s.startswith(sep, i):
            parts.append("".join(cur))
            cur = []
            i += len(sep)
            continue
        cur.append(c)
        i += 1
    parts.append("".join(cur))
    return parts


def parse_order(text):
    """a passes-in-order text (rd_pass_order_text): (replays, span median,
    [piece dicts]) or None"""
    m = R_PO_HEAD.match(text)
    if not m:
        return None
    body = text.split("cleared:", 1)[1] if "cleared:" in text else ""
    pieces = []
    for part in body.split(";"):
        q = R_PO_PIECE.match(part.strip())
        if not q:
            continue
        g = q.groups()
        mb = [float(x) if x else 0.0 for x in g[8:14]]
        pieces.append({"place": int(g[0]), "label": g[1], "target": g[2],
                       "size": "%sx%s" % (g[3], g[4]), "ms": float(g[5]), "share": int(g[6]),
                       "draws": int(g[7]), "c_load": mb[0], "c_store": mb[1], "d_load": mb[2],
                       "d_store": mb[3], "cleared": mb[4], "copied": mb[5],
                       "in": (int(g[14]), int(g[15])) if g[14] else None})
    return int(m.group(1)), float(m.group(2)), pieces


def parse_top(text):
    """the GPU top passes line's text: ([(label, target, size, passes, draws,
    ms)], (shown, passes a replay, timed replays) or None)"""
    out = []
    for part in split_at(text, ", "):
        q = R_TOP_PIECE.match(part.strip())
        if q:
            out.append({"label": q.group(1), "target": q.group(2),
                        "size": "%sx%s" % (q.group(3), q.group(4)),
                        "passes": float(q.group(5)) if q.group(5) else 1.0,
                        "draws": int(q.group(6)) if q.group(6) else None,
                        "ms": float(q.group(7))})
    t = R_TOP_TAIL.search(text)
    return out, ((int(t.group(1)), float(t.group(2)), int(t.group(3))) if t else None)


def parse_classes(text):
    """the perf classes line's text after its colon: [class dicts]"""
    out = []
    for part in split_at(text, "; "):
        q = R_CLASS.match(part.strip())
        if q:
            g = q.groups()
            out.append({"label": g[0], "ms": float(g[1]), "passes": float(g[2]),
                        "draws": int(g[3]), "c_load": float(g[4]), "c_store": float(g[5]),
                        "d_load": float(g[6]), "d_store": float(g[7]), "cleared": float(g[8])})
    return out


def parse_traffic(text):
    """the bench's traffic line (after `pass's load and store ops):`): [piece dicts]"""
    body = text.split("ops):", 1)[1] if "ops):" in text else text
    out = []
    for part in body.split(";"):
        q = R_TRAFFIC_PIECE.match(part.strip())
        if q:
            g = q.groups()
            mb = [float(x) if x else 0.0 for x in g[3:8]]
            out.append({"place": int(g[0]), "label": g[1], "target": g[2], "c_load": mb[0],
                        "c_store": mb[1], "d_load": mb[2], "d_store": mb[3], "copied": mb[4]})
    return out


def merge_orders(orders):
    """several blocks' passes-in-order (replays, span, pieces) into one table:
    a piece by its label, target, size and its rank among the like; its ms the
    median of the blocks' medians, bytes their mean; the span the median"""
    keyed, order = {}, []
    # a piece in K of a block's N replays (a pass some pictures lack, or one
    # whose size changes from picture to picture in a build that keyed it by
    # size: the record's passes) counts K/N of the block toward its picture
    # share; a block without it counts 0
    for _, _, pieces in orders:
        seen = {}
        for p in pieces:
            k0 = (p["label"], p["target"], p["size"])
            seen[k0] = seen.get(k0, 0) + 1
            k = k0 + (seen[k0],)
            if k not in keyed:
                keyed[k] = []
                order.append((p["place"], len(order), k))
            keyed[k].append(p)
    order.sort()
    span = med([o[1] for o in orders]) if orders else None
    rows = []
    for _, _, k in order:
        ps = keyed[k]
        r = {"label": k[0], "target": k[1], "size": k[2], "blocks": len(ps),
             "ms": med([p["ms"] for p in ps]), "draws": med([p["draws"] for p in ps])}
        for f in ("c_load", "c_store", "d_load", "d_store", "cleared"):
            r[f] = sum(p[f] for p in ps) / len(ps)
        r["share"] = 100.0 * r["ms"] / span if span else None
        r["frac"] = sum(p["in"][0] / p["in"][1] if p.get("in") else 1.0
                        for p in ps) / max(1, len(orders))
        rows.append(r)
    return {"replays": sum(o[0] for o in orders), "span": span, "pieces": rows}


def per_picture(rows):
    """each pass name's time a picture where any of its pieces is in only some
    replays: the pieces' medians times their share of the replays, summed
    (the 13 record pieces of an older lamps log are its two passes a picture)"""
    by, names = {}, []
    for r in rows:
        if r["label"] not in by:
            by[r["label"]] = [0.0, 0, False]
            names.append(r["label"])
        b = by[r["label"]]
        b[0] += r["ms"] * r.get("frac", 1.0)
        b[1] += 1
        b[2] = b[2] or r.get("frac", 1.0) < 0.995
    return [(n, by[n][0], by[n][1]) for n in names if by[n][2]]


def top_five(rows):
    """the five largest pieces of a table by ms"""
    return sorted(rows, key=lambda r: -r["ms"])[:5]


def passes_data(run):
    """the per-pass table per scene (the 10 s blocks outside bench runs) and per
    bench frame; None without a log"""
    path = (run.log or {}).get("path")
    if not path:
        return None
    with open(path, errors="replace") as fp:
        text = fp.read()
    rr = rr_module()
    lg = rr.Log(os.path.basename(path), text)
    lines = text.splitlines()
    spans = bench_spans(lg)
    first_room = run.first_room_stage()
    groups, korder = {}, []
    for i, b in enumerate(lg.blocks):
        if any(a < b.line <= e for a, e in spans):
            continue
        nxt = lg.blocks[i + 1].line - 1 if i + 1 < len(lg.blocks) else len(lines)
        k = b.stage_key()
        g = groups.get(k)
        if g is None:
            g = groups[k] = {"orders": [], "tops": [], "classes": [], "blocks": 0, "gpu": []}
            korder.append(k)
        g["blocks"] += 1
        if b.scene_gpu is not None:
            g["gpu"].append(b.scene_gpu)
        for line in lines[b.line - 1:nxt]:
            if line.startswith("window: GPU passes in order: "):
                o = parse_order(line[len("window: GPU passes in order: "):])
                if o and o[2]:
                    g["orders"].append(o)
            elif line.startswith("window: GPU top passes: "):
                g["tops"].append(parse_top(line[len("window: GPU top passes: "):]))
            elif line.startswith("window: perf classes a picture"):
                g["classes"].append(parse_classes(line.split("): ", 1)[1] if "): " in line
                                                  else ""))
    scenes = []
    for k in korder:
        g = groups[k]
        sc = {"scene": scene_label(k, first_room), "stage": k[0], "kind": k[1],
              "blocks": g["blocks"], "gpu_median": med(g["gpu"]) if g["gpu"] else None}
        if g["orders"]:
            sc["source"] = "passes in order"
            sc.update(merge_orders(g["orders"]))
        else:
            # older logs: the five most expensive pieces a block, by label
            keyed, ko = {}, []
            per = []
            for tops, tail in g["tops"]:
                if tail:
                    per.append(tail[1])
                for t in tops:
                    kk = (t["label"], t["target"], t["size"])
                    if kk not in keyed:
                        keyed[kk] = []
                        ko.append(kk)
                    keyed[kk].append(t)
            rows = [{"label": kk[0], "target": kk[1], "size": kk[2], "blocks": len(keyed[kk]),
                     "ms": med([t["ms"] for t in keyed[kk]]),
                     "passes": med([t["passes"] for t in keyed[kk]])} for kk in ko]
            for r in rows:
                r["share"] = (100.0 * r["ms"] / sc["gpu_median"] if sc["gpu_median"]
                              else None)
            ckeyed, cko = {}, []
            for cl in g["classes"]:
                for c in cl:
                    if c["label"] not in ckeyed:
                        ckeyed[c["label"]] = []
                        cko.append(c["label"])
                    ckeyed[c["label"]].append(c)
            classes = []
            for lab in cko:
                cs = ckeyed[lab]
                c = {"label": lab, "blocks": len(cs), "ms": med([x["ms"] for x in cs])}
                for f in ("passes", "c_load", "c_store", "d_load", "d_store", "cleared"):
                    c[f] = sum(x[f] for x in cs) / len(cs)
                classes.append(c)
            sc.update({"source": "top passes" if rows else "none", "pieces":
                       sorted(rows, key=lambda r: -r["ms"]), "classes":
                       sorted(classes, key=lambda c: -c["ms"]),
                       "passes_a_replay": med(per) if per else None})
        sc["largest"] = top_five(sc.get("pieces", []))
        scenes.append(sc)
    # the bench's frames: one entry a frame of each bench run
    frames, run_no, cur = [], 0, {}
    for n, t in lg.bench:
        if t.startswith("starts "):
            run_no += 1
            cur = {}
            continue
        m = R_BENCH_NAME.match(t)
        if m:
            f = {"run": run_no, "frame": int(m.group(1)), "name": m.group(3),
                 "number": int(m.group(4)), "gpu": None, "order": None, "traffic": []}
            cur[f["frame"]] = f
            frames.append(f)
            continue
        m = re.match(r"^frame (\d+) \| ", t)
        if not m or int(m.group(1)) not in cur:
            continue
        f = cur[int(m.group(1))]
        rest = t[m.end():]
        mb = R_BENCH_BASE.match(t)
        if mb:
            f["gpu"] = float(mb.group(3))
            f["passes"] = int(mb.group(2))
        elif rest.startswith("passes in order"):
            o = parse_order(rest.split("): ", 1)[1] if "): " in rest else "")
            if o:
                f["order"] = merge_orders([o])
        elif rest.startswith("traffic a picture by piece"):
            f["traffic"] = parse_traffic(rest)
    for f in frames:
        f["largest"] = top_five(f["order"]["pieces"]) if f["order"] else []
    return {"label": run.label, "version": run.version(), "commit": run.commit(), "log": path,
            "scenes": scenes, "frames": frames}


def mb_text(r):
    return "c %.1f/%.1f d %.1f/%.1f" % (r["c_load"], r["c_store"], r["d_load"], r["d_store"])


def render_passes(d):
    o = ["== %s: %s (commit %s); GPU time by pass per scene (the log's 10 s blocks outside bench "
         "runs) and per bench frame; MB loaded/stored, colour (c) then depth (d)"
         % (d["label"], d["version"] or "version not known", d["commit"] or "-")]
    for sc in d["scenes"]:
        if sc["source"] == "none":
            continue
        o.append("")
        gm = sc["gpu_median"]
        if sc["source"] == "passes in order":
            o.append("%s: %d blocks, %d timed replays, span median %s ms; every piece in order "
                     "(median of the blocks' medians)" % (sc["scene"], sc["blocks"],
                                                          sc["replays"], f2(sc["span"])))
            o.append("  %-3s %-28s %-14s %7s %6s %6s  %s" % ("#", "pass", "target", "ms",
                                                            "share", "draws", "MB"))
            for i, r in enumerate(sc["pieces"], 1):
                o.append("  %-3d %-28s %-14s %7.2f %5.0f%% %6.0f  %s clr %.1f%s" % (
                    i, r["label"], r["target"] + " " + r["size"], r["ms"], r["share"] or 0,
                    r["draws"], mb_text(r), r["cleared"],
                    "  in %.0f%% of replays" % (100.0 * r["frac"])
                    if r.get("frac", 1.0) < 0.995 else ""))
            pp = per_picture(sc["pieces"])
            if pp:
                o.append("  a picture, where a pass's pieces are in only some replays (each "
                         "median times its share of the replays, summed): " + ", ".join(
                             "%s %.2f ms over %d pieces" % x for x in pp))
        else:
            o.append("%s: %d blocks, GPU median %s ms; the five most expensive pieces a block "
                     "(this build logs no full table; %s passes a replay)"
                     % (sc["scene"], sc["blocks"], f2(gm), f1(sc["passes_a_replay"])
                        if sc["passes_a_replay"] is not None else "?"))
            for r in sc["pieces"]:
                o.append("  %-28s %-14s %7.2f ms %5s  in %d of %d blocks, %.1f passes" % (
                    r["label"], r["target"] + " " + r["size"], r["ms"],
                    "%.0f%%" % r["share"] if r["share"] is not None else "-", r["blocks"],
                    sc["blocks"], r["passes"]))
            if sc["classes"]:
                o.append("  classes (the six largest a block): " + "; ".join(
                    "%s %.2f ms %.1f passes %s clr %.1f" % (c["label"], c["ms"], c["passes"],
                                                            mb_text(c), c["cleared"])
                    for c in sc["classes"]))
        if sc["largest"]:
            o.append("  largest: " + ", ".join("%s %s %.2f ms" % (r["label"], r["target"],
                                                                  r["ms"]) for r in sc["largest"]))
    for f in d["frames"]:
        o.append("")
        o.append("bench run %d frame %d: %s (frame %d), baseline GPU %s ms" % (
            f["run"], f["frame"], f["name"], f["number"], f2(f["gpu"])))
        if f["order"]:
            for i, r in enumerate(f["order"]["pieces"], 1):
                o.append("  %-3d %-28s %-14s %7.2f %5.0f%% %6.0f  %s clr %.1f" % (
                    i, r["label"], r["target"] + " " + r["size"], r["ms"], r["share"] or 0,
                    r["draws"], mb_text(r), r["cleared"]))
            o.append("  largest: " + ", ".join("%s %s %.2f ms" % (r["label"], r["target"],
                                                                  r["ms"]) for r in f["largest"]))
        elif f["traffic"]:
            o.append("  no times by pass (a build before the passes-in-order line); the "
                     "baseline's traffic by piece:")
            for r in f["traffic"]:
                o.append("  %-3d %-28s %-10s %s%s" % (r["place"], r["label"], r["target"],
                                                     mb_text(r), " copied %.1f" % r["copied"]
                                                     if r["copied"] else ""))
        else:
            o.append("  no pass line for this frame")
    return "\n".join(o)


# the blind test (docs/port/PICTURE_GATE.md; port/platform/window_blind.c's lines)
BLIND_ALPHA = 0.05      # the binomial test's level
BLIND_MIN_FLIPS = 40    # a test shorter than this gives no "not spotted"
BLIND_HIT_S = 1.5       # port/platform/blind_ab.h ICO_BLIND_HIT_MS
BLIND_RULE = ("spotted when P(hits or more of the inputs | chance) < %.2f; too short under %d "
              "flips; else not spotted" % (BLIND_ALPHA, BLIND_MIN_FLIPS))
BLIND_HEAD = "window: remote: blind: "
BLIND_BEGIN = re.compile(r"begins: row (\S+) .*?seed (\d+)")
BLIND_FLIP = re.compile(r"flip (\d+) at present (\d+): arm ([AB]) \(Main tick (\d+), "
                        r"([\d.]+) s in\)")
BLIND_SEEN = re.compile(r"seen at present (\d+) \(Main tick (\d+), ([\d.]+) s in, [^)]*\): "
                        r"(a hit|a repeat|a false alarm)")
BLIND_SUMMARY = re.compile(r"summary: row (\S+), ([\d.]+) s, (\d+) flips, (\d+) taps, (\d+) "
                           r"hits, (\d+) false alarms, (\d+) repeats; hit rate ([\d.]+), chance "
                           r"([\d.]+); seed (\d+); (.*)$")


def binom_tail(k, n, p):
    """P(X >= k) for X ~ Binomial(n, p)"""
    if k <= 0:
        return 1.0
    if p <= 0.0:
        return 0.0
    if p >= 1.0:
        return 1.0
    total = 0.0
    for i in range(k, n + 1):
        total += math.comb(n, i) * p ** i * (1.0 - p) ** (n - i)
    return min(1.0, total)


def blind_data(lines):
    """the last blind test of a log's lines; None without one"""
    start = None
    for i, line in enumerate(lines):
        j = line.find(BLIND_HEAD)
        if j >= 0 and BLIND_BEGIN.match(line[j + len(BLIND_HEAD):]):
            start = i
    if start is None:
        return None
    d = {"row": None, "seed": None, "flips": [], "hits": 0, "false_alarms": 0, "repeats": 0,
         "summary": None, "length_s": 0.0}
    for line in lines[start:]:
        j = line.find(BLIND_HEAD)
        if j < 0:
            continue
        rest = line[j + len(BLIND_HEAD):].rstrip()
        m = BLIND_BEGIN.match(rest)
        if m:
            if d["row"] is not None:
                break  # a later test (not the last: start is the last)
            d["row"], d["seed"] = m.group(1), int(m.group(2))
            continue
        m = BLIND_FLIP.match(rest)
        if m:
            d["flips"].append({"n": int(m.group(1)), "present": int(m.group(2)),
                               "arm": m.group(3), "tick": int(m.group(4)),
                               "s": float(m.group(5))})
            d["length_s"] = max(d["length_s"], float(m.group(5)))
            continue
        m = BLIND_SEEN.match(rest)
        if m:
            w = m.group(4)
            d["hits" if w == "a hit" else "repeats" if w == "a repeat" else "false_alarms"] += 1
            d["length_s"] = max(d["length_s"], float(m.group(3)))
            continue
        m = BLIND_SUMMARY.match(rest)
        if m:
            g = m.groups()
            d["summary"] = {"row": g[0], "length_s": float(g[1]), "flips": int(g[2]),
                            "taps": int(g[3]), "hits": int(g[4]), "false_alarms": int(g[5]),
                            "repeats": int(g[6]), "hit_rate": float(g[7]),
                            "chance": float(g[8]), "seed": int(g[9]), "ended": g[10]}
            d["length_s"] = float(g[1])
            break
    t = d["length_s"]
    n_flips = len(d["flips"])
    covered = sum(min(BLIND_HIT_S, max(0.0, t - f["s"])) for f in d["flips"])
    d["n_flips"] = n_flips
    d["taps"] = d["hits"] + d["false_alarms"]
    d["chance"] = min(1.0, covered / t) if t > 0 else 0.0
    d["hit_rate"] = d["hits"] / d["taps"] if d["taps"] else 0.0
    d["p"] = binom_tail(d["hits"], d["taps"], d["chance"]) if d["taps"] else 1.0
    if d["taps"] and d["p"] < BLIND_ALPHA:
        d["verdict"] = "spotted"
    elif n_flips < BLIND_MIN_FLIPS:
        d["verdict"] = "too short"
    else:
        d["verdict"] = "not spotted"
    s = d["summary"]
    d["agrees"] = s is not None and (s["flips"], s["taps"], s["hits"], s["false_alarms"],
                                     s["repeats"]) == (n_flips, d["taps"], d["hits"],
                                                       d["false_alarms"], d["repeats"]) and \
        abs(s["chance"] - d["chance"]) < 0.0015
    return d


def render_blind(d):
    s = d["summary"]
    out = ["blind: row %s, seed %s, %.1f s, %d flips, %d taps: %d hits, %d false alarms (%d "
           "repeats not counted)" % (d["row"], d["seed"], d["length_s"], d["n_flips"], d["taps"],
                                     d["hits"], d["false_alarms"], d["repeats"]),
           "blind: hit rate %.3f against chance %.3f (%d flips x %.1f s / %.1f s, the last window "
           "cut at the end); P(%d or more hits of %d inputs by chance) = %.4f"
           % (d["hit_rate"], d["chance"], d["n_flips"], BLIND_HIT_S, d["length_s"], d["hits"],
              d["taps"], d["p"])]
    if s is None:
        out.append("blind: no summary line (the test was not stopped, or the log ends before "
                   "it): counted from the flip and seen lines alone")
    else:
        out.append("blind: the game's summary %s (%d flips, %d taps, %d hits, chance %.3f; %s)"
                   % ("agrees" if d["agrees"] else "DIFFERS", s["flips"], s["taps"], s["hits"],
                      s["chance"], s["ended"]))
    why = {"spotted": "the hits are above chance",
           "too short": "the hits are not above chance, but under %d flips are too few to call it "
                        "unnoticed" % BLIND_MIN_FLIPS,
           "not spotted": "the hits are not above chance"}[d["verdict"]]
    out.append("blind: verdict: %s (%s; rule: %s)" % (d["verdict"], why, BLIND_RULE))
    return "\n".join(out)


def blind_add_parser(sub):
    s = sub.add_parser("blind")
    s.add_argument("run")


def blind_main(a):
    """the blind view: RUN a folder (its ico-pc.log), a log, or a label"""
    p = resolve(a.run, a.dir)
    if p is not None and os.path.isdir(p):
        p = os.path.join(p, "ico-pc.log")
    if p is None or not os.path.isfile(p):
        print("phone_report: %s: no log (the blind view reads ico-pc.log)" % a.run,
              file=sys.stderr)
        return 1
    with open(p, errors="replace") as fh:
        d = blind_data(fh.read().splitlines())
    if d is None:
        print("phone_report: %s: no blind test in the log" % p, file=sys.stderr)
        return 1
    if a.json:
        json.dump(d, sys.stdout, indent=1, sort_keys=True)
        sys.stdout.write("\n")
    else:
        print(render_blind(d))
    return 0


def resolve(arg, root):
    if os.path.exists(arg):
        return arg
    p = os.path.join(root, arg)
    return p if os.path.exists(p) else None


def main(argv=None):
    ap = argparse.ArgumentParser(prog="phone_report.py",
                                 description="a phone run's files read into decisions")
    ap.add_argument("--dir", default=os.environ.get("ICO_PHONE_OUT") or "phone-runs",
                    help="the runs' folder (labels are looked up there)")
    ap.add_argument("--logs", help="a folder of extra logs named <...->LABEL.log")
    ap.add_argument("--json", action="store_true", help="the data as JSON")
    sub = ap.add_subparsers(dest="cmd")
    s = sub.add_parser("summary")
    s.add_argument("run")
    s.add_argument("--threshold", type=float, default=RATE_THRESHOLD,
                   help="the frame rate's line: the share of seconds at or above this (29.5)")
    s = sub.add_parser("stair")
    s.add_argument("run")
    s.add_argument("--kind", help="one frame kind (lamps, room3, ...)")
    s = sub.add_parser("rows")
    s.add_argument("run")
    s.add_argument("--kind", help="one frame kind (play3, lamps, ...)")
    s.add_argument("--top", type=int, help="the N largest rows a frame")
    s = sub.add_parser("compare")
    s.add_argument("run_a")
    s.add_argument("run_b")
    s.add_argument("--threshold", type=float, default=RATE_THRESHOLD,
                   help="the frame rate's line: the share of seconds at or above this (29.5)")
    sub.add_parser("history")
    blind_add_parser(sub)
    s = sub.add_parser("rate-compare")
    s.add_argument("run_a")
    s.add_argument("run_b")
    s.add_argument("--target", type=float, default=RATE_TARGET,
                   help="the pictures a second every scene must hold (default 45)")
    s.add_argument("--near", type=float, default=THERMAL_NEAR,
                   help="the headroom two scenes may differ by and be compared (default 0.1)")
    s = sub.add_parser("rate")
    s.add_argument("run")
    s.add_argument("--target", type=float, default=RATE_TARGET,
                   help="the pictures a second every scene must hold (default 45)")
    s = sub.add_parser("passes")
    s.add_argument("run")
    s = sub.add_parser("under")
    s.add_argument("run")
    s.add_argument("--fps", type=float, default=30.0,
                   help="the seconds with fewer pictures than this (default 30)")
    s.add_argument("--frames", help="a frames folder (its manifest.tsv): which seconds a frame "
                                    "covers")
    s.add_argument("--near", type=int, default=15,
                   help="Main ticks a frame may lie outside a second's own and still cover it")
    try:
        a = ap.parse_args(argv)
    except SystemExit as e:
        return 2 if e.code else 0
    if not a.cmd:
        ap.print_usage(sys.stderr)
        return 2
    if a.cmd == "blind":
        return blind_main(a)

    def load(arg):
        p = resolve(arg, a.dir)
        if p is None:
            print("phone_report: %s: no such run (looked in %s)" % (arg, a.dir), file=sys.stderr)
            return None
        label = arg if not os.path.exists(arg) else None
        r = Run(p, a.logs, label)
        if r.empty():
            print("phone_report: %s: no log, CSV, scenes.csv or status.txt" % p, file=sys.stderr)
            return None
        return r

    if a.cmd == "history":
        d = history_data(a.dir, a.logs)
        text = render_history(d)
    elif a.cmd == "compare":
        ra, rb = load(a.run_a), load(a.run_b)
        if ra is None or rb is None:
            return 1
        d = compare_data(ra, rb, a.threshold)
        text = render_compare(d)
    elif a.cmd == "rate-compare":
        ra, rb = load(a.run_a), load(a.run_b)
        if ra is None or rb is None:
            return 1
        da, db = scene_rate_data(ra, a.target), scene_rate_data(rb, a.target)
        if da is None or db is None:
            print("phone_report: %s: no log (the rate view reads its 10 s blocks)"
                  % (ra.path if da is None else rb.path), file=sys.stderr)
            return 1
        d = rate_compare_data(da, db, a.near)
        text = render_rate_compare(d)
    else:
        r = load(a.run)
        if r is None:
            return 1
        if a.cmd == "summary":
            d = summary_data(r, a.threshold)
            text = render_summary(d)
        elif a.cmd == "rate":
            d = scene_rate_data(r, a.target)
            if d is None:
                print("phone_report: %s: no log (the rate view reads its 10 s blocks)" % r.path,
                      file=sys.stderr)
                return 1
            text = render_scene_rate(d)
        elif a.cmd == "passes":
            d = passes_data(r)
            if d is None:
                print("phone_report: %s: no log (the passes view reads its lines)" % r.path,
                      file=sys.stderr)
                return 1
            text = render_passes(d)
        elif a.cmd == "stair":
            d = stair_data(r, a.kind)
            text = render_stair(d)
        elif a.cmd == "under":
            if not r.scenes:
                print("phone_report: %s: no scenes.csv" % r.path, file=sys.stderr)
                return 1
            if a.frames and not os.path.isfile(os.path.join(a.frames, "manifest.tsv")):
                print("phone_report: --frames %s: no manifest.tsv" % a.frames, file=sys.stderr)
                return 1
            d = under_data(r, a.fps, a.frames, a.near)
            text = render_under(d)
        else:
            d = rows_data(r, a.kind, a.top)
            text = render_rows(d)
    try:
        if a.json:
            json.dump(d, sys.stdout, indent=1, sort_keys=True, default=str)
            sys.stdout.write("\n")
        else:
            print(text)
        sys.stdout.flush()
    except BrokenPipeError:
        # a reader that stopped early (| head)
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())
    return 0


if __name__ == "__main__":
    sys.exit(main())
