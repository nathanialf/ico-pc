#!/usr/bin/env python3
"""report_read.py: the first read of a player's report (docs/port/REPORT_READING.md).

  python3 -I tools/report_read.py REPORT [--form-disc D] [--form-version V]
                                         [--form-platform P] [--form-gpu G]
                                         [--all-blocks] [--bucket K]

REPORT is a report zip (read in memory, never unpacked), an unzipped report
folder or one bare log.  The tool prints, in this order:

  1. identity     per run: version, platform, GPU and driver, the disc as the
                  log names it, the game's rate, the video settings; then every
                  claim of the issue form (the --form-* arguments) the log
                  contradicts
  2. ends         how each run ended (clean / crash with its signal and where /
                  device lost and what was running / the watchdog / the
                  AppImage's unreadable end), from its own lines, last-run.txt
                  and the next run's start lines, with the attempts' states
  3. load         seconds bucketed by triangles a picture (the `window: per
                  second` lines), per stage kind: the GPU span's quartiles,
                  the share of seconds over the slot, the longest present
                  interval
  4. rate         per 10 s block: the shown rate against the rate the
                  picture's CPU and GPU times allow, min(rate in force,
                  1000 / max(G, C)); a block under 0.9 of it is marked;
                  the rules that held the in-betweens (the allowance's
                  refusals, the idle asks not idle by the deadline, the
                  balance's halvings, the steps late by the wake alone and
                  the device's measured wake allowance)
  5. stages       the slowest stages
  6. stalls       the `window: stall:` lines by kind and the stall classes
  7. gameplay     the game's event journal and its values lines, when present
  8. pictures     the per-picture table (pictures.txt): per stage the shown
                  interval's distribution, the pictures on the GPU at each
                  hand-over, the pictures held or left out by rule, and for
                  every picture slower than 2x its stage's median which
                  column explains it (the queued time, a CPU part, the GPU
                  time, or the pacing rule that held pictures before it)
  9. split        the split lines (the pre-pass's end, the shadow levels by
                  pass, the stores by target)
  10. bench       an rc build's bench (the `window: bench:` lines): each run,
                  its frames, each candidate's time against the baseline's
                  (outside or inside its quartiles) and the picture check's
                  pictures compared and differing, the differences saved,
                  and the candidates summed over the frames; the live
                  check's pictures and verdicts; the flicker watch's
                  events, its 10 s counts summed and each event's verdict
  13. units       the renderer's units a release turns on (UNITS): the device
                  table's line, dual-source blending, each unit's last start-up
                  verdict before the first 10 s block, its 10 s lines (blocks
                  and the last), the native draw's measured blend rounding
                  and its order cases' bounds (each replay's class, the bounds
                  held, the verdict under the GS arithmetic's bounds alone),
                  the VU line's one-pass clause, the two-pass blend's draws
                  drawn twice a picture, the start-up checks' time
  14. glc         OpenGL's shader compiles (port/rhi/gl/gl_compile.c): the
                  compile thread's line, the compiles of 100 ms or more (each
                  start-up shader's) with the compile thread's CPU time
                  against the wall time, the compiling-for lines, a compile
                  given up on for no progress, the abandoned compile's
                  return (its link status) and its thread's end, the
                  pipelines that waited for a module after the start, the
                  summary ("N compiled ..., X given up on, M not tried")
  15. breaks      SCENE's breaks a picture (the `costs a picture` line): each
                  reason's count and MB over the blocks, and its names (the
                  first piece between, what the pass begun again changed, the
                  effect in force), with the breaks a line of an older build
                  leaves unnamed

Every section says what it could not find; an unknown line is skipped, and a
section that fails on an input prints why instead of stopping the others.
Standard library only.  Reporter files are data: run it with -I, from a
directory that is not the report's.
"""
import argparse
import os
import re
import statistics
import sys
import zipfile

MEMBER_CAP = 512 * 1024 * 1024  # bytes read of one file at most
LIST_CAP = 200  # rows of a long list printed at most

# --- reading the input ---------------------------------------------------------------


class Report:
    """the files of one report, by base name (logs and the small text files)"""

    def __init__(self, label):
        self.label = label
        self.files = {}  # base name -> text
        self.skipped = []  # base names not read (nested zips, pictures, dumps)


def _decode(b):
    return b.decode("utf-8", errors="replace")


TEXT_NAMES = re.compile(r"(\.log|\.txt|\.toml)$")


def read_report(path):
    if os.path.isdir(path):
        r = Report(path)
        for name in sorted(os.listdir(path)):
            p = os.path.join(path, name)
            if not os.path.isfile(p):
                continue
            if TEXT_NAMES.search(name):
                with open(p, "rb") as f:
                    r.files[name] = _decode(f.read(MEMBER_CAP))
            else:
                r.skipped.append(name)
        return r
    if zipfile.is_zipfile(path):
        r = Report(path)
        with zipfile.ZipFile(path) as z:
            for info in z.infolist():
                if info.is_dir():
                    continue
                name = os.path.basename(info.filename)
                if not TEXT_NAMES.search(name):
                    r.skipped.append(name)
                    continue
                with z.open(info) as f:
                    r.files[name] = _decode(f.read(MEMBER_CAP))
        return r
    r = Report(path)
    with open(path, "rb") as f:
        r.files[os.path.basename(path)] = _decode(f.read(MEMBER_CAP))
    r.bare = True
    return r


def run_logs(r):
    """the logs oldest first: ico-pc-previous.log then ico-pc.log; a bare
    input's one file; any other *.log after them"""
    if getattr(r, "bare", False):
        return list(r.files.keys())
    names = []
    for n in ("ico-pc-previous.log", "ico-pc.log"):
        if n in r.files:
            names.append(n)
    for n in sorted(r.files):
        if n.endswith(".log") and n not in names:
            names.append(n)
    return names


# --- small helpers -------------------------------------------------------------------

LASTRUN_HASH = re.compile(r"\s+\[[0-9a-f]{8}\]\s*$")


def last_run_fields(text):
    out = {}
    for line in text.splitlines():
        line = LASTRUN_HASH.sub("", line).rstrip()
        k, sep, v = line.partition(": ")
        if sep and k and k == k.strip():
            out.setdefault(k, v.strip())
    return out


def paren_body(s, i):
    """the text inside the balanced parentheses opening at s[i]; (body, end)"""
    depth = 0
    for j in range(i, len(s)):
        if s[j] == "(":
            depth += 1
        elif s[j] == ")":
            depth -= 1
            if depth == 0:
                return s[i + 1:j], j + 1
    return s[i + 1:], len(s)


def fnum(s):
    try:
        return float(s)
    except (TypeError, ValueError):
        return None


def tris_num(s):
    if s is None or s == "-":
        return None
    if s.endswith("k"):
        v = fnum(s[:-1])
        return None if v is None else v * 1000.0
    return fnum(s)


def quartiles(v):
    v = sorted(v)
    if len(v) == 1:
        return v[0], v[0], v[0]
    q = statistics.quantiles(v, n=4, method="inclusive")
    return q[0], q[1], q[2]


def f1(x):
    return "-" if x is None else "%.1f" % x


def short(s, n=160):
    s = s.strip()
    return s if len(s) <= n else s[:n - 3] + "..."


KIND_WORDS = ("play", "scene", "title", "pause", "settings", "vibration setting",
              "memory card files", "Continue files", "loading", "save done", "other")
SCENE_RE = re.compile(r"^(?:stage (\d+) )?(" + "|".join(re.escape(k) for k in KIND_WORDS) +
                      r")(?: \((.*)\))?$")


def parse_scene(text):
    """a scene key (window_scene.c): stage, kind, name; None when unknown"""
    keep = text.endswith(" (keep frames)")
    if keep:
        text = text[:-len(" (keep frames)")]
    m = SCENE_RE.match(text)
    if not m:
        return None
    stage = int(m.group(1)) if m.group(1) else None
    return stage, m.group(2), m.group(3) or "", keep


# --- the line forms (docs/port/REPORT_READING.md "The lines it reads") ------------------

R_VERSION = re.compile(r"^ico_pc: version (\S+)(?: \(commit ([^)]*)\))?")
R_STARTED = re.compile(r"^ico_pc: started (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)")
R_PLAYING = re.compile(r"^ico_pc: playing (\S+) \(([^)]*)\)")
R_DISC = re.compile(r"^ico_pc: disc (\S+) \(([^)]*)\)")
R_DEVICE = re.compile(r"^window: device: (.+)$")
# section 13: the renderer's units a release turns on, by the names their lines carry (the
# start-up verdict `rd: NAME: ...`, the 10 s line `window: NAME: ...`)
UNITS = ["vu lean", "vu pm", "one-pass blend", "discard-free twins", "fast pixel build",
         "composites", "shadow volumes", "count straight", "paste", "reduce", "soft", "flat",
         "const", "mask", "plain", "box", "blended sprites", "a1x", "a1x forms", "aa0 fixed",
         "aa0 rows", "aura rows", "aura alpha", "glow box", "glow band", "glow straight",
         "post lean", "menu lean", "fx straight", "sprite straight", "crack straight",
         "fog straight", "mblur", "mblur forms",
         # on in a release by the owner's ruling of 2026-12-02 (each held to its own gate, not
         # byte-exact): the native draw (its verdict `rd: native draw: on (start-up check: ...)`,
         # its 10 s line `rd: native draw: on: N draws ...`), the one-pass present (`rd: present:
         # turn all: ...`, `window: turn all: ...`), the softening in the reduction, the
         # softening's pairs (its counts in play: the a1x forms' line, "by the pairs entry")
         "native draw", "turn all", "soft fold", "aa0 pairs",
         # on in a release by the owner's ruling for lamps of 2026-12-12 (exact, each behind its
         # start-up self-test): their verdicts `rd: NAME: on (self-test passed: ...)` or `...: off
         # for the run (...)`, their 10 s lines `window: NAME: ...`
         "vu early", "shadow rects", "date area", "depth alone", "tail depth"]
_UNIT_ALT = "|".join(re.escape(u) for u in sorted(UNITS, key=len, reverse=True))
R_UNIT_VERDICT = re.compile(r"^rd: (?:present: )?(%s): (.+)$" % _UNIT_ALT)
# the native draw's 10 s line, written by the render thread (rd_native.c replaySeen)
R_NATIVE_TEN = re.compile(r"^rd: (native draw): (on: \d+ draws .+)$")
# the native draw's lines that are no verdict (its parts' start lines, its keys, its modules)
R_NATIVE_PART = re.compile(r"^rd: native draw: (shared vertices|the position-only stream|vu_native"
                           r"|\d+ (keys|of the start-up set)|the blend rounds |the blend's rounding)")
# the native draw's start-up check's measure of the blend's rounding and the order cases' bounds
# in it (port/render/rd_native_round.h), or why it was not measured
R_NATIVE_ROUND = re.compile(r"^rd: native draw: (the blend rounds .*|the blend's rounding not "
                            r"measured: .*)$")
# its line after the verdict: each replay's class, the bounds held and the verdict under the GS
# arithmetic's bounds alone (rd_native_round.h rd__blend_round_bounds_text)
R_NATIVE_BOUNDS = re.compile(r"^rd: native draw: the blend's rounding: (.*)$")
R_UNIT_STATE = re.compile(r"(^|: )(on|off|held|failed|not applicable)\b")
R_UNIT_TEN = re.compile(r"^window: (%s): (.+)$" % _UNIT_ALT)
R_UNIT_ONEPASS = re.compile(r"; (one-pass blend[ (][^;]*)")
R_UNIT_TWOPASS = re.compile(r"two-pass blend ([0-9.]+) draws drawn twice")
R_BREAKS = re.compile(r"SCENE's pass ended mid-picture ([0-9.]+) times")
R_BREAK_ITEM = re.compile(r"^(.+?) ([0-9.]+), ([0-9.]+) MB(?: \[(.*)\])?$")
R_BREAK_NAME = re.compile(r"^(.+) ([0-9.]+)$")
BREAK_PARTS = ("after", "begun again", "under")


def split_top(s, sep):
    """s split at sep outside brackets and parentheses"""
    out, depth, at, i = [], 0, 0, 0
    while i < len(s):
        c = s[i]
        if c in "([":
            depth += 1
        elif c in ")]":
            depth -= 1
        elif depth == 0 and s.startswith(sep, i):
            out.append(s[at:i])
            i += len(sep)
            at = i
            continue
        i += 1
    out.append(s[at:])
    return out


def parse_breaks(line):
    """the costs line's breaks: (all a picture, {reason: [n, MB, {part: {name: n}}]}), or None
    without the clause"""
    m = R_BREAKS.search(line)
    if not m:
        return None
    total = float(m.group(1))
    out = {}
    rest = line[m.end():]
    if rest.startswith(" ("):
        body, _ = paren_body(rest, 1)
        for item in split_top(body, "; "):
            im = R_BREAK_ITEM.match(item.strip())
            if not im:
                continue
            names = {}
            if im.group(4):
                for part in split_top(im.group(4), "; "):
                    head, _, lst = part.partition(": ")
                    if head not in BREAK_PARTS:
                        continue
                    for nm in lst.split(", "):
                        nm_m = R_BREAK_NAME.match(nm.strip())
                        if nm_m:
                            names.setdefault(head, {})[nm_m.group(1)] = float(nm_m.group(2))
            out[im.group(1)] = [float(im.group(2)), float(im.group(3)), names]
    return total, out
R_UNIT_CHECKS = re.compile(r"\| ([0-9.]+) ms in all")
R_API = re.compile(r"^window: Graphics API (.+)$")
R_VIDEO = re.compile(r"^video: (.* preset: .*)$")
R_DISPLAY = re.compile(r"^window: display refresh: ([\d.]+) Hz, (\d+x\d+)")
R_RHI_GPU = re.compile(r"^(rhi_\w+): (.+?) \(((?:Vulkan|Direct3D|OpenGL|Metal)[^;]*); device ")
R_HEART = re.compile(r"^ico_pc: heartbeat ([\d.]+) s \|(?: vsync \d+, tick \d+, stage (-?\d+))?")
R_PRESENTS = re.compile(r"^window: (\d+) presents, (\d+) movie presents and (\d+) game frames .*? "
                        r"in ([\d.]+) s: ([\d.]+) presented fps, ([\d.]+) game fps; (\d+) vsyncs "
                        r"\(([\d.]+) Hz simulated\)")
R_FRAMERATE = re.compile(r"; framerate ([^\s,;]+), present ([^\s,;(]+)")
R_PRES_DISPLAY = re.compile(r"display ([\d.]+) Hz")
R_SCENE_LINE = re.compile(r"^window: perf scene: (.*?), (\d+) pictures \((\d+) keep frames\): "
                          r"([\d.]+) of ([\d.]+) fps \(the game ([\d.]+) of ([\d.]+)\), ([^;]+)")
R_SCENE_GPU = re.compile(r"the GPU's work ([\d.]+) ms a picture")
R_SCENE_CPU = re.compile(r"the render thread's own CPU ([\d.]+) ms")
R_SCENE_ALLOW = re.compile(r"; rate: shown [\d.]+ a second, the pictures' times allow ([\d.]+) ")
R_WHERE_HEAD = re.compile(r"^window: where: (.*?): limit ")
R_WHERE_CPU = re.compile(r"^window: where: CPU a picture: render thread ([\d.]+) ms")
R_WHERE_GPU = re.compile(r"^window: where: GPU a picture ([\d.]+) ms \(work ([\d.]+) ms\)")
R_RANKED = re.compile(r"^window: perf ranked: (.*?): ([\d.]+) of ([\d.]+) fps \(the game ([\d.]+) "
                      r"of ([\d.]+)\), ")
R_REPLAYS = re.compile(r"^window: (\d+) replays: CPU ([\d.]+) ms \(max ([\d.]+)\): (.*)$")
R_REPL_GPU = re.compile(r"; GPU ([\d.]+) ms \(max ([\d.]+)\)")
R_INFORCE = re.compile(r"of the ([\d.]+) a second in force")
# the presents line's allowance part (pace_budget_block_text): the in-betweens it refused, and
# while paced the balance's halvings and the steps late by the pacer's wake alone (on time);
# "climbs refused" in older logs
R_BUDGET_REFUSED = re.compile(r", (\d+) refused, \d+ drops, \d+ climbs(?:, climbs refused \d+|, probes held \d+, failed \d+)?[;)]")
R_BUDGET_HALVED = re.compile(r"; the balance halved by (\d+) steps late, (\d+) steps past their "
                             r"due time by the wake alone \(at most ([\d.]+) ms\)"
                             r"(?:, the wake allowance ([\d.]+) ms \(([^()]*)\))?\)")
# the step rule's line: the idle asks not idle by the step's deadline (none asked)
R_NOT_IDLE = re.compile(r"; (\d+) not idle by the step's deadline, none asked\)")
R_PERSEC = re.compile(r"^window: per second \(")
R_STALL_PRESENT = re.compile(r"^window: stall: a present of ([\d.]+) ms")
R_STALL_PIECE = re.compile(r"^window: stall: (.+?) (\d+x\d+) ([\d.]+) ms against the block's "
                           r"median ([\d.]+) ms")
R_STALL_CLASSES = re.compile(r"^window: stalls by what coincided: (\d+) in the block, (\d+) of "
                             r"them hangs .*?by class: (.*)$")
R_SPLIT_STAGE = re.compile(r"^window: VU pre-pass: the record of (\d+) of (\d+) replays ended before "
                           r"the one before ended \(its end stamped at the compute stage"
                           r"(?:, by ([\d.]+) ms on average where it did)?")
R_SPLIT_SHADOW = re.compile(r"^window: shadow levels a picture \((\d+) timed replays, (\d+) with the "
                            r"levels; [^)]*\): SHADOW0 step ([\d.]+) ms, tent ([\d.]+) ms; SHADOW1 "
                            r"step ([\d.]+) ms, tent ([\d.]+) ms; SHADOW2 step ([\d.]+) ms, tent "
                            r"([\d.]+) ms; all ([\d.]+) ms in ([\d.]+) passes")
R_SPLIT_STORES = re.compile(r"^window: stores a picture by target \((\d+) timed replays; [^)]*\): (.*) "
                            r"\((\d+) of (\d+)(?: kept, more summed in the whole)?; all "
                            r"([\d.]+)/([\d.]+) MB\)$")
R_GAP = re.compile(r"^window: the gap in numbers \((\d+) pictures; .*?blocked until it in (\d+), by "
                   r"the first counter read that found it done in (\d+) .*?not seen in (\d+)\): "
                   r"recorded while the picture before was unfinished (\d+) \(of them (\d+) not "
                   r"yet handed to the GPU\), submitted while it was unfinished (\d+)"
                   r"(?: \(not known at (\d+) hand-overs, (\d+) records\))?; written while .*?: "
                   r"mesh ranges again (\d+) of (\d+) pictures \((\d+) of (\d+) KB\), textures "
                   r"in place (\d+) of (\d+) \((\d+) of (\d+) KB\), the VU record (\d+) of (\d+); "
                   r"from such a write's submission to that picture's end: (?:shortest ([\d.]+) "
                   r"ms, median ([\d.]+) ms \((\d+) writes, (\d+) of them against an end seen by "
                   r"a blocked wait\)|no such write)"
                   r"(?:[^;]*; mesh ranges written again in place while an earlier picture that "
                   r"may read them through the vertex stage was unfinished (\d+) of (\d+) "
                   r"pictures \((\d+) of (\d+) KB\))?")
R_GAP_UNKNOWN = re.compile(r"^window: the gap in numbers: not known \((\d+) pictures")
R_CRASH = re.compile(r"^ico_pc: CRASH: (\S+) \((0x[0-9a-fA-F]+)\) at (\S+)")
R_WHILE = re.compile(r"^ico_pc: while: (.*)$")
R_LASTSTEP = re.compile(r"^ico_pc: the last step: (.*)$")
R_WATCHDOG = re.compile(r"^ico_pc: WATCHDOG: (.*)$")
R_LOSS = re.compile(r"^(?:rhi_\w+: device lost|window: the graphics device was lost)")
R_EXIT_QUIT = re.compile(r"^ico_pc: exit: the quit came from (.*)$")
R_EXIT = re.compile(r"^ico_pc: exit: (.*)$")
R_APPIMAGE_END = re.compile(r"^ico_pc: the end: (the AppImage's files could not be read .*)$")
R_APPIMAGE = re.compile(r"^ico_pc: AppImage ")
R_APPIMAGE_NOTED = re.compile(r"^ico_pc: start: the AppImage's files (noted|not noted) for the exit")
R_SHUTDOWN = re.compile(r"^(window: performance profile \(the run's end|audio: SDL output closed|"
                        r"rd: submit thread: ended|rhi_\w+: pipeline cache (?:unchanged|written))")
R_PREV = re.compile(r"^ico_pc: the previous run: ([a-z][a-z -]*?): (.*)$")
R_PREV_ENDED = re.compile(r"^ico_pc: the previous run ended: (.*)$")
R_START_STEP = re.compile(r"^window: start: (.*)$")
ATTEMPTS = ("VU pre-pass", "VU index compaction", "VU zero-area cull", "discard-free twins",
            "fast pixel build", "one-pass blend", "A/B")
R_ATTEMPT = re.compile(r"^(?:rd|rhi_\w+): (" + "|".join(re.escape(a) for a in ATTEMPTS) +
                       r"): ((?:on|off|trying|every trial|the in-play judge)\b.*)$")
R_GAME = re.compile(r"^(game|gameplay): (.*)$")


def attempt_state(text):
    """the state words of an attempt line: up to the first '(', ';' or ':'"""
    m = re.match(r"([^(;:,]*)", text)
    s = m.group(1).strip().rstrip(",")
    return s or text[:40]


# --- one log ---------------------------------------------------------------------------


class Block:
    """one 10 s block: from a `window: N presents` line to the next"""

    def __init__(self, line_no, m, line, time_s, stage):
        self.line = line_no
        self.time = time_s
        self.hb_stage = stage
        self.presents = int(m.group(1))
        self.movie = int(m.group(2))
        self.seconds = fnum(m.group(4))
        self.shown = fnum(m.group(5))
        self.game_fps = fnum(m.group(6))
        self.vsync_hz = fnum(m.group(8))
        fm = R_FRAMERATE.search(line)
        self.framerate = fm.group(1) if fm else None
        self.present_mode = fm.group(2) if fm else None
        dm = R_PRES_DISPLAY.search(line[fm.end() if fm else 0:])
        self.display_hz = fnum(dm.group(1)) if dm else None
        rm = R_BUDGET_REFUSED.search(line)
        self.refused = int(rm.group(1)) if rm else None
        hm = R_BUDGET_HALVED.search(line)
        self.halved = int(hm.group(1)) if hm else None
        self.wake_only = int(hm.group(2)) if hm else None
        self.wake_max = fnum(hm.group(3)) if hm else None
        # the device's measured wake allowance and where it came from (a build before the
        # measure: none, the fixed 0.5 ms)
        self.wake_allow = fnum(hm.group(4)) if hm and hm.group(4) else None
        self.wake_from = hm.group(5) if hm and hm.group(5) else None
        self.not_idle = None  # the step rule line's
        self.scene = None  # (stage, kind, name)
        self.target = None
        self.game_rate = None
        self.scene_gpu = None
        self.scene_cpu = None
        self.scene_allow = None  # the perf scene line's rate clause: what the times allow
        self.where_cpu = None
        self.where_gpu = None
        self.repl_cpu = None
        self.repl_gpu = None
        self.in_force = None
        self.secs = []  # (stage or None, gpu, tris, longest)
        self.split_stage = None  # (before, of, ms on average where it did or None)
        self.split_shadow = None  # (timed, with levels, [step, tent] x 3, all ms, passes)
        self.split_stores = None  # (timed, [(name, colour, depth)], all colour, all depth)
        self.gap = None  # the gap in numbers: R_GAP's groups, or "unknown" with its pictures

    def stage_key(self):
        if self.scene:
            st, kind, name, _ = self.scene
            return st, kind, name
        return self.hb_stage, None, ""

    def rate_in_force(self):
        if self.in_force:
            return self.in_force, "in force"
        if self.framerate and re.match(r"^\d+(\.\d+)?$", self.framerate):
            v = float(self.framerate)
            if self.display_hz:
                v = min(v, self.display_hz)
            return v, "framerate"
        if self.framerate == "original" and self.game_rate:
            return self.game_rate, "the game's rate"
        if self.target:
            return self.target, "target"
        if self.display_hz:
            return self.display_hz, "display"
        return None, None

    def g_c(self):
        g, gs = (self.scene_gpu, "work") if self.scene_gpu is not None else (
            (self.where_gpu, "where") if self.where_gpu is not None else (self.repl_gpu, "span"))
        c, cs = (self.scene_cpu, "own") if self.scene_cpu is not None else (
            (self.where_cpu, "where") if self.where_cpu is not None else (self.repl_cpu, "replays"))
        return g, gs, c, cs


# OpenGL's compile lines (port/rhi/gl/gl_compile.c), section 14; the first that matches
R_GLC = [
    ("thread", re.compile(r"shaders: (?:compiled on a thread of their own|no compile thread)")),
    ("hold", re.compile(r"ICO_GL_COMPILE_TEST_HOLD")),
    ("compiled", re.compile(r"shader (\S+): compiled in ([\d.]+) s(?:; the compile thread's CPU "
                            r"([\d.]+) s)?(?:; start-up shader (\d+))?")),
    ("compiling", re.compile(r"shader (\S+): compiling for ([\d.]+) s")),
    ("noprogress", re.compile(r"shader (\S+): (?:no progress for|the graphics driver has "
                              r"compiled it for)")),
    ("returned", re.compile(r"the abandoned compile of (\S+) returned after ([\d.]+) s")),
    ("ended", re.compile(r"(?:the compile thread|the after-the-start compile thread) left in the "
                         r"compile of (\S+) has ended")),
    ("waited", re.compile(r"shader (\S+): a pipeline waited ([\d.]+) s for its compile after "
                          r"the start")),
    ("later", re.compile(r"shaders after the start: ")),
    ("summary", re.compile(r"shaders: \d+ compiled in ")),
]


class Log:
    def __init__(self, name, text):
        self.name = name
        self.lines = 0
        self.version = None
        self.commit = None
        self.started = None
        self.summary = None
        self.platform = None
        self.gpu = None
        self.gpu_api = None
        self.device = None
        self.api = None
        self.video = None
        self.window_mode = None
        self.display = None
        self.disc = None
        self.disc_how = None
        self.game_rate = None
        self.vsync_hz = None
        self.appimage = False
        self.appimage_noted = None
        self.blocks = []
        self.stalls_present = []
        self.stalls_piece = {}
        self.stall_classes = {}
        self.stall_blocks = 0
        self.stall_total = 0
        self.stall_hangs = 0
        self.attempts = {}  # name -> (state, line)
        self.self_test_open = {}  # name -> line of its `trying`
        self.start_step = None
        self.heart = None  # (time, stage, line)
        self.crash = None
        self.crash_while = None
        self.crash_step = None
        self.crash_after_end = None
        self.watchdog = None
        self.loss = None  # (line, snapshot)
        self.exit = None
        self.quit = None
        self.appimage_end = None
        self.shutdown_first = None
        self.prev = {}
        self.prev_ended = None
        self.prev_attempts = []
        self.game = {}
        self.game_n = 0
        self.persec_lines = 0
        self.bench = []  # (line, text) of the `window: bench: ` lines
        self.diag = []  # (line, text) of the `window: diag179: ` lines (issue 179's test build)
        # the renderer's units (section 13): the device table's line, dual-source blending,
        # each unit's last start-up verdict before the first 10 s block, its 10 s lines, the
        # VU line's one-pass clause, the two-pass draws a picture, the start-up checks' time
        self.u_table = None
        self.u_dual = None
        self.u_verdict = {}  # unit -> (line, text)
        self.u_ten = {}  # unit -> [blocks, (line, text) of the last]
        self.u_onepass = []  # (line, clause)
        self.u_twopass = []  # draws drawn twice a picture, per block
        self.u_checks = None  # (line, ms in all)
        self.u_native_round = None  # (line, text): the native draw's measured blend rounding
        self.u_native_bounds = None  # (line, text): its classes, bounds held, the GS verdict
        self.u_in_play = False
        # OpenGL's shader compiles (section 14): (line, kind, text) of the `rhi_gl: ` lines
        # gl_compile.c writes about them
        self.glc = []
        self.breaks = []  # (line, all a picture, {reason: [n, MB, names]}) per costs line
        self._parse(text)

    def _snapshot(self):
        return {
            "attempts": dict(self.attempts),
            "open": dict(self.self_test_open),
            "start_step": self.start_step,
            "heart": self.heart,
        }

    def _parse(self, text):
        cur = None
        for n, line in enumerate(text.splitlines(), 1):
            self.lines = n
            line = line.rstrip("\r")
            if not line:
                continue
            c0 = line[0]
            if c0 in "rw":
                self._unit(n, line)
            if c0 == "r" and line.startswith("rhi_gl: "):
                self._glc(n, line)
            if c0 == "w" and line.startswith("window: bench: "):
                self.bench.append((n, line[len("window: bench: "):]))
                continue
            if c0 == "w" and line.startswith("window: flicker watch"):
                # the flicker watch's lines (window_live.c): read with the bench's
                self.bench.append((n, line[len("window: "):]))
                continue
            if c0 == "w" and line.startswith("window: diag179: "):
                self.diag.append((n, line[len("window: diag179: "):]))
                continue
            if c0 == "w":
                cur = self._window(n, line, cur)
            elif c0 == "i":
                self._ico(n, line)
            elif c0 == "r":
                self._rd(n, line)
            elif c0 == "v":
                m = R_VIDEO.match(line)
                if m and self.video is None:
                    self.video = m.group(1)
            elif c0 == "a":
                m = R_SHUTDOWN.match(line)
                if m and self.shutdown_first is None:
                    self.shutdown_first = (n, m.group(1))
            elif c0 == "g":
                m = R_GAME.match(line)
                if m:
                    self.game_n += 1
                    kind = m.group(1) + ": " + m.group(2).split(":", 1)[0][:48]
                    e = self.game.setdefault(kind, [0, []])
                    e[0] += 1
                    e[1].append((n, line))
                    if len(e[1]) > 8:
                        del e[1][0]
        if cur is not None:
            self._close(cur)

    def _glc(self, n, line):
        """an OpenGL compile line section 14 reads"""
        t = line[len("rhi_gl: "):]
        for kind, rx in R_GLC:
            m = rx.match(t)
            if m:
                self.glc.append((n, kind, t, m))
                return

    def _unit(self, n, line):
        """a line section 13 reads (it is read by the others too)"""
        if line.startswith("rhi_vk: "):
            if self.u_table is None and line.startswith("rhi_vk: device table: ") and \
                    "of the table's" in line:
                self.u_table = (n, line[len("rhi_vk: device table: "):])
            elif line.startswith("rhi_vk: no dualSrcBlend"):
                self.u_dual = (n, "no (%s)" % line[len("rhi_vk: "):])
            return
        if line.startswith("window: logging: "):
            self.u_in_play = True
            return
        m = R_UNIT_TEN.match(line) or R_NATIVE_TEN.match(line)
        if m:
            e = self.u_ten.setdefault(m.group(1), [0, None])
            e[0] += 1
            e[1] = (n, m.group(2))
            return
        if line.startswith("window: VU: "):
            m = R_UNIT_ONEPASS.search(line)
            if m:
                self.u_onepass.append((n, m.group(1)))
            return
        if line.startswith("window: costs a picture: "):
            m = R_UNIT_TWOPASS.search(line)
            if m:
                self.u_twopass.append(float(m.group(1)))
            b = parse_breaks(line)
            if b is not None:
                self.breaks.append((n, b[0], b[1]))
            return
        if line.startswith("rd: start-up checks: their times"):
            m = R_UNIT_CHECKS.search(line)
            if m and self.u_checks is None:
                self.u_checks = (n, float(m.group(1)))
            return
        if self.u_in_play:
            return
        m = R_NATIVE_BOUNDS.match(line)
        if m:
            self.u_native_bounds = (n, m.group(1))
            return
        m = R_NATIVE_ROUND.match(line)
        if m:
            self.u_native_round = (n, m.group(1))
            return
        m = R_UNIT_VERDICT.match(line)
        if m and not R_NATIVE_PART.match(line):
            states = list(R_UNIT_STATE.finditer(m.group(2)))
            if states:  # the verdict from its last state word on
                self.u_verdict[m.group(1)] = (n, m.group(2)[states[-1].start(2):])

    def _close(self, b):
        b.game_rate = b.game_rate or self.game_rate
        self.blocks.append(b)

    def _window(self, n, line, cur):
        m = R_PRESENTS.match(line)
        if m:
            if cur is not None:
                self._close(cur)
            self.shutdown_first = None  # a block after it: the run went on
            t, st = (self.heart[0], self.heart[1]) if self.heart else (None, None)
            b = Block(n, m, line, t, st)
            if self.vsync_hz is None:
                self.vsync_hz = b.vsync_hz
            return b
        if line.startswith("window: perf scene: "):
            m = R_SCENE_LINE.match(line)
            if m and cur is not None:
                cur.scene = parse_scene(m.group(1))
                cur.target = fnum(m.group(5))
                cur.game_rate = fnum(m.group(7))
                if self.game_rate is None:
                    self.game_rate = cur.game_rate
                g = R_SCENE_GPU.search(line)
                c = R_SCENE_CPU.search(line)
                cur.scene_gpu = fnum(g.group(1)) if g else None
                cur.scene_cpu = fnum(c.group(1)) if c else None
                a = R_SCENE_ALLOW.search(line)
                cur.scene_allow = fnum(a.group(1)) if a else None
            return cur
        if line.startswith("window: perf ranked: "):
            m = R_RANKED.match(line)
            if m and cur is not None and cur.scene is None:
                cur.scene = parse_scene(m.group(1))
                cur.target = fnum(m.group(3))
                cur.game_rate = fnum(m.group(5))
            if m and self.game_rate is None:
                self.game_rate = fnum(m.group(5))
            return cur
        if line.startswith("window: where: "):
            if cur is not None:
                m = R_WHERE_HEAD.match(line)
                if m and cur.scene is None:
                    cur.scene = parse_scene(m.group(1))
                m = R_WHERE_CPU.match(line)
                if m:
                    cur.where_cpu = fnum(m.group(1))
                m = R_WHERE_GPU.match(line)
                if m:
                    cur.where_gpu = fnum(m.group(2))
            return cur
        m = R_REPLAYS.match(line)
        if m:
            if cur is not None:
                rest = m.group(4)
                mean = rest.split("; longest:", 1)[0]
                w = re.search(r"\bwait ([\d.]+)", mean)
                p = re.search(r"\bpresent ([\d.]+)", mean)
                cpu = fnum(m.group(2))
                if cpu is not None:
                    cpu -= (fnum(w.group(1)) if w else 0.0) + (fnum(p.group(1)) if p else 0.0)
                    cur.repl_cpu = max(cpu, 0.0)
                g = R_REPL_GPU.search(rest)
                cur.repl_gpu = fnum(g.group(1)) if g else None
            return cur
        if R_PERSEC.match(line):
            self.persec_lines += 1
            if cur is not None:
                self._persec(line, cur)
            return cur
        if line.startswith("window: step rule: "):
            m = R_NOT_IDLE.search(line)
            if m and cur is not None:
                cur.not_idle = int(m.group(1))
            return cur
        if line.startswith("window: worst second of the block"):
            m = R_INFORCE.search(line)
            if m and cur is not None:
                cur.in_force = fnum(m.group(1))
            return cur
        if line.startswith("window: stall"):
            self._stall(line)
            return cur
        if line.startswith("window: the gap in numbers"):
            if cur is not None:
                m = R_GAP.match(line)
                u = R_GAP_UNKNOWN.match(line)
                cur.gap = m.groups() if m else (("unknown", u.group(1)) if u else None)
            return cur
        if (line.startswith("window: VU pre-pass: the record of ") or
                line.startswith("window: shadow levels a picture ") or
                line.startswith("window: stores a picture by target ")):
            if cur is not None:
                self._split(line, cur)
            return cur
        m = R_START_STEP.match(line)
        if m:
            self.start_step = (n, m.group(1))
            return cur
        if line.startswith("window: device: ") and self.device is None:
            self.device = line[len("window: device: "):]
        elif line.startswith("window: Graphics API ") and self.api is None:
            self.api = line[len("window: Graphics API "):]
        elif line.startswith("window: display refresh: ") and self.display is None:
            m = R_DISPLAY.match(line)
            if m:
                self.display = "%s Hz, %s" % (m.group(1), m.group(2))
        elif R_LOSS.match(line):
            self._lost(n)
        elif R_SHUTDOWN.match(line) and self.shutdown_first is None:
            self.shutdown_first = (n, R_SHUTDOWN.match(line).group(1))
        return cur

    def _split(self, line, b):
        m = R_SPLIT_STAGE.match(line)
        if m:
            b.split_stage = (int(m.group(1)), int(m.group(2)),
                             fnum(m.group(3)) if m.group(3) else None)
            return
        m = R_SPLIT_SHADOW.match(line)
        if m:
            v = [fnum(m.group(i)) for i in range(3, 9)]
            b.split_shadow = (int(m.group(1)), int(m.group(2)), v, fnum(m.group(9)),
                              fnum(m.group(10)))
            return
        m = R_SPLIT_STORES.match(line)
        if m:
            ents = []
            for e in m.group(2).split(", "):
                name, sep, cd = e.rpartition(" ")
                c, sep2, d = cd.partition("/")
                if sep and sep2 and fnum(c) is not None and fnum(d) is not None:
                    ents.append((name, fnum(c), fnum(d)))
            b.split_stores = (int(m.group(1)), ents, fnum(m.group(5)), fnum(m.group(6)))

    def _persec(self, line, b):
        i = line.find("):", len("window: per second ("))
        if i < 0:
            return
        body = line[i + 2:].split("; ", 1)[0]
        for seg in body.split(" | "):
            seg = seg.strip()
            st, sep, vals = seg.partition(":")
            if not sep:
                continue
            stage = int(st) if re.match(r"^-?\d+$", st) else None
            for e in vals.split():
                f = e.split("/")
                if len(f) != 5:
                    continue
                b.secs.append((stage, fnum(f[0]) if f[0] != "-" else None, tris_num(f[1]),
                               fnum(f[4]) if f[4] != "-" else None))

    def _stall(self, line):
        m = R_STALL_PRESENT.match(line)
        if m:
            self.stalls_present.append(fnum(m.group(1)))
            return
        m = R_STALL_PIECE.match(line)
        if m:
            e = self.stalls_piece.setdefault(m.group(1), [])
            e.append((fnum(m.group(3)), fnum(m.group(4))))
            return
        m = R_STALL_CLASSES.match(line)
        if m:
            self.stall_blocks += 1
            self.stall_total += int(m.group(1))
            self.stall_hangs += int(m.group(2))
            for item in m.group(3).split(";", 1)[0].split(", "):
                mm = re.match(r"^(.*?) (\d+)$", item.strip())
                if mm:
                    self.stall_classes[mm.group(1)] = (self.stall_classes.get(mm.group(1), 0) +
                                                       int(mm.group(2)))

    def _lost(self, n):
        if self.loss is None:
            self.loss = (n, self._snapshot())

    def _ico(self, n, line):
        if line.startswith("ico_pc: heartbeat "):
            m = R_HEART.match(line)
            if m:
                self.heart = (fnum(m.group(1)), int(m.group(2)) if m.group(2) else None, n)
            return
        if line.startswith("ico_pc: the previous run"):
            m = R_PREV.match(line)
            if m:
                k = m.group(1)
                if k in ATTEMPT_PREV_KEYS:
                    self.prev_attempts.append((k, m.group(2)))
                else:
                    self.prev.setdefault(k, m.group(2))
                return
            m = R_PREV_ENDED.match(line)
            if m and self.prev_ended is None:
                self.prev_ended = m.group(1)
            return
        m = R_VERSION.match(line)
        if m and self.version is None:
            self.version, self.commit = m.group(1), m.group(2)
            return
        m = R_STARTED.match(line)
        if m and self.started is None:
            self.started = m.group(1)
            return
        if line.startswith("ico_pc: summary: ") and self.summary is None:
            self._summary(line[len("ico_pc: summary: "):])
            return
        m = R_PLAYING.match(line)
        if m:
            self.disc, self.disc_how = (m.group(1), m.group(2)), "playing"
            return
        m = R_DISC.match(line)
        if m and self.disc is None:
            self.disc, self.disc_how = (m.group(1), m.group(2)), "disc"
            return
        m = R_CRASH.match(line)
        if m and self.crash is None:
            self.crash = (n, m.group(1), m.group(2), m.group(3), self._snapshot())
            self.crash_after_end = self.shutdown_first or (self.exit and (self.exit[0], "ico_pc: exit"))
            return
        m = R_WHILE.match(line)
        if m and self.crash is not None and self.crash_while is None:
            self.crash_while = m.group(1)
            return
        m = R_LASTSTEP.match(line)
        if m and self.crash is not None and self.crash_step is None:
            self.crash_step = m.group(1)
            return
        m = R_WATCHDOG.match(line)
        if m and self.watchdog is None:
            self.watchdog = (n, m.group(1), self._snapshot())
            return
        m = R_APPIMAGE_END.match(line)
        if m:
            self.appimage_end = (n, m.group(1))
            return
        m = R_EXIT_QUIT.match(line)
        if m:
            self.quit = (n, m.group(1))
            return
        m = R_EXIT.match(line)
        if m and self.exit is None:
            self.exit = (n, m.group(1))
            return
        if R_APPIMAGE.match(line):
            self.appimage = True
            return
        m = R_APPIMAGE_NOTED.match(line)
        if m:
            self.appimage = True
            self.appimage_noted = m.group(1)

    def _rd(self, n, line):
        m = R_ATTEMPT.match(line)
        if m:
            name, text = m.group(1), m.group(2)
            state = attempt_state(text)
            self.attempts[name] = (state, n)
            if state.startswith("trying"):
                self.self_test_open[name] = n
            else:
                self.self_test_open.pop(name, None)
            return
        if R_LOSS.match(line):
            self._lost(n)
            return
        m = R_SHUTDOWN.match(line)
        if m and self.shutdown_first is None:
            self.shutdown_first = (n, m.group(1))
            return
        if self.gpu is None:
            m = R_RHI_GPU.match(line)
            if m:
                rest = line[m.end():]
                body, _ = paren_body("(" + rest, 0)
                drv = re.search(r"driver (.*)$", body)
                self.gpu = m.group(2) + ((" (driver " + drv.group(1) + ")") if drv else "")
                self.gpu_api = m.group(3)

    def _summary(self, s):
        self.summary = s
        parts = []
        i = 0
        # fields split on '; ' outside parentheses
        depth, start = 0, 0
        while i < len(s):
            ch = s[i]
            if ch == "(":
                depth += 1
            elif ch == ")":
                depth -= 1
            elif ch == ";" and depth == 0:
                parts.append(s[start:i].strip())
                start = i + 1
            i += 1
        parts.append(s[start:].strip())
        if len(parts) > 1:
            self.platform = parts[1]
        for k, p in enumerate(parts):
            if p.startswith("GPU ") and self.gpu is None:
                self.gpu = p[4:]
            if p.startswith("window mode "):
                self.window_mode = p[len("window mode "):]
            if k == 3 and self.api is None:
                self.api = p
            if k == 4 and self.video is None:
                self.video = p


ATTEMPT_PREV_KEYS = ("zero-area cull", "discard-free twins", "fast pixel build", "one-pass blend",
                     "VU index compaction", "index compaction", "submit ahead")


# --- the sections --------------------------------------------------------------------

DISC_WORDS = {
    "pal": "SCES-50760", "europe": "SCES-50760", "european": "SCES-50760", "eu": "SCES-50760",
    "ntsc": "SCUS-97113", "ntsc-u": "SCUS-97113", "usa": "SCUS-97113", "us": "SCUS-97113",
    "north american": "SCUS-97113", "america": "SCUS-97113",
    "jpn": "SCPS-11003", "japan": "SCPS-11003", "japanese": "SCPS-11003", "ntsc-j": "SCPS-11003",
    "kor": "SCPS-56001", "korea": "SCPS-56001", "korean": "SCPS-56001",
    "cn": "SCPS-55001", "asia": "SCPS-55001", "asian": "SCPS-55001", "chinese": "SCPS-55001",
    "chn": "SCCS-40005", "china": "SCCS-40005", "mainland chinese": "SCCS-40005",
    "jun26": "SCUS-97158", "demo": "SCUS-97158", "aug6": "PROTO-20010806",
    "preview": "PROTO-20010806",
}
PLATFORM_WORDS = {
    "windows": ["windows"], "win": ["windows"], "linux": ["linux"], "macos": ["macos"],
    "mac": ["macos"], "android": ["android"], "ios": ["ios"],
    "steam deck": ["linux", "@deck"], "deck": ["linux", "@deck"], "steamdeck": ["linux", "@deck"],
}
DECK_GPU = ("vangogh", "custom gpu 0932", "custom gpu 0405", "sephiroth")


def form_checks(logs, args, out):
    claims = []
    if args.form_disc:
        claims.append(("disc", args.form_disc))
    if args.form_version:
        claims.append(("version", args.form_version))
    if args.form_platform:
        claims.append(("platform", args.form_platform))
    if args.form_gpu:
        claims.append(("GPU", args.form_gpu))
    if not claims:
        out.append("the form's claims: none given (--form-disc, --form-version, --form-platform, "
                   "--form-gpu)")
        return
    for what, claim in claims:
        for lg in logs:
            res = check_claim(what, claim, lg)
            if res is None:
                out.append("form %s %r against %s: the log does not say" % (what, claim, lg.name))
            elif res[0]:
                out.append("form %s %r against %s: agrees (%s)" % (what, claim, lg.name, res[1]))
            else:
                out.append("MISMATCH: the form says %s %r, %s says %s" % (what, claim, lg.name,
                                                                         res[1]))


def check_claim(what, claim, lg):
    c = claim.strip().lower()
    if what == "disc":
        if lg.disc is None:
            return None
        serial = DISC_WORDS.get(c, claim.strip().upper())
        said = "disc %s (%s)" % lg.disc
        return lg.disc[0].upper() == serial, said
    if what == "version":
        if lg.version is None:
            return None
        v = c if c.startswith("v") else "v" + c
        return lg.version.lower() == v, "version " + lg.version
    if what == "platform":
        text = " ".join(x for x in (lg.platform, lg.device) if x)
        if not text:
            return None
        want = PLATFORM_WORDS.get(c, [c])
        hay = text.lower()
        gpu = (lg.gpu or "").lower()
        ok = True
        for w in want:
            if w == "@deck":
                ok = ok and any(d in gpu for d in DECK_GPU)
            else:
                ok = ok and w in hay
        return ok, "platform %s%s" % (text, (", GPU " + lg.gpu) if "@deck" in want and lg.gpu else "")
    if what == "GPU":
        if lg.gpu is None:
            return None
        toks = re.findall(r"[a-z0-9]+", c)
        g = lg.gpu.lower()
        return all(t in g for t in toks), "GPU " + lg.gpu
    return None


def section_identity(r, logs, args):
    out = ["== 1. identity"]
    if not logs:
        out.append("not found: no log in the input (looked for ico-pc.log, ico-pc-previous.log, "
                   "*.log)")
    for lg in logs:
        out.append("%s (%d lines):" % (lg.name, lg.lines))
        out.append("  version: %s" % ((lg.version + (" (commit %s)" % lg.commit if lg.commit else ""))
                                      if lg.version else "not found (no `ico_pc: version` line)"))
        out.append("  started: %s" % (lg.started or "not found"))
        plat = lg.platform or ("Android" if lg.device and lg.device.startswith("Android") else None)
        out.append("  platform: %s%s%s" % (plat or "not found (no `ico_pc: summary:` line)",
                                            ("; device " + lg.device) if lg.device else "",
                                            "; an AppImage" if lg.appimage else ""))
        out.append("  GPU: %s" % (lg.gpu or "not found (no summary or rhi device line)"))
        out.append("  disc: %s" % (("%s (%s), the `%s` line" % (lg.disc[0], lg.disc[1], lg.disc_how))
                                   if lg.disc else "not found (no `ico_pc: playing` or "
                                   "`ico_pc: disc` line: the run ended before the disc was read?)"))
        # no perf line: the median of the blocks' simulated vsync, not the first block's (a
        # block with resyncs reads low, and the first is often one)
        hz = sorted(b.vsync_hz for b in lg.blocks if b.vsync_hz)
        rate = ("the game's rate %s a second (the perf lines)" % f1(lg.game_rate)) if lg.game_rate \
            else ("vsync %s Hz simulated (the median of %d 10 s blocks' presents lines)"
                  % (f1(hz[(len(hz) - 1) // 2]), len(hz)) if hz
                  else "not found (no 10 s block)")
        out.append("  tick rate: %s" % rate)
        out.append("  API: %s" % (lg.api or "not found"))
        out.append("  video: %s" % (lg.video or "not found (no `video: ... preset:` line, no summary)"))
        extra = []
        if lg.window_mode:
            extra.append("window mode " + lg.window_mode)
        if lg.display:
            extra.append("display " + lg.display)
        modes = sorted({b.present_mode for b in lg.blocks if b.present_mode})
        rates = sorted({b.framerate for b in lg.blocks if b.framerate})
        if rates:
            extra.append("framerate " + ", ".join(rates))
        if modes:
            extra.append("present " + ", ".join(modes))
        if extra:
            out.append("  display: " + "; ".join(extra))
    rep = r.files.get("report.txt")
    if rep:
        for line in rep.splitlines()[:12]:
            if line.startswith(("what ended the run:", "disc:", "written ")):
                out.append("report.txt: " + short(line, 200))
    form_checks(logs, args, out)
    return out


def describe_attempts(snap):
    if not snap or not snap["attempts"]:
        return "none logged"
    items = sorted(snap["attempts"].items(), key=lambda kv: kv[1][1])
    return "; ".join("%s %s (line %d)" % (k, v[0], v[1]) for k, v in items)


def end_of(lg):
    """(the end's words, its detail lines) from the log's own lines"""
    det = []
    if lg.appimage_end:
        n, t = lg.appimage_end
        det.append("the AppImage's end (line %d): %s" % (n, short(t, 220)))
        if lg.quit:
            det.append("the quit (line %d): %s" % lg.quit)
        return "closed: the AppImage's files could not be read at the very end (not a crash)", det
    if lg.crash:
        n, sig, code, at, snap = lg.crash
        where = []
        if lg.crash_after_end:
            where.append("at exit: after the run's end began (line %d: `%s`)" % lg.crash_after_end)
        elif lg.heart and lg.heart[1] is not None:
            where.append("in the run: the last heartbeat at %s s, stage %d" % (f1(lg.heart[0]),
                                                                              lg.heart[1]))
        det.extend(where)
        if lg.crash_while:
            det.append("while: " + short(lg.crash_while))
        if lg.crash_step:
            det.append("the last step: " + short(lg.crash_step))
        if lg.quit:
            det.append("the quit (line %d): %s" % lg.quit)
        elif lg.appimage and lg.crash_after_end:
            det.append("the quit's kind: not logged by this version (no `ico_pc: exit: the quit "
                       "came from` line)")
        det.append("attempts then: " + describe_attempts(snap))
        return "crash: %s (%s) at %s (line %d)" % (sig, code, at, n), det
    if lg.watchdog:
        n, why, snap = lg.watchdog
        det.append("attempts then: " + describe_attempts(snap))
        return "the watchdog (line %d): %s" % (n, short(why)), det
    if lg.loss:
        n, snap = lg.loss
        running = []
        for name, at in sorted(snap["open"].items(), key=lambda kv: kv[1]):
            running.append("the start-up self-test of the %s (`%s` at line %d, no verdict before "
                           "the loss)" % (name, snap["attempts"][name][0], at))
        det.append("running then: " + ("; ".join(running) if running else
                                        "no attempt's self-test was open"))
        if snap["start_step"]:
            det.append("the window's last start step (line %d): %s" % (snap["start_step"][0],
                                                                       short(snap["start_step"][1])))
        if snap["heart"]:
            h = snap["heart"]
            det.append("the last heartbeat: %s s%s" % (f1(h[0]), (", stage %d" % h[1])
                                                         if h[1] is not None else ""))
        det.append("attempts then: " + describe_attempts(snap))
        return "device lost (line %d)" % n, det
    if lg.exit:
        det.append("attempts at the end: " + describe_attempts({"attempts": lg.attempts}))
        if lg.quit:
            det.append("the quit (line %d): %s" % lg.quit)
        return "clean: ico_pc: exit: %s (line %d)" % (lg.exit[1], lg.exit[0]), det
    det.append("attempts at the log's end: " + describe_attempts({"attempts": lg.attempts}))
    return ("no end in this log (still running when the report was made, or it ended without a "
            "word: see the other sources)"), det


def section_ends(r, logs):
    out = ["== 2. how each run ended"]
    if not logs:
        out.append("not found: no log")
        return out
    first = logs[0]
    if first.prev or first.prev_ended:
        out.append("the run before %s (its start lines):" % first.name)
        out.append("  version: %s" % first.prev.get("version", "not said"))
        out.append("  end: %s" % first.prev.get("end", "not said"))
        if first.prev.get("phase"):
            out.append("  phase: %s" % short(first.prev["phase"]))
        if first.prev_ended:
            out.append("  ended: %s" % short(first.prev_ended, 220))
    lastrun = {"ico-pc.log": "last-run.txt", "ico-pc-previous.log": "last-run-previous.txt"}
    for i, lg in enumerate(logs):
        words, det = end_of(lg)
        out.append("run %d of %d: %s (version %s, started %s)" % (i + 1, len(logs), lg.name,
                                                                  lg.version or "?",
                                                                  lg.started or "?"))
        out.append("  end (its own lines): " + words)
        for d in det:
            out.append("    " + d)
        lr = r.files.get(lastrun.get(lg.name, ""))
        if lr:
            f = last_run_fields(lr)
            agree = "" if f.get("version", "").split(" ")[0] == (lg.version or "") else \
                " (its version %s is not the log's)" % f.get("version", "?")
            out.append("  end (%s): %s%s" % (lastrun[lg.name], f.get("end", "not said"), agree))
            if f.get("phase"):
                out.append("    phase: %s" % short(f["phase"]))
        if i + 1 < len(logs):
            nxt = logs[i + 1]
            if nxt.prev.get("end"):
                agree = "" if nxt.prev.get("version", "").split(" ")[0] == (lg.version or "") else \
                    " (its version %s is not this log's)" % nxt.prev.get("version", "?")
                out.append("  end (%s's start lines): %s%s" % (nxt.name, nxt.prev["end"], agree))
            for k, v in nxt.prev_attempts:
                out.append("    the next start on its %s: %s" % (k, short(v)))
    marks = sorted(n for n in r.files if n.endswith("-mark.txt"))
    if marks:
        out.append("the attempts' mark files:")
        for n in marks:
            out.append("  %s: %s" % (n, short(r.files[n].strip().replace("\n", " | "))))
    if r.skipped:
        out.append("not read: %s" % ", ".join(sorted(r.skipped)))
    return out


def section_load(logs, bucket_k):
    out = ["== 3. time against load (the `window: per second` lines; seconds bucketed by the median "
           "VU triangles of a picture, %dk wide)" % bucket_k]
    width = bucket_k * 1000.0
    any_lines = False
    for lg in logs:
        if lg.persec_lines == 0:
            out.append("%s: not found: no `window: per second` lines" % lg.name)
            continue
        any_lines = True
        # stage -> kind for the seconds whose stage is not the block's scene
        last_kind = {}
        rows = {}  # kind -> list of (tris, gpu, over, longest, stage)
        untimed = 0
        for b in lg.blocks:
            bst, bkind, _ = b.stage_key()
            if bkind and bst is not None:
                last_kind[bst] = bkind
            rate, _ = b.rate_in_force()
            slot = 1000.0 / rate if rate else None
            for st, gpu, tris, longest in b.secs:
                if gpu is None or tris is None:
                    untimed += 1
                    continue
                kind = bkind if (st == bst and bkind) else last_kind.get(st, "?")
                over = None if slot is None else gpu > slot
                rows.setdefault(kind, []).append((tris, gpu, over, longest, st))
        n_all = sum(len(v) for v in rows.values())
        out.append("%s: %d timed seconds (%d without a timed picture or triangles)" % (
            lg.name, n_all, untimed))
        groups = [("every kind", [x for v in rows.values() for x in v])]
        for kind in sorted(rows, key=lambda k: -len(rows[k])):
            groups.append((kind, rows[kind]))
        for kind, vals in groups:
            if not vals:
                continue
            stages = sorted({v[4] for v in vals if v[4] is not None})
            out.append("  %s (%d seconds; stages %s):" % (kind, len(vals),
                                                         " ".join(str(s) for s in stages) or "?"))
            out.append("    %-12s %7s %24s %10s %12s" % ("triangles", "seconds",
                                                         "GPU span ms p25/med/p75",
                                                         "over slot", "longest ms"))
            buckets = {}
            for v in vals:
                buckets.setdefault(int(v[0] // width), []).append(v)
            for k in sorted(buckets):
                bv = buckets[k]
                q1, q2, q3 = quartiles([v[1] for v in bv])
                overs = [v[2] for v in bv if v[2] is not None]
                share = ("%d %%" % round(100.0 * sum(overs) / len(overs))) if overs else "-"
                lmax = max((v[3] for v in bv if v[3] is not None), default=None)
                out.append("    %-12s %7d %24s %10s %12s" % (
                    "%d-%dk" % (k * bucket_k, (k + 1) * bucket_k), len(bv),
                    "%s / %s / %s" % (f1(q1), f1(q2), f1(q3)), share,
                    "-" if lmax is None else "%.0f" % lmax))
    if not any_lines:
        out.append("(the per-second lines are in the logs of the releases that write them; an "
                   "older log has only the 10 s blocks: see the rate table)")
    return out


def block_rate(b):
    g, gs, c, cs = b.g_c()
    rate, rsrc = b.rate_in_force()
    lim = None
    m = max(x for x in (g, c) if x is not None) if (g is not None or c is not None) else None
    if m and m > 0:
        lim = 1000.0 / m
    exp = None
    if lim is not None:
        exp = min(lim, rate) if rate else lim
    marked = exp is not None and b.shown is not None and b.shown < 0.9 * exp
    return g, gs, c, cs, rate, rsrc, lim, exp, marked


def held_text(b):
    """the rules that held in-betweens in the block: the allowance's refusals, the idle asks not
    idle by the deadline, the balance's halvings and the steps late by the wake alone"""
    parts = []
    if b.refused is not None:
        parts.append("refused %d" % b.refused)
    if b.not_idle is not None:
        parts.append("not idle %d" % b.not_idle)
    if b.halved is not None:
        parts.append("halved %d" % b.halved)
        if b.wake_allow is not None:
            parts.append("wake %d (at most %s ms, allowance %s ms: %s)"
                         % (b.wake_only, b.wake_max, b.wake_allow, b.wake_from))
        else:
            parts.append("wake %d (at most %s ms)" % (b.wake_only, b.wake_max))
    return ", ".join(parts) if parts else "-"


def scene_text(b):
    st, kind, name = b.stage_key()
    s = ("stage %d" % st) if st is not None else "stage ?"
    if kind:
        s += " " + kind
    if name:
        s += " (%s)" % name
    if b.scene and b.scene[3]:
        s += " (keep frames)"
    return s


def section_rate(logs, all_blocks):
    out = ["== 4. rate per 10 s block (shown against min(rate in force, 1000 / max(G, C)); "
           "'<0.9' marks a block under 0.9 of it)"]
    for lg in logs:
        if not lg.blocks:
            out.append("%s: not found: no `window: N presents ... presented fps` lines" % lg.name)
            continue
        rows = []
        timed = 0
        for b in lg.blocks:
            g, gs, c, cs, rate, rsrc, lim, exp, marked = block_rate(b)
            if exp is not None:
                timed += 1
            rows.append((b, g, gs, c, cs, rate, rsrc, lim, exp, marked))
        nm = sum(1 for x in rows if x[9])
        out.append("%s: %d blocks, %d with a CPU or GPU time, %d marked" % (lg.name, len(rows),
                                                                           timed, nm))
        show = rows if all_blocks else [x for x in rows if x[9]]
        if not all_blocks:
            out.append("  (the marked blocks; --all-blocks prints every block)")
        if not show:
            continue
        out.append("  %-6s %8s %-34s %6s %13s %12s %12s %7s %7s %8s %4s %s" % (
            "line", "time s", "scene", "shown", "in force", "CPU ms", "GPU ms", "1/max", "expect",
            "short", "", "held"))
        for b, g, gs, c, cs, rate, rsrc, lim, exp, marked in show[:LIST_CAP]:
            out.append("  %-6d %8s %-34s %6s %13s %12s %12s %7s %7s %8s %4s %s" % (
                b.line, f1(b.time), short(scene_text(b), 34), f1(b.shown),
                ("%s %s" % (f1(rate), rsrc)) if rate else "-",
                ("%s %s" % (f1(c), cs)) if c is not None else "-",
                ("%s %s" % (f1(g), gs)) if g is not None else "-",
                f1(lim), f1(exp), f1(exp - b.shown) if exp is not None and b.shown is not None
                else "-", "<0.9" if marked else "", held_text(b)))
        if len(show) > LIST_CAP:
            out.append("  ... %d more not printed" % (len(show) - LIST_CAP))
    out.append("(CPU: 'own' the perf scene line's render thread's own CPU, 'where' the where: line's, "
               "'replays' the replays line's CPU less its waits and present calls; GPU: 'work' the "
               "perf scene line's GPU work, 'span' the replays line's GPU span; held: the present "
               "allowance's refusals, the idle asks not idle by the step's deadline, the balance's "
               "halvings by late steps and the steps late by the pacer's wake alone, taken as on "
               "time; '-' where the log has none of them)")
    return out


def section_stages(logs):
    out = ["== 5. the slowest stages (by their lowest block against the rate in force)"]
    for lg in logs:
        groups = {}
        for b in lg.blocks:
            if b.shown is None:
                continue
            groups.setdefault(scene_text(b), []).append(b)
        if not groups:
            out.append("%s: not found: no 10 s block" % lg.name)
            continue
        rows = []
        for key, bs in groups.items():
            rated = [(b.shown / b.rate_in_force()[0]) for b in bs if b.rate_in_force()[0]]
            low = min(b.shown for b in bs)
            ratio = min(rated) if rated else 1.0
            gs = [b.g_c()[0] for b in bs if b.g_c()[0] is not None]
            cs = [b.g_c()[2] for b in bs if b.g_c()[2] is not None]
            nmark = sum(1 for b in bs if block_rate(b)[8])
            rows.append((ratio, low, key, bs, gs, cs, nmark))
        rows.sort(key=lambda x: (x[0], x[1], x[2]))
        out.append("%s:" % lg.name)
        out.append("  %-40s %6s %8s %7s %9s %9s %7s" % ("scene", "blocks", "median", "lowest",
                                                         "GPU med", "CPU med", "marked"))
        for ratio, low, key, bs, gs, cs, nmark in rows[:10]:
            out.append("  %-40s %6d %8s %7s %9s %9s %7d" % (
                short(key, 40), len(bs), f1(statistics.median([b.shown for b in bs])), f1(low),
                f1(statistics.median(gs)) if gs else "-", f1(statistics.median(cs)) if cs else "-",
                nmark))
    return out


def section_stalls(logs):
    out = ["== 6. stalls by kind (the `window: stall:` lines)"]
    for lg in logs:
        if not lg.stalls_present and not lg.stalls_piece and not lg.stall_blocks:
            out.append("%s: not found: no `window: stall` lines" % lg.name)
            continue
        out.append("%s:" % lg.name)
        out.append("  %-28s %6s %10s %10s %14s" % ("kind", "count", "median ms", "longest ms",
                                                   "x its median"))
        rows = []
        if lg.stalls_present:
            v = [x for x in lg.stalls_present if x is not None]
            rows.append(("a present", len(v), statistics.median(v), max(v), None))
        for k, v in lg.stalls_piece.items():
            ms = [x[0] for x in v if x[0] is not None]
            ratio = [x[0] / x[1] for x in v if x[0] is not None and x[1]]
            rows.append((k, len(ms), statistics.median(ms), max(ms),
                         statistics.median(ratio) if ratio else None))
        rows.sort(key=lambda x: (-x[1], x[0]))
        for k, n, med, mx, ratio in rows[:20]:
            out.append("  %-28s %6d %10s %10s %14s" % (short(k, 28), n, f1(med), f1(mx),
                                                       f1(ratio) if ratio else "-"))
        if lg.stall_blocks:
            out.append("  the blocks' classes (%d blocks with a stall line, %d stalls, %d of them "
                       "hangs): %s" % (lg.stall_blocks, lg.stall_total, lg.stall_hangs,
                                      ", ".join("%s %d" % (k, v) for k, v in
                                                sorted(lg.stall_classes.items(),
                                                       key=lambda kv: -kv[1]) if v) or "none"))
    return out


def section_gameplay(logs):
    out = ["== 7. gameplay (the `game:` journal and the `gameplay:` values lines)"]
    for lg in logs:
        if not lg.game:
            out.append("%s: not found: no `game:` or `gameplay:` lines" % lg.name)
            continue
        out.append("%s: %d lines" % (lg.name, lg.game_n))
        for kind in sorted(lg.game, key=lambda k: (-lg.game[k][0], k)):
            n, last = lg.game[kind]
            out.append("  %s: %d" % (kind, n))
            for ln, text in last[-3:]:
                out.append("    line %d: %s" % (ln, short(text, 200)))
    return out


# --- 8. the per-picture table (port/platform/pic_log.h) ------------------------------------

PIC_HEAD = "# pictures:"
PIC_COLUMNS = "# columns: "
# the columns a slow picture is explained by: its queued time, its CPU parts (not the whole,
# not fence_ms, which is inside wait and readback), its GPU time
PIC_EXPLAIN = ("queued_ms", "interp_ms", "wait_ms", "acquire_ms", "upload_ms", "walk_ms",
               "bind_ms", "submit_ms", "present_ms", "readback_ms", "gpu_ms")
PIC_SHOWN = ("P", "K")  # the presented kinds
PIC_SLOW = 2.0  # slower than this many times its stage's median interval
PIC_SHARE = 0.25  # a column explains it when over its median by this share of the excess


def pic_num(s):
    """a table value: '-' not measured (None), '~' estimated (its number)"""
    if s is None or s == "-":
        return None
    return fnum(s[1:] if s.startswith("~") else s)


def parse_pictures(text):
    """the table's columns, rows (dicts by column, in the table's order), the lines that did
    not fit the columns, and its end line (None: cut)"""
    cols, rows, bad, end = None, [], 0, None
    for line in text.splitlines():
        if line.startswith(PIC_COLUMNS):
            cols = line[len(PIC_COLUMNS):].split()
        elif line.startswith("# end: "):
            end = line[2:]
        elif line.startswith("#") or not line.strip():
            continue
        else:
            f = line.split()
            if cols is None or len(f) != len(cols):
                bad += 1
                continue
            rows.append(dict(zip(cols, f)))
    return cols, rows, bad, end


def pic_stage(row):
    return "%s %s" % (row.get("stage", "-"), row.get("scene", "?"))


def pic_rank(v, q):
    """the nearest-rank percentile q (0-100) of the sorted list v"""
    k = max(1, int(-(-q * len(v) // 100)))
    return v[min(k, len(v)) - 1]


def pic_medians(rows):
    """per stage, each column's median over its presented pictures (None where none known)"""
    by = {}
    for r in rows:
        if r.get("kind") in PIC_SHOWN:
            by.setdefault(pic_stage(r), []).append(r)
    med = {}
    for st, rs in by.items():
        m = {}
        for c in PIC_EXPLAIN + ("interval_ms",):
            v = [x for x in (pic_num(r.get(c)) for r in rs) if x is not None]
            m[c] = statistics.median(v) if v else None
        med[st] = m
    return med


def explain_pictures(rows):
    """every presented picture slower than PIC_SLOW x its stage's median interval: (row, its
    stage, its interval, the median, the explanation's words), in the table's order"""
    med = pic_medians(rows)
    out = []
    holds = {}  # the H and L rows since the presented picture before: rule -> count
    for r in sorted(rows, key=lambda x: fnum(x.get("t_s")) or 0.0):
        kind = r.get("kind")
        if kind in ("H", "L"):
            holds[r.get("rule", "?")] = holds.get(r.get("rule", "?"), 0) + 1
            continue
        if kind not in PIC_SHOWN:
            continue
        before, holds = holds, {}
        st = pic_stage(r)
        m = med.get(st, {})
        iv, miv = pic_num(r.get("interval_ms")), m.get("interval_ms")
        if iv is None or not miv or iv <= PIC_SLOW * miv:
            continue
        best = None
        for c in PIC_EXPLAIN:
            v, mc = pic_num(r.get(c)), m.get(c)
            if v is None or mc is None:
                continue
            if best is None or v - mc > best[1]:
                best = (c, v - mc, v, mc)
        words = []
        if best is not None and best[1] > 0 and best[1] >= PIC_SHARE * (iv - miv):
            words.append("%s %.1f (its stage's median %.1f, +%.1f)" % (best[0], best[2], best[3],
                                                                       best[1]))
        if before:
            words.append("held: %s before it" % ", ".join(
                "%s x%d" % (k, v) for k, v in sorted(before.items(), key=lambda kv: (-kv[1],
                                                                                     kv[0]))))
        if not words:
            if best is None:
                words.append("no column measured")
            else:
                words.append("no column explains it (the most over its median: %s +%.1f)" % (
                    best[0], best[1]))
        out.append((r, st, iv, miv, "; ".join(words)))
    return out


# the game thread's 10 s line's submit part (rd_submit_queue.c rd__sq_hand_text)
R_HANDS = re.compile(r"the pictures on the GPU at each hand-over to it: 0 in (\d+), 1 in (\d+), "
                     r"2 in (\d+); (\d+) waited for the picture before's GPU end first, "
                     r"([\d.]+) ms on average(?:; (\d+) not known)?")


def hand_counts(text):
    """the 10 s lines' hand-overs to the GPU summed: blocks, [0, 1, 2, not known], waits,
    wait ms (not known: a read of the pictures before the backend could not answer)"""
    blocks, on, waits, wait_ms = 0, [0, 0, 0, 0], 0, 0.0
    for line in text.splitlines():
        if not line.startswith("window: game thread: "):
            continue
        m = R_HANDS.search(line)
        if not m:
            continue
        blocks += 1
        for i in range(3):
            on[i] += int(m.group(i + 1))
        on[3] += int(m.group(6) or 0)
        w = int(m.group(4))
        waits += w
        wait_ms += w * float(m.group(5))
    return blocks, on, waits, wait_ms


def section_pictures(r, logs):
    out = ["== 8. pictures (the per-picture table: pictures.txt; shown intervals per stage, the "
           "pictures on the GPU at each hand-over, the holds by rule, the slow pictures "
           "explained)"]
    for lg in logs:
        if r.files.get(lg.name, "").startswith(PIC_HEAD):
            continue  # a bare table, not a log
        blocks, on, waits, wait_ms = hand_counts(r.files.get(lg.name, ""))
        if not blocks:
            out.append("%s: not found: no hand-over counts in the 10 s lines (`the pictures on "
                       "the GPU at each hand-over to it`)" % lg.name)
            continue
        n = sum(on[:3])
        out.append("%s: the 10 s lines' hand-overs to the GPU (%d blocks): 0 in %d, 1 in %d, 2 in "
                   "%d; two or more in flight (1 or 2 before it) in %d of %d; %d waited for the "
                   "picture before's GPU end first, %s ms on average" % (
                       lg.name, blocks, on[0], on[1], on[2], on[1] + on[2], n, waits,
                       f1(wait_ms / waits) if waits else "-") +
                   ("; %d not known (a read the backend could not answer: not in the %d)" % (
                       on[3], n) if on[3] else ""))
    names = [n for n in sorted(r.files) if n == "pictures.txt" or
             r.files[n].startswith(PIC_HEAD)]
    if not names:
        out.append("not found: no pictures.txt (the per-picture table)")
        return out
    for name in names:
        cols, rows, bad, end = parse_pictures(r.files[name])
        if cols is None:
            out.append("%s: not found: no `# columns:` line" % name)
            continue
        missing = [c for c in ("t_s", "kind", "stage", "scene", "on_gpu", "interval_ms", "rule")
                   if c not in cols]
        if missing:
            out.append("%s: not read: the columns lack %s" % (name, ", ".join(missing)))
            continue
        pics = [x for x in rows if x["kind"] in ("P", "K", "R")]
        held = [x for x in rows if x["kind"] in ("H", "L")]
        ts = [t for t in (fnum(x["t_s"]) for x in rows) if t is not None]
        out.append("%s: %d rows (%d pictures, %d held or left out)%s; %s%s" % (
            name, len(rows), len(pics), len(held),
            ", t %.3f to %.3f s" % (min(ts), max(ts)) if ts else "",
            end if end is not None else "no end line (the table was cut)",
            "; %d lines not of the columns" % bad if bad else ""))
        # per stage: the presented pictures' intervals
        by = {}
        for x in rows:
            if x["kind"] in PIC_SHOWN:
                v = pic_num(x["interval_ms"])
                if v is not None:
                    by.setdefault(pic_stage(x), []).append(v)
        out.append("  the shown interval per stage (ms, the presented pictures' present returns "
                   "apart; nearest rank):")
        out.append("  %-18s %8s %7s %7s %7s %7s %8s %10s" % ("stage", "pictures", "p10", "p50",
                                                         "p90", "p99", "longest",
                                                         "over 2x p50"))
        for st in sorted(by, key=lambda k: (fnum(k.split(" ")[0]) is None,
                                            fnum(k.split(" ")[0]) or 0, k)):
            v = sorted(by[st])
            p50 = statistics.median(v)
            out.append("  %-18s %8d %7.1f %7.1f %7.1f %7.1f %8.1f %10d" % (
                short(st, 18), len(v), pic_rank(v, 10), p50, pic_rank(v, 90), pic_rank(v, 99),
                v[-1], sum(1 for x in v if x > PIC_SLOW * p50)))
        if not by:
            out.append("  none: no presented picture with an interval")
        # the pictures on the GPU at the hand-over
        on = {}
        for x in pics:
            on[x["on_gpu"]] = on.get(x["on_gpu"], 0) + 1
        known = sum(v for k, v in on.items() if k != "-")
        two = sum(v for k, v in on.items() if k != "-" and (fnum(k) or 0) >= 1)
        out.append("  the earlier pictures on the GPU at each hand-over to it (on_gpu): %s; "
                   "two or more in flight (on_gpu 1 or more): %d of the %d measured" % (
                       ", ".join("%s in %d" % (k, on[k]) for k in sorted(
                           (k for k in on if k != "-"), key=lambda k: fnum(k) or 0)) or "none",
                       two, known) +
                   ("; not measured in %d (no submit thread, a read the backend could not answer, "
                    "or not a picture)" % on["-"] if "-" in on else ""))
        # the holds
        rules = {}
        for x in held:
            k = "%s %s" % (x["kind"], x["rule"])
            rules[k] = rules.get(k, 0) + 1
        out.append("  held (H) or left out (L), by rule: %s" % (", ".join(
            "%s %d" % (k, v) for k, v in sorted(rules.items(), key=lambda kv: (-kv[1], kv[0])))
            or "none"))
        # the slow pictures
        slow = explain_pictures(rows)
        out.append("  pictures slower than %.0fx their stage's median interval: %d" % (PIC_SLOW,
                                                                                    len(slow)))
        if slow:
            out.append("  %-11s %-18s %8s %8s  %s" % ("t_s", "stage", "interval", "median",
                                                       "explained by"))
        for row, st, iv, miv, words in slow[:LIST_CAP]:
            out.append("  %-11s %-18s %8.1f %8.1f  %s" % (row["t_s"], short(st, 18), iv, miv,
                                                         words))
        if len(slow) > LIST_CAP:
            out.append("  ... %d more" % (len(slow) - LIST_CAP))
    return out


def section_split(logs):
    out = ["== 9. the split lines (the VU pre-pass's end at the compute stage against the picture "
           "before's, the shadow levels by pass, the stores by target; each block's figures "
           "weighted by its timed replays)"]
    for lg in logs:
        st = [b.split_stage for b in lg.blocks if b.split_stage]
        sh = [b.split_shadow for b in lg.blocks if b.split_shadow]
        so = [b.split_stores for b in lg.blocks if b.split_stores]
        if not (st or sh or so):
            out.append("%s: not found: no split lines (`window: VU pre-pass: the record of`, "
                       "`window: shadow levels a picture`, `window: stores a picture by "
                       "target`)" % lg.name)
            continue
        out.append("%s:" % lg.name)
        if st:
            k = sum(x[0] for x in st)
            m = sum(x[1] for x in st)
            lead = sum(x[0] * x[2] for x in st if x[2] is not None)
            out.append("  the VU pre-pass's record ended before the picture before ended: %d of %d "
                       "replays in %d blocks%s" % (
                           k, m, len(st),
                           " (by %.2f ms on average where it did)" % (lead / k) if k else
                           "; none: no record ran beside the picture before's last work (or the "
                           "driver writes that stamp at the pipeline's end)"))
        else:
            out.append("  the VU pre-pass's record: not found (no `window: VU pre-pass: the record "
                       "of` line: not Vulkan, the record not by compute, or no replay timed after "
                       "another)")
        if sh:
            t = sum(x[0] for x in sh)
            v = [sum(x[0] * x[2][i] for x in sh) / t for i in range(6)] if t else [0.0] * 6
            out.append("  the shadow levels a picture (%d blocks, %d timed replays, %d with the "
                       "levels; GPU ms): SHADOW0 step %.2f, tent %.2f; SHADOW1 step %.2f, tent "
                       "%.2f; SHADOW2 step %.2f, tent %.2f; all %.2f ms in %.1f passes" % (
                           len(sh), t, sum(x[1] for x in sh), v[0], v[1], v[2], v[3], v[4], v[5],
                           sum(x[0] * x[3] for x in sh) / t if t else 0.0,
                           sum(x[0] * x[4] for x in sh) / t if t else 0.0))
        else:
            out.append("  the shadow levels: not found (no `window: shadow levels a picture` line: "
                       "no shadow level's pass in a timed replay)")
        if so:
            t = sum(x[0] for x in so)
            ents = {}
            order = []
            for x in so:
                for name, c, d in x[1]:
                    if name not in ents:
                        ents[name] = [0.0, 0.0]
                        order.append(name)
                    ents[name][0] += x[0] * c
                    ents[name][1] += x[0] * d
            names = sorted(order, key=lambda n: (-(ents[n][0] + ents[n][1]), order.index(n)))
            out.append("  the stores a picture by target (%d blocks, %d timed replays; MB of "
                       "colour/depth, the entries each block named, the largest first): %s; all "
                       "%.1f/%.1f MB" % (
                           len(so), t, ", ".join("%s %.1f/%.1f" % (
                               n, ents[n][0] / t, ents[n][1] / t) for n in names[:8]) or "none",
                           sum(x[0] * x[2] for x in so) / t if t else 0.0,
                           sum(x[0] * x[3] for x in so) / t if t else 0.0))
        else:
            out.append("  the stores by target: not found (no `window: stores a picture by "
                       "target` line)")
    return out


def section_gap(logs):
    out = ["== 11. the gap in numbers (pictures recorded and handed to the GPU while the picture "
           "before was unfinished, uploads written while an earlier picture that reads the same "
           "buffer was unfinished, and the time from such a write's submission to that "
           "picture's end, on the CPU's monotonic clock; summed over the blocks)"]
    for lg in logs:
        gs = [b.gap for b in lg.blocks if b.gap and b.gap[0] != "unknown"]
        unk = [b.gap for b in lg.blocks if b.gap and b.gap[0] == "unknown"]
        if not gs and not unk:
            out.append("%s: not found: no `window: the gap in numbers` line (a build before it, "
                       "or no 10 s block with a replay)" % lg.name)
            continue
        out.append("%s:" % lg.name)
        if unk:
            out.append("  not known in %d blocks (%d pictures): the backend cannot read a "
                       "submission's end without waiting for it" % (
                           len(unk), sum(int(u[1]) for u in unk)))
        if not gs:
            continue

        def tot(i):
            return sum(int(g[i]) for g in gs if g[i] is not None)
        pics = tot(0)
        out.append("  %d pictures in %d blocks; their ends seen by a blocked frame slot's wait %d, "
                   "by a counter read %d (a bound), not seen %d" % (
                       pics, len(gs), tot(1), tot(2), tot(3)))
        out.append("  recorded while the picture before was unfinished %d (%d not yet handed "
                   "over); submitted while it was unfinished %d%s" % (
                       tot(4), tot(5), tot(6),
                       " (not known at %d hand-overs)" % tot(7) if tot(7) else ""))
        out.append("  over an unfinished reader: mesh ranges again %d of %d pictures (%d of %d "
                   "KB), textures in place %d of %d (%d of %d KB), the VU record %d of %d" % tuple(
                       tot(i) for i in range(9, 19)))
        if any(g[23] is not None for g in gs):
            out.append("  mesh ranges written again in place over a range a picture not yet past "
                       "its frame slot's fence drew: %d of %d pictures with an unfinished reader "
                       "(%d of %d KB; 0 of 0 but under the tests' ICO_RD_ARENA_IN_PLACE=1)" % tuple(
                           tot(i) for i in range(23, 27)))
        samp = [g for g in gs if g[19] is not None]
        if samp:
            n = sum(int(g[21]) for g in samp)
            out.append("  from such a write's submission to that picture's end: shortest %.2f ms "
                       "(of the blocks' shortest), the blocks' medians %.2f-%.2f ms, %d writes, %d "
                       "against an end seen by a blocked wait" % (
                           min(float(g[19]) for g in samp), min(float(g[20]) for g in samp),
                           max(float(g[20]) for g in samp), n, sum(int(g[22]) for g in samp)))
        else:
            out.append("  from such a write's submission to that picture's end: no such write "
                       "with its reader's end seen")
    return out


# --- 10. the rc bench (port/platform/window_bench.c, bench_plan.c, bench_pic.c) ------------
R_BENCH_START = re.compile(r"starts (at the title|at the pause): (\d+) frames?")
R_BENCH_END = re.compile(r"ended \(([^)]*)\) after ([\d.]+) s: (\d+) of (\d+) frames, (\d+) of "
                         r"(\d+) variants with a timed replay, (\d+) pictures compared and (\d+) "
                         r"differing, (\d+) differences saved")
R_BENCH_HEAD = re.compile(r"frame (\d+) of (\d+): (.+?) \(frame (\d+), ")
R_BENCH_VERDICT = re.compile(r"frame (\d+) \| (.+?) \| candidate: (.*)$")
R_BENCH_SELF = re.compile(r"frame (\d+) \| baseline \| the baseline against itself: compared "
                          r"(\d+), differing (\d+)(.*)$")
R_BENCH_PIC = re.compile(r"picture ([\d.]+) ms against the baseline's ([\d.]+) ms \(its "
                         r"quartiles ([\d.]+)-([\d.]+); ([+-]?[\d.]+) ms: (outside|inside)")
R_BENCH_GPU = re.compile(r"GPU ([\d.]+) ms against ([\d.]+) ms \(([\d.]+)-([\d.]+); "
                         r"(outside|inside)\)")
R_BENCH_PICS = re.compile(r"\| pictures compared (\d+), differing (\d+)(?: \(first at repeat "
                          r"(\d+), box ([\d,-]+), (\d+) pixels)?")
R_BENCH_NOTRUN = re.compile(r"frame (\d+): the picture check not run: (.*)$")
R_BENCH_WHY = re.compile(r"frame (\d+) \| (.+?) \| why \(which condition, (\d+) differing of "
                         r"(\d+) as it ran\): (.*)$")
R_BENCH_SAVED = re.compile(r"frame (\d+) \| (.+?) \| the first difference saved in (\S+)")
R_BENCH_STEP = re.compile(r"(?:frame (\d+) \| (.+?)|live (\d+)) \| (where|inputs of that draw)\b(.*)$")
# the lamp frames' undoings (port/render/rd_bench_pipes.h; bench_plan.c ico_bench_undo_line)
R_BENCH_UNDO = re.compile(r"frame (\d+) \| (.+?) \| (made again|placed by the old arena's rule|"
                          r"held once more): (.*)$")
R_LIVE_KEPT = re.compile(r"live check: kept picture (\d+) of at most (\d+): frame (\d+) \(stage "
                         r"(-?\d+)(?:, a cutscene)?, replay (\d+)(?:, between ticks at alpha "
                         r"[0-9.]+ \(its blended frame copied on the render thread in [0-9.]+ "
                         r"ms\))?\), (\d+)x(\d+), .*?; in flight: (.*)$")
R_LIVE = re.compile(r"live (\d+) of (\d+): frame (\d+) \((?:stage (-?\d+), )?replay (\d+), "
                    r"(\d+)x(\d+)\): (.*?); in flight: (.*)$")
R_LIVE_WHY = re.compile(r"live (\d+) \| why \(which condition gives the live picture, (\d+) "
                        r"rounds each\): (.*)$")
R_LIVE_END = re.compile(r"live check: (.+?): (\d+) of (\d+) compared \((\d+) the same, (\d+) "
                        r"differing\), (\d+) not compared, (\d+) differences saved"
                        r"(; stages with a picture checked: .*?)?"
                        r"(?:; flicker events: (\d+) seen in play, (\d+) with a picture kept, "
                        r"(\d+) with a verdict)?$")
# the flicker watch (port/render/rd_live_flick.c, port/platform/window_live.c, flick_watch.c)
R_FLICK_ON = re.compile(r"flicker watch: on \(a release candidate\)")
R_FLICK_EVENT = re.compile(r"flicker watch: event (\d+): frame (\d+) \(replay (\d+)(?:, stage "
                           r"(-?\d+))?(, a cutscene)?\), tiles (\S+) of (\d+x\d+) \(pixels (\S+) "
                           r"of \d+x\d+\), (\d+) tiles?, a jump of (\d+) levels \(their own motion "
                           r"at most (\d+) levels a picture\), back after (\d+) pictures? "
                           r"\(replay \d+\); its jump (.*?), its return (.*?); its picture: "
                           r"(.*?)(?: \(\d+ events said so far\))?$")
R_FLICK_TEN = re.compile(r"flicker watch in ([0-9.]+) s: (\d+) pictures watched \((\d+)x(\d+) "
                         r"tiles, (\d+) bytes read back a picture, ([0-9.]+) ms of the render "
                         r"thread a picture\), (\d+) not watched; (\d+) jumps \((\d+) armed, "
                         r"(\d+) past the bounds\), (\d+) events, (\d+) pictures kept in the "
                         r"jump, (\d+) let go, (\d+) jumps that did not return, (\d+) "
                         r"whole-picture changes, (\d+) things that moved across the tiles")
# the 10 s line's tail (from v0.11.17's second watch on): what the rule left out, the pass's
# counters a picture and its GPU time by the device's per-pass timing
R_FLICK_LEFT = re.compile(r"; left out: (\d+) pictures with a jump on a moving tile, (\d+) returns "
                          r"not exact; (\d+) events shorter than \d+ pictures; its pass a picture: "
                          r"([0-9.]+) render passes, ([0-9.]+) draws, (\d+) bytes stored, (\d+) "
                          r"loaded, (\d+) texels read(?: \(of DISPLAY \d+ pictures, of SCENE "
                          r"through the reduction's steps \d+\))?; on the GPU (?:([0-9.]+) ms "
                          r"measured \(the "
                          r"device's per-pass timing over (\d+) timed pictures; the piece before "
                          r"it, (.*?), ([0-9.]+) ms\)|not measured)")
# the 10 s line's source of the pictures watched (from v0.11.17's release candidate 25 on):
# DISPLAY, or SCENE where the present samples SCENE
R_FLICK_SRC = re.compile(r"texels read \(of DISPLAY (\d+) pictures, of SCENE through the "
                         r"reduction's steps (\d+)\)")
R_FLICK_STAGE = re.compile(r"flicker watch: stage (-?\d+)'s visit: (\d+) events?: (.*)$")
R_FLICK_VERDICT = re.compile(r"live (\d+) \| flicker event: event (\d+): .*?; its picture "
                             r"against its quiet redraw: (.*?); the native draw against the "
                             r"reference path: (.*)$")


def flick_summary(tens):
    """the flicker watch's 10 s counts summed: one line"""
    if not tens:
        return None
    k = [sum(int(m.group(i)) for m in tens) for i in range(7, 17)]
    pics = sum(int(m.group(2)) for m in tens)
    worst = max(float(m.group(6)) for m in tens)
    line = ("  flicker watch: %d blocks, %d pictures watched (%sx%s tiles, %s bytes read back a "
            "picture, at most %.3f ms of the render thread a picture), %d not watched; %d jumps "
            "(%d armed, %d past the bounds), %d events, %d pictures kept in the jump, %d let go, "
            "%d jumps that did not return, %d whole-picture changes, %d things that moved" % (
                len(tens), pics, tens[-1].group(3), tens[-1].group(4), tens[-1].group(5), worst,
                k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7], k[8], k[9]))
    lefts = [R_FLICK_LEFT.search(m.string) for m in tens]
    lefts = [(m, x) for m, x in zip(tens, lefts) if x]
    if not lefts:
        return line
    moving = sum(int(x.group(1)) for _, x in lefts)
    inexact = sum(int(x.group(2)) for _, x in lefts)
    short = sum(int(x.group(3)) for _, x in lefts)
    stored = max(int(x.group(6)) for _, x in lefts)
    texels = max(int(x.group(8)) for _, x in lefts)
    timed = [(float(x.group(9)), int(x.group(10)), x.group(11), float(x.group(12)))
             for _, x in lefts if x.group(9) is not None]
    gpu = "not measured"
    if timed:
        n = sum(t[1] for t in timed)
        ms = sum(t[0] * t[1] for t in timed) / n
        worst_gpu = max(t[0] for t in timed)
        before = sum(t[3] * t[1] for t in timed) / n
        gpu = ("%.3f ms measured a picture over %d timed pictures (at most %.3f in a block; the "
               "piece before it %.3f ms, %s)" % (ms, n, worst_gpu, before, timed[-1][2]))
    srcs = [R_FLICK_SRC.search(m.string) for m, _ in lefts]
    srcs = [x for x in srcs if x]
    src = ""
    if srcs:
        src = (" (of DISPLAY %d pictures, of SCENE through the reduction's steps %d)" % (
            sum(int(x.group(1)) for x in srcs), sum(int(x.group(2)) for x in srcs)))
    return line + ("; left out: %d pictures with a jump on a moving tile, %d returns not exact; "
                   "%d events shorter than the watch's reach; its pass at most %d bytes stored and "
                   "%d texels read a picture%s; on the GPU %s" % (moving, inexact, short, stored,
                                                                 texels, src, gpu))


def section_bench(logs):
    out = ["== 10. the bench (an rc build's candidates against the baseline on kept frames; a "
           "time is outside when the candidate's median lies outside the baseline's quartiles "
           "and every round's delta has one sign; the picture check's pictures compared and "
           "differing)"]
    for lg in logs:
        if not lg.bench:
            out.append("%s: not found: no `window: bench:` line (not an rc build, or the bench "
                       "off or not reached: the title or a pause)" % lg.name)
            continue
        out.append("%s:" % lg.name)
        runs = 0
        cur = None
        tot = {}  # name -> [frames, outside, compared, differing]
        order = []
        tens = []  # the flicker watch's 10 s counts
        for n, t in lg.bench:
            if R_FLICK_ON.match(t):
                out.append("  flicker watch: on (line %d)" % n)
                continue
            m = R_FLICK_EVENT.match(t)
            if m:
                out.append("  flicker watch: event %s (line %d): frame %s%s, tiles %s of %s "
                           "(pixels %s), %s tiles, a jump of %s levels (motion %s), back after %s "
                           "pictures; its jump %s, its return %s; its picture: %s" % (
                               m.group(1), n, m.group(2),
                               " (stage %s%s)" % (m.group(4), ", a cutscene" if m.group(5) else "")
                               if m.group(4) is not None else "",
                               m.group(6), m.group(7), m.group(8), m.group(9), m.group(10),
                               m.group(11), m.group(12), m.group(13), m.group(14), m.group(15)))
                continue
            m = R_FLICK_TEN.match(t)
            if m:
                tens.append(m)
                continue
            m = R_FLICK_STAGE.match(t)
            if m:
                out.append("  flicker watch: stage %s's visit (line %d): %s event%s: %s" % (
                    m.group(1), n, m.group(2), "" if m.group(2) == "1" else "s", m.group(3)))
                continue
            m = R_FLICK_VERDICT.match(t)
            if m:
                out.append("      live %s: flicker event %s: its picture against its quiet redraw: "
                           "%s; the native draw against the reference: %s" % m.groups())
                continue
            m = R_BENCH_START.match(t)
            if m:
                runs += 1
                out.append("  run %d %s (line %d): %s frames" % (runs, m.group(1), n, m.group(2)))
                continue
            m = R_BENCH_END.match(t)
            if m:
                out.append("  run %d ended (%s) after %s s: %s of %s frames, %s of %s variants "
                           "timed, %s pictures compared, %s differing, %s differences saved" % (
                               runs, m.group(1), m.group(2), m.group(3), m.group(4), m.group(5),
                               m.group(6), m.group(7), m.group(8), m.group(9)))
                continue
            m = R_BENCH_HEAD.match(t)
            if m:
                cur = m.group(3)
                out.append("    frame %s of %s: %s (frame %s)" % (m.group(1), m.group(2), cur,
                                                                 m.group(4)))
                continue
            m = R_BENCH_SELF.match(t)
            if m:
                out.append("      the baseline against itself: %s of %s differ%s" % (
                    m.group(3), m.group(2), m.group(4)))
                continue
            m = R_BENCH_NOTRUN.match(t)
            if m:
                out.append("      the picture check not run: %s" % m.group(2))
                continue
            m = R_BENCH_SAVED.match(t)
            if m:
                out.append("      saved: %s: %s" % (m.group(2), m.group(3)))
                continue
            m = R_BENCH_UNDO.match(t)
            if m:
                out.append("      %s: %s: %s" % (m.group(2), m.group(3), m.group(4)))
                continue
            m = R_BENCH_STEP.match(t)
            if m:
                out.append("      %s (%s): %s%s" % (
                    m.group(4), m.group(2) if m.group(2) else "live %s" % m.group(3),
                    m.group(4), m.group(5)))
                continue
            m = R_LIVE_KEPT.match(t)
            if m:
                out.append("  live check: kept picture %s of %s: frame %s (stage %s, replay %s), "
                           "%sx%s; in flight: %s" % m.groups()[:8])
                continue
            m = R_LIVE.match(t)
            if m:
                out.append("    live %s of %s: frame %s%s: %s" % (
                    m.group(1), m.group(2), m.group(3),
                    " (stage %s)" % m.group(4) if m.group(4) is not None else "", m.group(8)))
                continue
            m = R_LIVE_WHY.match(t)
            if m:
                out.append("      why (live %s, %s rounds each): %s" % m.groups())
                continue
            m = R_LIVE_END.match(t)
            if m:
                out.append("  live check (%s): %s of %s compared, %s the same, %s differing, %s "
                           "not compared, %s differences saved%s%s" % (
                               m.groups()[:7] + (m.group(8) or "",
                                                 "; flicker events: %s seen, %s kept, %s with a "
                                                 "verdict" % m.groups()[8:11]
                                                 if m.group(9) is not None else "")))
                continue
            m = R_BENCH_WHY.match(t)
            if m:
                out.append("      why: %s (%s of %s differing as it ran): %s" % (
                    m.group(2), m.group(3), m.group(4), m.group(5)))
                continue
            m = R_BENCH_VERDICT.match(t)
            if not m:
                continue
            name, rest = m.group(2), m.group(3)
            pm = R_BENCH_PIC.search(rest)
            gm = R_BENCH_GPU.search(rest)
            xm = R_BENCH_PICS.search(rest)
            words = []
            if pm:
                words.append("%s ms (%s; the baseline %s ms, %s-%s)" % (
                    pm.group(5), pm.group(6), pm.group(2), pm.group(3), pm.group(4)))
            else:
                words.append("no timed replay")
            if gm:
                words.append("GPU %s against %s ms (%s)" % (gm.group(1), gm.group(2),
                                                           gm.group(5)))
            if xm:
                words.append("pictures %s of %s differ%s" % (
                    xm.group(2), xm.group(1),
                    " (first at repeat %s, box %s, %s pixels)" % (
                        xm.group(3), xm.group(4), xm.group(5)) if xm.group(3) else ""))
            elif "pictures not compared (it changes the picture by design)" in rest:
                words.append("priced only")
            out.append("      %s: %s" % (name, "; ".join(words)))
            if name not in tot:
                tot[name] = [0, 0, 0, 0]
                order.append(name)
            tot[name][0] += 1
            tot[name][1] += 1 if pm and pm.group(6) == "outside" else 0
            if xm:
                tot[name][2] += int(xm.group(1))
                tot[name][3] += int(xm.group(2))
        line = flick_summary(tens)
        if line:
            out.append(line)
        if order:
            out.append("  the candidates over the frames:")
            for name in order:
                f, o, c, d = tot[name]
                out.append("    %s: %d frames, the time outside the baseline's quartiles on %d; "
                           "pictures %d of %d differ" % (name, f, o, d, c))
    return out


# --- 12. issue 179's test build (port/platform/window_diag179.c, diag179_plan.c) ---------
R_DIAG_STEP = re.compile(r"step (\S+): (done|lost the device|not applicable|skipped|paused): (.*?)"
                         r"(?: \(([\d.]+) s\))?$")
R_DIAG_LIVE = re.compile(r"live: (\S+): (.+?) ends: (.*)$")


def section_diag(r, logs):
    out = ["== 12. the test build's answers (issue 179's test build: its results file, or the "
           "log's `window: diag179: result:` lines; then its steps and its live configurations as "
           "the log says them)"]
    res = r.files.get("diag179-results.txt")
    if res:
        out.append("diag179-results.txt:")
        out.extend("  " + ln for ln in res.splitlines() if ln.strip())
    for lg in logs:
        if not lg.diag:
            out.append("%s: not found: no `window: diag179:` line (not the test build)" % lg.name)
            continue
        out.append("%s:" % lg.name)
        results = [t[len("result: "):] for _, t in lg.diag if t.startswith("result: ")]
        if results and not res:
            out.append("  the results (the log's own):")
            out.extend("    " + t for t in results)
        states = {}
        lost = []
        for n, t in lg.diag:
            m = R_DIAG_STEP.match(t)
            if not m:
                continue
            states[m.group(2)] = states.get(m.group(2), 0) + 1
            if m.group(2) == "lost the device":
                lost.append("    %s (line %d): %s" % (m.group(1), n, short(m.group(3), 300)))
        if states:
            out.append("  steps ended in this log: %s" % ", ".join(
                "%d %s" % (states[k], k) for k in sorted(states)))
        if lost:
            out.append("  lost the device:")
            out.extend(lost)
        live = [R_DIAG_LIVE.match(t) for _, t in lg.diag]
        live = [m for m in live if m]
        if live:
            out.append("  the live configurations:")
            out.extend("    %s (%s): %s" % (m.group(1), m.group(2), short(m.group(3), 300))
                       for m in live)
        starts = [t for _, t in lg.diag if t.startswith("issue 179's test build: start ")]
        if starts:
            out.append("  %s" % short(starts[-1], 300))
    return out


def section_units(logs):
    out = ["== 13. the renderer's units (the device table's line, dual-source blending, each "
           "unit's start-up verdict, its 10 s lines in play, the one-pass blend's clause, the "
           "two-pass draws a picture, the start-up checks' time)"]
    for lg in logs:
        if lg.u_table is None and not lg.u_verdict and not lg.u_ten:
            out.append("%s: not found: no device table line, no unit's verdict or 10 s line"
                       % lg.name)
            continue
        out.append("%s:" % lg.name)
        out.append("  device table: %s" % (short(lg.u_table[1], 300) if lg.u_table
                                           else "not found"))
        out.append("  dual-source blending: %s" % (
            lg.u_dual[1] if lg.u_dual else "yes (no `no dualSrcBlend` line)" if lg.u_table
            else "not known"))
        if lg.u_checks:
            out.append("  start-up checks: %.1f ms in all (line %d)" % (lg.u_checks[1],
                                                                      lg.u_checks[0]))
        out.append("  %-20s %-60s %s" % ("unit", "start-up verdict", "10 s lines"))
        for u in UNITS:
            v = lg.u_verdict.get(u)
            t = lg.u_ten.get(u)
            if v is None and t is None:
                continue
            out.append("  %-20s %-60s %s" % (
                u, short(v[1], 60) if v else "-",
                "%d, the last (line %d): %s" % (t[0], t[1][0], short(t[1][1], 200)) if t
                else "none"))
        if lg.u_native_round:
            out.append("  the native draw's blend rounding (line %d): %s"
                       % (lg.u_native_round[0], short(lg.u_native_round[1], 400)))
        elif "native draw" in lg.u_verdict:
            out.append("  the native draw's blend rounding: not found (a build before the "
                       "measure, or its check not run)")
        if lg.u_native_bounds:
            out.append("  the native draw's order bounds (line %d): %s"
                       % (lg.u_native_bounds[0], short(lg.u_native_bounds[1], 400)))
        if lg.u_onepass:
            n, c = lg.u_onepass[-1]
            out.append("  the VU line's one-pass clause in %d blocks, the last (line %d): %s"
                       % (len(lg.u_onepass), n, short(c, 300)))
        else:
            out.append("  the VU line's one-pass clause: not found (held, off from the start, or "
                       "no VU line)")
        if lg.u_twopass:
            v = lg.u_twopass
            out.append("  two-pass blend: draws drawn twice a picture in %d blocks: min %s, "
                       "median %s, max %s" % (len(v), f1(min(v)), f1(statistics.median(v)),
                                              f1(max(v))))
    return out


def section_glc(logs):
    out = ["== 14. OpenGL's shader compiles (the compile thread, the compiles of 100 ms or more "
           "with their CPU time, the ones that made no progress, the abandoned compile's return "
           "and its thread's end, the modules after the start, the summary)"]
    for lg in logs:
        if not lg.glc:
            out.append("%s: not found: no OpenGL compile lines" % lg.name)
            continue
        out.append("%s:" % lg.name)
        by = {}
        for e in lg.glc:
            by.setdefault(e[1], []).append(e)
        for kind, label in (("thread", "compile thread"), ("hold", "test hold")):
            for n, _, t, _ in by.get(kind, [])[-2:]:
                out.append("  %s (line %d): %s" % (label, n, short(t, 300)))
        done = by.get("compiled", [])
        if done:
            out.append("  compiled lines: %d (start-up shaders %d), %.1f s in all, the compile "
                       "thread's CPU %.1f s of it" % (
                           len(done), sum(1 for e in done if e[3].group(4)),
                           sum(float(e[3].group(2)) for e in done),
                           sum(float(e[3].group(3) or 0) for e in done)))
            out.append("  %-28s %9s %9s %6s %s" % ("shader", "wall s", "CPU s", "CPU %", "line"))
            for n, _, _, m in sorted(done, key=lambda e: -float(e[3].group(2)))[:8]:
                wall = float(m.group(2))
                cpu = m.group(3)
                out.append("  %-28s %9.3f %9s %6s %d" % (
                    short(m.group(1), 28), wall, "%.3f" % float(cpu) if cpu else "-",
                    "%.0f" % (100.0 * float(cpu) / wall) if cpu and wall > 0 else "-", n))
        slow = by.get("compiling", [])
        if slow:
            n, _, t, _ = slow[-1]
            out.append("  compiling-for lines: %d, the last (line %d): %s" % (len(slow), n,
                                                                              short(t, 300)))
        for kind, label in (("noprogress", "given up on"), ("returned", "the abandoned compile "
                            "returned"), ("ended", "its thread ended")):
            for n, _, t, _ in by.get(kind, []):
                out.append("  %s (line %d): %s" % (label, n, short(t, 300)))
        if by.get("noprogress") and not by.get("returned"):
            out.append("  the abandoned compile's return: not found (it had not returned when "
                       "the log ended)")
        if by.get("returned") and not by.get("ended"):
            out.append("  its thread's end: not found (no `has ended` line after the return)")
        waits = by.get("waited", [])
        if waits:
            out.append("  pipelines that waited for a module after the start: %d, %.2f s in all, "
                       "the longest %s %.2f s" % (
                           len(waits), sum(float(e[3].group(2)) for e in waits),
                           max(waits, key=lambda e: float(e[3].group(2)))[3].group(1),
                           max(float(e[3].group(2)) for e in waits)))
        for kind in ("later", "summary"):
            for n, _, t, _ in by.get(kind, [])[-2:]:
                out.append("  %s (line %d): %s" % (kind, n, short(t, 300)))
    return out


def section_breaks(logs):
    out = ["== 15. SCENE's breaks a picture (the `costs a picture` line: each reason's count and "
           "MB, the mean over the blocks; its names: the first piece between, what the pass begun "
           "again changed, the effect in force)"]
    for lg in logs:
        if not lg.breaks:
            out.append("%s: not found: no `costs a picture` line with SCENE's breaks" % lg.name)
            continue
        nb = len(lg.breaks)
        named = sum(1 for _, _, r in lg.breaks if any(v[2] for v in r.values()))
        out.append("%s: %d blocks (%d with the names), %s breaks a picture" % (
            lg.name, nb, named, f1(sum(t for _, t, _ in lg.breaks) / nb)))
        reasons = []
        for _, _, r in lg.breaks:
            for k in r:
                if k not in reasons:
                    reasons.append(k)
        for k in reasons:
            n = sum(r[k][0] for _, _, r in lg.breaks if k in r) / nb
            mb = sum(r[k][1] for _, _, r in lg.breaks if k in r) / nb
            out.append("  %-12s %5s a picture, %6s MB" % (k, f1(n), f1(mb)))
            unnamed = sum(r[k][0] for _, _, r in lg.breaks if k in r and not r[k][2]) / nb
            for part in BREAK_PARTS:
                sums = {}
                for _, _, r in lg.breaks:
                    if k in r:
                        for nm, v in r[k][2].get(part, {}).items():
                            sums[nm] = sums.get(nm, 0.0) + v
                if sums:
                    out.append("    %-12s %s" % (part + ":", ", ".join(
                        "%s %.2f" % (nm, v / nb) for nm, v in
                        sorted(sums.items(), key=lambda e: -e[1]))))
            if unnamed > 0.0:
                out.append("    unnamed:     %.2f a picture (blocks of a build without the names)"
                           % unnamed)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("report", help="a report zip, an unzipped report folder or a log")
    ap.add_argument("--form-disc", help="the issue form's disc (pal, ntsc, jpn, kor, cn, chn, or a serial)")
    ap.add_argument("--form-version", help="the issue form's version (v0.11.16)")
    ap.add_argument("--form-platform", help="the issue form's platform (windows, linux, macos, "
                    "android, ios, steam deck)")
    ap.add_argument("--form-gpu", help="the issue form's GPU (words the GPU's name must hold)")
    ap.add_argument("--all-blocks", action="store_true", help="every 10 s block in the rate table")
    ap.add_argument("--bucket", type=int, default=4, help="the triangle bucket in thousands (4)")
    args = ap.parse_args(argv)
    if args.bucket < 1:
        ap.error("--bucket must be 1 or more")
    try:
        r = read_report(args.report)
    except (OSError, zipfile.BadZipFile) as e:
        print("report_read: cannot read %s: %s" % (args.report, e))
        return 2
    logs = [Log(n, r.files[n]) for n in run_logs(r)]
    out = ["report_read: %s" % os.path.basename(os.path.normpath(args.report)),
           "files: %s" % (", ".join(sorted(r.files)) or "none")]
    sections = [
        ("identity", lambda: section_identity(r, logs, args)),
        ("ends", lambda: section_ends(r, logs)),
        ("load", lambda: section_load(logs, args.bucket)),
        ("rate", lambda: section_rate(logs, args.all_blocks)),
        ("stages", lambda: section_stages(logs)),
        ("stalls", lambda: section_stalls(logs)),
        ("gameplay", lambda: section_gameplay(logs)),
        ("pictures", lambda: section_pictures(r, logs)),
        ("split", lambda: section_split(logs)),
        ("bench", lambda: section_bench(logs)),
        ("gap", lambda: section_gap(logs)),
        ("diag", lambda: section_diag(r, logs)),
        ("units", lambda: section_units(logs)),
        ("glc", lambda: section_glc(logs)),
        ("breaks", lambda: section_breaks(logs)),
    ]
    for name, fn in sections:
        try:
            out.extend(fn())
        except Exception as e:  # a section's failure must not hide the others
            out.append("== %s: could not be read from this input (%s: %s)" % (name,
                                                                             type(e).__name__, e))
    sys.stdout.write("\n".join(out) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
