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
  new-game           restart the app and play a new game to the first moment
                     of control, pressing Start through every scene (for
                     saving the start a state is made from)

What skips game content: the commands skip and play (Start through the
scenes), skip-opening (the boot's opening), and first-room-bench's state
load (it starts in the first room); --skip-opening adds skip-opening to any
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
the opening for this start alone).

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

APP = "com.defnf.icopc"
ACTIVITY = APP + "/.IcoActivity"
FILES = "/sdcard/Android/data/%s/files" % APP
REMOTE = FILES + "/remote"
TAG = "IcoRemote"
TOKEN = re.compile(r"^[A-Za-z0-9_.,+-]+$")
# bench-run's ROWS (port/platform/bench_rows.h): one word of items joined by + or ,
ROWS = re.compile(r"^[A-Za-z0-9_'():.-]+([+,][A-Za-z0-9_'():.-]+)*$")


class PhoneError(Exception):
    """kind: timeout, connection, crashed, background, hung, warm, refused,
    failed, usage"""

    def __init__(self, kind, msg):
        Exception.__init__(self, msg)
        self.kind = kind
        self.msg = msg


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


def num(st, key, default=0):
    try:
        return int(str(st.get(key, default)).split()[0])
    except (ValueError, IndexError):
        return default


class Phone:
    def __init__(self, adb, device, tick=1.0, hung_after=20.0, max_temp=42.0, log=None,
                 health_every=5.0):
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
        rc, out, _ = self.shell("dumpsys battery", timeout=20)
        m = re.search(r"temperature:\s*(-?\d+)", out) if rc == 0 else None
        return int(m.group(1)) / 10.0 if m else None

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
        c = self.battery_c()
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

    def launch(self, boot=(), timeout=600):
        """a fresh start: the stale command files removed, boot's commands
        left for the start (skip-opening), the app stopped and started; the
        status of the new run returned"""
        old = (self.status() or {}).get("run")
        self.shell("mkdir -p %s && rm -f %s/cmd-*.txt %s/.cmd-*.tmp" % (REMOTE, REMOTE, REMOTE),
                   timeout=20, check=True)
        for words in boot:
            self.send(words)
        self.shell("am force-stop %s" % APP, timeout=30, check=True)
        self.shell("am start -n %s" % ACTIVITY, timeout=30, check=True)
        self.last_seq = self.last_seq_at = None
        st = self.wait(lambda s: s.get("run") and s.get("run") != old,
                       "the app's new run", timeout, running=False)
        self.next_id = num(st, "cmd_seen")
        self.log("the app runs: %s %s (commit %s), run %s"
                 % (st.get("version"), st.get("stage"), st.get("commit"), st.get("run")))
        return st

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

    def pull(self, dest, extra=("remote/status.txt", "remote/manifest.txt")):
        """the manifest's files (and extra) into dest; the paths pulled"""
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
        if e.kind == "warm":
            ph.log("too warm: stopping the bench gently")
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


PLANS = {"new-game-through": (plan_new_game_through, None),
         "first-room-bench": (plan_first_room, "play3"),
         "frame-file-bench": (plan_frame_file, "room3"),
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
                        "effects, scene, shadows, glow, nodual, floor, all, or parts of row "
                        "names with _ for a space, joined by +)")
    r.add_argument("--scenes-timeout", type=float, default=3600.0)
    r.add_argument("--pauses", type=int, default=4)
    r.add_argument("--keep-timeout", type=float, default=120.0)
    r.add_argument("--skip-opening-scenes", action="store_true")
    r.add_argument("--title-bench-wait", type=float, default=60.0)
    r.add_argument("--title-benches", type=int, default=4)
    r.add_argument("--control-settle", type=int, default=30)
    r.add_argument("--play-seconds", type=float, default=25.0)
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
                   hung_after=args.hung_after, max_temp=args.max_temp)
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
        args.kind = args.kind or kind or "effects"
        c0 = ph.battery_c()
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
        if ph is not None and args.what == "run" and e.kind not in ("usage", "connection"):
            steps.append(left_as_it_is(ph, os.path.join(args.out, label, "at-failure")))
        print("phone_run: %s %s: FAILED (%s): %s%s" % (label, getattr(args, "plan", args.what),
                                                       e.kind, e.msg,
                                                       "; after: " + "; ".join(steps)
                                                       if steps else ""))
        return 2 if e.kind == "usage" else 1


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
    words = "the app left running as it is, not stopped (last status: %s)" % brief(st)
    try:
        m, _ = ph.pull(dest)
        words += "; the latest bench run's files (run %s, %s) pulled into %s" % (
            m.get("bench_run"), m.get("where"), dest)
    except PhoneError as e2:
        words += "; no bench files pulled (%s)" % e2.msg
    return words


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
