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
  - a new run told from the old by its run id;
  - the plan first-room-bench end to end through main(): the commands in
    order, the load exact, the summary line; a load through the checkpoint
    refused unless allowed.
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
    lines = ["seq=%d" % g["seq"], "version=v0.0.0-rc1", "commit=abc", "run=%s" % g["run"],
             "stage=%s" % g["stage"], "main_tick=%d" % g["tick"], "bench=%s" % g["bench"],
             "bench_runs=%d" % g["runs"], "cmd_seen=%d" % g["seen"], "cmd_queued=0",
             "cmd_running=0", "cmd_last=%d" % g["last"], "cmd_last_state=%s" % g["state"],
             "cmd_last_result=%s" % g["result"], "load=%s" % g["load"],
             "load_tick=%d" % g["load_tick"], "ready=1", "path.remote=on", "end=1"]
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
    elif verb == "bench-run":
        g["runs"] += 1
        g["bench"] = "ended"
        st["files"]["remote/manifest.txt"] = (
            "run=%s\nbench_run=%d\nwhere=by a command\nended=done\nframes=1\nframes_timed=1\n"
            "rows=41\nvariants=64\nvariants_timed=40\npictures_compared=100\n"
            "pictures_differing=3\nseconds=120.0\nfiles=2\nfile=logs/ico-pc.log\n"
            "file=logs/bench-1.csv\nend=1\n" % (g["run"], g["runs"]))
    elif verb in g.get("refuse", {}):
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
elif args[:1] == ["pull"]:
    src, dst = args[1], args[2]
    rel = src.split("/files/", 1)[1] if "/files/" in src else src
    if rel in st.get("files", {}):
        with open(dst, "w") as f:
            f.write(st["files"][rel])
    else:
        out, rc = "adb: error: remote object '%s' does not exist" % src, 1
elif args[:1] == ["shell"]:
    cmd = args[1]
    g = st.get("game")
    if cmd.startswith("cat ") and "status.txt" in cmd:
        if g is not None:
            for line in g.pop("pending", []):
                game_take(g, line)
            out = status_text(g)
        else:
            out = take("status", "")
    elif cmd.startswith("cat ") and "manifest.txt" in cmd:
        out = st.get("files", {}).get("remote/manifest.txt", "")
    elif cmd.startswith("dumpsys battery"):
        out = "  temperature: %d\n" % take("battery", 300)
    elif cmd.startswith("pidof"):
        out = take("pidof", "4242") + "\n"
    elif cmd.startswith("dumpsys activity"):
        out = take("front", "  topResumedActivity=ActivityRecord{1 u0 com.defnf.icopc/.IcoActivity}")
    elif "/.cmd-" in cmd and " mv " in cmd:
        m = re.search(r"echo '([^']*)' > (\S+) && mv (\S+) (\S+)", cmd)
        st.setdefault("sent", []).append({"line": m.group(1), "tmp": m.group(2),
                                          "dst": m.group(4)})
        if g is not None:
            g.setdefault("pending", []).append(m.group(1))
    elif cmd.startswith("am start"):
        if g is not None:
            g["starts"] = g.get("starts", 0) + 1
            g["run"] = "run-%d" % g["starts"]
            g["stage"] = "opening"
            g["seen"] = g["last"] = 0
            g["state"] = g["result"] = ""
    elif cmd.startswith("am force-stop") or cmd.startswith("mkdir"):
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
    base = {"seq": seq, "run": "r1", "stage": "play", "cmd_seen": 0, "cmd_last": 0,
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
    # a load through the checkpoint: refused unless allowed
    f.put({"game": game(load_word="checkpoint"), "files": {},
           "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "first-room-bench", "--label", "rc10"], adb=f.adb())
    ok(rc == 1 and "did not resume exactly" in buf.getvalue(),
       "a checkpoint load ends the plan: %r" % buf.getvalue())


def main():
    root = tempfile.mkdtemp(prefix="phone_run_test-", dir=os.getcwd())
    try:
        case_parse()
        case_command(root)
        case_waits(root)
        case_connect(root)
        case_pull(root)
        case_plan(root)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print("phone_run_test: %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
