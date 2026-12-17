#!/usr/bin/env python3
"""phone_run.py: drive a test phone's release candidate from the build host
over adb (docs/port/ANDROID_REMOTE.md).

The game's remote (an rc build alone) takes command files in its own files
folder (<files>/remote/cmd-<id>.txt), rewrites <files>/remote/status.txt at
every change and every second, writes manifest.txt when a bench run ends and
puts each change of state in the system log under the tag IcoRemote.  This
tool writes the commands, blocks on those signals with timeouts, watches the
phone (its battery temperature, the app's process, the activity in front,
the status's sequence) and pulls a run's files.

  phone_run.py status [--json]
  phone_run.py thermal [--json]
  phone_run.py cmd VERB [ARG...] [--no-wait] [--timeout S]   (VERB one of REMOTE_VERBS)
  phone_run.py run PLAN --label LABEL [options]
  phone_run.py pull --label LABEL
  phone_run.py set KEY=VALUE [KEY=VALUE...] [--label LABEL]
  phone_run.py restore [--label LABEL] [--from FILE]

The plans (the first measures how the game plays; the others skip game
content and are for comparing builds on one frame, not for measuring how
the game plays):
  new-game-through   restart the app and send NOTHING until the game reaches
                     the title by itself (the opening's lamp scenes play in
                     full) and the bench's title run on the opening's frames
                     has ended by itself (its files pulled into
                     <out>/<label>/title/1, each frame's baseline in the
                     summary); while the status says frames are still
                     held at the title (the bench's cap reached), the
                     game's next title bench waited to its own end too,
                     nothing sent (title/2, ...; at most --title-benches
                     runs, default 1: the title's time-out, 300 Main ticks
                     on its menu, then gives way to the attract movie; the
                     bound said in the summary); then New Game chosen with
                     the game's own menu presses (the last title run's
                     files pulled after it), then NOTHING sent until the
                     status shows the boy in play
                     in the first room for --control-settle Main ticks (30;
                     a scene's change shows the play layout for a few ticks)
                     (every scene of the new game plays in
                     full: the horsemen, the boat, the hall); the status
                     recorded once a second meanwhile into
                     <out>/<label>/scenes.csv from the start's first status on;
                     then --walk ticks of the left
                     stick up, a wait (at most --keep-timeout s) for the bench
                     to keep the first room's play frame, --play-seconds (25)
                     of play with nothing sent (the status recorded, the
                     log's 10 s blocks of play), the paused hold: the pause
                     menu opened and held for --paused-blocks (3) whole 10
                     s blocks of the log ((N + 1) x 10 s, the block it
                     opened in being part play; 0 for none) with nothing
                     else sent, the status recorded (its rows' stage
                     "pause", the summary's "<stage> pause" range apart
                     from "<stage> play"), then closed;
                     pause, run the bench (the first room in play
                     first, then the frames kept from the scenes), and while
                     frames are held for the next pause unpause, pause and run
                     again (at most --pauses runs, default 4); pull after
                     each run.  The summary names each stage's range of
                     presented pictures a second and GPU ms.
  first-room-bench   restart the app, the title, load save state slot
                     --slot (default 4), --settle ticks with nothing pressed,
                     --walk ticks of the left stick up, keep the newest frame
                     as --kind (default play3, the first room in play), run the
                     bench, pull
  frame-file-bench   push --frame FILE.rddump into the remote folder, the
                     title, keep it as --kind (default room3), run the bench,
                     pull: every build timed on the same bytes
  frames-bench       every frame of --frames DIR (its manifest.tsv, else
                     each *.rddump, the kind from the name's head) pushed
                     once (passed over where the phone holds the same
                     SHA-256), a fresh start with the opening skipped, then
                     for each frame: bench-file, bench-run (--rows), pull,
                     the frame's rows cut into <label>/frames/<name>.csv and
                     indexed in <label>/frames.txt (tools/phone_report.py
                     compares two such runs frame by frame); the heat
                     checked before each frame (--cool-to waits for it);
                     the thermal gate first (below; a fresh start after it
                     when it closed the app, --no-restart or not)
  frames-capture     one play-through with nothing skipped (as
                     new-game-through, the title bench stopped once begun):
                     bench-save first, so every frame the bench keeps (the
                     opening's lamps and dark pictures, the boat's effects
                     frame, the halls, stage 40's aura frame, the first
                     room, the first room in play) is written as a file;
                     frame-save at the horsemen (stage 41, --capture-after
                     s in), the first room's letterboxed shot and the
                     pause; the files pulled into <label>/frames/ with
                     manifest.tsv (name, kind, stage, number, effects,
                     bytes, SHA-256, build, settings).  A build without
                     bench-save: the picture for a bug report (snap) at
                     each keep and moment instead, its zip's frame taken
  worst-capture      one play-through with nothing skipped (as new-game-through,
                     the title bench stopped once begun) with the game's
                     worst mode on (held-worst, left in the folder before
                     the start): each stage's slowest picture so far kept in
                     memory; at the pause after --play-seconds of play,
                     held-save writes them and they are pulled into
                     <label>/frames/ with manifest.tsv (frames-bench's
                     format, with each frame's Main tick and GPU ms) and
                     held.tsv (the game's index)
  new-game           restart the app and play a new game to the first moment
                     of control, pressing Start through every scene (for
                     saving the start a state is made from)
  touch-look         no restart: the game as it is (in play, so the camera
                     turns); the touch controls must take touches (the
                     status's touch= acts:1); the remote's own finger drags
                     the look pad right, left, down and up (drag look
                     look:DX,DY over --drag-ticks, held --drag-hold), and
                     each drag's result names the camera stick the game was
                     given before the lift and as it was pushed, with
                     Invert camera X / Y and Mirror: the stick pushed the
                     drag's way, the stick given that turned by the two
                     (each once on x, Invert up/down on y), from the live
                     pad; <label>/touch-look.txt the four rows; failed
                     when one is not
  blind-ab           no restart: the game as it is (in play); the blind test
                     (docs/port/PICTURE_GATE.md): `blind-ab --blind NAME
                     SECONDS+60` sent (the switch NAME flipped by the game at
                     random gaps of 4 to 8 s, the owner taps the screen's
                     top quarter when he sees the picture change; the
                     game's own end a minute past the host's stop), the
                     status recorded into <label>/scenes.csv for --seconds
                     (240: about 40 flips), `blind-ab stop` (its summary in
                     the run's summary), ico-pc.log pulled; read with
                     tools/phone_report.py blind <label>
  sequence           the --step PLAN[:ROWS] given (again for each step), in
                     order, each its own fresh start (the plan's own) with its
                     own label <label>-<n>-<rows or plan>, --frames shared;
                     the heat and the battery checked between steps (--cool-to
                     waits); the first failure, a GPU fault included, ends
                     it; each finished step's config.toml pulled and its
                     numbers read by tools/phone_report.py; an index
                     <label>-sequence.txt and one summary
  es-switch          Options > Graphics between Vulkan and OpenGL ES on
                     Android, which restarts the app: a fresh start at the
                     title (skip-opening), `graphics-api --es-to` (opengles)
                     sent without waiting for its end (the process ends), the
                     new run followed (the status's run changes, its Main
                     tick moves), then `graphics-api --es-answer` (keep or
                     revert) sent once the status says the countdown exists
                     (trial=waiting-button or counting; revert: the
                     second restart followed too); the log's renderer lines
                     (the trial, the switch, the probe) in the summary and
                     ico-pc.log pulled into <out>/<label>/
  release-check      a release build (no remote, no bench): --apk installed
                     (refused when its name or the log's version is a
                     release candidate's), a remote command file (ping) and a
                     bench one (bench-run) left in the remote folder, the
                     settle, the start; the title's screens to a new game by
                     keys (adb shell input keyevent) decided from the log's
                     stage and menu screen lines and the disc's region table
                     (port/core/region_<disc>.c); the new game's scenes left
                     to play --watch-seconds (600) with nothing pressed; the
                     logs (ico-pc.log, ico-pc-previous.log, last-run*.txt) and
                     config.toml pulled and read by tools/report_read.py (the
                     start-up checks' time, each unit's verdict, the 10 s
                     blocks by stage, the run before's GPU lines); the proof
                     that nothing debug answered (no status, manifest, bench
                     or frame file written, both command files left, no
                     remote or bench line); the game stopped

--at-from RUN (worst-capture, frames-capture): the moments (held-at) of a
previous run's scenes.csv, each stage's --at-worst (2) seconds with the
largest GPU ms at least --at-gap (90) Main ticks apart, left in the folder
before the start; each kept at its tick in this run and pulled with the rest.

What skips game content: the commands skip and play (Start through the
scenes), skip-opening (the boot's opening), first-room-bench's state
load (it starts in the first room), and frame-file-bench and frames-bench
(frame files, no game); --skip-opening adds skip-opening to any
plan; --skip-opening-scenes makes new-game-through press Start through the
opening before the title and stop the title bench (the lamp scenes and
their bench left out).  By default new-game-through sends nothing from the
start until the title bench has ended.

The thermal gate (new-game-through, frames-bench, and those steps of a
sequence): runs made at different thermal states are not comparable (one
scene's GPU time moved by a third between two runs of nearly one build), so
before the start Android's thermal status and headroom are read (the
running app's status, thermal= and headroom=, else `dumpsys thermalservice`:
its status, and the headroom made from its SKIN sensors' temperatures
against their SEVERE thresholds as Android makes it, (T - severe + 30) /
30, the largest); unless the status is 0 and the headroom at most
--cool-headroom (0.60), the app is closed (its quit, else a force stop), no
key is sent (the screen left as the phone keeps it) and the figures are
read again every 30 s until they are, at most --cool-timeout s (1200, also
--cool-to's bound): then the run starts all the same, marked started warm.
Neither figure readable: not gated, said.  --no-cool: no wait (the figures
still read).  <out>/<label>/run-manifest.txt records the gate's words, the
figures at its first read, at the start and at the run's end
(tools/phone_report.py's rate view prints them, STARTED WARM in capitals).
`phone_run.py thermal [--json]` prints the figures alone (read-only).

Common options: --device HOST:PORT (else $ICO_PHONE; the fixed address is
tried first, then the phone's wireless debugging services by mDNS), --adb
PATH (else $ADB, adb on PATH, $ANDROID_HOME or $ANDROID_SDK_ROOT's
platform-tools), --out DIR (else $ICO_PHONE_OUT, else ./phone-runs), --apk
FILE (installed first, data kept), --max-temp C (default 42.0: the bench is
stopped gently and the run ends above it), --skip-opening (the boot skips
the opening for this start alone), --no-gpu-fault-stop (by default a run
stops at the first GPU fault line in the app's log, read after each start
and in every pulled log: "the run before's GPU driver lines: N ..." or
"loss ladder: N ..." with N from 1; the game is then quit gently, its files
pulled into <label>/at-gpu-fault).

run's --env NAME=VALUE (again for each): a renderer or graphics backend
switch (ICO_VK_, ICO_RD_ or ICO_RHI_) for every start of the run, written to
<files>/remote/env.txt before each start (the file removed when none is
given); the game reads it before its renderer, removes it, and logs each
switch (docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "Platform switches for one
start").  surfaceflinger --label LABEL: `dumpsys SurfaceFlinger` kept in
<out>/<label>/surfaceflinger.txt and each layer's composition type printed
(the game's layers, the ones the compositor drew with the GPU: CLIENT);
new-game-through takes the same capture once in play.

run's --expect-api vulkan|opengles: the Graphics API the run must be on.
After each start (and, in a plan with no start of its own, before its first
bench-keep, bench-file or bench-run) the app's log is read for the start's
`window: Graphics API NAME (...)` line (window_host.c: the API chosen, or the
one an automatic fallback took; the last such line); another API, or none
named within API_WAIT_TICKS reads a tick apart, fails the run there, before
anything is measured (release-check starts a release build its own way and
is not checked).
With or without it, the API read (or "not named") and the one expected are
written into <out>/<label>/run-manifest.txt (api=, api_expected=).  The
new-game-through plan waits only for the status's fields and the bench's
manifest, which both backends write: it runs on OpenGL ES as on Vulkan.  A
video setting such as vsync is changed by `set` before the run (`set
vsync=false --label L`, then `restore --label L` after it), not by a switch
of the run.

A command's wait does not count down while the status says a bench run is
in progress (the run holds the game's pump and the command behind it);
bench-run's own wait does.

set changes [video] keys of the app's config.toml for a measurement: the
app stopped first, the file pulled into <out>/<label>/config-<UTC
time>.toml before any change, each key's own line rewritten (a key the
section lacks added at its end), pushed through a temporary name and read
back; only the keys of SET_KEYS (the measurement's keys of the file
port/config/config.c writes: preset, framerate, vsync, show_fps,
downsample, the upscaling rows and the effect_* rows) with their own values
(framerate: original, uncapped or a whole number 30 to 1000, as
port/game/video_options.c reads it, written quoted as the game writes it).  restore puts the oldest
copy under the label back (--from FILE: that file), the file it replaces
saved first.  Never a file outside the app's folder; no save touched.

Each run prints one summary line last, "phone_run: ..." , and exits 0 when
the plan ended as asked, 1 when it failed (the reason named: a timeout, the
connection lost, the app's process gone, the app not in front, the status
standing still, too warm, a command refused or failed), 2 for a bad call.
A failed run leaves the app as it is (not stopped): the last status is
printed whole, the latest bench run's files are pulled into
<out>/<label>/at-failure and the summary says the app was left running.
Python's standard library only; run with python3 -I.
"""
import argparse
import csv
import hashlib
import json
import os
import queue
import re
import shlex
import shutil
import subprocess
import sys
import threading
import time
import zipfile

APP = "com.defnf.icopc"
ACTIVITY = APP + "/.IcoActivity"
FILES = "/sdcard/Android/data/%s/files" % APP
REMOTE = FILES + "/remote"
TAG = "IcoRemote"
# the start's Graphics API line (window_host.c: "window: Graphics API NAME
# (chosen ...)" or "(automatic, after ...)"); the APIs --expect-api names,
# and how many reads of a start's log, a tick apart (30 s at the default
# tick), look for the line when one is expected
API_START = r"^window: Graphics API [a-z0-9]+ \("
API_START_RE = re.compile(r"^window: Graphics API ([a-z0-9]+) \(", re.M)
APIS = ("vulkan", "opengles")
API_WAIT_TICKS = 30
# the commands that begin a measurement: the API is checked before the first
# of them when the run made no start of its own
MEASURE_VERBS = ("bench-keep", "bench-file", "bench-run")
# a fresh start waits at most this long (s) for the stopped process to be gone
GONE_TIMEOUT = 30.0
# and then this many ticks more (10 s at the default tick) before the start:
# the kernel's GPU driver frees a dead process's work after its /proc entry is
# gone, and both device losses of 2026-12-01 (rc50's second start, rc57's
# first) were starts within a second of the previous process's end
START_SETTLE_TICKS = 10
TOKEN = re.compile(r"^[A-Za-z0-9_.,:+-]+$")
# --env NAME=VALUE: a renderer or graphics backend switch for the starts of
# this run, written to <files>/remote/env.txt before each start (the game's
# window_remote_env_early reads it before the renderer and removes it; the
# same rule as port/platform/remote_cmd.c ico_remote_env_line)
ENV_LINE = re.compile(r"^(ICO_VK_|ICO_RD_|ICO_RHI_)[A-Z0-9_]+=[A-Za-z0-9_.,:+-]+$")
ENV_FILE = REMOTE + "/env.txt"
# the compositor's view of the run (`dumpsys SurfaceFlinger`): its whole text
# kept in the run's folder and the game's layers' composition read from the
# hardware composer's layer table (DEVICE: an overlay plane, no GPU work of
# the compositor's; CLIENT: the compositor draws it with the GPU)
SF_DUMP = "dumpsys SurfaceFlinger"
SF_FILE = "surfaceflinger.txt"
SF_COMP = ("DEVICE", "CLIENT", "SOLID_COLOR", "CURSOR", "SIDEBAND", "DISPLAY_DECORATION")
# a GPU fault in a log the tool reads: the kernel GPU driver's faults of the
# run before (port/platform/exit_info.c, "the run before's GPU driver lines:
# N GPU faults ...", "no GPU fault ..." when none) and the starts in a row
# that lost the graphics device (port/platform/diag_host.c "loss ladder: N
# starts ..."); the run stops at the first (--no-gpu-fault-stop: on)
GPU_FAULT = "run before's GPU driver lines: [1-9]|loss ladder: [1-9]"
GPU_FAULT_RE = re.compile(GPU_FAULT)
# the app's log's last line of a run that ended (port/platform/diag_host.c: "ico_pc: the run
# ended: SIGSEGV (invalid memory access)" after a crash block), read when the status stands still
RUN_ENDED = r"^ico_pc: the run ended: "
# bench-run's ROWS (port/platform/bench_rows.h): one word of items joined by + or ,
ROWS = re.compile(r"^[A-Za-z0-9_'():.-]+([+,][A-Za-z0-9_'():.-]+)*$")
# the remote's verbs (port/platform/remote_cmd.c k_verbs; the test compares the
# two): cmd refuses any other before the phone is touched
REMOTE_VERBS = ("ping", "press", "hold", "release", "stick", "idle", "skip-opening", "title",
                "play", "skip", "pause", "unpause", "state-load", "state-save", "bench-keep",
                "bench-file", "bench-run", "bench-stop", "snap", "quit", "new-game",
                "bench-save", "frame-save", "held-at", "held-worst", "held-save", "finger",
                "drag", "graphics-api", "blind-ab", "asan-check")
# a finger's or a drag's result (window_remote.c stick_words): the camera
# stick given, as pushed, its source, the axes Invert turned and Mirror
STICK_WORDS = re.compile(r"camera stick (\d+),(\d+) \(pushed (\d+),(\d+), ([a-z ]+), Invert "
                         r"(none|x|y|x\+y), Mirror (on|off), read (\d+)\); touch holds ([^;\s]+)")


class PhoneError(Exception):
    """kind: timeout, connection, crashed, background, hung, warm, refused,
    failed, usage"""

    def __init__(self, kind, msg):
        Exception.__init__(self, msg)
        self.kind = kind
        self.msg = msg


def gpu_fault_lines(text):
    """the lines of a log's text that name a GPU fault (GPU_FAULT)"""
    return [ln.strip() for ln in text.splitlines() if GPU_FAULT_RE.search(ln)]


def find_adb(given):
    if given:
        return given
    if os.environ.get("ADB"):
        return os.environ["ADB"]
    found = shutil.which("adb")
    if found:
        return found
    for var in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        root = os.environ.get(var)
        if root and os.path.isfile(os.path.join(root, "platform-tools", "adb")):
            return os.path.join(root, "platform-tools", "adb")
    raise PhoneError("usage", "no adb: give --adb, set $ADB or put adb on PATH")


def parse_kv(text):
    """a remote file's key=value lines: (the keys, whole: its last line is
    end=1). path.<name> keys go into "paths", file= lines into "file" (a
    list)."""
    out = {"paths": {}, "file": []}
    whole = False
    for line in text.splitlines():
        if "=" not in line:
            continue
        k, v = line.split("=", 1)
        whole = False
        if k == "end":
            whole = v == "1"
        elif k.startswith("path."):
            out["paths"][k[5:]] = v
        elif k == "file":
            out["file"].append(v)
        else:
            out[k] = v
    return out, whole


def parse_status(text):
    """status.txt; None when it is not whole or has no seq"""
    out, whole = parse_kv(text)
    del out["file"]
    return out if whole and "seq" in out else None


def parse_line(line):
    """an IcoRemote logcat line's key=value words"""
    out = {}
    for w in line.split():
        if "=" in w:
            k, v = w.split("=", 1)
            out[k] = v
    return out


def fnum(st, key, default=0.0):
    try:
        return float(str(st.get(key, default)).split()[0])
    except (ValueError, IndexError):
        return default


def num(st, key, default=0):
    try:
        return int(str(st.get(key, default)).split()[0])
    except (ValueError, IndexError):
        return default


class Phone:
    def __init__(self, adb, device, tick=1.0, hung_after=20.0, max_temp=42.0, log=None,
                 health_every=5.0, stop_battery=15, falling_under=25, fault_stop=True):
        # the adb program, or a list (a program and its first arguments: the
        # tests' fake)
        self.adb = list(adb) if isinstance(adb, (list, tuple)) else [adb]
        self.health_every = health_every
        self.health_at = None
        self.device = device
        self.serial = device
        self.tick = tick
        self.hung_after = hung_after
        self.max_temp = max_temp
        # the battery guard: the level (percent) at which a run stops gently,
        # and the level under which a falling level while not charging stops
        # it too (the game's load can drain it faster than a charger fills it)
        self.stop_battery = stop_battery
        self.falling_under = falling_under
        self.last_level = None
        self.guard = True  # off while a battery stop itself runs
        # a GPU fault line in the app's log (GPU_FAULT) ends the run: read on
        # the phone after each start and in every pulled ico-pc.log
        self.fault_stop = fault_stop
        self.log = log or (lambda s: print("[phone_run] " + s, flush=True))
        self.next_id = 0
        self.last_seq = None
        self.last_seq_at = None
        # --env's lines, written before every start (launch); none: the file
        # removed so a start is plain
        self.env_lines = []
        # --expect-api (None: any) and the API the start's log named; the
        # run's folder and its run-manifest.txt's keys (the cool-down gate's
        # dict when it made one: the API's keys kept in it)
        self.expect_api = None
        self.api = None
        self.api_seen = False
        self.api_kv = {}
        self.run_dest = None
        self.run_manifest = None

    # ------------------------------------------------------------ adb

    def run(self, args, timeout=60, serial=True, check=False):
        cmd = self.adb + (["-s", self.serial] if serial and self.serial else []) + args
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        except subprocess.TimeoutExpired:
            raise PhoneError("timeout", "adb %s gave no answer in %d s" % (" ".join(args), timeout))
        except OSError as e:
            raise PhoneError("usage", "adb could not be run (%s): %s" % (self.adb, e))
        if check and r.returncode != 0:
            raise PhoneError("failed", "adb %s: %s" % (" ".join(args),
                                                        (r.stderr or r.stdout).strip()))
        return r.returncode, r.stdout, r.stderr

    def shell(self, command, timeout=60, check=False):
        return self.run(["shell", command], timeout=timeout, check=check)

    def online(self):
        rc, out, _ = self.run(["get-state"], timeout=15)
        return rc == 0 and out.strip() == "device"

    def connect(self):
        """the fixed address first, then the phone's wireless debugging
        services by mDNS (their port changes when it is turned off and on)"""
        if self.serial and self.online():
            return self.serial
        if not self.device:
            raise PhoneError("usage", "no phone: give --device HOST:PORT or set $ICO_PHONE")
        tried = []
        rc, out, _ = self.run(["connect", self.device], timeout=20, serial=False)
        tried.append(self.device)
        self.serial = self.device
        if rc == 0 and ("connected to" in out) and self.online():
            self.log("connected to %s" % self.device)
            return self.serial
        host = self.device.rsplit(":", 1)[0]
        rc, out, _ = self.run(["mdns", "services"], timeout=20, serial=False)
        for line in out.splitlines():
            m = re.search(r"(_adb-tls-connect|_adb)\._tcp\.?\s+(\d+\.\d+\.\d+\.\d+):(\d+)", line)
            if not m or m.group(2) != host:
                continue
            addr = "%s:%s" % (m.group(2), m.group(3))
            if addr in tried:
                continue
            tried.append(addr)
            rc, out2, _ = self.run(["connect", addr], timeout=20, serial=False)
            self.serial = addr
            if rc == 0 and "connected to" in out2 and self.online():
                self.log("connected to %s (found by mDNS; %s did not answer)"
                         % (addr, self.device))
                return self.serial
        self.serial = self.device
        raise PhoneError("connection", "the phone does not answer at %s (tried %s)"
                         % (self.device, ", ".join(tried)))

    def ensure(self):
        if not self.online():
            self.log("the connection dropped: connecting again")
            self.connect()

    # ------------------------------------------------------------ reads

    def status(self):
        rc, out, _ = self.shell("cat %s/status.txt 2>/dev/null" % REMOTE, timeout=20)
        st = parse_status(out) if rc == 0 else None
        if st is not None:
            seq = num(st, "seq", -1)
            now = time.monotonic()
            if seq != self.last_seq:
                self.last_seq = seq
                self.last_seq_at = now
        return st

    def battery_c(self):
        return self.battery()["temp"]

    def battery(self):
        """dumpsys battery: the level (percent), the status (2 charging, 3
        discharging, 4 not charging, 5 full) and the temperature (C); None
        for a field not read"""
        rc, out, _ = self.shell("dumpsys battery", timeout=20)
        out = out if rc == 0 else ""

        def field(name):
            m = re.search(r"^\s*%s:\s*(-?\d+)" % name, out, re.M)
            return int(m.group(1)) if m else None

        t = field("temperature")
        return {"level": field("level"), "status": field("status"),
                "temp": t / 10.0 if t is not None else None}

    def battery_guard(self, b=None):
        """raises PhoneError("battery") when the level is under stop_battery,
        or when the phone is not charging (status not 2 or 5) and the level
        has fallen since the last read while under falling_under"""
        b = b or self.battery()
        lv, stt = b["level"], b["status"]
        prev, self.last_level = self.last_level, lv if lv is not None else self.last_level
        if lv is None:
            return b
        if lv < self.stop_battery:
            raise PhoneError("battery", "the battery is at %d %% (status %s), under the stop "
                             "level %d %%" % (lv, stt, self.stop_battery))
        if (stt not in (2, 5) and lv < self.falling_under and prev is not None and lv < prev):
            raise PhoneError("battery", "the battery fell from %d to %d %% while not charging "
                             "(status %s), under %d %%" % (prev, lv, stt, self.falling_under))
        return b

    def pid(self):
        rc, out, _ = self.shell("pidof %s" % APP, timeout=20)
        return out.strip() if rc == 0 else ""

    def in_front(self):
        rc, out, _ = self.shell("dumpsys activity activities | grep -E "
                                "'topResumedActivity|mResumedActivity'", timeout=20)
        return rc == 0 and APP in out

    def health(self, st, running=True):
        """raises PhoneError naming what is wrong: the status standing still
        (each call), then once every health_every seconds the connection,
        the process, the activity in front and the heat"""
        now = time.monotonic()
        # only once the game's Main tick has begun: before it the app may be
        # preparing its graphics (minutes on a phone's first start), when the
        # window's loop that writes the status does not turn
        ticking = st is not None and num(st, "main_tick") > 0
        if (running and ticking and self.last_seq_at is not None
                and now - self.last_seq_at > self.hung_after):
            # a status that stands still because the process is gone is a crash, not a held
            # loop (two runs of 2026-12-12 were called held while their logs ended in a
            # SIGSEGV inside the GPU driver): the process asked for first
            if not self.pid():
                raise PhoneError("crashed", "the app's process is gone (a crash or a close): "
                                 "its status stopped at seq %s %.0f s before"
                                 % (self.last_seq, now - self.last_seq_at))
            # the process still there (the system's crash dump may hold it for a while): the
            # app's own log says whether its run ended (the crash block's last line)
            rc, out, _ = self.shell("grep -E %s %s/logs/ico-pc.log 2>/dev/null"
                                    % (shlex.quote(RUN_ENDED), FILES), timeout=30)
            ended = [ln.strip() for ln in (out or "").splitlines() if ln.strip()] if rc == 0 else []
            if ended:
                raise PhoneError("crashed", "the app's log says \"%s\": its status stopped at "
                                 "seq %s %.0f s before" % (ended[-1], self.last_seq,
                                                           now - self.last_seq_at))
            raise PhoneError("hung", "the status stopped advancing (seq %s for %.0f s): the "
                             "game's loop is held" % (self.last_seq, now - self.last_seq_at))
        if self.health_at is not None and now - self.health_at < self.health_every:
            return
        self.health_at = now
        if not self.online():
            try:
                self.connect()
            except PhoneError as e:
                raise PhoneError("connection", "the connection was lost: " + e.msg)
        if running and not self.pid():
            raise PhoneError("crashed", "the app's process is gone (a crash or a close)")
        if running and not self.in_front():
            raise PhoneError("background", "the app is not in front")
        b = self.battery_guard() if self.guard else self.battery()
        c = b["temp"]
        if c is not None and c > self.max_temp:
            raise PhoneError("warm", "the battery is at %.1f C (the limit %.1f C)"
                             % (c, self.max_temp))

    # ------------------------------------------------------------ waits

    def _logcat(self):
        """the IcoRemote lines from now, on a queue (None at their end)"""
        q = queue.Queue()
        cmd = self.adb + ["-s", self.serial, "logcat", "-v", "raw", "-s", TAG + ":I", "-T", "1"]
        try:
            p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                 text=True)
        except OSError:
            q.put(None)
            return None, q

        def pump():
            for line in p.stdout:
                q.put(line.rstrip("\n"))
            q.put(None)

        threading.Thread(target=pump, daemon=True).start()
        return p, q

    def wait(self, pred, what, timeout, running=True, bench_holds=False):
        """block until pred(status) is true: on each IcoRemote line (or a tick
        without one) the status is read and the phone's health checked; a
        timeout or a health problem raises PhoneError.  bench_holds: while the
        status says a bench run is in progress (it holds the game's pump, a
        command waits behind it) the timeout does not count down"""
        deadline = time.monotonic() + timeout
        st = self.status()
        if st is not None and pred(st):
            return st
        p, q = self._logcat()
        ended = False
        held_s = 0.0
        then = time.monotonic()
        try:
            while True:
                now = time.monotonic()
                if bench_holds and st is not None and st.get("bench") == "running":
                    deadline += now - then
                    held_s += now - then
                then = now
                left = deadline - now
                if left <= 0:
                    raise PhoneError("timeout", "%s: not seen in %.0f s%s (last status: %s)"
                                     % (what, timeout,
                                        " (and %.0f s of a bench run not counted)" % held_s
                                        if held_s >= 1 else "", brief(st)))
                if not ended:
                    try:
                        item = q.get(timeout=min(self.tick, left))
                        if item is None:
                            ended = True
                    except queue.Empty:
                        pass
                else:
                    # the log stream ended: the status file alone, read once a
                    # tick (a blocking read on a queue that gets nothing more)
                    try:
                        q.get(timeout=min(self.tick, left))
                    except queue.Empty:
                        pass
                st = self.status() or st
                if st is not None and pred(st):
                    return st
                self.health(st, running)
        finally:
            if p is not None:
                p.kill()
                p.wait()

    # ------------------------------------------------------------ commands

    def send(self, words):
        for w in words:
            if not TOKEN.match(w):
                raise PhoneError("usage", "a command word may hold letters, digits and _.,+- "
                                 "alone: %r" % w)
        st = self.status()
        base = max(num(st or {}, "cmd_seen"), num(st or {}, "cmd_last"), self.next_id)
        cid = base + 1
        self.next_id = cid
        line = "%d %s" % (cid, " ".join(words))
        tmp = "%s/.cmd-%d.tmp" % (REMOTE, cid)
        dst = "%s/cmd-%d.txt" % (REMOTE, cid)
        rc, out, err = self.shell("mkdir -p %s && echo %s > %s && mv %s %s"
                                  % (REMOTE, shlex.quote(line), tmp, tmp, dst), timeout=20)
        if rc != 0:
            raise PhoneError("failed", "the command could not be written: %s"
                             % (err or out).strip())
        return cid

    def cmd(self, words, timeout=120, wait=True, bench_holds=True):
        """a command sent and its end waited for; bench_holds (all but
        bench-run's own wait): a bench run in progress holds the command
        behind it, so its time is not counted against the timeout"""
        if words and words[0] in MEASURE_VERBS and not self.api_seen and self.run_dest:
            self.api_check()  # a plan with no start of its own: before measuring
        cid = self.send(words)
        self.log("command %d: %s" % (cid, " ".join(words)))
        if not wait:
            return cid, None
        st = self.wait(lambda s: num(s, "cmd_last") >= cid and num(s, "cmd_running") != cid,
                       "command %d (%s) to end" % (cid, " ".join(words)), timeout,
                       bench_holds=bench_holds)
        if num(st, "cmd_last") == cid and st.get("cmd_last_state") != "done":
            raise PhoneError("refused" if st.get("cmd_last_state") == "refused" else "failed",
                             "command %d (%s) %s: %s" % (cid, " ".join(words),
                                                         st.get("cmd_last_state"),
                                                         st.get("cmd_last_result")))
        self.log("command %d: %s: %s" % (cid, st.get("cmd_last_state"),
                                         st.get("cmd_last_result")))
        return cid, st

    # ------------------------------------------------------------ the app

    def follow_restart(self, old_run, timeout):
        """the app restarting itself (Options > Graphics between Vulkan and
        OpenGL ES on Android: port/platform/gfx_trial.h): the status read
        once a tick, the process allowed to be gone meanwhile, until a run
        other than old_run has a Main tick; that status.  Not seen in
        timeout s raises PhoneError("timeout")"""
        t0 = time.monotonic()
        tick = threading.Event()
        gone = False
        while True:
            st = self.status()
            if st is not None and st.get("run") not in (None, old_run) and \
                    num(st, "main_tick") > 0 and self.pid():
                self.log("the app started again (run %s, %s)" % (
                    st.get("run"), "its process was seen gone" if gone else "quickly"))
                return st
            gone = gone or not self.pid()
            if time.monotonic() - t0 >= timeout:
                raise PhoneError("timeout", "the app's restart: no new run in %.0f s (last "
                                 "status: %s; the process %s)" % (
                                     timeout, brief(st), "was gone" if gone else "stayed"))
            tick.wait(self.tick)

    def install(self, apk):
        self.log("installing %s (data kept)" % apk)
        rc, out, err = self.run(["install", "-r", apk], timeout=600)
        if rc != 0 or "Success" not in out:
            raise PhoneError("failed", "the install failed: %s" % (err or out).strip())

    def wait_gone(self, pids, timeout=None):
        """after a stop: pidof read once a tick until it names none of pids
        (the stopped process reaped, its files and its GPU device closed by
        the kernel); the seconds it took.  A process still there after
        timeout s raises PhoneError: a start beside it is not a fresh one"""
        timeout = GONE_TIMEOUT if timeout is None else timeout
        t0 = time.monotonic()
        tick = threading.Event()
        while True:
            now = self.pid().split()
            left = [p for p in pids if p in now]
            if not left:
                return time.monotonic() - t0
            if time.monotonic() - t0 >= timeout:
                raise PhoneError("failed", "the app's process %s still there %.0f s after its "
                                 "stop: no new start beside it" % (" ".join(left), timeout))
            tick.wait(self.tick)

    def launch(self, boot=(), timeout=600):
        """a fresh start: the stale command files removed, boot's commands
        left for the start (skip-opening), the app stopped, its process
        waited for until it is gone, and started; the status of the new run
        returned"""
        old = (self.status() or {}).get("run")
        self.shell("mkdir -p %s && rm -f %s/cmd-*.txt %s/.cmd-*.tmp" % (REMOTE, REMOTE, REMOTE),
                   timeout=20, check=True)
        self.put_env()
        for words in boot:
            self.send(words)
        before = self.pid().split()
        t0 = time.monotonic()
        self.shell("am force-stop %s" % APP, timeout=30, check=True)
        # the stopped process gone before the new one starts: a start a second
        # after a stop began its GPU work while the old process may still have
        # been closing (two starts of this kind each met a GPU fault in their
        # first seconds; docs/port/ANDROID_REMOTE.md)
        gone = self.wait_gone(before) if before else 0.0
        threading.Event().wait(START_SETTLE_TICKS * self.tick)
        self.shell("am start -n %s" % ACTIVITY, timeout=30, check=True)
        self.log("the app stopped%s; started %.1f s after the stop"
                 % (" (process %s gone %.1f s after it)" % (" ".join(before), gone)
                    if before else " (no process was running)", time.monotonic() - t0))
        self.last_seq = self.last_seq_at = None
        st = self.wait(lambda s: s.get("run") and s.get("run") != old,
                       "the app's new run", timeout, running=False)
        self.next_id = num(st, "cmd_seen")
        self.log("the app runs: %s %s (commit %s), run %s"
                 % (st.get("version"), st.get("stage"), st.get("commit"), st.get("run")))
        self.fault_check_phone()
        if self.run_dest:
            self.api_check()
        return st

    def api_check(self):
        """the start's Graphics API (API_START_RE's last line in the app's
        log, read again every tick, API_WAIT_TICKS reads at most, when one
        is expected) into run-manifest.txt (api=, api_expected=); with
        --expect-api another API, or none named, fails the run here:
        PhoneError("api")"""
        reads = 0
        while True:
            rc, out, _ = self.shell("grep -E %s %s 2>/dev/null" % (shlex.quote(API_START), LOG),
                                    timeout=30)
            reads += 1
            names = API_START_RE.findall(out or "") if rc == 0 else []
            api = names[-1] if names else None
            if api is not None or self.expect_api is None or reads >= API_WAIT_TICKS:
                break
            threading.Event().wait(self.tick)
        self.api, self.api_seen = api, True
        self.api_kv = {"api": api or "not named",
                       "api_expected": self.expect_api or "any (no --expect-api)"}
        if self.run_manifest is not None:
            self.run_manifest.update(self.api_kv)
        manifest_merge(self.run_dest, self.api_kv)
        if self.expect_api is not None and api != self.expect_api:
            raise PhoneError("api", "the start's Graphics API is %s, not %s (--expect-api): "
                             "nothing measured" % (
                                 api if api else "not named in its log (no \"window: Graphics "
                                 "API NAME (\" line in %d reads)" % reads, self.expect_api))
        self.log("Graphics API %s%s" % (api or "not named in the log",
                                        " (as --expect-api asked)" if self.expect_api else ""))

    def put_env(self):
        """--env's switches into the start's switch file (ENV_FILE), or the
        file removed when there are none (a file a crashed start left)"""
        if not self.env_lines:
            self.shell("rm -f %s" % ENV_FILE, timeout=20, check=True)
            return
        text = "".join(ln + "\n" for ln in self.env_lines)
        self.shell("printf %%s %s > %s.tmp && mv %s.tmp %s"
                   % (shlex.quote(text), ENV_FILE, ENV_FILE, ENV_FILE), timeout=20, check=True)
        self.log("switches for the start (%s): %s" % (ENV_FILE, " ".join(self.env_lines)))

    def fault_check_phone(self):
        """the app's log on the phone read for a GPU fault line (the start's
        own lines say whether the run before met one and how many starts
        in a row lost the device): PhoneError("gpu-fault") at the first"""
        if not self.fault_stop:
            return
        rc, out, _ = self.shell("grep -E %s %s/logs/ico-pc.log 2>/dev/null"
                                % (shlex.quote(GPU_FAULT), FILES), timeout=30)
        lines = gpu_fault_lines(out or "") if rc == 0 else []
        if lines:
            raise PhoneError("gpu-fault", "the app's log names a GPU fault: %s" % lines[0])

    def fault_check_file(self, path):
        if not self.fault_stop or os.path.basename(path) != "ico-pc.log":
            return
        try:
            with open(path, errors="replace") as f:
                lines = gpu_fault_lines(f.read())
        except OSError:
            return
        if lines:
            raise PhoneError("gpu-fault", "%s names a GPU fault: %s" % (path, lines[0]))

    def manifest(self):
        rc, out, _ = self.shell("cat %s/manifest.txt 2>/dev/null" % REMOTE, timeout=20)
        if rc != 0:
            return None
        m, whole = parse_kv(out)
        return m if whole and "bench_run" in m else None

    def bench_quiet(self, timeout):
        """a bench run the app began by itself (at the title, with the
        opening's frames) stopped, so the commands after it are not held"""
        st = self.status() or {}
        if st.get("bench") != "running":
            return
        self.log("a bench run began by itself: stopping it")
        self.send(["bench-stop"])
        self.wait(lambda s: s.get("bench") != "running", "the bench to stop", timeout)

    def pull(self, dest, extra=("remote/status.txt", "remote/manifest.txt"), check=True):
        """the manifest's files (and extra) into dest; the paths pulled; a
        pulled ico-pc.log naming a GPU fault raises PhoneError("gpu-fault")
        (check False: not read, for the pulls after a failure)"""
        m = self.manifest()
        if m is None:
            raise PhoneError("failed", "no whole manifest.txt on the phone (no bench run ended?)")
        os.makedirs(dest, exist_ok=True)
        got = []
        for rel in list(m["file"]) + list(extra):
            src = rel if rel.startswith("/") else "%s/%s" % (FILES, rel)
            local = os.path.join(dest, os.path.basename(rel))
            rc, out, err = self.run(["pull", src, local], timeout=300)
            if rc != 0:
                raise PhoneError("failed", "%s could not be pulled: %s" % (rel,
                                                                          (err or out).strip()))
            got.append(local)
        if check:
            for local in got:
                self.fault_check_file(local)
        return m, got


def brief(st):
    if not st:
        return "none read"
    return "seq %s stage %s screen %s control %s bench %s cmd %s %s" % (
        st.get("seq"), st.get("stage"), st.get("screen"), st.get("control"), st.get("bench"),
        st.get("cmd_last"), st.get("cmd_last_state"))


# ------------------------------------------------------------ the plans


def bench_and_pull(ph, args, label, steps):
    """bench-run with the heat watched, then the manifest's files pulled"""
    bench_run_gently(ph, args)
    dest = os.path.join(args.out, label)
    m, got = ph.pull(dest)
    steps.append("bench ended (%s): %s of %s frames timed, %s rows, %s of %s pictures differing"
                 % (m.get("ended"), m.get("frames_timed"), m.get("frames"), m.get("rows"),
                    m.get("pictures_differing"), m.get("pictures_compared")))
    return dest, got


def plan_first_room(ph, args, steps):
    boot = [["skip-opening"]] if args.skip_opening else []
    ph.launch(boot, timeout=args.start_timeout)
    ph.cmd(["title"], timeout=args.helper_timeout)
    ph.bench_quiet(args.helper_timeout)
    _, st = ph.cmd(["state-load", str(args.slot)], timeout=180)
    load = st.get("load", "")
    steps.append("load %s" % load)
    if not load.startswith("exact") and not args.allow_checkpoint:
        raise PhoneError("failed", "slot %d did not resume exactly (%s): this build's frame is "
                         "not the same start (--allow-checkpoint to bench it anyway)"
                         % (args.slot, load))
    if args.settle > 0:
        ph.cmd(["idle", str(args.settle)], timeout=args.helper_timeout)
    if args.walk > 0:
        ph.cmd(["stick", "l", "up", str(args.walk)], timeout=args.helper_timeout)
    _, st = ph.cmd(["bench-keep", args.kind], timeout=60)
    steps.append("kept %s at Main tick %s (%s ticks after the load): %s"
                 % (args.kind, st.get("main_tick"),
                    num(st, "main_tick") - num(st, "load_tick"), st.get("cmd_last_result")))
    return bench_and_pull(ph, args, args.label, steps)


def plan_frame_file(ph, args, steps):
    if not args.frame or not os.path.isfile(args.frame):
        raise PhoneError("usage", "frame-file-bench needs --frame FILE.rddump")
    name = os.path.basename(args.frame)
    if not name.endswith(".rddump") or not TOKEN.match(name):
        raise PhoneError("usage", "the frame's name must end in .rddump and hold letters, digits "
                         "and _.,+- alone")
    ph.run(["push", args.frame, "%s/%s" % (REMOTE, name)], timeout=300, check=True)
    if args.restart:
        boot = [["skip-opening"]] if args.skip_opening else []
        ph.launch(boot, timeout=args.start_timeout)
        ph.cmd(["title"], timeout=args.helper_timeout)
    ph.bench_quiet(args.helper_timeout)
    _, st = ph.cmd(["bench-file", args.kind, name], timeout=120)
    steps.append("frame %s as %s" % (name, args.kind))
    return bench_and_pull(ph, args, args.label, steps)


class SceneLog:
    """the status once a second into a CSV, and each stage's range of
    presented pictures a second and GPU ms"""

    COLUMNS = ("uptime", "stage_no", "stage", "screen", "control", "first_room", "fps",
               "gpu_ms", "main_tick", "thermal", "battery_c")

    def __init__(self, path, every=1.0):
        self.path = path
        self.every = every
        self.at = None
        self.rows = 0
        self.ranges = {}  # stage_no -> [fps lo, hi, gpu lo, hi]
        self.order = []
        with open(path, "w") as f:
            f.write(",".join(self.COLUMNS) + "\n")

    def add(self, st):
        now = time.monotonic()
        if self.at is not None and now - self.at < self.every:
            return
        self.at = now
        with open(self.path, "a") as f:
            f.write(",".join(str(st.get(k, "")).replace(",", " ") for k in self.COLUMNS) + "\n")
        self.rows += 1
        # play apart from the stage's scenes (the first room's shot), and the
        # pause menu apart from both (new-game-through's paused hold)
        stage = st.get("stage_no", "?") + (" pause" if st.get("stage") == "pause" else
                                           " play" if st.get("control") == "1" else "")
        try:
            fps = float(st.get("fps", ""))
        except ValueError:
            fps = None
        try:
            gpu = float(st.get("gpu_ms", ""))
        except ValueError:
            gpu = None
        if stage not in self.ranges:
            self.ranges[stage] = [None, None, None, None]
            self.order.append(stage)
        r = self.ranges[stage]
        if fps is not None:
            r[0] = fps if r[0] is None else min(r[0], fps)
            r[1] = fps if r[1] is None else max(r[1], fps)
        if gpu is not None:
            r[2] = gpu if r[2] is None else min(r[2], gpu)
            r[3] = gpu if r[3] is None else max(r[3], gpu)

    def summary(self):
        def rng(lo, hi, unit):
            return "none" if lo is None else "%.1f-%.1f%s" % (lo, hi, unit)
        return ", ".join("stage %s %s fps GPU %s" % (k, rng(r[0], r[1], ""),
                                                      rng(r[2], r[3], " ms"))
                         for k, r in ((k, self.ranges[k]) for k in self.order))


class Settled:
    """the boy in play in the first room, held: control=1 and first_room=1
    for at least `ticks` Main ticks across the statuses read.  On a
    phone the layout of each scene's change was seen to flip to the play layout
    for three or four ticks, and control reads 1 there: at the first room's
    start that is before its letterboxed camera shot, not play
    (docs/port/ANDROID_REMOTE.md).  A status read outside it starts again."""

    def __init__(self, ticks):
        self.ticks = ticks
        self.since = None

    def __call__(self, st):
        if st.get("control") == "1" and st.get("first_room") == "1":
            t = num(st, "main_tick")
            if self.since is None or t < self.since:
                self.since = t
            return t - self.since >= self.ticks
        self.since = None
        return False


KINDS = ("lamps-volume", "lamps", "dark", "sun", "pause", "boat", "hall43", "hall45", "room3",
         "effects", "play3", "deja")  # bench_plan.h's ICO_BENCH_* order


def bench_baselines(path, seen=None):
    """each frame's baseline (its first row, variant 0) in a bench CSV:
    "<kind>#<number> <picture> ms GPU <gpu> ms" joined by ', '.  seen: the
    frames named already (the process's CSV holds every run before), left
    out and added to"""
    out = []
    seen = set() if seen is None else seen
    earlier = bool(seen)
    try:
        with open(path, newline="") as f:
            for row in csv.DictReader(f):
                if row.get("frame") == "frame":
                    continue  # the header again before a later frame's rows
                key = (row.get("frame"), row.get("number"))
                if key in seen:
                    continue
                seen.add(key)
                try:
                    kind = KINDS[int(row.get("kind", ""))]
                except (ValueError, IndexError):
                    kind = "kind %s" % row.get("kind")
                out.append("%s#%s %s ms GPU %s ms" % (kind, row.get("number"),
                                                      row.get("picture_ms"), row.get("gpu_ms")))
    except OSError:
        return "no CSV"
    return ", ".join(out) if out else ("no new frame's rows" if earlier else "no rows")


# The title's time-out: on the title menu with nothing pressed the game
# counts (60 - systemStatus[0] * 10) / systemStatus[1] * 10 Main ticks
# (ico2/script/src/op.c, tick(): 300 at the game's 30 ticks a second, 10 s of
# its time) and then switches to the attract movie (stage 57 or 58).  A title
# bench holds the game, so the count runs only between the runs: on the phone
# (rc6) the title came up at Main tick 2685, the first run held it at 2708,
# the second at 2770, and the files' pull after the second let it run on to
# the movie at tick 2979.  So New Game follows one title run by default, and
# a last run that leaves nothing held has its files pulled after New Game is
# taken: between its end and the command only the status reads pass (with
# frames still held at the bound the game begins another run by itself,
# which holds it again).
TITLE_BENCHES_DEFAULT = 1


def title_benches(ph, args, dest, log, steps):
    """the title bench (begun) waited to its end by itself; while the frames
    it could not time in its cap are held at the title, the game begins
    another title bench by itself: each waited for (its start at most
    --title-bench-wait, its end --bench-timeout), nothing sent, at most
    --title-benches runs.  Each run's files are pulled into title/<n>; a
    run that leaves nothing held (no run follows it) by the function
    returned (None: nothing left to pull), which the plan calls once New
    Game is taken: the title's time-out counts while the game runs"""
    seen = set()
    n = runs = held = 0
    while True:
        n += 1
        before = runs
        if n > 1:
            try:
                ph.wait(lambda s: log.add(s) or s.get("bench") == "running" or
                        num(s, "bench_runs") > before,
                        "title bench %d to begin" % n, args.title_bench_wait)
            except PhoneError as e:
                if e.kind != "timeout":
                    raise
                steps.append("no title bench %d began in %.0f s with %d frames held: on to New "
                             "Game" % (n, args.title_bench_wait, held))
                return None
        floor = 1 if n == 1 else before + 1
        st = ph.wait(lambda s: log.add(s) or (num(s, "bench_runs") >= floor and
                                              s.get("bench") != "running"),
                     "title bench %d to end" % n, args.bench_timeout)
        runs = num(st, "bench_runs")

        def pull(n=n, st=st):
            sub = os.path.join(dest, "title", str(n))
            m, _ = ph.pull(sub)
            got = num(m, "held") if "held" in m else num(st, "bench_held")
            csvs = [f for f in m.get("file", []) if f.endswith(".csv")]
            base = bench_baselines(os.path.join(sub, os.path.basename(csvs[0])), seen) \
                if csvs else "no CSV"
            steps.append("title bench %d ended (%s): %s of %s frames timed, %s rows, %d held; "
                         "baselines: %s" % (n, m.get("ended"), m.get("frames_timed"),
                                            m.get("frames"), m.get("rows"), got, base))
            if got > 0 and n >= args.title_benches:
                steps.append("%d frames still held at the title after %d title benches "
                             "(--title-benches): on to New Game (the game may begin another "
                             "title bench before it takes New Game)" % (got, n))
            return got

        if num(st, "bench_held") == 0:
            return pull  # no run follows: pulled once New Game is taken
        held = pull()  # a run may follow: its files are the newest after it
        if held == 0 or n >= args.title_benches:
            return None


def plan_new_game_through(ph, args, steps):
    boot = [["skip-opening"]] if args.skip_opening else []
    dest = os.path.join(args.out, args.label)
    os.makedirs(dest, exist_ok=True)
    # the status recorded once a second (the wait's own tick: --tick, 1 s)
    # from the start's first status on: the opening's lamp scenes, the title
    # bench, the new game's scenes
    gate, rm = cool_gate(ph, args, dest, "new-game-through")
    steps.append(gate)
    log = SceneLog(os.path.join(dest, "scenes.csv"), every=args.tick)
    log.add(ph.launch(boot, timeout=args.start_timeout))
    last_pull = None
    if args.skip_opening_scenes:
        # the old way: Start through the attract opening, the title bench
        # stopped (skips game content)
        ph.cmd(["title"], timeout=args.helper_timeout)
        ph.bench_quiet(args.helper_timeout)
        steps.append("the opening skipped to the title (--skip-opening-scenes), no title bench")
    else:
        # no input at all: the opening plays to the title by itself, and the
        # bench runs at the title on the opening's frames to its own end
        st = ph.wait(lambda s: log.add(s) or s.get("stage") == "title",
                     "the game reaching the title by itself", args.scenes_timeout)
        try:
            st = ph.wait(lambda s: log.add(s) or s.get("bench") == "running" or
                         num(s, "bench_runs") > 0,
                         "the title bench to begin", args.title_bench_wait)
        except PhoneError as e:
            if e.kind != "timeout":
                raise
            steps.append("no title bench in %.0f s (no frame of the opening kept: %s)"
                         % (args.title_bench_wait, (ph.status() or {}).get("bench_list")))
        else:
            last_pull = title_benches(ph, args, dest, log, steps)
    # the first command since the start: the title's own presses to New
    # Game (Start through the attract movie if the menu gave way to it),
    # then the last title run's files
    _, st0 = ph.cmd(["new-game"], timeout=args.helper_timeout)
    if last_pull is not None:
        last_pull()
    # from here nothing is sent until the boy is in play in the first room:
    # every scene of the new game plays in full
    log.add(st0)
    held = Settled(args.control_settle)
    st = ph.wait(lambda s: log.add(s) or held(s),
                 "the boy in play in the first room for %d ticks (the scenes played through)"
                 % args.control_settle, args.scenes_timeout)
    steps.append("in play in the first room at Main tick %s" % st.get("main_tick"))
    if args.walk > 0:
        ph.cmd(["stick", "l", "up", str(args.walk)], timeout=args.helper_timeout)
    # the bench keeps the first room's play frame by itself after 60 pictures
    # of play (bench_plan.h ICO_BENCH_PLAY3): waited for before the pause
    try:
        st = ph.wait(lambda s: log.add(s) or "play3@" in s.get("bench_list", ""),
                     "the first room's play frame kept", args.keep_timeout)
        steps.append("kept: %s" % st.get("bench_list"))
    except PhoneError as e:
        if e.kind != "timeout":
            raise
        steps.append("no first room play frame kept in %.0f s (kept: %s)"
                     % (args.keep_timeout, (ph.status() or {}).get("bench_list")))
    if args.play_seconds > 0:
        # play measured before the pause: nothing sent, the status recorded
        # (the game's log closes a 10 s block of "stage 3 play" in it)
        t0 = float((ph.status() or {}).get("uptime", 0) or 0)
        st = ph.wait(lambda s: log.add(s) or
                     float(s.get("uptime", 0) or 0) >= t0 + args.play_seconds,
                     "%.0f s of play in the first room" % args.play_seconds,
                     args.play_seconds + 60)
        steps.append("%.0f s of play recorded" % args.play_seconds)
    steps.append(sf_capture(ph, dest, "in play"))
    if args.paused_blocks > 0:
        steps.append(paused_hold(ph, args, log))
    steps.append(log.summary())
    got = []
    runs = 0
    m = {}
    for n in range(max(1, args.pauses)):
        ph.battery_guard()  # between benches
        if n > 0:
            ph.cmd(["unpause"], timeout=args.helper_timeout)
        ph.cmd(["pause"], timeout=args.helper_timeout)
        bench_run_gently(ph, args)
        m, got = ph.pull(dest)
        runs += 1
        held = num(m, "held")
        steps.append("pause %d: bench ended (%s): %s of %s frames timed, %s rows, %s held (%s)"
                     % (runs, m.get("ended"), m.get("frames_timed"), m.get("frames"),
                        m.get("rows"), held, m.get("list")))
        if held == 0:
            break
    steps.append(pull_config(ph, dest))
    steps.append(cool_end(ph, dest, rm))
    got.append(log.path)
    got.append(os.path.join(dest, RUN_MANIFEST))
    return dest, got


PAUSED_BLOCK_S = 10.0  # the game's log closes a block every 10 s (window_host.c)


def paused_hold(ph, args, log):
    """the pause menu over the first room, held with nothing else sent for
    --paused-blocks whole 10 s blocks of the log ((N + 1) x 10 s: the block
    the pause opened in is part play), the status recorded (its stage reads
    "pause", scenes.csv's rows and the summary's "<stage> pause" range apart
    from play), then the menu closed; the step's words"""
    hold = (args.paused_blocks + 1) * PAUSED_BLOCK_S
    _, st = ph.cmd(["pause"], timeout=args.helper_timeout)
    log.add(st)
    t0, tick0 = fnum(st, "uptime"), st.get("main_tick")
    seen = {"reads": 0, "paused": 0}

    def held(s):
        log.add(s)
        seen["reads"] += 1
        seen["paused"] += s.get("stage") == "pause"
        return fnum(s, "uptime") >= t0 + hold

    st = ph.wait(held, "%.0f s paused in the first room" % hold, hold + 60)
    ph.cmd(["unpause"], timeout=args.helper_timeout)
    return ("paused hold: %.0f s (%d whole 10 s blocks) from Main tick %s to %s, %d of %d status "
            "reads paused%s" % (hold, args.paused_blocks, tick0, st.get("main_tick"),
                                seen["paused"], seen["reads"],
                                "" if seen["paused"] else " (NOT PAUSED: no read showed the pause "
                                "menu, the paused scene not measured)"))


def bench_run_gently(ph, args):
    """bench-run with the heat watched: too warm, the bench stopped gently"""
    rows = getattr(args, "rows", "") or ""
    try:
        ph.cmd(["bench-run"] + ([rows] if rows else []), timeout=args.bench_timeout,
               bench_holds=False)
    except PhoneError as e:
        if e.kind in ("warm", "battery"):
            ph.log("%s: stopping the bench gently" % ("too warm" if e.kind == "warm"
                                                       else "the battery low"))
            try:
                ph.send(["bench-stop"])
            except PhoneError:
                pass
        raise


def stick_read(text):
    """a finger's or a drag's result read: {given, pushed, source, invert,
    mirror, reads, holds}, or None"""
    m = STICK_WORDS.search(text or "")
    if m is None:
        return None
    return {"given": (int(m.group(1)), int(m.group(2))),
            "pushed": (int(m.group(3)), int(m.group(4))), "source": m.group(5),
            "invert": m.group(6), "mirror": m.group(7) == "on", "reads": int(m.group(8)),
            "holds": m.group(9)}


def stick_expect(pushed, invert, mirror):
    """the stick the game should be given for one pushed: x negated by
    Invert camera left/right and by Mirror (each once), y by Invert camera
    up/down (port/input/pad_host.c camera_turn, ico_input_vpad_to_frame); a
    byte negated is about 255 - b, the centre 128 itself"""
    def neg(b):
        return 128 if b == 128 else 255 - b
    flip_x = ("x" in invert) != mirror
    flip_y = "y" in invert
    return (neg(pushed[0]) if flip_x else pushed[0], neg(pushed[1]) if flip_y else pushed[1])


# drag look look:DX,DY: the four ways, each the stick's full push (window_remote.c)
TOUCH_LOOK_WAYS = (("right", 1, 0), ("left", -1, 0), ("down", 0, 1), ("up", 0, -1))


def plan_touch_look(ph, args, steps):
    """the look pad dragged by the remote's own finger the four ways, the
    camera stick read from each drag's result: no restart, the game as it
    is; the touch controls must take touches (the status's touch= acts:1)"""
    st = ph.status() or {}
    touch = st.get("touch", "")
    if "acts:1" not in touch:
        raise PhoneError("failed", "the touch controls take no touch now (touch=%s): Touch "
                         "controls Off, or a gamepad connected with them on Auto, or a build "
                         "without the remote's fingers" % (touch or "not in the status"))
    dest = os.path.join(args.out, args.label)
    os.makedirs(dest, exist_ok=True)
    rows, bad = [], []
    for name, dx, dy in TOUCH_LOOK_WAYS:
        _, st = ph.cmd(["drag", "look", "look:%d,%d" % (dx, dy), str(args.drag_ticks),
                        str(args.drag_hold)], timeout=args.helper_timeout)
        r = stick_read(st.get("cmd_last_result"))
        if r is None:
            raise PhoneError("failed", "drag %s: no camera stick in its result: %s"
                             % (name, st.get("cmd_last_result")))
        px, py = r["pushed"]
        pushed_ok = ((dx > 0 and px >= 192) or (dx < 0 and px <= 63) or dx == 0) and \
                    ((dy > 0 and py >= 192) or (dy < 0 and py <= 63) or dy == 0) and \
                    (dx != 0 or abs(px - 128) <= 1) and (dy != 0 or abs(py - 128) <= 1)
        want = stick_expect(r["pushed"], r["invert"], r["mirror"])
        given_ok = abs(r["given"][0] - want[0]) <= 1 and abs(r["given"][1] - want[1]) <= 1
        verdict = "ok" if pushed_ok and given_ok and r["source"] == "live" else "WRONG"
        if verdict != "ok":
            bad.append(name)
        rows.append("%s\tpushed %d,%d\tgiven %d,%d\texpected %d,%d\t%s\tInvert %s\tMirror "
                    "%s\t%s" % (name, px, py, r["given"][0], r["given"][1], want[0], want[1],
                                 r["source"], r["invert"], "on" if r["mirror"] else "off",
                                 verdict))
    path = os.path.join(dest, "touch-look.txt")
    with open(path, "w") as f:
        f.write("way\tpushed\tgiven\texpected\tsource\tinvert\tmirror\tverdict\n")
        f.write("\n".join(rows) + "\n")
    steps.append("the look pad dragged right, left, down and up: " +
                 ("each stick as expected" if not bad else "WRONG: " + ", ".join(bad)))
    if bad:
        raise PhoneError("failed", "the camera stick not as expected for %s (%s)"
                         % (", ".join(bad), path))
    return dest, [path]


# the log's lines of the renderer switch by a restart, of its trial and of the
# OpenGL ES probe (port/platform/window_gfx_restart.c, window_gles_probe.c)
ES_LINES = re.compile(r"renderer (trial|switch)|OpenGL ES on this device|Graphics API|"
                      r"keep countdown after the restart")


# the status's trial= words once the trial start's keep countdown exists
# (window_gfx_restart.h window_gfx_trial_word)
ES_COUNTDOWN = ("waiting-button", "counting")


def es_answer(ph, word, timeout):
    """graphics-api keep/revert, sent once the status says the countdown
    exists (trial=waiting-button or counting), not before; the status at its
    end (None for revert: the app restarts)"""
    ph.wait(lambda s: s.get("trial") in ES_COUNTDOWN,
            "the trial's keep countdown (status trial=%s)" % "|".join(ES_COUNTDOWN), timeout)
    if word == "revert":
        cid = ph.send(["graphics-api", word])
        ph.log("command %d: graphics-api revert (the app restarts)" % cid)
        return None
    return ph.cmd(["graphics-api", word], timeout=timeout)[1]


def plan_es_switch(ph, args, steps):
    dest = os.path.join(args.out, args.label)
    os.makedirs(dest, exist_ok=True)
    ph.launch([["skip-opening"]], timeout=args.start_timeout)
    # the title helper refuses the boot's stage 0 as "past the title"
    # (frames_start's rule): the game's first stage waited for first
    ph.wait(lambda s: s.get("stage") in ("opening", "title", "menu", "movie"),
            "the boot reaching the opening or the title", args.start_timeout)
    _, st = ph.cmd(["title"], timeout=args.helper_timeout)
    run0 = st.get("run")
    steps.append("at the title (run %s)" % run0)
    cid = ph.send(["graphics-api", args.es_to])
    steps.append("command %d: graphics-api %s (the app restarts)" % (cid, args.es_to))
    st = ph.follow_restart(run0, args.start_timeout)
    run1 = st.get("run")
    steps.append("started again (run %s)" % run1)
    st = es_answer(ph, args.es_answer, args.start_timeout)
    if args.es_answer == "revert":
        st = ph.follow_restart(run1, args.start_timeout)
        steps.append("revert: started again (run %s)" % st.get("run"))
    else:
        steps.append("keep: %s" % (st or {}).get("cmd_last_result"))
    local = os.path.join(dest, "ico-pc.log")
    rc, out, err = ph.run(["pull", LOG, local], timeout=120)
    if rc != 0:
        raise PhoneError("failed", "ico-pc.log could not be pulled: %s" % (err or out).strip())
    with open(local, errors="replace") as fh:
        lines = [ln.rstrip() for ln in fh if ES_LINES.search(ln)]
    steps.extend("log: " + ln for ln in lines[-12:])
    steps.append(pull_config(ph, dest))
    return dest, [local]


def plan_new_game(ph, args, steps):
    boot = [["skip-opening"]] if args.skip_opening else []
    ph.launch(boot, timeout=args.start_timeout)
    _, st = ph.cmd(["play"], timeout=args.helper_timeout)
    steps.append("in play at stage %s, Main tick %s" % (st.get("stage_no"), st.get("main_tick")))
    return None, []


# ------------------------------------------------------------ frame files

FRAMES = REMOTE + "/frames"
DUMPS = FILES + "/dumps"
MANIFEST_COLS = ("name", "kind", "stage", "number", "effects", "bytes", "sha256", "build",
                 "commit", "settings", "source", "tick", "gpu_ms")
# what the bench checked a kept frame for (window_bench.c's picks), by kind
KIND_HOLDS = {"lamps-volume": "the lamps (drawn into the glow's WORK2) and a shadow volume",
              "lamps": "the lamps (drawn into the glow's WORK2), no shadow volume",
              "dark": "the glow's dark plan", "sun": "the glow's whole plan",
              "boat": "the stage's most VU triangles so far",
              "hall43": "the statue or a guard", "hall45": "the statue or a guard",
              "room3": "the first room, 300 pictures into it",
              "effects": "the motion blur, the softening and the aura (each where its switch "
                         "is on)",
              "play3": "the first room in play, the motion blur where its switch is on",
              "deja": "an aura object (a Shadow drawn into AURA_WORK)",
              "pause": "the paused picture"}


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def rddump_number(path):
    """an .rddump's own frame number (rd_dump.c's header: the magic, the
    version and three sizes, gsW and gsH, three words more from version 10,
    the region's 8 bytes from version 12, then the number); None when it is
    not a dump"""
    try:
        with open(path, "rb") as f:
            head = f.read(64)
    except OSError:
        return None
    if len(head) < 12 or head[:8] != b"ICORDMP\0":
        return None
    ver = int.from_bytes(head[8:12], "little")
    at = 32 + (12 if ver >= 10 else 0) + (8 if ver >= 12 else 0)
    if len(head) < at + 4:
        return None
    return int.from_bytes(head[at:at + 4], "little")


def read_manifest(path):
    """manifest.tsv's rows as dicts (its header the first line)"""
    with open(path, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def write_manifest(path, rows):
    with open(path, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=MANIFEST_COLS, delimiter="\t", extrasaction="ignore",
                           lineterminator="\n")
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, "") for k in MANIFEST_COLS})


def frames_of(folder, default_kind):
    """the frames of a folder: manifest.tsv's rows in order, else every
    *.rddump by name, the kind the name's head where it is a kind
    ("hall43-5841.rddump"), else default_kind"""
    if not os.path.isdir(folder):
        raise PhoneError("usage", "--frames %s is not a folder" % folder)
    man = os.path.join(folder, "manifest.tsv")
    out = []
    if os.path.isfile(man):
        for r in read_manifest(man):
            out.append({"name": r["name"], "kind": r.get("kind") or default_kind,
                        "path": os.path.join(folder, r["name"]), "sha256": r.get("sha256", "")})
    else:
        for n in sorted(os.listdir(folder)):
            if n.endswith(".rddump"):
                head = n[:-7].rsplit("-", 1)[0]
                out.append({"name": n, "kind": head if head in KINDS else default_kind,
                            "path": os.path.join(folder, n), "sha256": ""})
    if not out:
        raise PhoneError("usage", "--frames %s holds no .rddump" % folder)
    for f in out:
        if not f["name"].endswith(".rddump") or not TOKEN.match(f["name"]):
            raise PhoneError("usage", "a frame's name must end in .rddump and hold letters, "
                             "digits and _.,+- alone: %r" % f["name"])
        if f["kind"] not in KINDS:
            raise PhoneError("usage", "%s: no frame kind %r" % (f["name"], f["kind"]))
        if not os.path.isfile(f["path"]):
            raise PhoneError("usage", "%s is not in %s" % (f["name"], folder))
        sha = sha256_file(f["path"])
        if f["sha256"] and f["sha256"] != sha:
            raise PhoneError("usage", "%s: its SHA-256 is not the manifest's (%s, the file %s)"
                             % (f["name"], f["sha256"][:12], sha[:12]))
        f["sha256"] = sha
        f["bytes"] = os.path.getsize(f["path"])
        f["number"] = rddump_number(f["path"])
        if f["number"] is None:
            raise PhoneError("usage", "%s is not an .rddump (no ICORDMP header)" % f["name"])
    return out


def phone_sha(ph, path):
    """the SHA-256 of a file on the phone, None where it is not there"""
    rc, out, _ = ph.shell("sha256sum %s 2>/dev/null" % path, timeout=120)
    m = re.match(r"([0-9a-f]{64})\s", out or "") if rc == 0 else None
    return m.group(1) if m else None


def push_frames(ph, frames, steps):
    """each frame pushed into the remote folder once: passed over where the
    phone already holds the same bytes, checked after a push"""
    pushed = same = 0
    for f in frames:
        dst = "%s/%s" % (REMOTE, f["name"])
        if phone_sha(ph, dst) == f["sha256"]:
            same += 1
            continue
        ph.run(["push", f["path"], dst], timeout=600, check=True)
        got = phone_sha(ph, dst)
        if got != f["sha256"]:
            raise PhoneError("failed", "%s on the phone after the push: SHA-256 %s, not %s"
                             % (f["name"], (got or "none")[:12], f["sha256"][:12]))
        pushed += 1
    steps.append("%d frames pushed, %d already on the phone (same SHA-256)" % (pushed, same))


def csv_slice(path, seen):
    """the CSV's rows after its first `seen` lines: (header, rows, lines
    now); the header the last one before or among them (the bench writes it
    once a process and again where a run begins with it)"""
    header, rows, lines = None, [], 0
    with open(path, newline="", errors="replace") as f:
        for cells in csv.reader(f):
            lines += 1
            if cells and cells[0] == "frame":
                header = cells
                continue
            if lines > seen and cells:
                rows.append(cells)
    return header, rows, lines


HOLDS_RE = re.compile(r"bench: frame \d+ of \d+: (.*?) holds (.*?) \(commands of each\)")


def last_holds(log_path):
    """the log's last "bench: frame i of n: <kind> holds <effects>" words"""
    last = None
    try:
        with open(log_path, errors="replace") as f:
            for line in f:
                m = HOLDS_RE.search(line)
                if m:
                    last = m.group(2)
    except OSError:
        pass
    return last


def baseline_of(header, rows):
    """(picture ms, q1, q3, n) of the baseline's row, None without one"""
    for cells in rows:
        r = dict(zip(header or [], cells))
        if r.get("variant") == "baseline":
            return r.get("picture_ms"), r.get("picture_q1"), r.get("picture_q3"), \
                r.get("picture_n")
    return None


def cool_down(ph, args):
    """before a frame: above --max-temp the run ends; above --cool-to (when
    given) the app is left idle until the battery is back under it, at most
    --cool-timeout s (a wait on the status, nothing sent)"""
    c = ph.battery_guard()["temp"]  # the level, between benches
    if c is not None and c > args.max_temp:
        raise PhoneError("warm", "the battery is at %.1f C before a frame (the limit %.1f C)"
                         % (c, args.max_temp))
    if args.cool_to and c is not None and c > args.cool_to:
        ph.log("battery %.1f C: waiting for %.1f C before the next frame" % (c, args.cool_to))
        ph.wait(lambda s: (ph.battery_c() or 0.0) <= args.cool_to,
                "the battery under %.1f C" % args.cool_to, args.cool_timeout)
    return c


# ------------------------------------------------------------ the thermal gate
#
# Play-through numbers made at different thermal states are not comparable:
# on the Pixel 4 XL one scene's GPU time moved by a third between runs of
# nearly one build at different states.  Before a measuring run
# (new-game-through, frames-bench and the sequences' steps of them) the
# phone is let cool: the app closed, nothing else sent, until Android's
# thermal status is 0 and its headroom at or under --cool-headroom.

COOL_HEADROOM = 0.60
COOL_POLL_S = 30.0
COOL_TIMEOUT_S = 1200.0
# read-only: Android's thermal service's state (the shell user may dump it)
THERMAL_DUMP = "dumpsys thermalservice"
# Android's headroom (PowerManager.getThermalHeadroom, the app's figure)
# is AOSP's TemperatureWatcher: for each SKIN sensor (type 3) its
# temperature against its SEVERE hot threshold (ThrottlingSeverity 3, the
# index into the thresholds), (T - severe + 30) / 30, the largest of them
# (1.0 at the threshold).  On a phone without `cmd thermalservice headroom`
# (Android 13, the Pixel 4 XL's last) the same figure is made from the
# dump's current SKIN temperatures and static thresholds
SKIN_TYPE = 3
SEVERE = 3
HEADROOM_DEGREES = 30.0
RUN_MANIFEST = "run-manifest.txt"

R_TS_STATUS = re.compile(r"^\s*Thermal Status:\s*(-?\d+)", re.M)
R_TS_TEMP = re.compile(r"Temperature\{mValue=(-?[\d.]+|NaN), mType=(-?\d+), mName=([^,}]+)")
R_TS_TYPE = re.compile(r"(?:mType=|\.type = |\btype: |\btype=)(\w+)")
R_TS_NAME = re.compile(r"(?:mName=|\.name = |\bname: |\bname=)([^,}]+)")
R_TS_HOT = re.compile(r"hotThrottlingThresholds\s*(?:=|:)\s*\[([^\]]*)\]")


def ts_section(text, head):
    """the indented lines under a dump's `head:` line"""
    out, inside = [], False
    for line in text.splitlines():
        if line.strip() == head:
            inside = True
            continue
        if inside:
            if line[:1] in ("\t", " ") and line.strip():
                out.append(line.strip())
            else:
                break
    return out


def ts_float(word):
    try:
        v = float(word.strip())
    except ValueError:
        return None
    return v if v == v else None  # NaN: none


def parse_thermalservice(text):
    """`dumpsys thermalservice`: {"status": Android's thermal status or
    None, "headroom": the headroom made from the SKIN sensors' current
    temperatures and SEVERE thresholds (None when no SKIN sensor has both),
    "skin": [(name, C, severe C)], "why": "" or why the headroom is not
    made}"""
    m = R_TS_STATUS.search(text or "")
    out = {"status": int(m.group(1)) if m else None, "headroom": None, "skin": [], "why": ""}
    temps = ts_section(text or "", "Current temperatures from HAL:") or \
        ts_section(text or "", "Cached temperatures:")
    severe = {}
    for line in ts_section(text or "", "Temperature static thresholds from HAL:"):
        t, n, h = R_TS_TYPE.search(line), R_TS_NAME.search(line), R_TS_HOT.search(line)
        if not (t and n and h) or t.group(1) not in (str(SKIN_TYPE), "SKIN"):
            continue
        vals = [ts_float(v) for v in h.group(1).split(",")]
        if len(vals) > SEVERE and vals[SEVERE] is not None:
            severe[n.group(1).strip()] = vals[SEVERE]
    for line in temps:
        t = R_TS_TEMP.search(line)
        if not t or int(t.group(2)) != SKIN_TYPE:
            continue
        name, c = t.group(3).strip(), ts_float(t.group(1))
        if c is not None and name in severe:
            out["skin"].append((name, c, severe[name]))
    if out["skin"]:
        out["headroom"] = max((c - s + HEADROOM_DEGREES) / HEADROOM_DEGREES
                              for _, c, s in out["skin"])
    elif not temps:
        out["why"] = "no current temperatures in the dump"
    else:
        out["why"] = "no SKIN sensor with a SEVERE threshold in the dump"
    return out


def thermal_words(t):
    """a reading's words: "status 0, headroom 0.55 (from ...)" """
    return "status %s, headroom %s (%s)" % (
        "not read" if t["status"] is None else t["status"],
        "not read" if t["headroom"] is None else "%.2f" % t["headroom"], t["source"])


def read_thermal(ph, app=True):
    """the phone's thermal status and headroom: the running app's status
    (thermal=, headroom=: Android's own figures as the game reads them) when
    app and its process is there, else (and for a figure it lacks) `dumpsys
    thermalservice` (the status, the headroom made from the SKIN sensors);
    {"status", "headroom", "source"}"""
    t = {"status": None, "headroom": None, "source": ""}
    srcs = []
    if app:
        st = ph.status()
        if st is not None and ("thermal" in st or "headroom" in st) and ph.pid():
            s, h = num(st, "thermal", -1), fnum(st, "headroom", -1.0)
            t["status"] = s if s >= 0 else None
            t["headroom"] = h if h >= 0 else None
            if t["status"] is not None or t["headroom"] is not None:
                srcs.append("the app's status")
    if t["status"] is None or t["headroom"] is None:
        rc, out, _ = ph.shell(THERMAL_DUMP, timeout=30)
        d = parse_thermalservice(out if rc == 0 else "")
        took = []
        if t["status"] is None and d["status"] is not None:
            t["status"] = d["status"]
            took.append("the status")
        if t["headroom"] is None and d["headroom"] is not None:
            t["headroom"] = d["headroom"]
            took.append("the headroom made from %d SKIN sensor%s" % (
                len(d["skin"]), "" if len(d["skin"]) == 1 else "s"))
        if took:
            srcs.append("%s: %s" % (THERMAL_DUMP, " and ".join(took)))
        elif rc != 0 or not out.strip():
            srcs.append("%s gave nothing" % THERMAL_DUMP)
        if t["headroom"] is None and d["why"]:
            srcs.append("headroom: %s" % d["why"])
    t["source"] = "; ".join(srcs) or "not read"
    return t


def cool_decision(t, headroom_max):
    """a reading against the gate: "cool" (status 0 and the headroom at or
    under headroom_max; a figure not read is not held against it when the
    other was read), "warm", or "unread" (neither read)"""
    s, h = t["status"], t["headroom"]
    if s is None and h is None:
        return "unread"
    if s is not None and s != 0:
        return "warm"
    if h is not None and h > headroom_max + 1e-9:
        return "warm"
    return "cool"


def close_app(ph):
    """the app closed for the cool-down: the game's own quit where a build
    with the remote runs (its status read), else a force stop; the words"""
    if not ph.pid():
        return "the app was not running"
    if ph.status() is not None:
        try:
            ph.send(["quit"])
            ph.wait(lambda s: not ph.pid(), "the game to close", 30, running=False)
        except PhoneError:
            pass
    if ph.pid():
        ph.shell("am force-stop %s" % APP, timeout=30)
        return "the app stopped"
    return "the game quit"


def write_run_manifest(dest, m):
    """phone_run's own record of a run (beside the game's manifest.txt):
    key=value lines, end=1 last"""
    os.makedirs(dest, exist_ok=True)
    with open(os.path.join(dest, RUN_MANIFEST), "w") as f:
        for k, v in m.items():
            f.write("%s=%s\n" % (k, str(v).replace("\n", " ")))
        f.write("end=1\n")


def manifest_merge(dest, kv):
    """run-manifest.txt's keys kv set (the file made with them when there is
    none), its other keys kept"""
    m = {}
    path = os.path.join(dest, RUN_MANIFEST)
    if os.path.isfile(path):
        with open(path, errors="replace") as f:
            for line in f:
                k, eq, v = line.rstrip("\n").partition("=")
                if eq and k != "end":
                    m[k] = v
    m.update(kv)
    write_run_manifest(dest, m)


def cool_gate(ph, args, dest, plan):
    """before a measuring run's start: Android's thermal status and headroom
    read (read_thermal); not cool, the app closed and nothing sent while the
    phone cools (the screen left as the phone keeps it: no key sent), read
    again every --cool-poll s until status 0 and the headroom at or under
    --cool-headroom, at most --cool-timeout s; then the run starts all the
    same, marked started warm.  The figures and the gate's words into
    <dest>/run-manifest.txt; the words for the summary"""
    limit = args.cool_headroom
    m = {"plan": plan, "label": os.path.basename(dest), "cool_headroom": "%.2f" % limit,
         "env": " ".join(ph.env_lines) or "none"}
    m.update(ph.api_kv)  # a start before the gate: its API kept
    ph.run_manifest = m
    first = read_thermal(ph)
    m["thermal_first"] = thermal_words(first)
    warm = False
    waited = 0.0
    m["app_closed"] = "0"
    if args.no_cool:
        words = "skipped (--no-cool): %s" % thermal_words(first)
        warm = cool_decision(first, limit) == "warm"
        last = first
    else:
        last, verdict = first, cool_decision(first, limit)
        if verdict == "unread":
            words = "not gated: the thermal state could not be read (%s)" % first["source"]
        elif verdict == "cool":
            words = "cool at the start: %s" % thermal_words(first)
        else:
            closed = close_app(ph)
            m["app_closed"] = "1"
            ph.log("thermal %s: %s; waiting for status 0 and headroom at most %.2f (at most "
                   "%.0f s, a read every %.0f s)" % (thermal_words(first), closed, limit,
                                                     args.cool_timeout, args.cool_poll))
            t0 = time.monotonic()
            reads = 1
            while True:
                waited = time.monotonic() - t0
                if waited >= args.cool_timeout:
                    warm = True
                    break
                time.sleep(min(args.cool_poll, max(0.0, args.cool_timeout - waited)))
                ph.ensure()
                last = read_thermal(ph, app=False)
                reads += 1
                waited = time.monotonic() - t0
                if cool_decision(last, limit) != "warm":
                    break
            if warm:
                words = ("GAVE UP after %.0f s (--cool-timeout): %s; the run starts warm"
                         % (waited, thermal_words(last)))
                ph.log("the phone did not cool in %.0f s (%s): the run starts all the same, "
                       "marked started warm" % (waited, thermal_words(last)))
            else:
                words = "cooled in %.0f s (%d reads; %s): %s" % (waited, reads, closed,
                                                                 thermal_words(last))
    m["cool_gate"] = words
    m["cool_waited_s"] = "%.0f" % waited
    m["started_warm"] = "1" if warm else "0"
    m["thermal_start"] = thermal_words(last)
    m["thermal_end"] = "not recorded (the run did not end)"
    write_run_manifest(dest, m)
    return ("thermal gate: %s" % words), m


def cool_end(ph, dest, m):
    """the run's end: the thermal figures read again (the app's status if it
    runs) into its run-manifest.txt; the words"""
    t = read_thermal(ph)
    m["thermal_end"] = thermal_words(t)
    write_run_manifest(dest, m)
    return "thermal at the end: %s%s" % (thermal_words(t), "; STARTED WARM"
                                         if m.get("started_warm") == "1" else "")


def sf_layers(text):
    """`dumpsys SurfaceFlinger`'s hardware composer tables read: a list of
    (layer name, composition type) for every layer of every display's
    "HWC layers" table (the name on its own line, the row with the type on
    the next, as Android 12 writes them)"""
    rows = []
    name = None
    inside = False
    for line in text.splitlines():
        if "HWC layers" in line:
            inside = True
            name = None
            continue
        if not inside:
            continue
        if line.startswith("---") or "Comp Type" in line or line.strip() == "Layer name":
            continue
        if not line.strip():
            inside = False
            continue
        if "|" in line:
            fields = [f.strip() for f in line.split("|")]
            comp = next((f for f in fields if f in SF_COMP), None)
            if comp is not None and name is not None:
                rows.append((name, comp))
            name = None
        else:
            name = line.strip()
    return rows


def sf_words(rows, app=APP):
    """the composition in words: the game's layers' types, and every layer
    the compositor drew with the GPU (CLIENT)"""
    if not rows:
        return "no hardware composer layer table read (the dump's form not known)"
    game = ["%s %s" % (n, c) for n, c in rows if app in n]
    client = [n for n, c in rows if c == "CLIENT"]
    return ("the game's layers: %s; layers drawn by the compositor's GPU (CLIENT): %s; %d "
            "layers in all" % ("; ".join(game) if game else "none found",
                               ", ".join(client) if client else "none", len(rows)))


def sf_capture(ph, dest, when):
    """the compositor's dump (SF_DUMP) into dest/SF_FILE (a later capture
    appended under its own heading) and the composition in words"""
    rc, out, err = ph.shell(SF_DUMP, timeout=60)
    if rc != 0 or not out:
        return "SurfaceFlinger: no dump (%s)" % (err or "rc %s" % rc).strip()[:120]
    os.makedirs(dest, exist_ok=True)
    with open(os.path.join(dest, SF_FILE), "a", encoding="utf-8") as f:
        f.write("==== %s (%s UTC) ====\n" % (when, stamp()))
        f.write(out if out.endswith("\n") else out + "\n")
    return "SurfaceFlinger %s: %s (%s)" % (when, sf_words(sf_layers(out)), SF_FILE)


def frames_start(ph, args):
    """a fresh start for the frames: the opening skipped (no frame of it
    kept by the bench), the title, a title bench stopped"""
    ph.launch([["skip-opening"]], timeout=args.start_timeout)
    # the title helper refuses the boot's stage 0 as "past the title": the
    # game's first stage waited for
    ph.wait(lambda s: s.get("stage") in ("opening", "title", "menu", "movie"),
            "the boot reaching the opening or the title", args.start_timeout)
    ph.cmd(["title"], timeout=args.helper_timeout)
    ph.bench_quiet(args.helper_timeout)


def plan_frames_bench(ph, args, steps):
    if not args.frames:
        raise PhoneError("usage", "frames-bench needs --frames DIR")
    frames = frames_of(args.frames, args.kind or "room3")
    dest = os.path.join(args.out, args.label)
    os.makedirs(os.path.join(dest, "frames"), exist_ok=True)
    gate, rm = cool_gate(ph, args, dest, "frames-bench")
    steps.append(gate)
    push_frames(ph, frames, steps)
    # the gate closed the app to cool: a fresh start even with --no-restart
    if args.restart or not args.no_restart or rm.get("app_closed") == "1":
        frames_start(ph, args)
    else:
        ph.bench_quiet(args.helper_timeout)
    csv_name, seen = None, 0
    index = []
    got = []
    for i, f in enumerate(frames):
        c = cool_down(ph, args)
        try:
            ph.cmd(["bench-file", f["kind"], f["name"]], timeout=120)
        except PhoneError as e:
            # the bench's bound of frames kept a process: a new start
            if e.kind != "failed" or "bound" not in e.msg:
                raise
            ph.log("the bench's bound of frames a process: a new start")
            frames_start(ph, args)
            ph.cmd(["bench-file", f["kind"], f["name"]], timeout=120)
        bench_run_gently(ph, args)
        m, got = ph.pull(dest)
        csvs = [x for x in m.get("file", []) if x.endswith(".csv")]
        row = {"name": f["name"], "kind": f["kind"], "sha256": f["sha256"],
               "number": f["number"], "bytes": f["bytes"], "ended": m.get("ended", ""),
               "rows": 0, "battery_c": "" if c is None else "%.1f" % c, "csv": ""}
        if csvs:
            name = os.path.basename(csvs[0])
            if name != csv_name:
                csv_name, seen = name, 0  # a new process: its own CSV
            header, rows, seen = csv_slice(os.path.join(dest, name), seen)
            stem = f["name"][:-7]
            rel = os.path.join("frames", stem + ".csv")
            with open(os.path.join(dest, rel), "w", newline="") as fh:
                w = csv.writer(fh, lineterminator="\n")
                if header:
                    w.writerow(header)
                w.writerows(rows)
            row["csv"], row["rows"] = rel, len(rows)
            base = baseline_of(header, rows)
            row["baseline"] = "%s ms (IQR %s-%s, n %s)" % base if base else "none"
        else:
            row["baseline"] = "no CSV"
        row["holds"] = last_holds(os.path.join(dest, "ico-pc.log")) or "not said"
        index.append(row)
        steps.append("%s as %s: baseline %s, %d rows, %s; holds %s" % (
            f["name"], f["kind"], row["baseline"], row["rows"], row["ended"], row["holds"]))
        with open(os.path.join(dest, "frames.txt"), "w") as fh:
            for r in index:
                fh.write("\t".join("%s=%s" % (k, r[k]) for k in
                                   ("name", "kind", "number", "sha256", "bytes", "csv", "rows",
                                    "baseline", "ended", "battery_c", "holds")) + "\n")
    steps.append(pull_config(ph, dest))
    steps.append(cool_end(ph, dest, rm))
    got.append(os.path.join(dest, "frames.txt"))
    got.append(os.path.join(dest, RUN_MANIFEST))
    return dest, got


class Capture:
    """frames-capture's moments: the frames the bench keeps (its status's
    bench_list) and the named moments (the horsemen, the first room's shot),
    each due once; snap mode (a build without bench-save) takes a picture for
    a bug report at each, at least SNAP_GAP s apart (a second snap inside its
    3 s delay would replace the first)"""

    SNAP_GAP = 5.0

    def __init__(self, ph, mode, after):
        self.ph = ph
        self.mode = mode
        self.after = after
        self.seen = set()
        self.first = {}
        self.done = set()
        self.taken = []  # (name, kind, stage, how, uptime)
        self.last_snap = None

    def moments(self, st):
        up = fnum(st, "uptime")
        out = []
        for e in (st.get("bench_list") or "").split(","):
            m = re.match(r"([a-z0-9-]+)@(-?\d+)#(\d+):", e)
            if m and e.split(":")[0] not in self.seen:
                out.append(("bench", m.group(1), m.group(2), m.group(3), e.split(":")[0]))
        for name, kind, cond in (("horsemen-41", "boat", st.get("stage_no") == "41"),
                                 ("room3-shot", "room3", st.get("first_room") == "1" and
                                  st.get("scene") == "1" and st.get("control") != "1")):
            if name in self.done:
                continue
            if not cond:
                self.first.pop(name, None)
                continue
            t0 = self.first.setdefault(name, up)
            if up - t0 >= (self.after if name == "horsemen-41" else 3.0):
                out.append(("moment", kind, st.get("stage_no"), name, name))
        return out

    def due(self, st):
        if st is None:
            return None
        for m in self.moments(st):
            if m[0] == "bench" and self.mode == "save":
                self.seen.add(m[4])  # the game writes it at its keep
                self.taken.append(("%s-%s" % (m[1], m[3]), m[1], m[2], "bench-save", None))
                continue
            if (self.mode == "snap" and self.last_snap is not None and
                    time.monotonic() - self.last_snap < self.SNAP_GAP):
                return None
            return m
        return None

    def take(self, m, st):
        kind, stage, key = m[1], m[2], m[4]
        name = "%s-%s" % (kind, m[3]) if m[0] == "bench" else m[3]
        if m[0] == "bench":
            self.seen.add(key)
        else:
            self.done.add(key)
        self.shot(name, kind, stage, st)

    def shot(self, name, kind, stage, st):
        if self.mode == "save":
            _, r = self.ph.cmd(["frame-save", name + ".rddump"], timeout=120)
            self.taken.append((name, kind, stage, "frame-save: " + str(r.get("cmd_last_result")),
                               fnum(st, "uptime")))
        else:
            self.ph.cmd(["snap"], timeout=120)
            self.last_snap = time.monotonic()
            self.taken.append((name, kind, stage, "snap (the picture for a bug report, 3 s "
                               "after the command)", fnum(st, "uptime")))


def settings_words(path):
    """the [video] keys of a config.toml that decide the picture"""
    keys = ("preset", "resolution", "aspect", "full_height", "framerate")
    out, sect = [], ""
    try:
        with open(path, errors="replace") as f:
            for line in f:
                t = line.strip()
                if t.startswith("["):
                    sect = t.strip("[]")
                    continue
                k, eq, v = t.partition("=")
                k = k.strip()
                if sect == "video" and eq and (k in keys or k.startswith("effect_")):
                    out.append("%s=%s" % (k, v.strip().strip('"')))
    except OSError:
        return "config.toml not read"
    return " ".join(out) or "no [video] keys"


def ls_phone(ph, folder, suffix):
    rc, out, _ = ph.shell("ls %s 2>/dev/null" % folder, timeout=30)
    return sorted(n.strip() for n in (out or "").split() if n.strip().endswith(suffix)) \
        if rc == 0 else []


def plan_frames_capture(ph, args, steps):
    dest = os.path.join(args.out, args.label)
    fdir = os.path.join(dest, "frames")
    os.makedirs(fdir, exist_ok=True)
    log = SceneLog(os.path.join(dest, "scenes.csv"), every=args.tick)
    zips_before = set(ls_phone(ph, DUMPS, ".zip"))
    moments = at_from(args, steps)
    st0 = ph.launch(held_at_commands(moments), timeout=args.start_timeout)
    log.add(st0)
    build, commit = st0.get("version", "?"), st0.get("commit", "?")
    mode = "save"
    try:
        ph.cmd(["bench-save"], timeout=120)
    except PhoneError as e:
        if e.kind not in ("refused", "failed"):
            raise
        mode = "snap"
        steps.append("bench-save not taken (%s): this build cannot write the frames the bench "
                     "keeps; a picture for a bug report taken at each keep and moment instead "
                     "(its frame 3 s after the keep, not the kept one)" % e.msg)
    cap = Capture(ph, mode, args.capture_after)

    def watch(goal, what, timeout):
        """wait for goal, taking every moment due on the way"""
        deadline = time.monotonic() + timeout
        while True:
            left = deadline - time.monotonic()
            if left <= 0:
                raise PhoneError("timeout", "%s: not seen in %.0f s" % (what, timeout))
            st = ph.wait(lambda s: log.add(s) or goal(s) or cap.due(s) is not None, what, left,
                         bench_holds=True)
            m = cap.due(st)
            if m is not None:
                cap.take(m, st)
                continue
            return st

    watch(lambda s: s.get("stage") == "title", "the game reaching the title by itself",
          args.scenes_timeout)
    try:
        watch(lambda s: s.get("bench") == "running" or num(s, "bench_runs") > 0,
              "the title bench to begin", args.title_bench_wait)
        ph.bench_quiet(args.helper_timeout)
        steps.append("the title bench stopped once begun (its frames written at their keep)")
    except PhoneError as e:
        if e.kind != "timeout":
            raise
        steps.append("no title bench began (kept: %s)" % (ph.status() or {}).get("bench_list"))
    _, st = ph.cmd(["new-game"], timeout=args.helper_timeout)
    held = Settled(args.control_settle)
    watch(held, "the boy in play in the first room (the scenes played through)",
          args.scenes_timeout)
    if args.walk > 0:
        ph.cmd(["stick", "l", "up", str(args.walk)], timeout=args.helper_timeout)
    try:
        watch(lambda s: "play3@" in s.get("bench_list", ""), "the first room's play frame kept",
              args.keep_timeout)
    except PhoneError as e:
        if e.kind != "timeout":
            raise
        steps.append("no first room play frame kept in %.0f s" % args.keep_timeout)
    # a play3 keep seen on the last status is taken before the pause
    st = ph.status() or {}
    m = cap.due(st)
    while m is not None:
        cap.take(m, st)
        m = cap.due(st)
    # a snap's picture is taken 3 s after its command: the pause waits it out,
    # or the play frame's picture would be the paused one
    def gap_past(s):
        return cap.last_snap is None or time.monotonic() - cap.last_snap >= cap.SNAP_GAP

    watch(gap_past, "the last picture's delay before the pause", 60)
    _, st = ph.cmd(["pause"], timeout=args.helper_timeout)
    watch(gap_past, "the last picture's delay", 60)
    cap.shot("pause", "pause", st.get("stage_no"), st)
    log.add(ph.status() or st)
    # the files
    rc, _, _ = ph.run(["pull", FILES + "/config.toml", os.path.join(dest, "config.toml")],
                      timeout=60)
    settings = settings_words(os.path.join(dest, "config.toml"))
    ph.run(["pull", FILES + "/logs/ico-pc.log", os.path.join(dest, "ico-pc.log")], timeout=300)
    rows = []
    if mode == "save":
        for n in ls_phone(ph, FRAMES, ".rddump"):
            ph.run(["pull", "%s/%s" % (FRAMES, n), os.path.join(fdir, n)], timeout=600,
                   check=True)
    else:
        # the snaps' zips in the order taken, each zip's own frame (not its
        # -prev or -blended one) and its presented picture
        watch(lambda s: len(set(ls_phone(ph, DUMPS, ".zip")) - zips_before) >=
              sum(1 for t in cap.taken if t[3].startswith("snap")), "every snap's zip", 120)
        new = sorted(set(ls_phone(ph, DUMPS, ".zip")) - zips_before)
        snaps = [t for t in cap.taken if t[3].startswith("snap")]
        for t, z in zip(snaps, new):
            local = os.path.join(dest, "snaps", z)
            os.makedirs(os.path.dirname(local), exist_ok=True)
            ph.run(["pull", "%s/%s" % (DUMPS, z), local], timeout=600, check=True)
            with zipfile.ZipFile(local) as zf:
                names = zf.namelist()
                main = [n for n in names if n.endswith(".rddump") and
                        not n.endswith("-prev.rddump") and not n.endswith("-blended.rddump")]
                pngs = [n for n in names if n.endswith("-present.png")]
                if main:
                    with open(os.path.join(fdir, t[0] + ".rddump"), "wb") as out:
                        out.write(zf.read(main[0]))
                if pngs:
                    with open(os.path.join(fdir, t[0] + ".png"), "wb") as out:
                        out.write(zf.read(pngs[0]))
    for name, kind, stage, how, _ in cap.taken:
        path = os.path.join(fdir, name + ".rddump")
        if not os.path.isfile(path):
            steps.append("%s: no file (%s)" % (name, how))
            continue
        rows.append({"name": name + ".rddump", "kind": kind, "stage": stage,
                     "number": rddump_number(path),
                     "effects": ("checked by the bench: " + KIND_HOLDS.get(kind, "?"))
                     if how == "bench-save" else "not checked (%s)" % how,
                     "bytes": os.path.getsize(path), "sha256": sha256_file(path),
                     "build": build, "commit": commit, "settings": settings, "source": how})
    if moments:
        # the moments' frames (--at-from), held in memory until now
        ph.cmd(["held-save"], timeout=600)
        rows += pull_held(ph, fdir, build, commit, settings, steps)
    write_manifest(os.path.join(fdir, "manifest.tsv"), rows)
    steps.append("%d frames in %s (%s)" % (len(rows), fdir, ", ".join(r["name"] for r in rows)))
    return dest, [os.path.join(fdir, r["name"]) for r in rows]


# ------------------------------------------------------------ held frames

HELD_INDEX = FRAMES + "/held.tsv"
# the game's bound of moments (port/platform/bench_held.h ICO_HELD_AT_MAX) and
# the moments one held-at command carries (its line stays under 256 bytes)
HELD_AT_MAX = 16
HELD_AT_CHUNK = 8


def scenes_rows(path):
    """a scenes.csv's seconds the game stepped (its Main tick moved since the
    row before), each with its stage, Main tick, the tick of the row
    before, fps and GPU ms"""
    out, prev = [], None
    with open(path, newline="", errors="replace") as f:
        for r in csv.DictReader(f):
            try:
                tick = int(r.get("main_tick", ""))
            except ValueError:
                continue
            if prev is not None and tick > prev:
                try:
                    gpu = float(r.get("gpu_ms", ""))
                except ValueError:
                    gpu = None
                try:
                    fps = float(r.get("fps", ""))
                except ValueError:
                    fps = None
                out.append({"stage": r.get("stage_no", ""), "tick": tick, "prev": prev,
                            "fps": fps, "gpu": gpu})
            prev = tick
    return out


def worst_seconds(path, n, gap):
    """each stage's n seconds with the largest GPU ms of a scenes.csv, at least
    gap Main ticks apart, in the order of the run: (stage, tick, gpu, fps), the
    tick the middle of the second (the row's tick less half the ticks since
    the row before: a row's fps and GPU ms are the second before it)"""
    by = {}
    for r in scenes_rows(path):
        if r["gpu"] is not None and r["stage"].isdigit():
            by.setdefault(int(r["stage"]), []).append(r)
    out = []
    for stage, rows in by.items():
        picked = []
        for r in sorted(rows, key=lambda x: (-x["gpu"], x["tick"])):
            mid = max(1, r["tick"] - (r["tick"] - r["prev"]) // 2)
            if len(picked) >= n:
                break
            if all(abs(mid - p[1]) >= gap for p in picked):
                picked.append((stage, mid, r["gpu"], r["fps"]))
        out += picked
    return sorted(out, key=lambda m: m[1])


def at_from(args, steps):
    """--at-from: the (stage, tick) moments of a previous run's scenes.csv
    (a file, or a run's folder or label under --out holding one), its
    --at-worst seconds a stage at least --at-gap ticks apart; [] without it"""
    src = getattr(args, "at_from", "") or ""
    if not src:
        return []
    path = src
    if os.path.isdir(path):
        path = os.path.join(path, "scenes.csv")
    elif not os.path.isfile(path):
        path = os.path.join(args.out, src, "scenes.csv")
    if not os.path.isfile(path):
        raise PhoneError("usage", "--at-from %s: no scenes.csv there" % src)
    moments = worst_seconds(path, args.at_worst, args.at_gap)
    if not moments:
        raise PhoneError("usage", "--at-from %s: no second with a GPU time" % path)
    if len(moments) > HELD_AT_MAX:
        raise PhoneError("usage", "--at-from %s: %d moments (%d a stage), more than the game "
                         "holds (%d): lower --at-worst" % (path, len(moments), args.at_worst,
                                                           HELD_AT_MAX))
    steps.append("moments from %s: %s" % (path, ", ".join(
        "%d:%d (%.1f ms)" % (m[0], m[1], m[2]) for m in moments)))
    return moments


def held_at_commands(moments):
    """the held-at commands of the moments, HELD_AT_CHUNK a command"""
    out = []
    for i in range(0, len(moments), HELD_AT_CHUNK):
        out.append(["held-at", ",".join("%d:%d" % (m[0], m[1])
                                        for m in moments[i:i + HELD_AT_CHUNK])])
    return out


def read_tsv(path):
    with open(path, newline="", errors="replace") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def pull_held(ph, fdir, build, commit, settings, steps):
    """held-save's index (frames/held.tsv) and each frame it names pulled into
    fdir: the manifest rows (frames-bench's format, the tick and the GPU ms
    added); a frame's file is checked against its own number"""
    os.makedirs(fdir, exist_ok=True)
    idx = os.path.join(fdir, "held.tsv")
    ph.run(["pull", HELD_INDEX, idx], timeout=120, check=True)
    rows = []
    for r in read_tsv(idx):
        name = r.get("name", "")
        if not name.endswith(".rddump") or not TOKEN.match(name):
            raise PhoneError("failed", "held.tsv names %r, not a frame file" % name)
        path = os.path.join(fdir, name)
        ph.run(["pull", "%s/%s" % (FRAMES, name), path], timeout=600, check=True)
        number = rddump_number(path)
        if number is None or str(number) != r.get("frame"):
            raise PhoneError("failed", "%s: its own number %s is not held.tsv's frame %s"
                             % (name, number, r.get("frame")))
        if r.get("source") == "worst":
            how = ("held: stage %s's slowest so far, %s ms GPU (the median of 3 pictures in a "
                   "row; the copied frame's own %s ms; the measured record's frame %s)"
                   % (r.get("stage"), r.get("gpu_ms"), r.get("own_ms"), r.get("record_frame")))
        else:
            how = ("held: the moment stage %s Main tick %s (kept at tick %s; its own GPU %s ms)"
                   % (r.get("stage"), r.get("at_tick"), r.get("tick"), r.get("own_ms")))
        rows.append({"name": name, "kind": r.get("kind", ""), "stage": r.get("stage", ""),
                     "number": number, "effects": "not checked (a held frame)",
                     "bytes": os.path.getsize(path), "sha256": sha256_file(path),
                     "build": build, "commit": commit, "settings": settings, "source": how,
                     "tick": r.get("tick", ""),
                     "gpu_ms": r.get("gpu_ms") if r.get("gpu_ms") not in ("", "-")
                     else r.get("own_ms", "")})
    steps.append("held frames: %s" % (", ".join(
        "%s (%s, %s ms)" % (x["name"], x["kind"], x["gpu_ms"]) for x in rows) or "none"))
    return rows


def rescue_held(ph, dest):
    """a failed worst-capture: the frames held so far written and pulled into
    <dest>/at-failure/frames (best effort, short waits); the words"""
    try:
        ph.cmd(["held-save"], timeout=120)
        rows = pull_held(ph, os.path.join(dest, "at-failure", "frames"), "?", "?", "", [])
        write_manifest(os.path.join(dest, "at-failure", "frames", "manifest.tsv"), rows)
        return "%d held frames pulled into %s" % (len(rows), os.path.join(dest, "at-failure",
                                                                          "frames"))
    except PhoneError as e:
        return "no held frames pulled (%s)" % e.msg


def plan_worst_capture(ph, args, steps):
    dest = os.path.join(args.out, args.label)
    fdir = os.path.join(dest, "frames")
    os.makedirs(fdir, exist_ok=True)
    log = SceneLog(os.path.join(dest, "scenes.csv"), every=args.tick)
    # the commands left before the start (the opening's stage is measured
    # from its first picture): the worst mode, the moments of --at-from
    boot = [["skip-opening"]] if args.skip_opening else []
    boot.append(["held-worst"])
    boot += held_at_commands(at_from(args, steps))
    st0 = ph.launch(boot, timeout=args.start_timeout)
    log.add(st0)
    build, commit = st0.get("version", "?"), st0.get("commit", "?")
    try:
        def worst_on(s):
            if s.get("cmd_last_state") == "refused":
                raise PhoneError("refused", "a command left before the start was refused: %s "
                                 "(a build without held frames?)" % s.get("cmd_last_result"))
            return "worst" in s.get("held_mode", "")

        st = ph.wait(lambda s: log.add(s) or worst_on(s), "the worst mode on (held-worst taken)",
                     120)
        # no input: the opening plays to the title by itself
        st = ph.wait(lambda s: log.add(s) or s.get("stage") == "title",
                     "the game reaching the title by itself", args.scenes_timeout)
        try:
            ph.wait(lambda s: log.add(s) or s.get("bench") == "running" or
                    num(s, "bench_runs") > 0, "the title bench to begin", args.title_bench_wait)
            ph.bench_quiet(args.helper_timeout)
            steps.append("the title bench stopped once begun")
        except PhoneError as e:
            if e.kind != "timeout":
                raise
        ph.cmd(["new-game"], timeout=args.helper_timeout)
        held = Settled(args.control_settle)
        st = ph.wait(lambda s: log.add(s) or held(s),
                     "the boy in play in the first room (the scenes played through)",
                     args.scenes_timeout)
        steps.append("in play in the first room at Main tick %s" % st.get("main_tick"))
        if args.walk > 0:
            ph.cmd(["stick", "l", "up", str(args.walk)], timeout=args.helper_timeout)
        if args.play_seconds > 0:
            t0 = fnum(ph.status() or {}, "uptime")
            ph.wait(lambda s: log.add(s) or fnum(s, "uptime") >= t0 + args.play_seconds,
                    "%.0f s of play in the first room" % args.play_seconds,
                    args.play_seconds + 60)
        ph.cmd(["pause"], timeout=args.helper_timeout)
        _, st = ph.cmd(["held-save"], timeout=600)
    except PhoneError as e:
        if e.kind not in ("usage", "connection", "crashed"):
            steps.append(rescue_held(ph, dest))
        raise
    log.add(st)
    steps.append(log.summary())
    ph.run(["pull", FILES + "/config.toml", os.path.join(dest, "config.toml")], timeout=60)
    settings = settings_words(os.path.join(dest, "config.toml"))
    rows = pull_held(ph, fdir, build, commit, settings, steps)
    write_manifest(os.path.join(fdir, "manifest.tsv"), rows)
    if st.get("held_at"):
        steps.append("moments: %s" % st.get("held_at"))
    log_path = os.path.join(dest, "ico-pc.log")
    ph.run(["pull", FILES + "/logs/ico-pc.log", log_path], timeout=300)
    ph.fault_check_file(log_path)
    steps.append("%d frames in %s" % (len(rows), fdir))
    return dest, [os.path.join(fdir, r["name"]) for r in rows] + [log.path]


# ------------------------------------------------------------ the app's settings

CONFIG = FILES + "/config.toml"
# the [video] keys `set` may change: the ones port/config/config.c's
# first-run file writes that decide what a measurement is made at, each with
# its values (a tuple of words, "bool", (low, high, step) for a number, or
# "framerate": the Frame rate row's values as ico_video_parse_framerate
# takes them, original, uncapped or a whole number FRAMERATE_MIN to
# FRAMERATE_MAX, a string in the file as ico_video_save writes it).
# The rest of [video] (the window, the packs, the colour rows, the graphics
# driver) and every other section are refused.
FRAMERATE_MIN, FRAMERATE_MAX = 30, 1000  # port/game/video_options.c
SET_KEYS = {
    "preset": ("original", "enhanced", "custom"),
    "framerate": "framerate",
    "vsync": "bool",
    "show_fps": "bool",
    "downsample": ("off", "box"),
    "upscaling": ("off", "fsr1", "fsr3"),
    "upscaling_sharpness": (0, 100, 1),
    "upscaling_quality": ("native", "quality", "balanced", "performance"),
    "effect_glow": "bool",
    "effect_glow_mode": ("original", "smooth"),
    "effect_depth_of_field": "bool",
    "effect_softening": "bool",
    "effect_motion_blur": "bool",
    "effect_motion_blur_mode": ("original", "smooth"),
    "effect_motion_blur_strength": (10, 100, 10),
    "effect_fog": "bool",
    "effect_cinematic_bars": "bool",
}


def setting_value(key, value):
    """KEY's VALUE as config.toml writes it (true/false, a quoted word, a
    number); PhoneError("usage") for a key or a value not allowed"""
    if key not in SET_KEYS:
        raise PhoneError("usage", "%s is not a [video] key set may change (it may change: %s)"
                         % (key, ", ".join(sorted(SET_KEYS))))
    kind = SET_KEYS[key]
    v = value.strip().strip('"').lower()
    if kind == "bool":
        if v in ("true", "on", "1"):
            return "true"
        if v in ("false", "off", "0"):
            return "false"
        raise PhoneError("usage", "%s takes true or false, not %r" % (key, value))
    if kind == "framerate":
        if v in ("original", "uncapped"):
            return '"%s"' % v
        if re.match(r"^\d+$", v) and FRAMERATE_MIN <= int(v) <= FRAMERATE_MAX:
            return '"%d"' % int(v)
        raise PhoneError("usage", "%s takes original, uncapped or a whole number %d to %d, not %r"
                         % (key, FRAMERATE_MIN, FRAMERATE_MAX, value))
    if isinstance(kind[0], int):
        lo, hi, step = kind
        if not re.match(r"^\d+$", v) or not lo <= int(v) <= hi or (int(v) - lo) % step:
            raise PhoneError("usage", "%s takes %d to %d in steps of %d, not %r"
                             % (key, lo, hi, step, value))
        return str(int(v))
    if v not in kind:
        raise PhoneError("usage", "%s takes %s, not %r" % (key, " or ".join(kind), value))
    return '"%s"' % v


def edit_video(text, changes):
    """config.toml's text with each [video] KEY's line set to its value:
    the key's own line rewritten (its indentation kept), a key the section
    lacks added after the section's last line; every other line as it was.
    (the new text, [(key, the value before or None, the value after)])"""
    lines = text.splitlines(True)
    start = end = None
    for i, ln in enumerate(lines):
        t = ln.strip()
        if t.startswith("[") and t.endswith("]"):
            if start is not None and end is None:
                end = i
            if t[1:-1].strip() == "video":
                if start is not None:
                    raise PhoneError("failed", "config.toml has two [video] sections: not edited")
                start = i
    if start is None:
        raise PhoneError("failed", "config.toml has no [video] section (start the game once so "
                         "it writes its file): not edited")
    end = len(lines) if end is None else end
    done = []
    adds = []
    for key, val in changes:
        at = [i for i in range(start + 1, end)
              if re.match(r"^\s*%s\s*=" % re.escape(key), lines[i])]
        if len(at) > 1:
            raise PhoneError("failed", "config.toml's [video] names %s on %d lines: not edited"
                             % (key, len(at)))
        if at:
            i = at[0]
            rhs = lines[i].split("=", 1)[1].strip()
            if rhs.startswith('"'):
                old = '"%s"' % rhs[1:].split('"', 1)[0]
            else:
                old = rhs.split("#", 1)[0].strip()
            nl = "\r\n" if lines[i].endswith("\r\n") else ("\n" if lines[i].endswith("\n") else "")
            indent = re.match(r"^\s*", lines[i]).group(0)
            lines[i] = "%s%s = %s%s" % (indent, key, val, nl)
            done.append((key, old, val))
        else:
            adds.append("%s = %s\n" % (key, val))
            done.append((key, None, val))
    if adds:
        # after the section's last line that is not blank
        at = end
        while at > start + 1 and not lines[at - 1].strip():
            at -= 1
        if not lines[at - 1].endswith("\n"):
            lines[at - 1] += "\n"
        lines[at:at] = adds
    return "".join(lines), done


def changed_lines(before, after):
    """the lines of after that are not before's at their place, with the
    lines added: a check that an edit touched nothing else"""
    import difflib
    a, b = before.splitlines(True), after.splitlines(True)
    out = []
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(a=a, b=b, autojunk=False).get_opcodes():
        if tag == "equal":
            continue
        if tag == "delete" or (tag == "replace" and i2 - i1 != j2 - j1):
            return None  # a line taken away: never an edit of ours
        out += b[j1:j2]
    return out


def stamp():
    return time.strftime("%Y%m%d-%H%M%S", time.gmtime())


def stop_app(ph):
    """the app stopped and its process waited for until it is gone (the
    file is read at the app's start and written by its menus)"""
    before = ph.pid().split()
    ph.shell("am force-stop %s" % APP, timeout=30, check=True)
    if before:
        ph.wait_gone(before)
    return before


def config_copy(ph, folder, tag=""):
    """the phone's config.toml pulled into folder as config-<UTC time><tag>.toml;
    its path"""
    os.makedirs(folder, exist_ok=True)
    base = os.path.join(folder, "config-%s%s" % (stamp(), tag))
    path, n = base + ".toml", 1
    while os.path.exists(path):
        n += 1
        path = "%s-%d.toml" % (base, n)
    rc, out, err = ph.run(["pull", CONFIG, path], timeout=60)
    if rc != 0 or not os.path.isfile(path):
        raise PhoneError("failed", "the app's config.toml could not be pulled (%s): nothing "
                         "changed (start the game once so it writes its file)"
                         % (err or out).strip())
    return path


def config_put(ph, data, folder):
    """data written as the phone's config.toml through a temporary name in
    the app's folder, then read back: PhoneError("failed") unless the bytes
    read back are data's"""
    tmp_local = os.path.join(folder, ".config-put.toml")
    with open(tmp_local, "wb") as f:
        f.write(data)
    tmp = CONFIG + ".phone_run.tmp"
    try:
        ph.run(["push", tmp_local, tmp], timeout=60, check=True)
        ph.shell("mv %s %s" % (tmp, CONFIG), timeout=30, check=True)
        back = os.path.join(folder, ".config-back.toml")
        ph.run(["pull", CONFIG, back], timeout=60, check=True)
        with open(back, "rb") as f:
            got = f.read()
        os.remove(back)
    finally:
        os.remove(tmp_local)
    if got != data:
        raise PhoneError("failed", "config.toml read back is not what was written (%d bytes, "
                         "%d expected)" % (len(got), len(data)))


def do_set(ph, args):
    """phone_run.py set KEY=VALUE...: the app stopped, the file saved, the
    keys set, read back; the summary's words"""
    changes = []
    for kv in args.pairs:
        k, eq, v = kv.partition("=")
        if not eq or not k.strip():
            raise PhoneError("usage", "a change is KEY=VALUE: %r" % kv)
        changes.append((k.strip(), setting_value(k.strip(), v)))
    folder = os.path.join(args.out, args.label)
    stop_app(ph)
    saved = config_copy(ph, folder)
    with open(saved, "rb") as f:
        raw = f.read()
    text = raw.decode("utf-8", "surrogateescape")
    new, done = edit_video(text, changes)
    extra = changed_lines(text, new)
    ours = set("%s = %s" % kv for kv in changes)
    if extra is None or any(ln.strip() not in ours for ln in extra):
        raise PhoneError("failed", "the edit would touch more than the keys asked: not written")
    if new == text:
        return "nothing to change (%s already as asked); the file as it was saved as %s" % (
            ", ".join("%s = %s" % (k, v) for k, v in changes), saved)
    config_put(ph, new.encode("utf-8", "surrogateescape"), folder)
    return "%s; the file before saved as %s; read back the same; the app stopped (the next start " \
           "reads it)" % (", ".join("%s %s -> %s" % (k, "absent" if o is None else o, n)
                                    for k, o, n in done), saved)


def do_restore(ph, args):
    """phone_run.py restore: the oldest copy `set` saved under the label (or
    --from FILE) put back; the file it replaces saved first"""
    folder = os.path.join(args.out, args.label)
    src = args.source
    if not src:
        copies = sorted(n for n in (os.listdir(folder) if os.path.isdir(folder) else [])
                        if re.match(r"^config-\d{8}-\d{6}(-\d+)?\.toml$", n))
        if not copies:
            raise PhoneError("usage", "no config-<time>.toml saved in %s (give --from FILE)"
                             % folder)
        src = os.path.join(folder, copies[0])
    if not os.path.isfile(src):
        raise PhoneError("usage", "--from %s is not a file" % src)
    with open(src, "rb") as f:
        data = f.read()
    if b"[video]" not in data:
        raise PhoneError("usage", "%s holds no [video] section: not a config.toml" % src)
    stop_app(ph)
    before = config_copy(ph, folder, "-before-restore")
    with open(before, "rb") as f:
        if f.read() == data:
            return "config.toml is already %s (the file saved as %s)" % (src, before)
    config_put(ph, data, folder)
    return "config.toml put back from %s; the file it replaced saved as %s; read back the same; " \
           "the app stopped" % (src, before)


def pull_config(ph, dest):
    """the app's config.toml into a run's folder (what the run was made at:
    tools/phone_report.py reads it); the words"""
    rc, out, err = ph.run(["pull", CONFIG, os.path.join(dest, "config.toml")], timeout=60)
    return "config.toml pulled" if rc == 0 else "no config.toml pulled (%s)" % (
        (err or out).strip()[:80])


# ------------------------------------------------------------ a sequence

STEP_PLANS = ("new-game-through", "first-room-bench", "frame-file-bench", "frames-bench",
              "frames-capture", "worst-capture", "new-game")


def parse_steps(words):
    """--step PLAN[:ROWS] each: [(plan, rows)]"""
    out = []
    for w in words:
        plan, _, rows = w.partition(":")
        if plan not in STEP_PLANS:
            raise PhoneError("usage", "--step %s: a step is one of %s, with :ROWS after it"
                             % (w, ", ".join(STEP_PLANS)))
        if rows and not ROWS.match(rows):
            raise PhoneError("usage", "--step %s: ROWS is one word: letters, digits and _-'():. "
                             "joined by + or ," % w)
        out.append((plan, rows))
    return out


def step_report(dest):
    """a finished step's numbers (tools/phone_report.py over its folder):
    the settings and the frame rate of a play-through, the frames' count of
    a frames-bench"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import phone_report
    try:
        r = phone_report.Run(dest)
    except Exception as e:  # a report must not end a sequence that ran
        return "not read (%s)" % e
    words = []
    if r.scenes:
        words.append(" / ".join(phone_report.rate_lines(phone_report.rate_data(r), r.settings)))
    else:
        words.append("settings: " + r.settings["words"])
    if r.frames:
        words.append("%d frames timed" % sum(1 for f in r.frames if f["baseline"]["ms"]
                                             is not None))
    return "; ".join(words)


def plan_sequence(ph, args, steps):
    """each --step in turn, each its own fresh start (the plans' own), the
    heat and the battery checked between them; the first failure (a GPU
    fault included) ends the sequence; one summary"""
    plan_steps = parse_steps(args.step)
    if not plan_steps:
        raise PhoneError("usage", "sequence needs --step PLAN[:ROWS] at least once")
    if any(p == "frames-bench" for p, _ in plan_steps) and not args.frames:
        raise PhoneError("usage", "a frames-bench step needs --frames DIR")
    index = os.path.join(args.out, args.label + "-sequence.txt")
    os.makedirs(args.out, exist_ok=True)
    done = []
    for n, (plan, rows) in enumerate(plan_steps, 1):
        if n > 1:
            c = cool_down(ph, args)
            ph.log("step %d (%s): battery %s C" % (n, plan, "?" if c is None else "%.1f" % c))
        slug = re.sub(r"[^A-Za-z0-9_.+-]", "_", rows)[:40] if rows else plan
        sub = argparse.Namespace(**vars(args))
        sub.label = "%s-%d-%s" % (args.label, n, slug)
        sub.plan, sub.rows = plan, rows
        kind = PLANS[plan][1]
        sub.kind = args.kind if plan == "frames-bench" else (args.kind or kind or "effects")
        sub_steps = []
        fn = PLANS[plan][0]
        try:
            dest, _ = fn(ph, sub, sub_steps)
        except PhoneError as e:
            steps.append("step %d %s%s (%s) FAILED (%s): %s%s" % (
                n, plan, ":" + rows if rows else "", sub.label, e.kind, e.msg,
                "; its steps: " + "; ".join(sub_steps) if sub_steps else ""))
            with open(index, "a") as f:
                f.write("%d\t%s\t%s\t%s\tFAILED %s\n" % (n, plan, rows, sub.label, e.kind))
            raise PhoneError(e.kind, "step %d of %d (%s) ended the sequence: %s"
                             % (n, len(plan_steps), sub.label, e.msg))
        dest = dest or os.path.join(args.out, sub.label)
        os.makedirs(dest, exist_ok=True)
        sub_steps.append(pull_config(ph, dest))
        rep = step_report(dest)
        steps.append("step %d %s%s (%s): %s; %s" % (n, plan, ":" + rows if rows else "",
                                                    sub.label, "; ".join(sub_steps), rep))
        done.append(sub.label)
        with open(index, "a") as f:
            f.write("%d\t%s\t%s\t%s\tok\t%s\n" % (n, plan, rows, sub.label, rep))
    steps.append("the sequence's %d steps ran: %s (index %s)" % (len(done), ", ".join(done),
                                                                 index))
    return None, [index]


# ------------------------------------------------------------ a release build

LOGS = FILES + "/logs"
LOG = LOGS + "/ico-pc.log"
# the files a release build's run leaves for its report (port/platform/report.c
# zips the same): this run's log, the run before's, and each one's end
RELEASE_FILES = ("logs/ico-pc.log", "logs/ico-pc-previous.log", "logs/last-run.txt",
                 "logs/last-run-previous.txt", "config.toml")
# the keys `adb shell input keyevent` sends: SDL's Android glue
# (SDLActivity.handleKeyEvent) hands a key from a device that is not a
# controller to onNativeKeyDown, a keyboard key with its scancode, and the
# game's default keyboard bindings (port/input/bindings.c default_text,
# [input] keyboard = true) take Space for Cross, E for Circle, R for
# Triangle, Enter for Start and the arrows for the d-pad
KEY = {"start": 66, "cross": 62, "circle": 33, "triangle": 46, "up": 19, "down": 20, "left": 21}
# the pad bits the region tables name for confirm and back
PAD_KEY = {0x40: "cross", 0x20: "circle", 0x10: "triangle"}
REGION_FIELDS = ("boot_elf", "stage_title", "pad_confirm", "pad_back", "layout_title_continue",
                 "layout_title_new", "layout_vibe", "layout_scene", "layout_mc_files",
                 "layout_load_files", "layout_load")
# the log's lines the drive reads (port/platform/trace_host.c's milestones,
# port/ui/settings_newgame.c's New Game screen, the disc's boot file: the
# start's `ico_pc: playing` line, else the game journal's tables line)
DRIVE_LINES = (r"stage_no -?[0-9]+ -> |menu screen -?[0-9]+ -> |^newgame: |"
               r"^game: value disc_tables: |^ico_pc: playing |^ico_pc: version |"
               r"^ico_pc: started ")
RC_LABEL = re.compile(r"-rc[0-9]+")


def region_tables(root=None):
    """each disc's table (port/core/region_<slug>.c) read for the fields the
    drive needs: [{slug, field: value}]"""
    root = root or os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                "port", "core")
    out = []
    for n in sorted(os.listdir(root)):
        m = re.match(r"^region_(\w+)\.c$", n)
        if not m or m.group(1) == "table":
            continue
        with open(os.path.join(root, n), errors="replace") as f:
            text = f.read()
        t = {"slug": m.group(1)}
        for k in REGION_FIELDS:
            v = re.search(r"\.%s\s*=\s*(\"[^\"]*\"|0x[0-9A-Fa-f]+|-?\d+)" % k, text)
            if v:
                w = v.group(1)
                t[k] = w.strip('"') if w.startswith('"') else int(w, 0)
        if all(k in t for k in REGION_FIELDS):
            out.append(t)
    return out


def disc_table(boot_elf, tables):
    """the table of the disc whose boot file the log names; tables that
    share the name (the North American disc and its preview) must agree on
    the drive's fields"""
    hits = [t for t in tables if t["boot_elf"] == boot_elf]
    if not hits:
        raise PhoneError("failed", "the log's disc %s is none of the region tables' (%s)"
                         % (boot_elf, ", ".join(t["boot_elf"] for t in tables)))
    for t in hits[1:]:
        if any(t[k] != hits[0][k] for k in REGION_FIELDS):
            raise PhoneError("failed", "the discs %s share the boot file %s but not their screens"
                             % (", ".join(h["slug"] for h in hits), boot_elf))
    return hits[0]


class LogState:
    """where the game is, from its log's lines (DRIVE_LINES): the stage, the
    menu screen, the New Game screen's opens and starts, the disc's boot
    file, the version and the start's time"""

    def __init__(self, text):
        self.stage = self.screen = None
        self.opened = self.started_ng = 0
        self.boot_elf = self.version = self.started = None
        for line in text.splitlines():
            m = re.search(r"stage_no (-?\d+) -> (-?\d+)", line)
            if m:
                self.stage = int(m.group(2))
                continue
            m = re.search(r"menu screen (-?\d+) -> (-?\d+)", line)
            if m:
                self.screen = int(m.group(2))
                continue
            if line.startswith("newgame: the screen opened"):
                self.opened += 1
            elif line.startswith("newgame: start"):
                self.started_ng += 1
            elif line.startswith("ico_pc: playing ") and "boot file " in line:
                self.boot_elf = line.split("boot file ", 1)[1].split()[0].strip(",;")
            elif line.startswith("game: value disc_tables: ") and self.boot_elf is None:
                m = re.search(r"read from (\S+) on ", line)
                self.boot_elf = m.group(1) if m else None
            elif line.startswith("ico_pc: version ") and self.version is None:
                self.version = line.split()[2]
            elif line.startswith("ico_pc: started ") and self.started is None:
                self.started = line[len("ico_pc: started "):].strip()


class ReleaseDrive:
    """the title's screens to a new game with keys alone, decided from the
    log (a release build has no status): the presses of the rc remote's
    journey (port/platform/diag179_plan.c ico_d179_journey_press) without
    its cursor read.  The opening plays untouched to the title menu; the
    menu with New Game alone: confirm; the menu with Continue: a move and a
    confirm, Down first, then Up, then Down ..., Back from wherever a
    confirm led that is not on the way (the save files, the port's Settings);
    the vibration choice: confirm; the New Game screen: Start; the attract
    movie once the menu was seen: Start; a boot sign (a screen of the
    title's stage) held SIGN_TICKS ticks before the menu was seen: Left,
    confirm and Start in turn; nothing before the game's first screen.  GAP_TICKS
    ticks between presses (a press in a screen's fade is dropped by the
    game: the next comes after the gap); at most TRIES tries at the menu
    with Continue."""

    GAP_TICKS = 3
    SIGN_TICKS = 30
    TRIES = 6

    def __init__(self, disc, tick=1.0):
        self.gap = self.GAP_TICKS * tick
        self.sign_wait = self.SIGN_TICKS * tick
        self.d = disc
        self.confirm = PAD_KEY[disc["pad_confirm"]]
        self.back = PAD_KEY[disc["pad_back"]]
        self.menu_seen = False
        self.last = None
        self.screen_at = None
        self.screen_seen = None
        self.tries = 0
        self.move_next = True
        self.boot_turn = 0
        self.presses = []

    def done(self, s):
        return s.started_ng > 0 and s.stage is not None and s.stage != self.d["stage_title"]

    def step(self, s, now):
        """the key to press now (a KEY name) and why, or (None, why)"""
        d = self.d
        if s.screen != self.screen_seen:
            self.screen_seen, self.screen_at = s.screen, now
        if s.screen in (d["layout_title_continue"], d["layout_title_new"]):
            self.menu_seen = True
        if self.last is not None and now - self.last < self.gap:
            return None, "the gap after a press"
        if s.started_ng:
            return None, "the new game began"
        if s.opened > s.started_ng:
            return self.press("start", "the New Game screen: start", now)
        if s.screen == d["layout_scene"]:
            if self.menu_seen:
                return self.press("start", "the attract movie after the menu: start", now)
            return None, "the opening plays"
        if s.screen == d["layout_title_new"]:
            return self.press(self.confirm, "the title menu with New Game alone: confirm", now)
        if s.screen == d["layout_title_continue"]:
            if self.move_next:
                if self.tries >= self.TRIES:
                    raise PhoneError("failed", "the title menu with Continue: no New Game after "
                                     "%d tries" % self.TRIES)
                key = "down" if self.tries % 2 == 0 else "up"
                self.move_next = False
                return self.press(key, "the title menu with Continue: %s" % key, now)
            self.move_next = True
            self.tries += 1
            return self.press(self.confirm, "the title menu with Continue: confirm", now)
        if s.screen == d["layout_vibe"]:
            return self.press(self.confirm, "the vibration choice: confirm", now)
        if self.menu_seen:
            return self.press(self.back, "screen %s, not on the way to New Game: back"
                              % s.screen, now)
        if s.screen is None or s.stage != d["stage_title"]:
            # the start: the graphics prepared, the shaders made (minutes on a
            # first start), no screen of the game's yet
            return None, "the start"
        if self.screen_at is not None and now - self.screen_at >= self.sign_wait:
            key = ("left", self.confirm, "start")[self.boot_turn % 3]
            self.boot_turn += 1
            return self.press(key, "screen %s held %.0f s before the menu: %s"
                              % (s.screen, now - self.screen_at, key), now)
        return None, "the boot's screens"

    def press(self, key, why, now):
        self.last = now
        self.presses.append((key, why))
        return key, why


def release_read(ph):
    """the log's drive lines read on the phone (a LogState)"""
    rc, out, _ = ph.shell("grep -E %s %s 2>/dev/null" % (shlex.quote(DRIVE_LINES), LOG),
                          timeout=30)
    return LogState(out if rc == 0 else "")


def remote_snapshot(ph):
    """what an rc build would write: status.txt's and manifest.txt's time and
    size, the bench's files in logs/, the frames in remote/frames/, the
    command files left in remote/"""
    rc, out, _ = ph.shell("stat -c '%%n %%Y %%s' %s/status.txt %s/manifest.txt 2>/dev/null"
                          % (REMOTE, REMOTE), timeout=30)
    st = {}
    for line in (out or "").splitlines():
        w = line.split()
        if len(w) == 3:
            st[os.path.basename(w[0])] = (w[1], w[2])
    bench = [n for n in ls_phone(ph, LOGS, "") if n.startswith("bench")]
    return {"stat": st, "bench": bench, "frames": ls_phone(ph, FRAMES, ".rddump"),
            "cmds": ls_phone(ph, REMOTE, ".txt")}


NEGATIVE_CMDS = (("1", "ping"), ("2", "bench-run"))


def negative_words(before, after, log_text):
    """the proof that nothing debug answered: (answered, words)"""
    bad, words = [], []
    for name in ("status.txt", "manifest.txt"):
        a, b = before["stat"].get(name), after["stat"].get(name)
        if b is not None and b != a:
            bad.append("remote/%s written" % name)
    new_bench = sorted(set(after["bench"]) - set(before["bench"]))
    if new_bench:
        bad.append("bench files written: %s" % ", ".join(new_bench))
    new_frames = sorted(set(after["frames"]) - set(before["frames"]))
    if new_frames:
        bad.append("frames written: %s" % ", ".join(new_frames))
    left = [c for c in ("cmd-%s.txt" % i for i, _ in NEGATIVE_CMDS) if c in after["cmds"]]
    if len(left) != len(NEGATIVE_CMDS):
        bad.append("a command file was taken (left: %s)" % (", ".join(left) or "none"))
    marks = [ln for ln in log_text.splitlines()
             if ln.startswith("window: remote: ") or ln.startswith("window: bench: ")]
    if marks:
        bad.append("%d remote or bench lines in the log, the first: %s" % (len(marks),
                                                                         marks[0][:120]))
    if bad:
        return True, "a debug path ANSWERED: " + "; ".join(bad)
    words.append("no status file written, no manifest, no bench file, no frame file")
    words.append("both command files (%s) left untaken" % ", ".join(
        "cmd-%s.txt %s" % c for c in NEGATIVE_CMDS))
    words.append("no remote or bench line in the log")
    return False, "nothing debug answered: " + ", ".join(words)


def release_report(dest):
    """the run's numbers from its log alone, read by tools/report_read.py:
    the version, the start-up checks' time, each unit's start-up verdict,
    the 10 s blocks' GPU ms a picture and pictures a second by stage, the
    run before's GPU fault lines; [lines]"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import report_read
    r = report_read.read_report(dest)
    logs = [report_read.Log(n, r.files[n]) for n in report_read.run_logs(r)
            if n == "ico-pc.log"]
    out = []
    if not logs:
        return ["no ico-pc.log pulled"]
    lg = logs[0]
    out.append("version %s (commit %s)" % (lg.version or "?", lg.commit or "?"))
    out.append("start-up checks: %s" % ("%.1f ms in all" % lg.u_checks[1] if lg.u_checks
                                        else "no times line"))
    for u in report_read.UNITS:
        v = lg.u_verdict.get(u)
        if v:
            out.append("  %-20s %s" % (u, report_read.short(v[1], 120)))
    groups, order = {}, []
    for b in lg.blocks:
        k = b.stage_key()
        if k not in groups:
            groups[k] = []
            order.append(k)
        groups[k].append(b)
    out.append("10 s blocks by stage (GPU ms a picture: median, max; pictures a second shown: "
               "median, lowest):")
    for k in order:
        bs = groups[k]
        g = [b.g_c()[0] for b in bs if b.g_c()[0] is not None]
        f = [b.shown for b in bs if b.shown is not None]
        out.append("  stage %s %s %s: %d blocks, GPU %s / %s ms, %s / %s fps" % (
            k[0] if k[0] is not None else "?", k[1] or "-", report_read.short(k[2] or "", 30),
            len(bs), report_read.f1(statistics_median(g)), report_read.f1(max(g) if g else None),
            report_read.f1(statistics_median(f)), report_read.f1(min(f) if f else None)))
    if not lg.blocks:
        out.append("  none")
    text = r.files.get("ico-pc.log", "")
    before = [ln for ln in text.splitlines() if "run before's GPU driver lines" in ln or
              "loss ladder:" in ln]
    out.append("the run before's GPU lines: %s" % (" | ".join(before) if before else "none"))
    return out


def statistics_median(xs):
    import statistics
    return statistics.median(xs) if xs else None


def check_release_apk(args):
    """release-check's APK: given, a file, its name not a release
    candidate's"""
    if not args.apk or not os.path.isfile(args.apk):
        raise PhoneError("usage", "release-check needs --apk FILE (the release's APK)")
    if RC_LABEL.search(os.path.basename(args.apk)):
        raise PhoneError("usage", "%s is a release candidate's (-rc<N> in its name): "
                         "release-check is for a release" % os.path.basename(args.apk))


def plan_release_check(ph, args, steps):
    """a release build driven with keys: the two command files left before
    the start, the settle, the start, the title's screens with keys to a new
    game, the scenes played --watch-seconds with nothing pressed, the logs
    pulled, the proof that nothing debug answered, the game quit"""
    dest = os.path.join(args.out, args.label)
    os.makedirs(dest, exist_ok=True)
    tables = region_tables()
    before_run = release_read(ph).started
    stop_app(ph)
    # the commands an rc would take: a remote command and a bench one
    ph.shell("mkdir -p %s && rm -f %s/cmd-*.txt %s/.cmd-*.tmp" % (REMOTE, REMOTE, REMOTE),
             timeout=20, check=True)
    for cid, verb in NEGATIVE_CMDS:
        ph.shell("echo '%s %s' > %s/cmd-%s.txt" % (cid, verb, REMOTE, cid), timeout=20,
                 check=True)
    snap = remote_snapshot(ph)
    threading.Event().wait(START_SETTLE_TICKS * ph.tick)
    ph.shell("am start -n %s" % ACTIVITY, timeout=30, check=True)
    t0 = time.monotonic()
    tick = threading.Event()
    s = release_read(ph)
    while s.started is None or s.started == before_run or s.version is None:
        if time.monotonic() - t0 > args.start_timeout:
            raise PhoneError("timeout", "no new run's start in the log in %.0f s"
                             % args.start_timeout)
        tick.wait(ph.tick)
        s = release_read(ph)
    if RC_LABEL.search(s.version):
        raise PhoneError("usage", "the app runs %s, a release candidate: release-check is for a "
                         "release" % s.version)
    steps.append("%s started %s" % (s.version, s.started))
    ph.fault_check_phone()
    drive = None
    t1 = time.monotonic()
    while True:
        if time.monotonic() - t1 > args.scenes_timeout:
            raise PhoneError("timeout", "the title's screens to a new game: not done in %.0f s "
                             "(stage %s, screen %s)" % (args.scenes_timeout, s.stage, s.screen))
        if drive is None and s.boot_elf:
            drive = ReleaseDrive(disc_table(s.boot_elf, tables), ph.tick)
            steps.append("disc %s (%s): confirm %s, back %s" % (
                s.boot_elf, drive.d["slug"], drive.confirm, drive.back))
        if drive is not None:
            if drive.done(s):
                break
            key, why = drive.step(s, time.monotonic())
            if key:
                ph.shell("input keyevent %d" % KEY[key], timeout=20, check=True)
                ph.log("key %s: %s (stage %s, screen %s)" % (key, why, s.stage, s.screen))
        ph.health(None)
        tick.wait(ph.tick)
        s = release_read(ph)
    steps.append("a new game by %d keys (%s); stage %s" % (
        len(drive.presses), ", ".join(k for k, _ in drive.presses), s.stage))
    t2 = time.monotonic()
    while time.monotonic() - t2 < args.watch_seconds:
        ph.health(None)
        tick.wait(ph.tick)
    steps.append("%.0f s of the new game's scenes with nothing pressed (stage %s at the end)"
                 % (args.watch_seconds, release_read(ph).stage))
    got = release_pull(ph, dest)
    after = remote_snapshot(ph)
    with open(os.path.join(dest, "ico-pc.log"), errors="replace") as f:
        text = f.read()
    answered, words = negative_words(snap, after, text)
    steps.append(words)
    steps.append(release_quit(ph))
    ph.shell("rm -f %s" % " ".join("%s/cmd-%s.txt" % (REMOTE, i) for i, _ in NEGATIVE_CMDS),
             timeout=20)
    report = release_report(dest)
    with open(os.path.join(dest, "release-check.txt"), "w") as f:
        f.write("\n".join(steps + report) + "\n")
    for ln in report:
        print("[phone_run] " + ln, flush=True)
    ph.fault_check_file(os.path.join(dest, "ico-pc.log"))
    if answered:
        raise PhoneError("failed", words)
    steps.append("the report in %s" % os.path.join(dest, "release-check.txt"))
    return dest, got


def release_pull(ph, dest):
    """the run's files (RELEASE_FILES) into dest, those that exist"""
    os.makedirs(dest, exist_ok=True)
    got = []
    for rel in RELEASE_FILES:
        local = os.path.join(dest, os.path.basename(rel))
        rc, _, _ = ph.run(["pull", "%s/%s" % (FILES, rel), local], timeout=300)
        if rc == 0:
            got.append(local)
    return got


def release_quit(ph):
    """the game quit (a release takes no quit command): stopped, its process
    waited for; the words"""
    try:
        before = stop_app(ph)
        return "the game quit (stopped%s)" % (", its process gone" if before else "")
    except PhoneError as e:
        return "the game could not be stopped (%s)" % e.msg


def release_stop(ph, dest, what):
    """a release-check ended early (heat, battery, a GPU fault, a failure):
    its files pulled, the game quit; the words"""
    try:
        got = release_pull(ph, dest)
        words = "%d files pulled into %s" % (len(got), dest)
    except PhoneError as e:
        words = "no files pulled (%s)" % e.msg
    return "%s: %s; %s" % (what, words, release_quit(ph))


# the blind test (plan_blind_ab): the host's wait by default (about 40 flips at
# the game's 4 to 8 s gaps), the game's own end past the host's stop, and a
# row's name (port/platform/blind_rows.h)
BLIND_SECONDS = 240.0
BLIND_MARGIN_S = 60
BLIND_NAME = re.compile(r"^[a-z0-9]+$")


def blind_add_args(r):
    """run's options for blind-ab"""
    r.add_argument("--blind", default="", metavar="NAME",
                   help="blind-ab: the switch flipped (a row of port/platform/blind_rows.h: "
                        "glowhold, ...)")
    r.add_argument("--seconds", type=float, default=BLIND_SECONDS,
                   help="blind-ab: the test's length before the stop (default %.0f s: about 40 "
                        "flips)" % BLIND_SECONDS)


def plan_blind_ab(ph, args, steps):
    """the blind test on the running game (no restart): blind-ab sent, the
    status recorded for --seconds, blind-ab stop, the log pulled"""
    if not BLIND_NAME.match(args.blind or ""):
        raise PhoneError("usage", "blind-ab needs --blind NAME (a row of "
                         "port/platform/blind_rows.h: glowhold, ...)")
    if not 1.0 <= args.seconds <= 3600 - BLIND_MARGIN_S:
        raise PhoneError("usage", "--seconds is 1 to %d" % (3600 - BLIND_MARGIN_S))
    dest = os.path.join(args.out, args.label)
    os.makedirs(dest, exist_ok=True)
    log = SceneLog(os.path.join(dest, "scenes.csv"))
    _, st = ph.cmd(["blind-ab", args.blind, str(int(args.seconds) + BLIND_MARGIN_S)],
                   timeout=args.helper_timeout)
    log.add(st)
    begun = st.get("cmd_last_result")
    t0 = fnum(st, "uptime")

    def held(s):
        log.add(s)
        return fnum(s, "uptime") >= t0 + args.seconds

    ph.wait(held, "%.0f s of the blind test" % args.seconds, args.seconds + 60)
    _, st = ph.cmd(["blind-ab", "stop"], timeout=args.helper_timeout)
    summary = st.get("cmd_last_result")
    local = os.path.join(dest, "ico-pc.log")
    rc, out, err = ph.run(["pull", LOG, local], timeout=300)
    if rc != 0:
        raise PhoneError("failed", "ico-pc.log could not be pulled: %s" % (err or out).strip())
    steps.append("blind-ab %s: %s" % (args.blind, begun))
    steps.append("stopped after %.0f s: %s" % (args.seconds, summary))
    steps.append("%d status reads in scenes.csv; the verdict: tools/phone_report.py blind %s"
                 % (log.rows, dest))
    return dest, [local, log.path]


PLANS = {"new-game-through": (plan_new_game_through, None),
         "worst-capture": (plan_worst_capture, None),
         "first-room-bench": (plan_first_room, "play3"),
         "frame-file-bench": (plan_frame_file, "room3"),
         "frames-bench": (plan_frames_bench, None),
         "frames-capture": (plan_frames_capture, None),
         "new-game": (plan_new_game, None),
         "touch-look": (plan_touch_look, None),
         "sequence": (plan_sequence, None),
         "release-check": (plan_release_check, None),
         "es-switch": (plan_es_switch, None)}
PLANS["blind-ab"] = (plan_blind_ab, None)


def main(argv, adb=None):
    """adb: the program as a list (the tests' fake), else --adb's search"""
    ap = argparse.ArgumentParser(prog="phone_run.py", add_help=True)
    ap.add_argument("--device", default=os.environ.get("ICO_PHONE", ""))
    ap.add_argument("--adb", default="")
    ap.add_argument("--out", default=os.environ.get("ICO_PHONE_OUT", "phone-runs"))
    ap.add_argument("--max-temp", type=float, default=42.0)
    ap.add_argument("--tick", type=float, default=1.0, help=argparse.SUPPRESS)
    ap.add_argument("--hung-after", type=float, default=20.0)
    ap.add_argument("--no-gpu-fault-stop", action="store_true",
                    help="go on past a GPU fault line in the app's log (by default the run stops "
                         "at the first: the run before's GPU driver lines or the loss ladder)")
    sub = ap.add_subparsers(dest="what")
    s = sub.add_parser("status")
    s.add_argument("--json", action="store_true")
    s = sub.add_parser("thermal")
    s.add_argument("--json", action="store_true")
    c = sub.add_parser("cmd")
    c.add_argument("words", nargs="+")
    c.add_argument("--no-wait", action="store_true")
    c.add_argument("--timeout", type=float, default=300.0)
    r = sub.add_parser("run")
    r.add_argument("plan", choices=list(PLANS))
    r.add_argument("--label", required=True)
    r.add_argument("--apk", default="")
    r.add_argument("--slot", type=int, default=4)
    r.add_argument("--settle", type=int, default=30)
    r.add_argument("--walk", type=int, default=60)
    r.add_argument("--kind", default="")
    blind_add_args(r)
    r.add_argument("--frame", default="")
    r.add_argument("--restart", action="store_true")
    r.add_argument("--es-to", default="opengles", choices=("opengles", "vulkan"),
                   help="es-switch: the Graphics API switched to")
    r.add_argument("--es-answer", default="keep", choices=("keep", "revert"),
                   help="es-switch: the countdown's answer after the restart")
    r.add_argument("--skip-opening", action="store_true")
    r.add_argument("--expect-api", choices=APIS, default=None,
                   help="fail the run before it measures when the start's Graphics API is "
                        "another (the API is written into run-manifest.txt either way)")
    r.add_argument("--env", action="append", default=[], metavar="NAME=VALUE",
                   help="a renderer or backend switch (ICO_VK_, ICO_RD_ or ICO_RHI_) for every "
                        "start of the run (again for each switch; docs/port/"
                        "ANDROID_DIAGNOSTICS_BENCH.md lists the platform ones)")
    r.add_argument("--allow-checkpoint", action="store_true")
    r.add_argument("--start-timeout", type=float, default=600.0)
    r.add_argument("--helper-timeout", type=float, default=300.0)
    r.add_argument("--bench-timeout", type=float, default=1200.0)
    r.add_argument("--rows", default="",
                   help="the rows each kept frame times beside its baseline (bench-run ROWS: "
                        "effects, scene, shadows, glow, nodual, floor, adreno, all, or parts of "
                        "row names with _ for a space, joined by +)")
    r.add_argument("--scenes-timeout", type=float, default=3600.0)
    r.add_argument("--pauses", type=int, default=4)
    r.add_argument("--keep-timeout", type=float, default=120.0)
    r.add_argument("--skip-opening-scenes", action="store_true")
    r.add_argument("--title-bench-wait", type=float, default=60.0)
    r.add_argument("--title-benches", type=int, default=TITLE_BENCHES_DEFAULT,
                   help="new-game-through: title runs waited for before New Game (default %d: "
                        "the title's time-out, 300 Main ticks on its menu, is not reached; "
                        "see TITLE_BENCHES_DEFAULT)" % TITLE_BENCHES_DEFAULT)
    r.add_argument("--control-settle", type=int, default=30)
    r.add_argument("--play-seconds", type=float, default=25.0)
    r.add_argument("--paused-blocks", type=int, default=3,
                   help="new-game-through: whole 10 s blocks held paused after the play (0: none)")
    r.add_argument("--min-battery", type=int, default=30,
                   help="refuse to start under this battery level (percent)")
    r.add_argument("--stop-battery", type=int, default=15,
                   help="stop gently (pause, pull, quit the game) under this level")
    r.add_argument("--falling-under", type=int, default=25,
                   help="stop gently when not charging and the level falls under this")
    r.add_argument("--frames", default="",
                   help="frames-bench: the folder of frames (manifest.tsv or *.rddump)")
    r.add_argument("--no-restart", action="store_true",
                   help="frames-bench: no fresh start first")
    r.add_argument("--cool-to", type=float, default=0.0,
                   help="frames-bench: before each frame, wait until the battery is under this")
    r.add_argument("--cool-timeout", type=float, default=COOL_TIMEOUT_S,
                   help="the longest wait of the thermal gate (and of --cool-to), s (default "
                        "%.0f)" % COOL_TIMEOUT_S)
    r.add_argument("--cool-headroom", type=float, default=COOL_HEADROOM,
                   help="new-game-through, frames-bench: before the start wait (the app closed) "
                        "until the thermal status is 0 and the headroom at most this (default "
                        "%.2f)" % COOL_HEADROOM)
    r.add_argument("--no-cool", action="store_true",
                   help="no thermal gate: start at once (the figures still recorded)")
    r.add_argument("--cool-poll", type=float, default=COOL_POLL_S, help=argparse.SUPPRESS)
    r.add_argument("--capture-after", type=float, default=10.0,
                   help="frames-capture: seconds into the horsemen (stage 41) before its frame")
    r.add_argument("--at-from", default="",
                   help="worst-capture, frames-capture: a previous run's scenes.csv (or its "
                        "folder or label): its slowest seconds kept as moments (held-at)")
    r.add_argument("--at-worst", type=int, default=2,
                   help="--at-from: the slowest seconds a stage (by GPU ms)")
    r.add_argument("--at-gap", type=int, default=90,
                   help="--at-from: Main ticks at least between two moments of a stage")
    r.add_argument("--step", action="append", default=[],
                   help="sequence: a step, PLAN or PLAN:ROWS, in order (again for each step)")
    r.add_argument("--drag-ticks", type=int, default=15,
                   help="touch-look: the Main ticks each drag moves over (1 to 3600)")
    r.add_argument("--drag-hold", type=int, default=10,
                   help="touch-look: the Main ticks each drag holds at its end (0 to 3600)")
    r.add_argument("--watch-seconds", type=float, default=600.0,
                   help="release-check: the new game's scenes played with nothing pressed")
    p = sub.add_parser("pull")
    p.add_argument("--label", required=True)
    sf = sub.add_parser("surfaceflinger")
    sf.add_argument("--label", required=True)
    s2 = sub.add_parser("set")
    s2.add_argument("pairs", nargs="+", metavar="KEY=VALUE")
    s2.add_argument("--label", default="settings")
    s3 = sub.add_parser("restore")
    s3.add_argument("--label", default="settings")
    s3.add_argument("--from", dest="source", default="")
    args = ap.parse_args(argv)
    if not args.what:
        ap.print_usage(sys.stderr)
        return 2
    bad_env = [e for e in getattr(args, "env", []) if not ENV_LINE.match(e) or len(e) > 95]
    if bad_env:
        print("phone_run: --env takes NAME=VALUE, NAME ICO_VK_, ICO_RD_ or ICO_RHI_ and capitals, "
              "digits or _, VALUE one word of letters, digits and _.,:+- (not %s)"
              % ", ".join(bad_env), file=sys.stderr)
        return 2
    if args.what in ("run", "set", "restore", "surfaceflinger") and not TOKEN.match(args.label):
        print("phone_run: --label holds letters, digits and _.,+- alone", file=sys.stderr)
        return 2
    if args.what == "cmd" and args.words[0] not in REMOTE_VERBS:
        print("phone_run: %r is not a remote verb (%s)" % (args.words[0], ", ".join(REMOTE_VERBS)),
              file=sys.stderr)
        return 2
    if args.what == "run" and args.plan == "touch-look" and not (
            1 <= args.drag_ticks <= 3600 and 0 <= args.drag_hold <= 3600):
        print("phone_run: --drag-ticks is 1 to 3600, --drag-hold 0 to 3600", file=sys.stderr)
        return 2
    if args.what == "run" and args.rows and not ROWS.match(args.rows):
        print("phone_run: --rows is one word: letters, digits and _-'():. joined by + or ,",
              file=sys.stderr)
        return 2
    label = getattr(args, "label", "") or ""
    steps = []
    ph = None
    try:
        ph = Phone(adb or find_adb(args.adb), args.device, tick=args.tick,
                   hung_after=args.hung_after, max_temp=args.max_temp,
                   stop_battery=getattr(args, "stop_battery", 15),
                   falling_under=getattr(args, "falling_under", 25),
                   fault_stop=not args.no_gpu_fault_stop)
        ph.env_lines = list(getattr(args, "env", []))
        if args.what == "run":
            ph.expect_api = args.expect_api
            ph.run_dest = os.path.join(args.out, label)
        ph.connect()
        if args.what == "status":
            st = ph.status()
            if st is None:
                raise PhoneError("failed", "no whole status.txt (is an rc build running?)")
            print(json.dumps(st, indent=1, sort_keys=True) if args.json else
                  "\n".join("%s=%s" % (k, v) for k, v in sorted(st.items()) if k != "paths") +
                  "".join("\npath.%s=%s" % kv for kv in sorted(st["paths"].items())))
            return 0
        if args.what == "thermal":
            t = read_thermal(ph)
            t["gate"] = cool_decision(t, COOL_HEADROOM)
            print(json.dumps(t, indent=1, sort_keys=True) if args.json else
                  "phone_run: thermal: %s; against the gate's default (status 0, headroom at "
                  "most %.2f): %s" % (thermal_words(t), COOL_HEADROOM, t["gate"]))
            return 0
        if args.what == "cmd":
            cid, st = ph.cmd(args.words, timeout=args.timeout, wait=not args.no_wait)
            print("phone_run: command %d %s%s" % (cid, " ".join(args.words),
                                                  ": sent" if st is None else
                                                  ": %s: %s" % (st.get("cmd_last_state"),
                                                                st.get("cmd_last_result"))))
            return 0
        if args.what in ("set", "restore"):
            words = do_set(ph, args) if args.what == "set" else do_restore(ph, args)
            print("phone_run: %s: %s" % (args.what, words))
            return 0
        if args.what == "surfaceflinger":
            print("phone_run: %s" % sf_capture(ph, os.path.join(args.out, label), "now"))
            return 0
        if args.what == "pull":
            m, got = ph.pull(os.path.join(args.out, label))
            print("phone_run: %s: %d files pulled into %s (bench run %s, %s)"
                  % (label, len(got), os.path.join(args.out, label), m.get("bench_run"),
                     m.get("ended")))
            return 0
        fn, kind = PLANS[args.plan]
        if args.plan not in ("frames-bench", "sequence", "release-check"):
            args.kind = args.kind or kind or "effects"
        if args.plan == "release-check":
            check_release_apk(args)
        if args.plan == "sequence":
            parse_steps(args.step)
        b0 = ph.battery()
        if b0["level"] is not None and b0["level"] < args.min_battery:
            # refused before anything is sent or installed
            raise PhoneError("battery-start", "the battery is at %d %% (status %s): under "
                             "--min-battery %d %%, nothing started (let it charge)"
                             % (b0["level"], b0["status"], args.min_battery))
        ph.battery_guard(b0)
        c0 = b0["temp"]
        if c0 is not None and c0 > args.max_temp:
            raise PhoneError("warm", "the battery is at %.1f C before the start (the limit %.1f C)"
                             % (c0, args.max_temp))
        if args.apk:
            ph.install(args.apk)
        dest, got = fn(ph, args, steps)
        c1 = ph.battery_c()
        print("phone_run: %s %s: ok: %s; battery %s C%s" % (
            label, args.plan, "; ".join(steps), "%.1f" % c1 if c1 is not None else "?",
            "; %d files in %s" % (len(got), dest) if dest else ""))
        return 0
    except PhoneError as e:
        if (ph is not None and args.what == "run" and args.plan == "release-check" and
                e.kind not in ("usage", "connection", "battery-start")):
            # a release takes no command: its files pulled and the game stopped
            steps.append(release_stop(ph, os.path.join(args.out, label, "at-" + e.kind),
                                      "release-check stop"))
        elif ph is not None and args.what == "run" and e.kind == "battery":
            steps.append(battery_stop(ph, os.path.join(args.out, label, "at-battery")))
        elif ph is not None and args.what == "run" and e.kind == "gpu-fault":
            steps.append(gentle_stop(ph, os.path.join(args.out, label, "at-gpu-fault"),
                                     "GPU fault stop", "the game quit, no new start"))
        elif ph is not None and args.what == "run" and e.kind == "warm":
            # too warm outside a bench run too: never left drawing unattended
            steps.append(gentle_stop(ph, os.path.join(args.out, label, "at-warm"),
                                     "heat stop", "the game quit so the phone can cool"))
        elif ph is not None and args.what == "run" and e.kind not in ("usage", "connection",
                                                                      "battery-start"):
            steps.append(left_as_it_is(ph, os.path.join(args.out, label, "at-failure")))
            steps.append(stop_after_failure(ph))
        print("phone_run: %s %s: FAILED (%s): %s%s" % (label, getattr(args, "plan", args.what),
                                                       e.kind, e.msg,
                                                       "; after: " + "; ".join(steps)
                                                       if steps else ""))
        return 2 if e.kind == "usage" else 1


def battery_stop(ph, dest):
    """the battery low: a bench run stopped, the game paused where it can be,
    the latest bench run's files pulled, the game quit so the phone charges;
    the words for the summary"""
    return gentle_stop(ph, dest, "battery stop", "the game quit so the phone can charge")


def gentle_stop(ph, dest, what, quit_words):
    """a bench run stopped, the game paused where it can be, the latest bench
    run's files pulled, the game quit; the words for the summary"""
    words = []
    ph.guard = False
    try:
        st = ph.status() or {}
        if st.get("bench") == "running":
            ph.send(["bench-stop"])
            ph.wait(lambda s: s.get("bench") != "running", "the bench to stop", 120,
                    running=False)
            words.append("the bench stopped")
        st = ph.status() or {}
        if st.get("control") == "1" and st.get("pause_menu") != "1":
            ph.cmd(["pause"], timeout=60)
            words.append("the game paused")
    except PhoneError as e2:
        words.append("no pause (%s)" % e2.msg)
    try:
        m, _ = ph.pull(dest, check=False)
        words.append("the latest bench run's files (run %s) pulled into %s"
                     % (m.get("bench_run"), dest))
    except PhoneError as e2:
        words.append("no bench files pulled (%s)" % e2.msg)
    try:
        if in_boot(ph):
            raise PhoneError("usage", "still in the boot: no quit sent")
        ph.send(["quit"])
        ph.wait(lambda s: not ph.pid(), "the game to close", 30, running=False)
    except PhoneError:
        pass
    if ph.pid():
        ph.shell("am force-stop %s" % APP, timeout=30)
        words.append("the game stopped (it did not close by its quit)")
    else:
        words.append(quit_words)
    return what + ": " + "; ".join(words)


def in_boot(ph):
    """the game still in its boot (no Main tick yet, or its first stage not
    reached): a quit then is not sent (a quit during the boot ended in a
    crash on the phone); the app is stopped instead"""
    st = ph.status() or {}
    return num(st, "main_tick") <= 0 or st.get("stage_no") == "0"


def stop_after_failure(ph):
    """after a failed run's status and files are taken: the game quit (its
    own quit first, then a force stop), so the phone is not left drawing at
    full load with nobody watching; the words for the summary"""
    try:
        ph.guard = False
        if not ph.pid():
            return "no game process left"
        if in_boot(ph):
            ph.shell("am force-stop %s" % APP, timeout=30)
            return "then the game stopped (still in its boot: no quit sent)"
        try:
            ph.send(["quit"])
            ph.wait(lambda s: not ph.pid(), "the game to close", 30, running=False)
        except PhoneError:
            pass
        if ph.pid():
            ph.shell("am force-stop %s" % APP, timeout=30)
            return "then the game stopped (it did not close by its quit)"
        return "then the game quit"
    except PhoneError as e2:
        return "the game could not be stopped (%s)" % e2.msg


def left_as_it_is(ph, dest):
    """a failed run: the app is not stopped (the game stays where it is, a
    bench run in progress ends by itself); its last status printed whole and
    the latest bench run's files pulled into dest; the words for the
    summary"""
    try:
        st = ph.status()
    except PhoneError:
        st = None
    if st is not None:
        print("[phone_run] the last status:\n" +
              "\n".join("  %s=%s" % (k, v) for k, v in sorted(st.items()) if k != "paths"),
              flush=True)
    words = "the app as it was at the failure (last status: %s)" % brief(st)
    try:
        m, _ = ph.pull(dest, check=False)
        words += "; the latest bench run's files (run %s, %s) pulled into %s" % (
            m.get("bench_run"), m.get("where"), dest)
    except PhoneError as e2:
        words += "; no bench files pulled (%s)" % e2.msg
    return words


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
