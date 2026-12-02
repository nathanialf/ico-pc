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
  phone_run.py cmd VERB [ARG...] [--no-wait] [--timeout S]
  phone_run.py run PLAN --label LABEL [options]
  phone_run.py pull --label LABEL

The plans (the first measures how the game plays; the others skip game
content and are for comparing builds on one frame, not for measuring how
the game plays):
  new-game-through   restart the app and send NOTHING until the game reaches
                     the title by itself (the opening's lamp scenes play in
                     full) and the bench's title run on the opening's frames
                     has ended by itself (its files pulled into
                     <out>/<label>/title/1, each frame's baseline in the
                     summary); while the manifest says frames are still
                     held at the title (the bench's cap reached), the
                     game's next title bench waited to its own end too,
                     nothing sent (title/2, ...; at most --title-benches
                     runs, default 4, the bound said in the summary);
                     then New Game chosen with the game's own menu
                     presses, then NOTHING sent until the status shows the boy in play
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
                     log's 10 s blocks of play), pause, run the bench (the first room in play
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
                     checked before each frame (--cool-to waits for it)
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

A command's wait does not count down while the status says a bench run is
in progress (the run holds the game's pump and the command behind it);
bench-run's own wait does.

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
# a fresh start waits at most this long (s) for the stopped process to be gone
GONE_TIMEOUT = 30.0
# and then this many ticks more (10 s at the default tick) before the start:
# the kernel's GPU driver frees a dead process's work after its /proc entry is
# gone, and both device losses of 2026-12-01 (rc50's second start, rc57's
# first) were starts within a second of the previous process's end
START_SETTLE_TICKS = 10
TOKEN = re.compile(r"^[A-Za-z0-9_.,:+-]+$")
# a GPU fault in a log the tool reads: the kernel GPU driver's faults of the
# run before (port/platform/exit_info.c, "the run before's GPU driver lines:
# N GPU faults ...", "no GPU fault ..." when none) and the starts in a row
# that lost the graphics device (port/platform/diag_host.c "loss ladder: N
# starts ..."); the run stops at the first (--no-gpu-fault-stop: on)
GPU_FAULT = "run before's GPU driver lines: [1-9]|loss ladder: [1-9]"
GPU_FAULT_RE = re.compile(GPU_FAULT)
# bench-run's ROWS (port/platform/bench_rows.h): one word of items joined by + or ,
ROWS = re.compile(r"^[A-Za-z0-9_'():.-]+([+,][A-Za-z0-9_'():.-]+)*$")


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
        return st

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
        # play apart from the stage's scenes (the first room's shot)
        stage = st.get("stage_no", "?") + (" play" if st.get("control") == "1" else "")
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


def title_benches(ph, args, dest, log, steps):
    """the title bench (begun) waited to its end by itself, its files pulled
    into title/1; while the frames it could not time in its cap are held at
    the title, the game begins another title bench by itself: each waited
    for (its start at most --title-bench-wait, its end --bench-timeout) and
    pulled into title/<n>, nothing sent, at most --title-benches runs"""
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
                return
        floor = 1 if n == 1 else before + 1
        st = ph.wait(lambda s: log.add(s) or (num(s, "bench_runs") >= floor and
                                              s.get("bench") != "running"),
                     "title bench %d to end" % n, args.bench_timeout)
        runs = num(st, "bench_runs")
        sub = os.path.join(dest, "title", str(n))
        m, _ = ph.pull(sub)
        held = num(m, "held") if "held" in m else num(st, "bench_held")
        csvs = [f for f in m.get("file", []) if f.endswith(".csv")]
        base = bench_baselines(os.path.join(sub, os.path.basename(csvs[0])), seen) \
            if csvs else "no CSV"
        steps.append("title bench %d ended (%s): %s of %s frames timed, %s rows, %d held; "
                     "baselines: %s" % (n, m.get("ended"), m.get("frames_timed"),
                                        m.get("frames"), m.get("rows"), held, base))
        if held == 0:
            return
        if n >= args.title_benches:
            steps.append("%d frames still held at the title after %d title benches "
                         "(--title-benches): on to New Game (the game may begin another title "
                         "bench before it takes New Game)" % (held, n))
            return


def plan_new_game_through(ph, args, steps):
    boot = [["skip-opening"]] if args.skip_opening else []
    dest = os.path.join(args.out, args.label)
    os.makedirs(dest, exist_ok=True)
    # the status recorded once a second (the wait's own tick: --tick, 1 s)
    # from the start's first status on: the opening's lamp scenes, the title
    # bench, the new game's scenes
    log = SceneLog(os.path.join(dest, "scenes.csv"), every=args.tick)
    log.add(ph.launch(boot, timeout=args.start_timeout))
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
            title_benches(ph, args, dest, log, steps)
    # the first command since the start: the title's own presses to New
    # Game (Start through the attract movie if the menu gave way to it)
    _, st0 = ph.cmd(["new-game"], timeout=args.helper_timeout)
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
    got.append(log.path)
    return dest, got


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
    push_frames(ph, frames, steps)
    if args.restart or not args.no_restart:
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
    got.append(os.path.join(dest, "frames.txt"))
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


PLANS = {"new-game-through": (plan_new_game_through, None),
         "worst-capture": (plan_worst_capture, None),
         "first-room-bench": (plan_first_room, "play3"),
         "frame-file-bench": (plan_frame_file, "room3"),
         "frames-bench": (plan_frames_bench, None),
         "frames-capture": (plan_frames_capture, None),
         "new-game": (plan_new_game, None)}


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
    r.add_argument("--frame", default="")
    r.add_argument("--restart", action="store_true")
    r.add_argument("--skip-opening", action="store_true")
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
    r.add_argument("--title-benches", type=int, default=4)
    r.add_argument("--control-settle", type=int, default=30)
    r.add_argument("--play-seconds", type=float, default=25.0)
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
    r.add_argument("--cool-timeout", type=float, default=900.0)
    r.add_argument("--capture-after", type=float, default=10.0,
                   help="frames-capture: seconds into the horsemen (stage 41) before its frame")
    r.add_argument("--at-from", default="",
                   help="worst-capture, frames-capture: a previous run's scenes.csv (or its "
                        "folder or label): its slowest seconds kept as moments (held-at)")
    r.add_argument("--at-worst", type=int, default=2,
                   help="--at-from: the slowest seconds a stage (by GPU ms)")
    r.add_argument("--at-gap", type=int, default=90,
                   help="--at-from: Main ticks at least between two moments of a stage")
    p = sub.add_parser("pull")
    p.add_argument("--label", required=True)
    args = ap.parse_args(argv)
    if not args.what:
        ap.print_usage(sys.stderr)
        return 2
    if args.what == "run" and not TOKEN.match(args.label):
        print("phone_run: --label holds letters, digits and _.,+- alone", file=sys.stderr)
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
        ph.connect()
        if args.what == "status":
            st = ph.status()
            if st is None:
                raise PhoneError("failed", "no whole status.txt (is an rc build running?)")
            print(json.dumps(st, indent=1, sort_keys=True) if args.json else
                  "\n".join("%s=%s" % (k, v) for k, v in sorted(st.items()) if k != "paths") +
                  "".join("\npath.%s=%s" % kv for kv in sorted(st["paths"].items())))
            return 0
        if args.what == "cmd":
            cid, st = ph.cmd(args.words, timeout=args.timeout, wait=not args.no_wait)
            print("phone_run: command %d %s%s" % (cid, " ".join(args.words),
                                                  ": sent" if st is None else
                                                  ": %s: %s" % (st.get("cmd_last_state"),
                                                                st.get("cmd_last_result"))))
            return 0
        if args.what == "pull":
            m, got = ph.pull(os.path.join(args.out, label))
            print("phone_run: %s: %d files pulled into %s (bench run %s, %s)"
                  % (label, len(got), os.path.join(args.out, label), m.get("bench_run"),
                     m.get("ended")))
            return 0
        fn, kind = PLANS[args.plan]
        if args.plan != "frames-bench":
            args.kind = args.kind or kind or "effects"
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
        if ph is not None and args.what == "run" and e.kind == "battery":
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


def stop_after_failure(ph):
    """after a failed run's status and files are taken: the game quit (its
    own quit first, then a force stop), so the phone is not left drawing at
    full load with nobody watching; the words for the summary"""
    try:
        ph.guard = False
        if not ph.pid():
            return "no game process left"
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
