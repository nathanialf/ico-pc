#!/usr/bin/env python3
"""phone_run_test.py: tools/phone_run.py against a fake adb (no phone, no
game; docs/port/ANDROID_REMOTE.md).

The fake (written into a folder under the working folder, the build folder
under ctest) answers adb's calls from a state file: scripted status files in
turn, or a simulated game that takes each command file written and shows it
done at the next read.  The cases:
  - the status's parse: whole only with its last line end=1; the paths;
  - a command's id after the status's highest, its file written through a
    temporary name and moved, the wait ending on its result; a refused and a
    failed result raised with the game's words;
  - the waits: a timeout named with the last status, the status standing
    still (hung), the app's process gone (crashed), the app not in front,
    too warm;
  - the connection: the fixed address, then a new port found by mDNS; lost
    when neither answers;
  - the manifest's files pulled into the label's folder, a file missing
    refused;
  - a new run told from the old by its run id; a fresh start only after the
    stopped process is gone (pidof), its line with both times, no wait with
    no process, a process that never goes refused and the app not started;
  - the plan first-room-bench end to end through main(): the commands in
    order, the load exact, the summary line; --rows carried by its bench-run
    and a malformed one refused; a load through the checkpoint refused unless
    allowed;
  - new-game-through over a scripted opening and scenes; with three frames
    at the title and one timed a title run, the game's title runs waited
    for and pulled (title/1 to title/3) with nothing sent, the bound
    --title-benches (said; New Game held behind a title run longer than its
    timeout, the wait not counting it), a failed run (the app not stopped,
    the last status printed, the latest bench files pulled);
  - frames-bench over a folder of three frames (two of one kind): pushed
    once (the one the phone holds with the same SHA-256 passed over, each
    push checked), a fresh start with the opening skipped, bench-file and
    bench-run with --rows per frame in the manifest's order, each frame's
    rows cut from the process's one CSV into frames/<name>.csv and indexed
    in frames.txt with its baseline and what it holds; a manifest SHA that
    is not the file's refused before anything is sent; too warm before a
    frame ends the run; --cool-to waits for the battery;
  - the battery guard: no start under --min-battery; a gentle stop (files
    pulled, the game quit) under --stop-battery or when falling while not
    charging under --falling-under; a low level while charging runs on;
  - worst-capture: an earlier run's scenes.csv read into moments (each
    stage's slowest seconds, apart, at the second's middle; eight a held-at
    command), held-worst and held-at left in the folder before the start,
    nothing more sent until the title bench, then New Game, the pause and
    held-save; the frames and held.tsv pulled into a manifest frames-bench
    reads; the summary's moments and frames; a build that refuses held-worst
    ends at once; a GPU fault line in the app's log (the run before's GPU
    driver lines, the loss ladder) ends the run at its start with the game
    quit, --no-gpu-fault-stop goes on, and a pulled log is read the same way.
"""
import io
import json
import os
import re
import shutil
import sys
import tempfile
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import phone_run as pr  # noqa: E402

FAKE = r'''
import json, os, re, sys
state_path = sys.argv[1]
args = sys.argv[2:]
with open(state_path) as f:
    st = json.load(f)
if args[:1] == ["-s"]:
    st.setdefault("serials", []).append(args[1])
    args = args[2:]
st.setdefault("calls", []).append(args)
out, rc = "", 0

def take(key, default):
    v = st.get(key)
    if isinstance(v, list) and v:
        return v.pop(0) if len(v) > 1 else v[0]
    return default if v is None else v

def status_text(g):
    g["seq"] += 1
    g["tick"] += 10
    if g.get("script"):
        # the new game's scenes, one status read each, nothing pressed
        row = g["script"].pop(0)
        if isinstance(row, dict):
            # the opening and the title bench, with no input
            if row.pop("title_bench_ends", False):
                # a title run's end: its frames, those timed and those held
                # for the next title run (the bench's cap); its CSV rows
                # added to the process's one CSV
                g["runs"] += 1
                g["held"] = row.pop("held", 0)
                fr, timed = row.pop("frames", 2), row.pop("timed", 2)
                if "csv_add" in row:
                    st["files"]["logs/bench-1.csv"] += row.pop("csv_add")
                st["files"]["remote/manifest.txt"] = (
                    "run=%s\nbench_run=%d\nwhere=at the title\nended=%s\nframes=%d\n"
                    "frames_timed=%d\nrows=50\nheld=%d\nlist=lamps-volume@1#746:run\nfiles=2\n"
                    "file=logs/ico-pc.log\nfile=logs/bench-1.csv\nend=1\n"
                    % (g["run"], g["runs"], "done" if g["held"] == 0 else "cap", fr, timed,
                       g["held"]))
            g.update(row)
        else:
            g["stage_no"], g["stage"], g["control"], g["first_room"], g["fps"], g["gpu"] = row
    lines = ["seq=%d" % g["seq"], "version=v0.0.0-rc1", "commit=abc", "run=%s" % g["run"],
             "stage=%s" % g["stage"], "main_tick=%d" % g["tick"], "bench=%s" % g["bench"],
             "uptime=%.1f" % (g["tick"] / 30.0),
             "bench_runs=%d" % g["runs"], "cmd_seen=%d" % g["seen"], "cmd_queued=0",
             "cmd_running=0", "cmd_last=%d" % g["last"], "cmd_last_state=%s" % g["state"],
             "cmd_last_result=%s" % g["result"], "load=%s" % g["load"],
             "stage_no=%s" % g.get("stage_no", 1), "control=%s" % g.get("control", 0),
             "first_room=%s" % g.get("first_room", 0), "fps=%s" % g.get("fps", "0.0"),
             "gpu_ms=%s" % g.get("gpu", "none"), "bench_held=%d" % g.get("held", 0),
             "bench_list=%s" % ("play3@3#5130:held" if g.get("control") else ""),
             "load_tick=%d" % g["load_tick"], "ready=1", "path.remote=on",
             "held_mode=%s" % g.get("held_mode", "off"), "held_at=%s" % g.get("held_at", ""),
             "end=1"]
    return "\n".join(lines) + "\n"

def game_take(g, line):
    m = re.match(r"(\d+) (\S+)(.*)", line)
    cid, verb, rest = int(m.group(1)), m.group(2), m.group(3).split()
    g["seen"] = max(g["seen"], cid)
    g["last"], g["state"], g["result"] = cid, "done", "ok " + verb
    g.setdefault("verbs", []).append(" ".join([verb] + rest))
    if verb == "state-load":
        g["load"] = g.get("load_word", "exact") + " slot " + rest[0]
        g["load_tick"] = g["tick"]
        if not g["load"].startswith("exact"):
            g["result"] = "continues from its checkpoint"
    elif verb == "title":
        g["stage"] = "title"
    elif verb == "new-game":
        g["stage"] = "scene"
        g["stage_no"] = 41
        g["script"] = list(g.get("scenes", []))
    elif verb == "bench-run":
        g["runs"] += 1
        g["bench"] = "ended"
        g["held"] = g["held_after"].pop(0) if g.get("held_after") else 0
        st["files"]["remote/manifest.txt"] = (
            "run=%s\nbench_run=%d\nwhere=by a command\nended=done\nframes=1\nframes_timed=1\n"
            "rows=41\nvariants=64\nvariants_timed=40\npictures_compared=100\n"
            "pictures_differing=3\nseconds=120.0\nheld=%d\nlist=play3@3#5130:run\n"
            "files=2\nfile=logs/ico-pc.log\nfile=logs/bench-1.csv\nend=1\n"
            % (g["run"], g["runs"], g.get("held", 0)))
    elif verb == "bench-file":
        g["cur"] = rest[1]
    elif verb == "quit":
        st["pidof"] = [""]  # the process closes
    elif verb == "held-worst":
        g["held_mode"] = "worst" + ("+at" if g.get("held_mode", "").endswith("at") else "")
    elif verb == "held-at":
        g["held_mode"] = "worst+at" if g.get("held_mode", "").startswith("worst") else "at"
        g.setdefault("held_at_asked", []).append(rest[0])
    elif verb == "held-save":
        # the held frames written: their index and files (made by the test)
        st["files"].update(g.get("held_files", {}))
        g["held_at"] = g.get("held_at_after", "")
    if verb == "bench-run" and g.get("cur"):
        # frames-bench: the frame's rows added to the process's one CSV (the
        # header once a process), its holds line to the log
        fr = g["frames"][g["cur"]]
        key = "logs/bench-%s.csv" % g["run"]
        head = "" if st["files"].get(key) else g["header"]
        st["files"][key] = st["files"].get(key, "") + head + fr["rows"]
        st["files"]["logs/ico-pc.log"] += ("window: bench: frame 1 of 1: %s holds %s (commands "
                                           "of each); list 11 empty\n" % (g["cur"], fr["holds"]))
        st["files"]["remote/manifest.txt"] = st["files"]["remote/manifest.txt"].replace(
            "file=logs/bench-1.csv", "file=" + key)
    if verb in g.get("refuse", {}):
        g["state"], g["result"] = "refused", g["refuse"][verb]

if args[:1] == ["get-state"]:
    ok = take("online", True)
    out, rc = ("device\n", 0) if ok else ("", 1)
elif args[:1] == ["connect"]:
    out = take("connect_" + args[1], "failed to connect to %s" % args[1])
elif args[:2] == ["mdns", "services"]:
    out = st.get("mdns", "")
elif args[:1] == ["logcat"]:
    # read only: the state is not written back (it runs beside other
    # calls); its call noted in a file of its own
    with open(state_path + ".logcat", "a") as f:
        f.write(" ".join(args) + "\n")
    out = "\n".join(st.get("logcat", [])) + ("\n" if st.get("logcat") else "")
    sys.stdout.write(out)
    sys.exit(0)
elif args[:1] == ["install"]:
    out = "Success\n"
elif args[:1] == ["push"]:
    st.setdefault("pushed", []).append(args[1:])
    import hashlib
    with open(args[1], "rb") as f:
        st.setdefault("phone_sha", {})[args[2]] = hashlib.sha256(f.read()).hexdigest()
elif args[:1] == ["pull"]:
    src, dst = args[1], args[2]
    rel = src.split("/files/", 1)[1] if "/files/" in src else src
    if rel in st.get("files", {}) and st["files"][rel].startswith("b64:"):
        import base64
        with open(dst, "wb") as f:
            f.write(base64.b64decode(st["files"][rel][4:]))
    elif rel in st.get("files", {}):
        with open(dst, "w") as f:
            f.write(st["files"][rel])
    else:
        out, rc = "adb: error: remote object '%s' does not exist" % src, 1
elif args[:1] == ["shell"]:
    cmd = args[1]
    g = st.get("game")
    if cmd.startswith("cat ") and "status.txt" in cmd:
        if g is not None:
            # a bench run holds the game's pump: the commands wait behind it
            if g.get("bench") != "running":
                for line in g.pop("pending", []):
                    game_take(g, line)
            out = status_text(g)
        else:
            out = take("status", "")
    elif cmd.startswith("cat ") and "manifest.txt" in cmd:
        out = st.get("files", {}).get("remote/manifest.txt", "")
    elif cmd.startswith("grep -E "):
        # the GPU fault lines of the app's log (the tool's own pattern)
        import shlex
        w = shlex.split(cmd)
        text = st.get("files", {}).get(w[3].split("/files/", 1)[1], "")
        out = "".join(ln + "\n" for ln in text.splitlines() if re.search(w[2], ln))
        rc = 0 if out else 1
    elif cmd.startswith("sha256sum "):
        path = cmd.split()[1]
        sha = st.get("phone_sha", {}).get(path)
        out = "%s  %s\n" % (sha, path) if sha else ""
    elif cmd.startswith("dumpsys battery"):
        out = "  status: %d\n  level: %d\n  temperature: %d\n" % (
            take("bstatus", 2), take("level", 80), take("battery", 300))
    elif cmd.startswith("pidof"):
        if st.get("stopped"):
            # after a force-stop: the old process still there for "linger"
            # reads (-1: never gone), then none
            if st.get("linger", 0) != 0:
                st["linger"] = st["linger"] - 1 if st["linger"] > 0 else -1
                out = "4242\n"
            else:
                out = "\n"
            st.setdefault("pidof_stopped", []).append(out.strip())
        else:
            out = take("pidof", "4242") + "\n"
    elif cmd.startswith("dumpsys activity"):
        out = take("front", "  topResumedActivity=ActivityRecord{1 u0 com.defnf.icopc/.IcoActivity}")
    elif "/.cmd-" in cmd and " mv " in cmd:
        m = re.search(r"echo '([^']*)' > (\S+) && mv (\S+) (\S+)", cmd)
        st.setdefault("sent", []).append({"line": m.group(1), "tmp": m.group(2),
                                          "dst": m.group(4),
                                          "control": (g or {}).get("control", 0),
                                          "script_left": len((g or {}).get("script") or []),
                                          "runs": (g or {}).get("runs", 0),
                                          "first_room": (g or {}).get("first_room", 0)})
        if g is not None:
            g.setdefault("pending", []).append(m.group(1))
    elif cmd.startswith("am start"):
        # the order seen: whether the old process was gone at the start
        st.setdefault("started_after", []).append(list(st.get("pidof_stopped", [])))
        st["stopped"] = False
        if g is not None:
            g["starts"] = g.get("starts", 0) + 1
            g["run"] = "run-%d" % g["starts"]
            g["stage"] = "opening"
            g["seen"] = g["last"] = 0
            g["state"] = g["result"] = ""
            g["script"] = [dict(r) for r in g.get("opening", [])]
    elif cmd.startswith("am force-stop"):
        st["stopped"] = True
        st["pidof_stopped"] = []
    elif cmd.startswith("mkdir"):
        pass
    else:
        st.setdefault("other_shell", []).append(cmd)
with open(state_path, "w") as f:
    json.dump(st, f)
sys.stdout.write(out)
sys.exit(rc)
'''

fails = []


def ok(cond, what):
    if not cond:
        fails.append(what)
        print("FAIL: " + what)


class Fake:
    def __init__(self, root, state):
        self.dir = tempfile.mkdtemp(prefix="fake-adb-", dir=root)
        self.state = os.path.join(self.dir, "state.json")
        self.script = os.path.join(self.dir, "fake_adb.py")
        with open(self.script, "w") as f:
            f.write(FAKE)
        self.put(state)

    def put(self, state):
        with open(self.state, "w") as f:
            json.dump(state, f)

    def get(self):
        with open(self.state) as f:
            return json.load(f)

    def adb(self):
        return [sys.executable, "-I", self.script, self.state]

    def phone(self, **kw):
        kw.setdefault("tick", 0.01)
        kw.setdefault("log", lambda s: None)
        return pr.Phone(self.adb(), "10.0.0.5:5555", **kw)


def status(seq, **kv):
    base = {"seq": seq, "run": "r1", "stage": "play", "main_tick": 100, "cmd_seen": 0, "cmd_last": 0,
            "cmd_running": 0, "cmd_queued": 0, "cmd_last_state": "", "bench": "idle"}
    base.update(kv)
    return "".join("%s=%s\n" % (k, v) for k, v in base.items()) + "end=1\n"


def raises(fn, kind, words):
    try:
        fn()
    except pr.PhoneError as e:
        ok(e.kind == kind, "%s: kind %s (got %s: %s)" % (words, kind, e.kind, e.msg))
        ok(words in e.msg, "%s: in %r" % (words, e.msg))
        return e
    ok(False, "%s: no error raised" % words)
    return None


def case_parse():
    ok(pr.parse_status("seq=3\nstage=play\npath.fog-fill=on\nend=1\n") ==
       {"seq": "3", "stage": "play", "paths": {"fog-fill": "on"}}, "a whole status")
    ok(pr.parse_status("seq=3\nstage=play\n") is None, "no end=1: not whole")
    ok(pr.parse_status("seq=3\nend=1\nstage=pl") is None, "a line after end=1: not whole")
    ok(pr.parse_status("stage=play\nend=1\n") is None, "no seq")
    m, whole = pr.parse_kv("run=x\nbench_run=1\nfile=logs/a\nfile=logs/b\nend=1\n")
    ok(whole and m["file"] == ["logs/a", "logs/b"], "the manifest's files")
    ok(pr.parse_line("seq=4 stage=play ready=1") == {"seq": "4", "stage": "play", "ready": "1"},
       "a logcat line")


def case_command(root):
    f = Fake(root, {"status": [status(1, cmd_seen=7, cmd_last=7, cmd_last_state="done"),
                               status(2, cmd_seen=7, cmd_last=7),
                               status(3, cmd_seen=8, cmd_last=7, cmd_running=8),
                               status(4, cmd_seen=8, cmd_last=8, cmd_last_state="done",
                                      cmd_last_result="Main ticks 10 to 12")],
                    "logcat": ["seq=2 stage=play", "seq=3 stage=play"]})
    ph = f.phone()
    cid, st = ph.cmd(["press", "cross", "3"], timeout=10)
    s = f.get()
    ok(cid == 8, "the id after the status's highest (%d)" % cid)
    ok(st["cmd_last_result"] == "Main ticks 10 to 12", "the result read")
    sent = s.get("sent", [])
    ok(len(sent) == 1 and sent[0]["line"] == "8 press cross 3" and
       sent[0]["tmp"].endswith("/remote/.cmd-8.tmp") and
       sent[0]["dst"].endswith("/remote/cmd-8.txt"),
       "the file through a temporary name: %s" % sent)
    with open(f.state + ".logcat") as fh:
        lc = fh.read()
    ok("logcat -v raw -s IcoRemote:I" in lc, "the wait blocked on the IcoRemote lines: %r" % lc)
    raises(lambda: ph.send(["press", "cross;reboot"]), "usage", "a command word may hold")

    f.put({"status": [status(1), status(2, cmd_seen=1, cmd_last=1, cmd_last_state="refused",
                                         cmd_last_result="no verb \"jump\"")]})
    raises(lambda: f.phone().cmd(["jump"], timeout=10), "refused", "no verb \"jump\"")
    f.put({"status": [status(1), status(2, cmd_seen=1, cmd_last=1, cmd_last_state="failed",
                                         cmd_last_result="no frame held")]})
    raises(lambda: f.phone().cmd(["bench-run"], timeout=10), "failed", "no frame held")


def case_waits(root):
    # a timeout: the seq moves, the command never ends
    f = Fake(root, {"status": [status(i, cmd_seen=1) for i in range(1, 400)]})
    raises(lambda: f.phone(hung_after=60).cmd(["ping"], timeout=0.3), "timeout",
           "not seen in")
    # the status standing still
    f.put({"status": [status(5)]})
    raises(lambda: f.phone(hung_after=0.05).wait(lambda s: False, "x", 10), "hung",
           "stopped advancing")
    # before the first Main tick (the app preparing its graphics) the same
    # standstill is no alarm: the wait runs to its timeout
    f.put({"status": [status(5, main_tick=0)]})
    raises(lambda: f.phone(hung_after=0.05).wait(lambda s: False, "x", 0.5), "timeout",
           "not seen in")
    # the process gone, the app not in front, too warm
    f.put({"status": [status(i) for i in range(1, 50)], "pidof": [""]})
    raises(lambda: f.phone(hung_after=60).wait(lambda s: False, "x", 10), "crashed",
           "process is gone")
    f.put({"status": [status(i) for i in range(1, 50)],
           "front": ["  topResumedActivity=ActivityRecord{2 u0 com.android.launcher/.Home}"]})
    raises(lambda: f.phone(hung_after=60).wait(lambda s: False, "x", 10), "background",
           "not in front")
    f.put({"status": [status(i) for i in range(1, 50)], "battery": [455]})
    raises(lambda: f.phone(hung_after=60, max_temp=42.0).wait(lambda s: False, "x", 10),
           "warm", "45.5 C")
    # a new run told by its run id
    f.put({"status": [status(1, run="old"), status(2, run="old"), status(3, run="new")]})
    ph = f.phone()
    st = ph.launch(timeout=10)
    calls = [" ".join(c) for c in f.get()["calls"]]
    ok(st["run"] == "new", "the new run (%s)" % st.get("run"))
    ok(any("rm -f" in c and "cmd-*.txt" in c for c in calls) and
       any("am force-stop com.defnf.icopc" in c for c in calls) and
       any("am start -n com.defnf.icopc/.IcoActivity" in c for c in calls),
       "the stale commands removed, the app stopped and started: %s" % calls)
    # the stopped process waited for: still there for three reads, then gone;
    # the start only after it was gone, and the line says how long
    f.put({"status": [status(1, run="old"), status(2, run="new")], "linger": 3})
    said = []
    ph = f.phone(log=said.append)
    st = ph.launch(timeout=10)
    s = f.get()
    ok(st["run"] == "new", "the new run after the wait (%s)" % st.get("run"))
    ok(s.get("started_after") == [["4242", "4242", "4242", ""]],
       "the start only after the old process was gone: %s" % s.get("started_after"))
    ok(any(re.search(r"the app stopped \(process 4242 gone [0-9.]+ s after it\); started "
                     r"[0-9.]+ s after the stop", x) for x in said),
       "the stop's line: %s" % said)
    # no process before the stop: nothing waited for
    f.put({"status": [status(1, run="old"), status(2, run="new")], "pidof": [""]})
    said = []
    f.phone(log=said.append).launch(timeout=10)
    ok(f.get().get("started_after") == [[]] and
       any("(no process was running)" in x for x in said),
       "no process: no wait (%s, %s)" % (f.get().get("started_after"), said))
    # a process that never goes: refused, and the app not started beside it
    f.put({"status": [status(1, run="old"), status(2, run="new")], "linger": -1})
    ph = f.phone()
    raises(lambda: ph.wait_gone(["4242"], timeout=0.05), "failed", "still there")
    f.put({"status": [status(1, run="old"), status(2, run="new")], "linger": -1})
    old_timeout = pr.GONE_TIMEOUT
    pr.GONE_TIMEOUT = 0.05
    try:
        ph = f.phone()
        raises(lambda: ph.launch(timeout=10), "failed", "no new start beside it")
    finally:
        pr.GONE_TIMEOUT = old_timeout
    ok(not f.get().get("started_after"), "not started beside a process that stayed")


def case_connect(root):
    f = Fake(root, {"online": [False, True], "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    ph = f.phone()
    ok(ph.connect() == "10.0.0.5:5555", "the fixed address")
    f.put({"online": [False, True],
           "mdns": "adb-ABC-xyz\t_adb-tls-connect._tcp\t10.0.0.9:40000\n"
                   "adb-ABC-xyz\t_adb-tls-connect._tcp\t10.0.0.5:41234\n",
           "connect_10.0.0.5:41234": "connected to 10.0.0.5:41234"})
    ph = f.phone()
    ok(ph.connect() == "10.0.0.5:41234" and ph.serial == "10.0.0.5:41234",
       "a new port found by mDNS (%s)" % ph.serial)
    ok(not any(c[:2] == ["connect", "10.0.0.9:40000"] for c in f.get()["calls"]),
       "another phone's service passed over")
    f.put({"online": [False], "mdns": ""})
    raises(lambda: f.phone().connect(), "connection", "does not answer at 10.0.0.5:5555")


def case_pull(root):
    manifest = ("run=r1\nbench_run=1\nwhere=by a command\nended=done\nframes=1\n"
                "frames_timed=1\nrows=41\nfiles=2\nfile=logs/ico-pc.log\nfile=logs/bench-1.csv\n"
                "end=1\n")
    files = {"remote/manifest.txt": manifest, "remote/status.txt": status(9),
             "logs/ico-pc.log": "the log\n", "logs/bench-1.csv": "a,b\n1,2\n"}
    f = Fake(root, {"files": files})
    dest = os.path.join(f.dir, "out", "rc1")
    m, got = f.phone().pull(dest)
    ok(m["rows"] == "41" and len(got) == 4, "the manifest's two files and the remote's two")
    with open(os.path.join(dest, "bench-1.csv")) as fh:
        ok(fh.read() == "a,b\n1,2\n", "the CSV's bytes")
    del files["logs/bench-1.csv"]
    f.put({"files": files})
    raises(lambda: f.phone().pull(dest), "failed", "bench-1.csv could not be pulled")
    files["remote/manifest.txt"] = manifest.replace("end=1\n", "")
    f.put({"files": files})
    raises(lambda: f.phone().pull(dest), "failed", "no whole manifest.txt")


def game(**kw):
    g = {"seq": 0, "tick": 0, "run": "before", "stage": "play", "bench": "idle", "runs": 0,
         "seen": 0, "last": 0, "state": "", "result": "", "load": "", "load_tick": 0}
    g.update(kw)
    return g


def case_plan(root):
    f = Fake(root, {"game": game(), "files": {"logs/ico-pc.log": "log\n",
                                             "logs/bench-1.csv": "csv\n",
                                             "remote/status.txt": "seq=1\nend=1\n"},
                    "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    out = os.path.join(f.dir, "runs")
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "first-room-bench", "--label", "rc9", "--slot", "4", "--settle", "20",
                      "--walk", "40"], adb=f.adb())
    text = buf.getvalue()
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0, "the plan ran (%d): %s" % (rc, text))
    ok(verbs == ["title", "state-load 4", "idle 20", "stick l up 40", "bench-keep play3",
                 "bench-run"], "the commands in order: %s" % verbs)
    last = text.strip().splitlines()[-1] if text.strip() else ""
    ok(re.match(r"phone_run: rc9 first-room-bench: ok: load exact slot 4; kept play3 at Main "
                r"tick \d+ \(\d+ ticks after the load\): ok bench-keep; bench ended \(done\): 1 "
                r"of 1 frames timed, 41 rows, 3 of 100 pictures differing; battery 30\.0 C; 4 "
                r"files in .*rc9$", last) is not None, "the summary line: %r" % last)
    ok(os.path.isfile(os.path.join(out, "rc9", "bench-1.csv")), "the CSV pulled")
    # --rows: the bench-run carries the host's rows (bench_rows.h); a word with a
    # space or an empty item refused before anything is sent
    f.put({"game": game(), "files": {"logs/ico-pc.log": "log\n", "logs/bench-1.csv": "csv\n",
                                     "remote/status.txt": "seq=1\nend=1\n"},
           "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "first-room-bench", "--label", "rc9rows", "--rows",
                      "effects+motion_blur_off"], adb=f.adb())
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs[-1:] == ["bench-run effects+motion_blur_off"],
       "--rows: bench-run ROWS sent (%d): %s" % (rc, verbs))
    for bad in ("effects glow", "effects++glow", "glow;scene"):
        ok(pr.main(["--device", "10.0.0.5:5555", "--out", out, "run", "first-room-bench",
                    "--label", "rc9bad", "--rows", bad], adb=f.adb()) == 2,
           "--rows %r refused" % bad)
    # a load through the checkpoint: refused unless allowed
    f.put({"game": game(load_word="checkpoint"), "files": {},
           "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "first-room-bench", "--label", "rc10"], adb=f.adb())
    ok(rc == 1 and "did not resume exactly" in buf.getvalue(),
       "a checkpoint load ends the plan: %r" % buf.getvalue())


OPENING = [{"stage_no": 1, "stage": "opening", "fps": "12.0", "gpu": "61.0"},
           {"stage_no": 1, "stage": "opening", "fps": "11.0", "gpu": "75.5"},
           {"stage_no": 1, "stage": "title", "fps": "30.0", "gpu": "20.0"},
           {"bench": "running"}, {"bench": "running"},
           {"bench": "ended", "title_bench_ends": True}]
TITLE_CSV = ("frame,kind,number,variant,knock,removed,passes,draws,triangles,picture_ms,"
             "picture_q1,picture_q3,picture_n,gpu_ms\n"
             "1,0,746,\"baseline\",0,0,40,900,9000,21.500,21,22,20,19.000\n"
             "1,0,746,\"no glow\",1,3,38,850,9000,18.000,17,19,20,16.000\n"
             "frame,kind,number,variant,knock,removed,passes,draws,triangles,picture_ms,"
             "picture_q1,picture_q3,picture_n,gpu_ms\n"
             "2,2,1545,\"baseline\",0,0,41,910,9100,25.250,25,26,20,23.500\n")


def case_through(root):
    scenes = [[41, "scene", 0, 0, "11.2", "70.1"], [41, "scene", 0, 0, "14.0", "61.5"],
              [42, "scene", 0, 0, "10.5", "88.0"], [42, "loading", 0, 0, "0.0", "none"],
              [43, "scene", 0, 0, "12.0", "64.0"],
              # the first room's change: the play layout for a status read
              # (control 1) before its letterboxed shot, then the shot, then play
              [3, "play", 1, 1, "13.0", "55.0"], [3, "scene", 0, 1, "13.0", "55.0"],
              [3, "scene", 0, 1, "13.0", "55.0"], [3, "play", 1, 1, "12.5", "56.0"]]
    f = Fake(root, {"game": game(scenes=scenes, held_after=[2, 1, 0], opening=OPENING),
                    "files": {"logs/ico-pc.log": "log\n", "logs/bench-1.csv": TITLE_CSV,
                              "remote/status.txt": "seq=1\nend=1\n"},
                    "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    out = os.path.join(f.dir, "runs")
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "new-game-through", "--label", "rc11", "--walk", "50", "--pauses", "4"],
                     adb=f.adb())
    text = buf.getvalue()
    st = f.get()
    verbs = st["game"].get("verbs", [])
    ok(rc == 0, "new-game-through ran (%d): %s" % (rc, text))
    ok(verbs == ["new-game", "stick l up 50", "pause", "bench-run", "unpause", "pause",
                 "bench-run", "unpause", "pause", "bench-run"],
       "the commands in order (none before new-game), a pause while frames are held: %s"
       % verbs)
    ok(st.get("sent") and all(x["runs"] >= 1 for x in st.get("sent", [])),
       "no command file written from the start until the title bench ended: %s"
       % [(x["line"], x["runs"]) for x in st.get("sent", [])])
    ok(os.path.isfile(os.path.join(out, "rc11", "title", "1", "bench-1.csv")),
       "the title bench's files pulled into title/1")
    sent = st.get("sent", [])
    at = [i for i, x in enumerate(sent) if x["line"].split()[1:2] == ["new-game"]]
    ok(len(at) == 1, "one new-game command")
    after = sent[at[0] + 1:] if at else []
    ok(after and all(x["control"] == 1 and x["first_room"] == 1 for x in after),
       "nothing sent between New Game and control in the first room: %s"
       % [(x["line"], x["control"], x["first_room"]) for x in after])
    ok(after and after[0]["script_left"] == 0,
       "the first command after New Game waits out the play layout's flicker before the "
       "first room's shot: %s" % [(x["line"], x["script_left"]) for x in after])
    ok(not any(x["line"].split()[1] in ("skip", "play", "skip-opening") for x in sent),
       "no command that skips game content")
    with open(os.path.join(out, "rc11", "scenes.csv")) as fh:
        rows = fh.read().splitlines()
    ok(rows and rows[0].startswith("uptime,stage_no,stage,screen,control,first_room,fps,gpu_ms"),
       "the scenes' CSV header")
    ok(any(r.split(",")[1] == "42" for r in rows[1:]), "a boat row recorded")
    ok(any(r.split(",")[1] == "1" and r.split(",")[2] == "opening" for r in rows[1:]),
       "the opening's lamp scenes recorded from the first status on")
    last = text.strip().splitlines()[-1] if text.strip() else ""
    ok("stage 41 11.2-14.0 fps GPU 61.5-70.1 ms" in last and
       "stage 42 0.0-10.5 fps GPU 88.0-88.0 ms" in last and
       "stage 3 " in last and "pause 3: bench ended" in last and "0 held" in last and
       "stage 1 11.0-30.0 fps GPU 20.0-75.5 ms" in last and
       "25 s of play recorded" in last and "stage 3 play 12.5-" in last and
       "title bench 1 ended (done): 2 of 2 frames timed, 50 rows, 0 held; baselines: "
       "lamps-volume#746 "
       "21.500 ms GPU 19.000 ms, dark#1545 25.250 ms GPU 23.500 ms" in last,
       "the summary's ranges by stage and the pauses: %r" % last)
    # the bound: the pauses stop at --pauses with frames still held
    f.put({"game": game(scenes=scenes, held_after=[3, 3, 3], opening=OPENING),
           "files": {"logs/ico-pc.log": "", "logs/bench-1.csv": "", "remote/status.txt": ""},
           "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "new-game-through", "--label", "rc12", "--walk", "0", "--pauses", "2"],
                     adb=f.adb())
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs.count("bench-run") == 2 and "stick l up 0" not in verbs,
       "two runs at --pauses 2, no walk at --walk 0: %s" % verbs)
    # --skip-opening-scenes: the old way, Start through the opening, no title bench
    f.put({"game": game(scenes=scenes, held_after=[0]),
           "files": {"logs/ico-pc.log": "", "logs/bench-1.csv": "", "remote/status.txt": ""},
           "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "new-game-through", "--label", "rc13", "--skip-opening-scenes"],
                     adb=f.adb())
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs[:2] == ["title", "new-game"] and
       "--skip-opening-scenes" in buf.getvalue(),
       "--skip-opening-scenes: title first, said in the summary: %s" % verbs)


def csv_frame(number, kind, picture, gpu):
    return ("frame,kind,number,variant,knock,removed,passes,draws,triangles,picture_ms,"
            "picture_q1,picture_q3,picture_n,gpu_ms\n"
            "1,%d,%d,\"baseline\",0,0,40,900,9000,%s,21,22,20,%s\n"
            % (kind, number, picture, gpu))


def title_opening(benches):
    """the opening to the title, then title runs by themselves: each one
    a few reads running, then its end with the frames it left held"""
    rows = [dict(r) for r in OPENING[:3]]
    for held, frames, add, running in benches:
        rows += [{"bench": "running"} for _ in range(running)]
        rows.append({"bench": "ended", "title_bench_ends": True, "held": held, "frames": frames,
                     "timed": 1, "csv_add": add})
    return rows


def case_title_held(root):
    """three frames kept at the title, the bench's cap times one a run: the
    game begins a title run again by itself while frames are held; the tool
    sends nothing until none is held (or --title-benches is reached), and a
    command sent while a bench runs waits behind it without its timeout
    counting down"""
    scenes = [[41, "scene", 0, 0, "11.0", "70.0"], [3, "play", 1, 1, "12.0", "55.0"]]
    three = [(2, 3, csv_frame(746, 0, "21.500", "19.000"), 2),
             (1, 2, csv_frame(627, 0, "30.000", "28.000"), 2),
             (0, 1, csv_frame(1545, 2, "25.250", "23.500"), 2)]

    def put(benches, held_after=(0,)):
        f.put({"game": game(scenes=scenes, held_after=list(held_after),
                            opening=title_opening(benches)),
               "files": {"logs/ico-pc.log": "log\n", "logs/bench-1.csv": "",
                         "remote/status.txt": "seq=1\nend=1\n"},
               "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})

    def run(label, *extra):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                          "new-game-through", "--label", label, "--walk", "0",
                          "--play-seconds", "0", "--keep-timeout", "0.2",
                          "--control-settle", "0"] + list(extra), adb=f.adb())
        text = buf.getvalue()
        return rc, text, (text.strip().splitlines()[-1] if text.strip() else "")

    f = Fake(root, {})
    out = os.path.join(f.dir, "runs")
    put(three)
    rc, text, last = run("rc14")
    st = f.get()
    verbs = st["game"].get("verbs", [])
    ok(rc == 0, "three title runs then New Game (%d): %s" % (rc, text))
    ok(st["game"]["runs"] >= 3 and verbs[:1] == ["new-game"],
       "New Game the first command, after the third title run: %s" % verbs)
    sent = st.get("sent", [])
    ok(sent and sent[0]["line"].split()[1] == "new-game" and sent[0]["runs"] == 3,
       "nothing sent before the third title run ended: %s"
       % [(x["line"], x["runs"]) for x in sent])
    for n in (1, 2, 3):
        ok(os.path.isfile(os.path.join(out, "rc14", "title", str(n), "bench-1.csv")),
           "title run %d's files pulled into title/%d" % (n, n))
    ok("title bench 1 ended (cap): 1 of 3 frames timed, 50 rows, 2 held; baselines: "
       "lamps-volume#746 21.500 ms GPU 19.000 ms" in last and
       "title bench 2 ended (cap): 1 of 2 frames timed, 50 rows, 1 held; baselines: "
       "lamps-volume#627 30.000 ms GPU 28.000 ms" in last and
       "title bench 3 ended (done): 1 of 1 frames timed, 50 rows, 0 held; baselines: "
       "dark#1545 25.250 ms GPU 23.500 ms" in last and "still held" not in last,
       "each title run in the summary, its new frames' baselines alone: %r" % last)

    # the bound: --title-benches 2 leaves a frame held; the summary says so,
    # New Game is sent, and the game's third title run (it begins before it
    # takes the command) holds the command for longer than --helper-timeout
    put([three[0], three[1], (0, 1, csv_frame(1545, 2, "25.250", "23.500"), 40)])
    rc, text, last = run("rc15", "--title-benches", "2", "--helper-timeout", "0.5")
    st = f.get()
    verbs = st["game"].get("verbs", [])
    sent = st.get("sent", [])
    ok(rc == 0 and verbs[:1] == ["new-game"],
       "the bound reached, then New Game waited out the third title run (%d): %s %s"
       % (rc, verbs, text))
    ok(sent and sent[0]["runs"] == 2, "New Game sent after the second title run: %s"
       % [(x["line"], x["runs"]) for x in sent])
    ok("title bench 2 ended (cap)" in last and "title bench 3" not in last and
       "1 frames still held at the title after 2 title benches (--title-benches)" in last,
       "the bound said in the summary: %r" % last)
    ok(not os.path.exists(os.path.join(out, "rc15", "title", "3")), "no third title pull")

    # a failed run: the boy never in play; the app left as it is (no stop
    # after the start), the last status printed, the latest bench files pulled
    put([three[2]])
    f.put(dict(f.get(), game=dict(f.get()["game"], scenes=[[41, "scene", 0, 0, "11.0",
                                                              "70.0"]])))
    rc, text, last = run("rc16", "--scenes-timeout", "0.5")
    calls = [" ".join(c) for c in f.get()["calls"]]
    ok(rc == 1 and "FAILED (timeout)" in last and "the app as it was at the failure"
       in last and "pulled into" in last,
       "a timeout exits 1, says the app was stopped after its files were taken: %r" % last)
    ok("[phone_run] the last status:" in text and "  stage=scene" in text,
       "the last status printed whole: %r" % text)
    ok(sum("am force-stop" in c for c in calls) == 1, "the app not stopped after the failure")
    ok(os.path.isfile(os.path.join(out, "rc16", "at-failure", "bench-1.csv")),
       "the latest bench run's files pulled into at-failure/")


FRAME_HEAD = ("frame,kind,number,variant,knock,removed,passes,draws,triangles,picture_ms,"
              "picture_q1,picture_q3,picture_n,gpu_ms\n")


def fake_dump(number, filler):
    """an .rddump's head (version 17: the number at byte 52) and some bytes"""
    head = (b"ICORDMP\0" + (17).to_bytes(4, "little") + bytes(32) + b"pal\0\0\0\0\0" +
            number.to_bytes(4, "little"))
    return head + filler.encode() * 10


def case_frames_bench(root):
    f = Fake(root, {})
    frames = os.path.join(f.dir, "frames")
    os.makedirs(frames)
    dumps = {"hall43-5841.rddump": fake_dump(5841, "hall"),
             "room3-12615.rddump": fake_dump(12615, "room"),
             "room3-shot.rddump": fake_dump(12500, "shot")}
    import hashlib
    sha = {}
    for n, b in dumps.items():
        with open(os.path.join(frames, n), "wb") as fh:
            fh.write(b)
        sha[n] = hashlib.sha256(b).hexdigest()
    order = ["room3-shot.rddump", "hall43-5841.rddump", "room3-12615.rddump"]
    man = "name\tkind\tstage\tnumber\teffects\tbytes\tsha256\n" + "".join(
        "%s\t%s\t3\t0\tx\t%d\t%s\n" % (n, "hall43" if n.startswith("hall") else "room3",
                                         len(dumps[n]), sha[n]) for n in order)
    with open(os.path.join(frames, "manifest.tsv"), "w") as fh:
        fh.write(man)
    rows = {"room3-shot.rddump": ("1,8,12500,\"baseline\",0,0,30,800,8000,50.100,49.0,51.0,96,40\n"
                                  "1,8,12500,\"the motion blur off\",0,0,29,799,8000,46.0,45,47,"
                                  "48,36\n", "the motion blur (2), the softening (3)"),
            "hall43-5841.rddump": ("1,6,5841,\"baseline\",0,0,30,800,8000,47.000,46.0,48.5,96,"
                                   "40\n", "the softening (3)"),
            "room3-12615.rddump": ("1,8,12615,\"baseline\",0,0,30,800,8000,51.250,50.0,52.0,96,"
                                   "40\n1,8,12615,\"the softening not drawn\",1,3,29,700,8000,"
                                   "45.0,44,46,48,36\n", "the softening (3), the aura (1)")}
    g = game(frames={k: {"rows": v[0], "holds": v[1]} for k, v in rows.items()},
             header=FRAME_HEAD)
    phone_dir = "/sdcard/Android/data/com.defnf.icopc/files/remote/"
    base = {"game": g, "files": {"logs/ico-pc.log": "log\n", "remote/status.txt": "seq=1\nend=1\n",
                                 "remote/manifest.txt": ""},
            "phone_sha": {phone_dir + "hall43-5841.rddump": sha["hall43-5841.rddump"],
                          phone_dir + "room3-shot.rddump": "0" * 64},
            "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"}
    f.put(json.loads(json.dumps(base)))
    out = os.path.join(f.dir, "runs")

    def run(label, *extra):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                          "frames-bench", "--label", label, "--frames", frames] + list(extra),
                         adb=f.adb())
        text = buf.getvalue()
        return rc, text, (text.strip().splitlines()[-1] if text.strip() else "")

    rc, text, last = run("fb1", "--rows", "effects")
    st = f.get()
    verbs = st["game"].get("verbs", [])
    ok(rc == 0, "frames-bench ran (%d): %s" % (rc, text))
    pushed = [p[1] for p in st.get("pushed", [])]
    ok(sorted(pushed) == [phone_dir + "room3-12615.rddump", phone_dir + "room3-shot.rddump"],
       "pushed once, the frame the phone holds with the same SHA-256 passed over (and the one "
       "with another pushed again): %s" % pushed)
    ok(verbs == ["skip-opening", "title", "bench-file room3 room3-shot.rddump",
                 "bench-run effects", "bench-file hall43 hall43-5841.rddump",
                 "bench-run effects", "bench-file room3 room3-12615.rddump",
                 "bench-run effects"],
       "a fresh start with the opening skipped, then each frame in the manifest's order with "
       "the rows: %s" % verbs)
    dest = os.path.join(out, "fb1")
    with open(os.path.join(dest, "frames.txt")) as fh:
        idx = [dict(w.split("=", 1) for w in line.rstrip("\n").split("\t"))
               for line in fh if line.strip()]
    ok([r["name"] for r in idx] == order, "frames.txt in order: %s" % idx)
    ok(idx and idx[0]["baseline"] == "50.100 ms (IQR 49.0-51.0, n 96)" and idx[0]["rows"] == "2"
       and idx[0]["holds"] == "the motion blur (2), the softening (3)" and
       idx[0]["sha256"] == sha["room3-shot.rddump"] and idx[0]["number"] == "12500",
       "the index's baseline, rows, holds, SHA and the dump's number: %s" % (idx[:1],))
    with open(os.path.join(dest, "frames", "room3-12615.csv")) as fh:
        cut = fh.read().splitlines()
    ok(cut and cut[0].startswith("frame,kind,number,variant") and len(cut) == 3 and
       all(",12615," in c for c in cut[1:]),
       "the last frame's rows alone cut from the one CSV, with the header: %s" % cut)
    ok("room3-shot.rddump as room3: baseline 50.100 ms" in last and
       "hall43-5841.rddump as hall43: baseline 47.000 ms" in last and
       "1 already on the phone" in last and "2 frames pushed" in last,
       "the summary names each frame's baseline: %r" % last)

    # a manifest SHA that is not the file's: refused before anything is sent
    with open(os.path.join(frames, "manifest.tsv"), "w") as fh:
        fh.write(man.replace(sha["hall43-5841.rddump"], "f" * 64))
    f.put(json.loads(json.dumps(base)))
    rc, text, last = run("fb2")
    ok(rc == 2 and "not the manifest's" in last and not f.get().get("sent"),
       "a changed frame refused, nothing sent: %r" % last)
    with open(os.path.join(frames, "manifest.tsv"), "w") as fh:
        fh.write(man)

    # too warm before a frame: the run ends there
    b = json.loads(json.dumps(base))
    b["battery"] = [300, 430]
    f.put(b)
    rc, text, last = run("fb3", "--no-restart")
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 1 and "FAILED (warm)" in last and "before a frame" in last and
       not any(v.startswith("bench-file") for v in verbs),
       "too warm before a frame ends the run, no frame begun: %r %s" % (last, verbs))

    # --cool-to: a frame waits until the battery is back under it
    b = json.loads(json.dumps(base))
    b["battery"] = [300, 395, 395, 370]
    f.put(b)
    rc, text, last = run("fb4", "--cool-to", "38", "--no-restart")
    ok(rc == 0 and f.get()["game"].get("verbs", [])[:1] == ["bench-file room3 room3-shot.rddump"]
       and "battery 39.5 C: waiting for 38.0 C before the next frame" in text,
       "--cool-to waited, then the frames ran (%d): %s" % (rc, text))


def case_battery(root):
    """the battery guard: refused to start under --min-battery; under
    --stop-battery, or falling while not charging under --falling-under, the
    run stops gently (the files pulled, the game quit) with its summary; a
    low level while charging runs on"""
    f = Fake(root, {})
    frames = os.path.join(f.dir, "frames")
    os.makedirs(frames)
    with open(os.path.join(frames, "room3-1.rddump"), "wb") as fh:
        fh.write(fake_dump(1, "a"))
    rows = {"room3-1.rddump": ("1,8,1,\"baseline\",0,0,30,800,8000,50.0,49.0,51.0,96,40\n",
                               "the softening (3)")}

    def put(**kw):
        b = {"game": game(frames={k: {"rows": v[0], "holds": v[1]} for k, v in rows.items()},
                          header=FRAME_HEAD),
             "files": {"logs/ico-pc.log": "log\n", "remote/status.txt": "seq=1\nend=1\n",
                       "remote/manifest.txt": ""},
             "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"}
        b.update(kw)
        f.put(b)

    out = os.path.join(f.dir, "runs")

    def run(label, *extra):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                          "frames-bench", "--label", label, "--frames", frames] + list(extra),
                         adb=f.adb())
        text = buf.getvalue()
        return rc, text, (text.strip().splitlines()[-1] if text.strip() else "")

    put(level=[20])
    rc, text, last = run("bat1")
    st = f.get()
    ok(rc == 1 and "FAILED (battery-start)" in last and "under --min-battery 30 %" in last and
       not st.get("sent") and not st.get("pushed") and
       not any("am start" in " ".join(c) for c in st.get("calls", [])),
       "under --min-battery: refused before anything is pushed, sent or started: %r" % last)
    put(level=[80, 12])
    rc, text, last = run("bat2")
    st = f.get()
    sent = [x["line"].split(" ", 1)[1] for x in st.get("sent", [])]
    ok(rc == 1 and "FAILED (battery): the battery is at 12 %" in last and
       "battery stop:" in last and "quit" in sent and
       "the game quit so the phone can charge" in last,
       "under --stop-battery: a gentle stop, the game quit (%s): %r" % (sent, last))
    put(level=[80, 24, 23], bstatus=[4])
    rc, text, last = run("bat3")
    ok(rc == 1 and "fell from 80 to 24 % while not charging (status 4)" in last and
       "battery stop:" in last,
       "falling while not charging under --falling-under: stopped: %r" % last)
    put(level=[80, 22, 21, 20, 19, 18], bstatus=[2])
    rc, text, last = run("bat4")
    ok(rc == 0 and "room3-1.rddump as room3: baseline 50.0 ms" in last,
       "a low level while charging runs on (%d): %r" % (rc, last))


SOURCE_SCENES = ("uptime,stage_no,stage,screen,control,first_room,fps,gpu_ms,main_tick,thermal,"
                 "battery_c\n"
                 "1.0,0,other,0,0,0,0.0,none,0,0,none\n"
                 "2.0,1,opening,55,0,0,25.0,40.00,30,0,none\n"
                 "3.0,1,opening,55,0,0,19.0,52.00,60,0,none\n"
                 "4.0,1,opening,55,0,0,18.0,55.00,90,0,none\n"
                 "5.0,1,title,50,0,0,30.0,30.00,120,0,none\n"
                 "6.0,42,scene,55,0,0,24.0,41.00,150,0,none\n"
                 "7.0,42,scene,55,0,0,25.0,40.00,180,0,none\n"
                 "8.0,42,scene,55,0,0,30.0,20.00,210,0,none\n"
                 "9.0,40,scene,55,0,0,17.0,57.00,240,0,none\n"
                 "10.0,40,scene,55,0,0,16.7,60.00,270,0,none\n"
                 "11.0,40,loading,55,0,0,0.0,none,300,0,none\n"
                 "12.0,40,scene,55,0,0,16.0,90.00,300,0,none\n"
                 "13.0,40,scene,55,0,0,29.0,33.00,330,0,none\n")


def held_files(frames):
    """held-save's files on the fake phone: held.tsv and each frame (base64)"""
    import base64
    head = ("name\tsource\tkind\tstage\ttick\tframe\tgpu_ms\tpicture_ms\town_ms\t"
            "record_frame\tbytes\tcopy_ms\tat_tick\n")
    files, lines = {}, []
    for name, source, kind, stage, tick, frame, gpu, own, at_tick in frames:
        data = fake_dump(frame, name)
        files["remote/frames/" + name] = "b64:" + base64.b64encode(data).decode()
        lines.append("\t".join(str(x) for x in (name, source, kind, stage, tick, frame, gpu, gpu,
                                                 own, frame - 3, len(data), "41.0", at_tick)))
    files["remote/frames/held.tsv"] = head + "".join(ln + "\n" for ln in lines)
    return files


def case_worst(root):
    """worst-capture: the worst mode and the moments of an earlier run's
    scenes.csv left before the start, nothing more sent until the title
    bench (stopped once begun), New Game, the boy in play, the pause,
    held-save; the frames pulled with a manifest frames-bench reads; a GPU
    fault line in the log stops the run gently at its start"""
    f = Fake(root, {})
    src = os.path.join(f.dir, "scenes-before.csv")
    with open(src, "w") as fh:
        fh.write(SOURCE_SCENES)
    got = pr.worst_seconds(src, 2, 60)
    ok(got == [(1, 15, 40.0, 25.0), (1, 75, 55.0, 18.0), (42, 135, 41.0, 24.0),
               (42, 195, 20.0, 30.0), (40, 255, 60.0, 16.7), (40, 315, 33.0, 29.0)],
       "each stage's two slowest seconds at least 60 ticks apart, at the second's middle, a "
       "second whose tick stood still left out: %s" % (got,))
    ok([m[:2] for m in pr.worst_seconds(src, 1, 60)] == [(1, 75), (42, 135), (40, 255)],
       "one a stage")
    ok(pr.held_at_commands([(1, i, 0, 0) for i in range(1, 11)]) ==
       [["held-at", "1:1,1:2,1:3,1:4,1:5,1:6,1:7,1:8"], ["held-at", "1:9,1:10"]],
       "eight moments a held-at command")
    scenes = [[41, "scene", 0, 0, "11.0", "70.0"], [40, "scene", 0, 0, "17.0", "59.0"],
              [3, "play", 1, 1, "12.0", "55.0"]]
    frames = [("worst-1-75.rddump", "worst", "lamps", 1, 75, 74, "55.20", "54.90", "-"),
              ("worst-40-11716.rddump", "worst", "deja", 40, 11716, 11715, "57.40", "58.10", "-"),
              ("at-42-135.rddump", "at", "boat", 42, 136, 135, "-", "40.80", "135")]
    log_ok = ("ico_pc: the run before's GPU driver lines: no GPU fault the kernel driver "
              "recovered and no submission it refused in 378 lines\n")

    def put(log):
        f.put({"game": game(scenes=scenes, opening=OPENING, held_files=held_files(frames),
                            held_at_after="1@15:missed,1@75#74:saved,42@135#135:saved"),
               "files": {"logs/ico-pc.log": log, "logs/bench-1.csv": "",
                         "remote/status.txt": "seq=1\nend=1\n", "config.toml":
                         "[video]\npreset = \"enhanced\"\n"},
               "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})

    out = os.path.join(f.dir, "runs")

    def run(label, *extra):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01"] +
                         [x for x in extra if x == "--no-gpu-fault-stop"] +
                         ["run", "worst-capture", "--label", label, "--walk", "0",
                          "--play-seconds", "0", "--control-settle", "0"] +
                         [x for x in extra if x != "--no-gpu-fault-stop"], adb=f.adb())
        text = buf.getvalue()
        return rc, text, (text.strip().splitlines()[-1] if text.strip() else "")

    put(log_ok)
    rc, text, last = run("wc1", "--at-from", src, "--at-gap", "60")
    st = f.get()
    verbs = st["game"].get("verbs", [])
    ok(rc == 0, "worst-capture ran (%d): %s" % (rc, text))
    ok(verbs == ["held-worst", "held-at 1:15,1:75,42:135,42:195,40:255,40:315", "bench-stop",
                 "new-game", "pause", "held-save"],
       "the worst mode and the moments before the start, then nothing until the title bench: "
       "%s" % verbs)
    starts = [i for i, c in enumerate(st["calls"]) if c[:2] == ["shell", "am start -n "
                                                                 "com.defnf.icopc/.IcoActivity"]]
    sent_at = [i for i, c in enumerate(st["calls"]) if c[:1] == ["shell"] and "/.cmd-" in c[1]]
    ok(starts and sent_at[:2] and all(i < starts[0] for i in sent_at[:2]),
       "both left in the folder before the start")
    dest = os.path.join(out, "wc1")
    rows = pr.read_manifest(os.path.join(dest, "frames", "manifest.tsv"))
    ok([r["name"] for r in rows] == [x[0] for x in frames] and rows[1]["kind"] == "deja" and
       rows[1]["tick"] == "11716" and rows[1]["gpu_ms"] == "57.40" and rows[2]["gpu_ms"] == "40.80"
       and rows[1]["number"] == "11715" and rows[0]["stage"] == "1" and
       "slowest so far, 57.40 ms GPU" in rows[1]["source"] and
       "the moment stage 42 Main tick 135" in rows[2]["source"],
       "the manifest's rows: %s" % rows)
    fr = pr.frames_of(os.path.join(dest, "frames"), "room3")
    ok([x["name"] for x in fr] == [x[0] for x in frames] and fr[1]["number"] == 11715,
       "frames-bench reads the manifest (SHA-256 and numbers checked)")
    ok("moments from %s: 1:15 (40.0 ms), 1:75 (55.0 ms)" % src in last and
       "held frames: worst-1-75.rddump (lamps, 55.20 ms), worst-40-11716.rddump (deja, 57.40 ms)"
       in last and "moments: 1@15:missed,1@75#74:saved,42@135#135:saved" in last and
       "3 frames in " in last,
       "the summary names the moments and the frames: %r" % last)
    # a GPU fault line in the app's log: stopped gently at the start
    put(log_ok + "ico_pc: the run before's GPU driver lines: 2 GPU faults the kernel driver "
                 "recovered (a submission answered EPROTO, errno 71)\n")
    rc, text, last = run("wc2")
    st = f.get()
    verbs = st["game"].get("verbs", [])
    ok(rc == 1 and "FAILED (gpu-fault)" in last and "run before's GPU driver lines: 2" in last and
       "GPU fault stop:" in last and "the game quit, no new start" in last and
       "new-game" not in verbs and "quit" in verbs,
       "a GPU fault line ends the run at its start, the game quit (%s): %r" % (verbs, last))
    put("ico_pc: loss ladder: 1 start in a row lost the graphics device before this one\n")
    rc, text, last = run("wc3")
    ok(rc == 1 and "FAILED (gpu-fault)" in last and "loss ladder: 1" in last,
       "the loss ladder's line too: %r" % last)
    rc, text, last = run("wc4", "--no-gpu-fault-stop")
    ok(rc == 0, "--no-gpu-fault-stop goes on (%d): %r" % (rc, last))
    # a pulled log naming a fault
    path = os.path.join(f.dir, "ico-pc.log")
    with open(path, "w") as fh:
        fh.write("x\nico_pc: loss ladder: 3 starts in a row lost the graphics device\n")
    raises(lambda: f.phone().fault_check_file(path), "gpu-fault", "loss ladder: 3")
    with open(path, "w") as fh:
        fh.write(log_ok)
    f.phone().fault_check_file(path)
    # a build without held frames: the boot command refused
    put(log_ok)
    g = f.get()
    g["game"]["refuse"] = {"held-worst": "no verb \"held-worst\""}
    f.put(g)
    rc, text, last = run("wc5")
    ok(rc == 1 and "FAILED (refused)" in last and "without held frames" in last,
       "a build without held frames refused at once: %r" % last)


def main():
    root = tempfile.mkdtemp(prefix="phone_run_test-", dir=os.getcwd())
    try:
        case_parse()
        case_command(root)
        case_waits(root)
        case_connect(root)
        case_pull(root)
        case_plan(root)
        case_through(root)
        case_title_held(root)
        case_frames_bench(root)
        case_battery(root)
        case_worst(root)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print("phone_run_test: %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
