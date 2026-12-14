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
    timeout, the wait not counting it), the paused hold after the play
    (pause, --paused-blocks whole 10 s blocks, unpause; its rows' stage
    pause, its own range in the summary; none at 0; a hold the status never
    showed paused said), a failed run (the app not stopped,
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
    quit, --no-gpu-fault-stop goes on, and a pulled log is read the same way;
  - set and restore: the app stopped, the file saved before any change, the
    allowed keys alone (others, bad values and another section's keys
    refused before the phone is touched; the frame rate's original,
    uncapped and 30 to 1000 written quoted, vsync a bool), a key's own
    line rewritten and an absent key added at the section's end, every
    other line kept, the
    temporary name and the read back (a bad read back said), restore's
    oldest copy;
  - sequence: two steps, each its own start with its rows, the index and one
    summary with each step's numbers; a malformed step refused; a GPU fault
    at the first step ends it with the game quit;
  - touch-look: the four drags of the look pad in order, each result's
    camera stick read and checked against Invert camera X / Y and Mirror
    (six combinations), the rows written; a stick not turned fails; touch
    controls taking no touch fail before anything is sent; --drag-ticks 0
    refused;
  - the verbs: the tool's list is remote_cmd.c's, each with a row in
    ANDROID_REMOTE.md's commands; cmd refuses another before adb is called;
  - the thermal gate: `dumpsys thermalservice` read (the status, the
    headroom made from the SKIN sensors in the HIDL and AIDL thresholds'
    words), the gate's decisions, the app's own figures first, warm: the
    app closed and read until cool, never cool: given up and started warm,
    nothing readable: not gated, --no-cool, run-manifest.txt's figures, the
    thermal verb, frames-bench with the gate before its push;
  - release-check: a release's APK installed, the two command files left
    before the start, the keys from the log's lines (a wrong confirm at the
    menu with Continue backed out of, New Game alone), the logs read by
    report_read.py, nothing debug answered, the game stopped; a build that
    answers fails; an rc's APK or version refused; the region tables read
    from the repository.
"""
import io
import json
import os
import queue
import re
import shutil
import sys
import tempfile
from contextlib import redirect_stderr, redirect_stdout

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
    # a read on the pause menu moves 10 s (the paused hold's blocks in a
    # few reads), any other a third of a second
    g["tick"] += 300 if g.get("menu") else 10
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
             "touch=%s" % g.get("touch", "fingers:0 remote:0 shown:1 acts:1 editor:0 holds:none"),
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
    elif verb == "pause":
        g["menu"] = True
        if g.get("pause_shows", True):
            g["stage"] = "pause"
    elif verb == "unpause":
        g["menu"] = False
        if g["stage"] == "pause":
            g["stage"] = "play"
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
    elif verb == "drag":
        # the look pad dragged by DX,DY of its radius: pushed full that way,
        # given turned by Invert and Mirror as the pad host does (or not at
        # all: "broken"), the result's words as window_remote.c writes them
        dx, dy = [float(v) for v in rest[1].split(":", 1)[1].split(",")]
        px = 255 if dx > 0 else 0 if dx < 0 else 128
        py = 255 if dy > 0 else 0 if dy < 0 else 128
        inv, mir = g.get("invert", "none"), g.get("mirror", False)
        gx = 255 - px if (("x" in inv) != mir) and px != 128 and not g.get("broken") else px
        gy = 255 - py if "y" in inv and py != 128 and not g.get("broken") else py
        g["reads"] = g.get("reads", 0) + int(rest[2]) + int(rest[3])
        g["result"] = ("before the lift camera stick %d,%d (pushed %d,%d, live, Invert %s, "
                       "Mirror %s, read %d); touch holds look; dragged look (2468,869 px) to "
                       "%s (2600,869 px) over %s ticks, held %s, lifted at %d"
                       % (gx, gy, px, py, inv, "on" if mir else "off", g["reads"], rest[1],
                          rest[2], rest[3], g["tick"]))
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

def rel_path(p):
    return p.split("/files/", 1)[1] if "/files/" in p else p

def rel_log(line):
    r = st["release"]
    st["files"]["logs/ico-pc.log"] = st["files"].get("logs/ico-pc.log", "") + line + "\n"
    m = re.search(r"menu screen -?\d+ -> (-?\d+)", line)
    if m:
        r["screen"] = int(m.group(1))

def rel_key(code):
    # the title's screens of a European disc: 13 New Game alone, 12 with
    # Continue (the cursor on Continue 0, New Game 1, the Settings row 2),
    # 9 the vibration choice, 19 the save files, 200 the Settings menu
    r = st["release"]
    sc = r.get("screen")
    r.setdefault("keys", []).append([code, sc])
    def go(to):
        rel_log("ico_pc: [1.0 s, vsync 1, tick 1, #12 Main] menu screen %s -> %s" % (sc, to))
    if sc == 13 and code == 62:
        go(9)
    elif sc == 12 and code == 20:
        r["cursor"] = min(2, r["cursor"] + 1)
    elif sc == 12 and code == 19:
        r["cursor"] = max(0, r["cursor"] - 1)
    elif sc == 12 and code == 62:
        go({0: 19, 1: 9, 2: 200}[r["cursor"]])
    elif sc in (19, 200) and code == 46:
        go(12)
    elif sc == 9 and code == 62:
        rel_log("newgame: the screen opened: Difficulty normal (the preset), New Game+ off")
        go(111)
    elif sc == 111 and code == 66:
        rel_log("newgame: start: Difficulty normal, Mirror mode off, New Game+ off")
        rel_log("ico_pc: [2.0 s, vsync 2, tick 2, #12 Main] stage_no 1 -> 41")
        sc2 = r["screen"]
        rel_log("ico_pc: [2.1 s, vsync 3, tick 3, #12 Main] menu screen %s -> 55" % sc2)
        for line in r.get("blocks", []):
            rel_log(line)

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
    import base64, hashlib
    with open(args[1], "rb") as f:
        data = f.read()
    st.setdefault("phone_sha", {})[args[2]] = hashlib.sha256(data).hexdigest()
    if st.get("corrupt_push"):
        data += b"x"
    if "/files/" in args[2] and not args[2].endswith(".rddump"):
        st.setdefault("files", {})[args[2].split("/files/", 1)[1]] = \
            "b64:" + base64.b64encode(data).decode()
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
        # the GPU fault lines of the app's log (the tool's own pattern), and
        # a release build's log as it grows: its next line at each read
        import shlex
        w = shlex.split(cmd)
        r = st.get("release")
        if r is not None and w[3].endswith("logs/ico-pc.log") and r.get("queue") and \
                not st.get("stopped"):
            rel_log(r["queue"].pop(0))
        text = st.get("files", {}).get(w[3].split("/files/", 1)[1], "")
        out = "".join(ln + "\n" for ln in text.splitlines() if re.search(w[2], ln))
        rc = 0 if out else 1
    elif cmd.startswith("sha256sum "):
        path = cmd.split()[1]
        sha = st.get("phone_sha", {}).get(path)
        out = "%s  %s\n" % (sha, path) if sha else ""
    elif cmd == "dumpsys thermalservice":
        # Android's thermal service's dump (the thermal gate's read), one
        # recorded text a read in turn; none by default (not readable)
        st["thermal_reads"] = st.get("thermal_reads", 0) + 1
        out = take("thermalservice", "")
    elif cmd == "dumpsys SurfaceFlinger":
        # the compositor's dump (sf_capture): a recorded text, none by default
        st["sf_reads"] = st.get("sf_reads", 0) + 1
        out = st.get("sf", "")
        rc = 0 if out else 1
    elif cmd.startswith("printf %s ") and "remote/env.txt.tmp && mv " in cmd:
        # the start's switch file (Phone.put_env): its text kept
        import shlex as _sh
        w = _sh.split(cmd.split(" > ", 1)[0])
        st.setdefault("files", {})["remote/env.txt"] = w[2]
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
    elif cmd.startswith("input keyevent "):
        if st.get("release") is not None:
            rel_key(int(cmd.split()[2]))
        else:
            st.setdefault("other_shell", []).append(cmd)
    elif cmd.startswith("stat -c "):
        lines = []
        for path in cmd.split()[3:]:
            if path.startswith("2>"):
                continue
            rp = rel_path(path)
            if rp in st.get("files", {}):
                lines.append("%s %s %d" % (path, st.get("mtime", {}).get(rp, 100),
                                           len(st["files"][rp])))
        out = "".join(ln + "\n" for ln in lines)
    elif cmd.startswith("ls "):
        d = rel_path(cmd.split()[1]).rstrip("/") + "/"
        names = sorted(k[len(d):] for k in st.get("files", {}) if k.startswith(d) and
                       "/" not in k[len(d):])
        out = "".join(n + "\n" for n in names)
    elif cmd.startswith("mv "):
        a, b = (rel_path(x) for x in cmd.split()[1:3])
        st["files"][b] = st["files"].pop(a)
        st.setdefault("moved", []).append([a, b])
    elif cmd.startswith("echo ") and " > " in cmd and " mv " not in cmd:
        m = re.match(r"echo '([^']*)' > (\S+)$", cmd)
        st.setdefault("files", {})[rel_path(m.group(2))] = m.group(1) + "\n"
    elif cmd.startswith("rm -f ") and "cmd-*" not in cmd:
        for path in cmd.split()[2:]:
            st.get("files", {}).pop(rel_path(path), None)
        st.setdefault("removed", []).append(cmd)
    elif cmd.startswith("am start"):
        # the order seen: whether the old process was gone at the start
        st.setdefault("started_after", []).append(list(st.get("pidof_stopped", [])))
        st["stopped"] = False
        r = st.get("release")
        if r is not None:
            f = st.setdefault("files", {})
            r["starts"] = r.get("starts", 0) + 1
            if "logs/ico-pc.log" in f:
                f["logs/ico-pc-previous.log"] = f["logs/ico-pc.log"]
            f["logs/ico-pc.log"] = ""
            r["screen"] = None
            for line in r["head"]:
                rel_log(line.replace("@N", str(r["starts"])))
            r["queue"] = list(r["boot"])
            if r.get("answers"):
                # a build whose remote answered: its status written
                f["remote/status.txt"] = "seq=1\nend=1\n"
                st.setdefault("mtime", {})["remote/status.txt"] = 200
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
        if "rm -f" in cmd and "cmd-*" in cmd:
            for k in [k for k in st.get("files", {}) if re.match(r"remote/cmd-\d+\.txt$", k)]:
                del st["files"][k]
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
    # the wait's logcat is a process of its own, killed when the wait ends:
    # at the fake's 0.01 s tick the scripted statuses can end the wait before
    # the fake's logcat has noted its call (a loaded CI runner, 2026-12-02),
    # so the wait goes on only once its first line came (the fake notes the
    # call before it prints), that line put back for the wait
    real_logcat = ph._logcat

    def logcat_noted():
        p, q = real_logcat()
        try:
            first = q.get(timeout=30)
        except queue.Empty:
            first = None
        q.put(first)
        return p, q

    ph._logcat = logcat_noted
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
    # the status standing still because the process is gone: a crash, not a held loop
    # (the fake's pidof answers by the order of its reads, so the order is fixed here and
    # not left to the clock: one health read first, with no standstill possible, takes the
    # "alive" answer; then the wait's first health read finds the standstill, any time
    # after the status read above being over hung_after 0, and asks for the process, gone.
    # Left to a 0.05 s hung_after a loaded runner found the standstill at the FIRST health
    # read, took "alive" there and called it a held loop, 2026-12-14)
    f.put({"status": [status(5)], "pidof": ["4242", ""]})
    ph = f.phone(hung_after=float("inf"))
    ph.health(ph.status())
    ok(f.get()["pidof"] == [""], "the first health read took the process alive: %s"
       % f.get()["pidof"])
    ph.hung_after = 0.0
    raises(lambda: ph.wait(lambda s: False, "x", 10), "crashed",
           "its status stopped at seq 5")
    # the process still there (the system's crash dump holding it), its log's run ended: a crash
    f.put({"status": [status(5)],
           "files": {"logs/ico-pc.log": "ico_pc: CRASH: SIGSEGV (invalid memory access) (0xb)\n"
                                        "ico_pc: the run ended: SIGSEGV (invalid memory access)\n"}})
    raises(lambda: f.phone(hung_after=0.05).wait(lambda s: False, "x", 10), "crashed",
           "the run ended: SIGSEGV")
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
    ok(verbs == ["new-game", "stick l up 50", "pause", "unpause", "pause", "bench-run",
                 "unpause", "pause", "bench-run", "unpause", "pause", "bench-run"],
       "the commands in order (none before new-game), the paused hold's pause and unpause "
       "before the benches, a pause while frames are held: %s" % verbs)
    ok(st.get("sent") and all(x["runs"] >= 1 for x in st.get("sent", [])),
       "no command file written from the start until the title bench ended: %s"
       % [(x["line"], x["runs"]) for x in st.get("sent", [])])
    ok(os.path.isfile(os.path.join(out, "rc11", "title", "1", "bench-1.csv")),
       "the title bench's files pulled into title/1")
    # the title run left nothing held: its files pulled once New Game is
    # taken, so the title's time-out (300 Main ticks on its menu) cannot run
    # out during the pull
    calls = st.get("calls", [])
    ng = [i for i, c in enumerate(calls) if c[:1] == ["shell"] and "/.cmd-" in c[1] and
          " new-game" in c[1]]
    pl = [i for i, c in enumerate(calls) if c[:1] == ["pull"] and
          os.path.join("rc11", "title", "1") in c[2]]
    ok(ng and pl and ng[0] < pl[0],
       "New Game sent before the title run's files are pulled: %s %s" % (ng[:1], pl[:1]))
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
    paused = [r for r in rows[1:] if r.split(",")[2] == "pause"]
    ok(len(paused) >= 4 and all(r.split(",")[1] == "3" for r in paused),
       "the paused hold's rows recorded with the stage pause: %s" % paused)
    last = text.strip().splitlines()[-1] if text.strip() else ""
    ok("stage 41 11.2-14.0 fps GPU 61.5-70.1 ms" in last and
       "stage 42 0.0-10.5 fps GPU 88.0-88.0 ms" in last and
       "stage 3 " in last and "pause 3: bench ended" in last and "0 held" in last and
       "stage 1 11.0-30.0 fps GPU 20.0-75.5 ms" in last and
       "25 s of play recorded" in last and "stage 3 play 12.5-" in last and
       re.search(r"paused hold: 40 s \(3 whole 10 s blocks\) from Main tick \d+ to \d+, "
                 r"(\d+) of \1 status reads paused;", last) is not None and
       "stage 3 pause " in last and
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
                      "new-game-through", "--label", "rc12", "--walk", "0", "--pauses", "2",
                      "--paused-blocks", "0"], adb=f.adb())
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs.count("bench-run") == 2 and "stick l up 0" not in verbs and
       verbs.count("pause") == 2 and "paused hold" not in buf.getvalue(),
       "two runs at --pauses 2, no walk at --walk 0, no paused hold at --paused-blocks 0: %s"
       % verbs)
    # --skip-opening-scenes: the old way, Start through the opening, no title bench
    f.put({"game": game(scenes=scenes, held_after=[0]),
           "files": {"logs/ico-pc.log": "", "logs/bench-1.csv": "", "remote/status.txt": ""},
           "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "new-game-through", "--label", "rc13", "--skip-opening-scenes",
                      "--paused-blocks", "1"], adb=f.adb())
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs[:2] == ["title", "new-game"] and
       "--skip-opening-scenes" in buf.getvalue(),
       "--skip-opening-scenes: title first, said in the summary: %s" % verbs)
    # a pause menu the status never shows: the hold said NOT PAUSED, the run goes on
    f.put({"game": game(scenes=scenes, held_after=[0], pause_shows=False),
           "files": {"logs/ico-pc.log": "", "logs/bench-1.csv": "", "remote/status.txt": ""},
           "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "new-game-through", "--label", "rc14", "--skip-opening-scenes",
                      "--paused-blocks", "1", "--play-seconds", "0"], adb=f.adb())
    last = buf.getvalue().strip().splitlines()[-1] if buf.getvalue().strip() else ""
    ok(rc == 0 and re.search(r"paused hold: 20 s \(1 whole 10 s blocks\) .*, 0 of \d+ status "
                             r"reads paused \(NOT PAUSED", last) is not None,
       "a hold the status never showed paused is said: %r" % last)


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
    rc, text, last = run("rc14", "--title-benches", "4")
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
    # (1.5 s against the run's 2 s: 0.5 s ran out on a loaded host after the run)
    put([three[0], three[1], (0, 1, csv_frame(1545, 2, "25.250", "23.500"), 40)])
    rc, text, last = run("rc15", "--title-benches", "2", "--helper-timeout", "1.5")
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

    # the default bound is one title run (phone_run.py TITLE_BENCHES_DEFAULT:
    # the title's time-out, 300 Main ticks on its menu, ran out on the phone
    # behind a second run's pull): New Game after the first, title/1 pulled,
    # the frames still held said; the game's own next runs hold the command
    ok(pr.TITLE_BENCHES_DEFAULT == 1, "the default bound is one title run")
    put(three)
    rc, text, last = run("rc17")
    st = f.get()
    verbs = st["game"].get("verbs", [])
    sent = st.get("sent", [])
    ok(rc == 0 and verbs[:1] == ["new-game"], "the default: New Game (%d): %s %s"
       % (rc, verbs, text))
    ok(sent and sent[0]["runs"] == 1, "New Game sent after the first title run: %s"
       % [(x["line"], x["runs"]) for x in sent])
    ok(os.path.isfile(os.path.join(out, "rc17", "title", "1", "bench-1.csv")) and
       not os.path.exists(os.path.join(out, "rc17", "title", "2")),
       "title/1 pulled, no title/2")
    ok("2 frames still held at the title after 1 title benches (--title-benches)" in last,
       "the default bound said in the summary: %r" % last)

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


# `dumpsys thermalservice` as Android 13's ThermalManagerService writes it
# (its HAL 2.0 thresholds in the HIDL struct's own words), written for the
# test, not recorded from the phone: status 1, the skin at 38.5 C against a
# SEVERE threshold of 45.0 C (headroom (38.5 - 45 + 30) / 30 = 0.78)
TS_HIDL = """IsStatusOverride: false
ThermalEventListeners:
	callbacks: 2
	killed: false
	broadcasts count: -1
ThermalStatusListeners:
	callbacks: 1
	killed: false
	broadcasts count: -1
Thermal Status: %d
Cached temperatures:
	Temperature{mValue=30.0, mType=2, mName=battery, mStatus=0}
HAL Ready: true
HAL connection:
	ThermalHAL 2.0 connected: yes
Current temperatures from HAL:
	Temperature{mValue=%s, mType=3, mName=VIRTUAL-SKIN, mStatus=%d}
	Temperature{mValue=52.1, mType=0, mName=cpu0-silver-usr, mStatus=0}
	Temperature{mValue=31.2, mType=2, mName=battery, mStatus=0}
Current cooling devices from HAL:
	CoolingDevice{mValue=0, mType=2, mName=thermal-cpufreq-0}
Temperature static thresholds from HAL:
	{.type = SKIN, .name = VIRTUAL-SKIN, .hotThrottlingThresholds = [NaN, 39.0, 43.0, 45.0, 47.0, 50.0, 55.0], .coldThrottlingThresholds = [NaN, NaN, NaN, NaN, NaN, NaN, NaN], .vrThrottlingThreshold = NaN}
	{.type = CPU, .name = cpu0-silver-usr, .hotThrottlingThresholds = [NaN, NaN, NaN, 95.0, NaN, NaN, 115.0], .coldThrottlingThresholds = [NaN, NaN, NaN, NaN, NaN, NaN, NaN], .vrThrottlingThreshold = NaN}
"""
# the same in an AIDL HAL's words (a later Android), two skin sensors
TS_AIDL = """Thermal Status: 0
Current temperatures from HAL:
	Temperature{mValue=33.0, mType=3, mName=skin-front, mStatus=0}
	Temperature{mValue=34.5, mType=3, mName=skin-back, mStatus=0}
Temperature static thresholds from HAL:
	TemperatureThreshold{type: SKIN, name: skin-front, hotThrottlingThresholds: [NaN, 40.0, 44.0, 48.0, 50.0, 52.0, 56.0], coldThrottlingThresholds: [NaN, NaN, NaN, NaN, NaN, NaN, NaN]}
	TemperatureThreshold{type: 3, name: skin-back, hotThrottlingThresholds: [NaN, 40.0, 44.0, 47.0, 50.0, 52.0, 56.0], coldThrottlingThresholds: [NaN, NaN, NaN, NaN, NaN, NaN, NaN]}
"""


def ts_text(status, skin_c):
    return TS_HIDL % (status, "%.1f" % skin_c, status)


def gate_args(**kw):
    a = {"cool_headroom": 0.60, "cool_timeout": 5.0, "cool_poll": 0.01, "no_cool": False}
    a.update(kw)
    import argparse
    return argparse.Namespace(**a)


def case_thermal_gate(root):
    """the thermal gate: `dumpsys thermalservice` read (the status; the
    headroom made from the SKIN sensors against their SEVERE threshold, in
    the HIDL and the AIDL thresholds' words; a dump without them); the
    gate's decision (status 0 and the headroom at or under the limit; a
    figure not read not held against it; neither read: not gated); the app's
    own status figures first while its process runs (no dump read); warm:
    the app closed, read every poll until cool, the run-manifest.txt's
    figures; never cool: given up at --cool-timeout and started warm;
    --no-cool: read once, no wait; the thermal verb read alone; and
    frames-bench end to end: the gate before the push and the start, the
    figures at the end"""
    d = pr.parse_thermalservice(ts_text(1, 38.5))
    ok(d["status"] == 1 and d["skin"] == [("VIRTUAL-SKIN", 38.5, 45.0)] and
       abs(d["headroom"] - 0.7833) < 1e-3, "thermalservice HIDL: status 1, headroom 0.78: %s" % d)
    d = pr.parse_thermalservice(TS_AIDL)
    ok(d["status"] == 0 and len(d["skin"]) == 2 and abs(d["headroom"] - 17.5 / 30) < 1e-9,
       "thermalservice AIDL: the larger of two skins' headrooms (34.5 C against 47: 0.58; 33 against 48: 0.50): %s" % d)
    d = pr.parse_thermalservice("Thermal Status: 2\nHAL Ready: true\n")
    ok(d["status"] == 2 and d["headroom"] is None and "no current temperatures" in d["why"],
       "thermalservice: no temperatures, the status alone: %s" % d)
    d = pr.parse_thermalservice("")
    ok(d["status"] is None and d["headroom"] is None, "thermalservice: nothing read")
    dec = pr.cool_decision
    ok(dec({"status": 0, "headroom": 0.60}, 0.60) == "cool" and
       dec({"status": 0, "headroom": 0.61}, 0.60) == "warm" and
       dec({"status": 1, "headroom": 0.50}, 0.60) == "warm" and
       dec({"status": 0, "headroom": None}, 0.60) == "cool" and
       dec({"status": None, "headroom": 0.70}, 0.60) == "warm" and
       dec({"status": None, "headroom": None}, 0.60) == "unread",
       "the gate's decisions")

    def gate(state, label, **kw):
        f = Fake(root, dict({"connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"}, **state))
        ph = f.phone()
        dest = os.path.join(f.dir, label)
        words, m = pr.cool_gate(ph, gate_args(**kw), dest, "new-game-through")
        with open(os.path.join(dest, "run-manifest.txt")) as fh:
            man = pr.parse_kv(fh.read())[0]
        return words, man, f.get()

    # the app's own figures while it runs: no dump read
    words, man, st = gate({"status": status(1, thermal=0, headroom="0.55")}, "g1")
    ok(words.startswith("thermal gate: cool at the start: status 0, headroom 0.55 (the app's "
                        "status)") and not st.get("thermal_reads") and
       man["started_warm"] == "0", "gate: the app's status, cool: %s / %s" % (words, st))
    # warm twice, then cool: the app stopped, three reads
    words, man, st = gate({"thermalservice": [ts_text(1, 40.0), ts_text(0, 34.0),
                                              ts_text(0, 32.5)]}, "g2")
    ok("cooled in" in words and "3 reads; the app stopped" in words and
       st.get("thermal_reads") == 3 and st.get("stopped") and
       man["thermal_first"].startswith("status 1, headroom 0.83 (dumpsys thermalservice: the "
                                       "status and the headroom made from 1 SKIN sensor)") and
       man["thermal_start"].startswith("status 0, headroom 0.58") and
       man["started_warm"] == "0" and man["thermal_end"].startswith("not recorded"),
       "gate: warm, the app closed, read until cool: %s / %s" % (words, man))
    # never cool: given up, started warm
    words, man, st = gate({"thermalservice": [ts_text(2, 43.0)]}, "g3", cool_timeout=0.05)
    ok("GAVE UP after 0 s (--cool-timeout): status 2, headroom 0.93" in words and
       man["started_warm"] == "1" and st.get("thermal_reads", 0) >= 2,
       "gate: never cool, given up and started warm: %s / %s" % (words, man))
    # nothing readable: not gated
    words, man, st = gate({}, "g4")
    ok("not gated: the thermal state could not be read (dumpsys thermalservice gave nothing"
       in words and man["started_warm"] == "0" and st.get("thermal_reads") == 1,
       "gate: nothing read, not gated: %s" % words)
    # --no-cool: read once, no wait, the warm start said
    words, man, st = gate({"thermalservice": [ts_text(1, 40.0)]}, "g5", no_cool=True)
    ok(words.startswith("thermal gate: skipped (--no-cool): status 1") and
       st.get("thermal_reads") == 1 and not st.get("stopped") and man["started_warm"] == "1",
       "gate: --no-cool, one read: %s / %s" % (words, man))
    # status 0 with the headroom above the limit (the rc39 opening's 0.74)
    words, man, st = gate({"thermalservice": [ts_text(0, 37.2), ts_text(0, 33.0)]}, "g6")
    ok("cooled in" in words and st.get("thermal_reads") == 2,
       "gate: status 0 at headroom 0.74 waits: %s" % words)
    # the read-only verb: the figures and the gate's decision, nothing else
    f = Fake(root, {"connect_10.0.0.5:5555": "connected to 10.0.0.5:5555",
                    "thermalservice": [ts_text(0, 37.2)]})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "thermal"], adb=f.adb())
    st = f.get()
    ok(rc == 0 and "phone_run: thermal: status 0, headroom 0.74 (dumpsys thermalservice" in
       buf.getvalue() and buf.getvalue().strip().endswith(": warm") and
       not st.get("stopped") and not st.get("other_shell"),
       "thermal: read alone, warm at 0.74: %r" % buf.getvalue())

    # frames-bench end to end: warm, the game quit, cool; then the frames
    f = Fake(root, {})
    frames = os.path.join(f.dir, "frames")
    os.makedirs(frames)
    with open(os.path.join(frames, "room3-1.rddump"), "wb") as fh:
        fh.write(fake_dump(1, "a"))
    f.put({"game": game(frames={"room3-1.rddump": {
        "rows": "1,8,1,\"baseline\",0,0,30,800,8000,50.0,49.0,51.0,96,40\n",
        "holds": "the softening (3)"}}, header=FRAME_HEAD),
        "files": {"logs/ico-pc.log": "log\n", "remote/status.txt": "seq=1\nend=1\n",
                  "remote/manifest.txt": ""},
        "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555",
        "thermalservice": [ts_text(1, 40.0), ts_text(0, 32.0)]})
    out = os.path.join(f.dir, "runs")
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "frames-bench", "--label", "th1", "--frames", frames, "--cool-poll",
                      "0.01"], adb=f.adb())
    last = buf.getvalue().strip().splitlines()[-1]
    st = f.get()
    sent = [x["line"].split(" ", 1)[1] for x in st.get("sent", [])]
    calls = [" ".join(c) for c in st.get("calls", [])]
    first_dump = next(i for i, c in enumerate(calls) if "thermalservice" in c)
    first_push = next(i for i, c in enumerate(calls) if c.startswith("push"))
    with open(os.path.join(out, "th1", "run-manifest.txt")) as fh:
        man = pr.parse_kv(fh.read())[0]
    ok(rc == 0 and "thermal gate: cooled in" in last and "the game quit" in last and
       sent[:1] == ["quit"] and first_dump < first_push and
       "thermal at the end: status 0, headroom 0.57" in last and
       man["thermal_end"].startswith("status 0, headroom 0.57") and man["plan"] ==
       "frames-bench", "frames-bench: the gate before the push, the end's figures (%d): %r / %s"
       % (rc, last, man))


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


CONFIG_TEXT = ("# ico-pc settings. Every key below is at its default; edit and restart.\n"
               "version = 1\n\n[paths]\niso = \"\"\n\n[video]\npreset = \"enhanced\"\n"
               "vsync = true\n  effect_softening = true\neffect_motion_blur = true # mine\n"
               "# effect_glow_mode = \"original\"\ngamma = 50\n\n[audio]\nenabled = true\n"
               "effect_motion_blur = true\n")


def phone_file(f, rel):
    """a file on the fake phone, as text"""
    import base64
    v = f.get()["files"].get(rel)
    if v is None:
        return None
    return base64.b64decode(v[4:]).decode() if v.startswith("b64:") else v


def case_settings(root):
    """set: the app stopped first, the file saved under the run folder before
    any change, only the allowed [video] keys taken, the edit read back,
    nothing else in the file touched; restore puts the first copy back"""
    f = Fake(root, {})
    out = os.path.join(f.dir, "runs")

    def put(**kw):
        b = {"files": {"config.toml": CONFIG_TEXT},
             "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"}
        b.update(kw)
        f.put(b)

    def run(*words):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01"] +
                         list(words), adb=f.adb())
        text = buf.getvalue()
        return rc, text, (text.strip().splitlines()[-1] if text.strip() else "")

    put()
    rc, text, last = run("set", "effect_motion_blur=false", "effect_softening=off",
                         "effect_glow_mode=smooth", "--label", "s1")
    st = f.get()
    calls = [" ".join(c) for c in st["calls"]]
    want = CONFIG_TEXT.replace("  effect_softening = true\n", "  effect_softening = false\n") \
        .replace("effect_motion_blur = true # mine\n", "effect_motion_blur = false\n") \
        .replace("gamma = 50\n", "gamma = 50\neffect_glow_mode = \"smooth\"\n")
    ok(rc == 0 and phone_file(f, "config.toml") == want,
       "set: the three keys changed, the absent one added at the section's end, the [audio] "
       "key of the same name and every other line kept (%d): %r %r"
       % (rc, last, phone_file(f, "config.toml")))
    stop = [i for i, c in enumerate(calls) if "am force-stop" in c]
    pull = [i for i, c in enumerate(calls) if c.startswith("pull ") and "config.toml" in c]
    push = [i for i, c in enumerate(calls) if c.startswith("push ")]
    ok(stop and pull and push and stop[0] < pull[0] < push[0] and
       any(c.endswith("/files/config.toml.phone_run.tmp") for c in calls if c.startswith("push "))
       and st.get("moved") == [["config.toml.phone_run.tmp", "config.toml"]],
       "set: stopped, pulled, then pushed through a temporary name and moved: %s" % calls)
    saved = [n for n in os.listdir(os.path.join(out, "s1")) if n.startswith("config-")]
    ok(len(saved) == 1 and open(os.path.join(out, "s1", saved[0])).read() == CONFIG_TEXT and
       "the file before saved as" in last and "read back the same" in last and
       "effect_motion_blur true -> false" in last and "effect_glow_mode absent -> \"smooth\""
       in last, "set: the copy before the change, the summary: %s %r" % (saved, last))
    # refused before anything is pulled or pushed: a key outside the list, a
    # bad value, a number off its steps, another section's key
    for bad in ("window_mode=fullscreen", "effect_motion_blur=maybe",
                "effect_motion_blur_strength=15", "volume=1", "preset=fast", "gpu_driver=x",
                "framerate=29", "framerate=1001", "framerate=45.5", "framerate=fast",
                "framerate=", "vsync=maybe"):
        put()
        rc, text, last = run("set", bad, "--label", "s2")
        calls = [" ".join(c) for c in f.get()["calls"]]
        ok(rc == 2 and not any(c.startswith(("pull ", "push ")) for c in calls) and
           not any("force-stop" in c for c in calls),
           "set %s refused before the phone is touched (%d): %r" % (bad, rc, last))
    # the Frame rate and vsync rows: the frame rate written quoted as the game
    # writes it (port/game/video_options.c ico_video_save), vsync a bool; the
    # key the section lacks added, the one it has rewritten
    put()
    rc, text, last = run("set", "framerate=uncapped", "vsync=off", "--label", "s5")
    want5 = CONFIG_TEXT.replace("vsync = true\n", "vsync = false\n") \
        .replace("gamma = 50\n", "gamma = 50\nframerate = \"uncapped\"\n")
    ok(rc == 0 and phone_file(f, "config.toml") == want5 and
       "vsync true -> false" in last and "framerate absent -> \"uncapped\"" in last,
       "set framerate and vsync (%d): %r %r" % (rc, last, phone_file(f, "config.toml")))
    for word, written in (("60", '"60"'), ("045", '"45"'), ("30", '"30"'), ("1000", '"1000"'),
                          ("Original", '"original"'), ("UNCAPPED", '"uncapped"')):
        ok(pr.setting_value("framerate", word) == written,
           "framerate=%s written %s (%r)" % (word, written, pr.setting_value("framerate", word)))
    # restore: the oldest copy back, the file it replaces saved first
    put(files={"config.toml": want})
    rc, text, last = run("restore", "--label", "s1")
    ok(rc == 0 and phone_file(f, "config.toml") == CONFIG_TEXT and "put back from" in last and
       any(n.endswith("-before-restore.toml") for n in os.listdir(os.path.join(out, "s1"))),
       "restore: the first copy back, the replaced file saved (%d): %r" % (rc, last))
    rc, text, last = run("restore", "--label", "nothing-here")
    ok(rc == 2 and "no config-<time>.toml saved" in last, "restore with no copy: %r" % last)
    # no config.toml on the phone: nothing written
    put(files={})
    rc, text, last = run("set", "effect_fog=false", "--label", "s3")
    ok(rc == 1 and "could not be pulled" in last and
       not any(c[:1] == ["push"] for c in f.get()["calls"]),
       "set with no file on the phone: nothing pushed: %r" % last)
    # a read back that differs: said
    put(corrupt_push=True)
    rc, text, last = run("set", "effect_fog=false", "--label", "s4")
    ok(rc == 1 and "read back is not what was written" in last, "a bad read back: %r" % last)
    # the edit alone, on texts
    new, done = pr.edit_video("[video]\r\neffect_fog = true\r\n[audio]\r\n",
                              [("effect_fog", "false")])
    ok(new == "[video]\r\neffect_fog = false\r\n[audio]\r\n" and
       done == [("effect_fog", "true", "false")], "edit: the line's CRLF kept: %r" % new)
    raises(lambda: pr.edit_video("[audio]\nx = 1\n", [("effect_fog", "false")]), "failed",
           "no [video] section")


def case_sequence(root):
    """sequence: each step its own start in order, the rows a step, the
    frames folder shared; an index and one summary; a GPU fault at a step's
    start ends the sequence there with the game quit"""
    f = Fake(root, {})
    frames = os.path.join(f.dir, "frames")
    os.makedirs(frames)
    with open(os.path.join(frames, "room3-1.rddump"), "wb") as fh:
        fh.write(fake_dump(1, "a"))
    rows = {"room3-1.rddump": ("1,8,1,\"baseline\",0,0,30,800,8000,50.0,49.0,51.0,96,40\n",
                               "the softening (3)")}

    def put(log):
        f.put({"game": game(frames={k: {"rows": v[0], "holds": v[1]} for k, v in rows.items()},
                            header=FRAME_HEAD),
               "files": {"logs/ico-pc.log": log, "remote/status.txt": "seq=1\nend=1\n",
                         "remote/manifest.txt": "", "config.toml":
                         "[video]\npreset = \"enhanced\"\neffect_motion_blur = false\n"},
               "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})

    out = os.path.join(f.dir, "runs")

    def run(*extra):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                          "sequence", "--label", "sq", "--frames", frames] + list(extra),
                         adb=f.adb())
        text = buf.getvalue()
        return rc, text, (text.strip().splitlines()[-1] if text.strip() else "")

    put("log\n")
    rc, text, last = run("--step", "frames-bench", "--step", "frames-bench:floor")
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs == ["skip-opening", "title", "bench-file room3 room3-1.rddump",
                             "bench-run", "skip-opening", "title",
                             "bench-file room3 room3-1.rddump", "bench-run floor"],
       "sequence: two starts, the second step's rows (%d): %s %r" % (rc, verbs, text))
    ok("step 1 frames-bench (sq-1-frames-bench):" in last and
       "step 2 frames-bench:floor (sq-2-floor):" in last and
       "the sequence's 2 steps ran: sq-1-frames-bench, sq-2-floor" in last and
       "config.toml pulled" in last and "1 frames timed" in last and
       "settings: preset enhanced, motion blur off, screen softening on (config.toml)" in last,
       "sequence: one summary naming each step, its folder and its numbers: %r" % last)
    with open(os.path.join(out, "sq-sequence.txt")) as fh:
        idx = fh.read().splitlines()
    ok(len(idx) == 2 and idx[1].startswith("2\tframes-bench\tfloor\tsq-2-floor\tok") and
       os.path.isfile(os.path.join(out, "sq-2-floor", "frames", "room3-1.csv")),
       "sequence: the index and each step's folder: %s" % idx)
    # a malformed step refused before anything is sent
    put("log\n")
    rc, text, last = run("--step", "frames-bench:effects glow")
    ok(rc == 2 and not f.get().get("sent"), "a malformed step refused: %r" % last)
    rc, text, last = run("--step", "release-check")
    ok(rc == 2, "release-check is not a step: %r" % last)
    # a GPU fault at the first step's start: the sequence ends there
    put("ico_pc: loss ladder: 1 start in a row lost the graphics device before this one\n")
    rc, text, last = run("--step", "frames-bench", "--step", "frames-bench:floor")
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 1 and "FAILED (gpu-fault)" in last and "step 1 of 2 (sq-1-frames-bench)" in last
       and "GPU fault stop:" in last and "quit" in verbs and
       not any(v.startswith("bench-file") for v in verbs),
       "a GPU fault ends the sequence at its first step, the game quit (%s): %r" % (verbs, last))


REL_HEAD = [
    "ico_pc: diagnostics: heartbeat every 2 s; the watchdog starts with the game",
    "ico_pc: started 2026-12-02 10:00:0@N in /storage/emulated/0/Android/data/com.defnf.icopc/"
    "files",
    "ico_pc: version v9.9.9 (commit v9.9.8-1-gabc)",
    "ico_pc: the run before's GPU driver lines: no GPU fault the kernel driver recovered and no "
    "submission it refused in 10 lines",
    "rd: vu lean: on (start-up self-test passed: 0 of 100 pixels differ)",
    "rd: start-up checks: their times (ms of its own): blend 16.0 | 2500.5 ms in all",
    "game: value disc_tables: tick 1, stage 1 \"logo\"; 75 rows (29657 records) read from "
    "SCES_507.60 on the European disc at the start (the disc's own)"]
REL_BOOT = ["ico_pc: [11.9 s, vsync 9, tick 1, #12 Main] stage_no -1 -> 1",
            "ico_pc: [11.9 s, vsync 9, tick 1, #12 Main] menu screen -1 -> 0",
            "ico_pc: [22.6 s, vsync 645, tick 319, #12 Main] menu screen 0 -> 55",
            "ico_pc: [100.6 s, vsync 5317, tick 2655, #12 Main] menu screen 55 -> 12"]
REL_BLOCKS = [
    "window: 300 presents, 0 movie presents and 280 game frames (280 frame numbers) in 10.0 s: "
    "30.0 presented fps, 28.0 game fps; 600 vsyncs (60.0 Hz simulated); framerate 60, present "
    "fifo",
    "window: perf scene: stage 41 scene (horsemen), 300 pictures (0 keep frames): 30.0 of 60.0 "
    "fps (the game 28.0 of 30.0), bound by the GPU; the GPU's work 31.5 ms a picture",
    "window: 290 presents, 0 movie presents and 270 game frames (270 frame numbers) in 10.0 s: "
    "29.0 presented fps, 27.0 game fps; 600 vsyncs (60.0 Hz simulated); framerate 60, present "
    "fifo",
    "window: perf scene: stage 41 scene (horsemen), 290 pictures (0 keep frames): 29.0 of 60.0 "
    "fps (the game 27.0 of 30.0), bound by the GPU; the GPU's work 33.5 ms a picture"]


def case_release(root):
    """release-check: a release's APK installed, the two command files left
    before the start, the title's screens by keys from the log (the menu
    with Continue: a wrong confirm into the Settings menu backed out of,
    then Up and New Game), the scenes left to play, the logs pulled and read
    by report_read.py, the proof that nothing debug answered, the game
    stopped; a build that answers, an rc's APK and an rc's version refused"""
    f = Fake(root, {})
    apk = os.path.join(f.dir, "ico-pc-v9.9.9-android-arm64.apk")
    with open(apk, "w") as fh:
        fh.write("apk")
    out = os.path.join(f.dir, "runs")

    def put(**kw):
        rel = {"head": REL_HEAD, "boot": REL_BOOT, "blocks": REL_BLOCKS, "cursor": 1}
        rel.update(kw)
        f.put({"release": rel,
               "files": {"logs/ico-pc.log": "ico_pc: started 2026-12-01 09:00:00 in x\n"
                         "ico_pc: version v9.9.8 (commit y)\n",
                         "logs/last-run.txt": "end: clean\n",
                         "remote/status.txt": "seq=9\nend=1\n", "logs/bench-1.csv": "old\n"},
               "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})

    def run(apk_path, *extra):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                          "release-check", "--label", "rel", "--apk", apk_path,
                          "--watch-seconds", "0.05"] + list(extra), adb=f.adb())
        text = buf.getvalue()
        return rc, text, (text.strip().splitlines()[-1] if text.strip() else "")

    put()
    rc, text, last = run(apk)
    st = f.get()
    calls = [" ".join(c) for c in st["calls"]]
    keys = [k for k, _ in st["release"].get("keys", [])]
    ok(rc == 0, "release-check ran (%d): %s" % (rc, text))
    ok(keys == [20, 62, 46, 19, 62, 62, 66],
       "the keys: Down, Space into the Settings row, R back, Up, Space on New Game, Space on "
       "the vibration choice, Enter on the New Game screen: %s" % st["release"].get("keys"))
    inst = [i for i, c in enumerate(calls) if c.startswith("install -r")]
    stop = [i for i, c in enumerate(calls) if "am force-stop" in c]
    cmds = [i for i, c in enumerate(calls) if "echo '" in c and "/remote/cmd-" in c]
    start = [i for i, c in enumerate(calls) if "am start" in c]
    ok(inst and stop and len(cmds) == 2 and start and inst[0] < stop[0] < cmds[0] < cmds[1]
       < start[0], "installed, stopped, the two command files, then the start: %s" % calls)
    ok("echo '1 ping'" in calls[cmds[0]] and "echo '2 bench-run'" in calls[cmds[1]],
       "a remote command and a bench command left")
    ok(not any(k.startswith("remote/cmd-") for k in st["files"]) and stop[-1] > start[0],
       "the command files removed and the game stopped at the end")
    ok("v9.9.9 started 2026-12-02 10:00:01" in last and
       "disc SCES_507.60 (pal): confirm cross, back triangle" in last and
       "a new game by 7 keys (down, cross, triangle, up, cross, cross, start); stage 41" in last
       and "nothing debug answered: no status file written, no manifest, no bench file, no "
       "frame file, both command files (cmd-1.txt ping, cmd-2.txt bench-run) left untaken, no "
       "remote or bench line in the log" in last and "the game quit" in last,
       "the summary: %r" % last)
    ok("[phone_run] start-up checks: 2500.5 ms in all" in text and
       re.search(r"\[phone_run\]   vu lean +on \(start-up self-test passed", text) and
       "[phone_run]   stage 41 scene horsemen: 2 blocks, GPU 32.5 / 33.5 ms, 29.5 / 29.0 fps"
       in text and "[phone_run] the run before's GPU lines: ico_pc: the run before's GPU "
       "driver lines: no GPU fault" in text,
       "the report from the log by report_read.py: %r" % text)
    dest = os.path.join(out, "rel")
    ok(all(os.path.isfile(os.path.join(dest, n)) for n in
           ("ico-pc.log", "ico-pc-previous.log", "last-run.txt", "release-check.txt")),
       "the log, the run before's and the report kept: %s" % os.listdir(dest))
    # a build whose debug path answers: the run fails, its files pulled, the game stopped
    put(answers=True)
    rc, text, last = run(apk)
    ok(rc == 1 and "a debug path ANSWERED: remote/status.txt written" in last and
       "release-check stop: 3 files pulled into" in last,
       "a build that answers fails, its files pulled: %r" % last)
    # an rc's APK, and an rc's version in the log: refused
    rcapk = os.path.join(f.dir, "ico-pc-v9.9.9-rc3-android-arm64.apk")
    with open(rcapk, "w") as fh:
        fh.write("apk")
    put()
    rc, text, last = run(rcapk)
    ok(rc == 2 and "a release candidate's" in last and
       not any(c[:1] == ["install"] for c in f.get()["calls"]),
       "an rc's APK refused before the install: %r" % last)
    put(head=[h.replace("v9.9.9 ", "v9.9.9-rc3 ") for h in REL_HEAD])
    rc, text, last = run(apk)
    ok(rc == 2 and "a release candidate: release-check is for a release" in last and
       not f.get()["release"].get("keys"), "an rc's version refused, no key sent: %r" % last)
    # the menu with New Game alone: one confirm
    put(boot=REL_BOOT[:3] + ["ico_pc: [100.6 s] menu screen 55 -> 13"],
        head=REL_HEAD[:-1] + ["ico_pc: playing SCES-50760 (the European disc), boot file "
                              "SCES_507.60"])
    rc, text, last = run(apk)
    ok(rc == 0 and [k for k, _ in f.get()["release"]["keys"]] == [62, 62, 66],
       "New Game alone: confirm, confirm, start; the disc from the start's playing line "
       "(%d): %s" % (rc, f.get()["release"]["keys"]))
    # the drive alone: nothing before the game's first screen however long;
    # a boot sign held 30 ticks: Left, confirm, Start in turn, 3 ticks apart;
    # the opening's scene before the menu: nothing; on the Japanese disc
    # confirm is Circle and back Cross
    t = {x["slug"]: x for x in pr.region_tables()}
    dr = pr.ReleaseDrive(t["pal"], tick=1.0)
    s0 = pr.LogState("")
    ok(dr.step(s0, 0.0)[0] is None and dr.step(s0, 500.0)[0] is None,
       "the drive: nothing before a screen")
    s1 = pr.LogState("x stage_no -1 -> 1\nx menu screen -1 -> 7\n")
    got = [dr.step(s1, t0)[0] for t0 in (600.0, 629.0, 630.0, 632.0, 633.0, 636.0)]
    ok(got == [None, None, "left", None, "cross", "start"],
       "the drive: a boot sign held 30 ticks, then Left, confirm, Start: %s" % got)
    s2 = pr.LogState("x stage_no -1 -> 1\nx menu screen 7 -> 55\n")
    ok(dr.step(s2, 700.0)[0] is None and dr.step(s2, 900.0)[0] is None,
       "the drive: the opening plays untouched before the menu")
    dj = pr.ReleaseDrive(t["jpn"], tick=1.0)
    s3 = pr.LogState("x stage_no -1 -> 1\nx menu screen 52 -> %d\n" % t["jpn"]["layout_title_new"])
    ok(dj.step(s3, 0.0)[0] == "circle" and (dj.confirm, dj.back) == ("circle", "cross"),
       "the drive on the Japanese disc: confirm Circle, back Cross")
    # the disc tables the drive reads, from the repository
    ok(t["pal"]["layout_title_continue"] == 12 and t["pal"]["pad_confirm"] == 0x40 and
       t["jpn"]["pad_confirm"] == 0x20 and t["jpn"]["pad_back"] == 0x40 and
       pr.disc_table("SCUS_971.13", list(t.values()))["layout_scene"] == 51,
       "the region tables read: %s" % sorted(t))


def case_touch_look(root):
    """touch-look: four drags in order, each stick read from the result and
    checked against Invert and Mirror; a game whose stick is not turned
    fails; touch controls that take no touch fail before anything is sent"""
    out = os.path.join(root, "runs-touch")
    for inv, mir in (("none", False), ("x", False), ("none", True), ("x", True), ("y", False),
                     ("x+y", True)):
        f = Fake(root, {"game": game(invert=inv, mirror=mir),
                        "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
        buf = io.StringIO()
        label = "touch-%s-%d" % (inv.replace("+", ""), mir)
        with redirect_stdout(buf):
            rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                          "touch-look", "--label", label, "--drag-ticks", "20", "--drag-hold",
                          "5"], adb=f.adb())
        verbs = f.get()["game"].get("verbs", [])
        ok(rc == 0, "touch-look Invert %s Mirror %s ran (%d): %s" % (inv, mir, rc, buf.getvalue()))
        ok(verbs == ["drag look look:1,0 20 5", "drag look look:-1,0 20 5",
                     "drag look look:0,1 20 5", "drag look look:0,-1 20 5"],
           "touch-look's drags in order: %s" % verbs)
        ok("each stick as expected" in buf.getvalue(), "touch-look's summary: %s" % buf.getvalue())
        with open(os.path.join(out, label, "touch-look.txt")) as fh:
            rows = fh.read().splitlines()
        ok(len(rows) == 5 and rows[0].startswith("way\t") and
           all(r.endswith("\tok") for r in rows[1:]), "touch-look.txt: %s" % rows)
        right = rows[1].split("\t")
        want_x = 0 if ("x" in inv) != mir else 255
        ok(right[0] == "right" and right[1] == "pushed 255,128" and
           right[2] == "given %d,128" % want_x, "the right drag's row: %s" % right)
    # the stick not turned by Invert: WRONG, failed
    f = Fake(root, {"game": game(invert="x", broken=True),
                    "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "touch-look", "--label", "touch-broken"], adb=f.adb())
    ok(rc == 1 and "not as expected for right, left" in buf.getvalue(),
       "an unturned stick fails (%d): %s" % (rc, buf.getvalue()))
    # no touch taken: nothing sent
    f = Fake(root, {"game": game(touch="fingers:0 remote:0 shown:0 acts:0 editor:0 holds:none"),
                    "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "touch-look", "--label", "touch-off"], adb=f.adb())
    ok(rc == 1 and "take no touch" in buf.getvalue() and
       not [v for v in f.get()["game"].get("verbs", []) if v.startswith("drag")],
       "touch-look with no touch taken: no drag (%d): %s" % (rc, buf.getvalue()))
    ok(pr.main(["--device", "10.0.0.5:5555", "run", "touch-look", "--label", "x",
                "--drag-ticks", "0"], adb=f.adb()) == 2, "--drag-ticks 0 refused")
    # stick_read and stick_expect alone
    r = pr.stick_read("camera stick 0,128 (pushed 255,128, live, Invert x, Mirror off, read 42); "
                      "touch holds look+r2; finger 1 moved at look:1,0 (2600,869 px)")
    ok(r == {"given": (0, 128), "pushed": (255, 128), "source": "live", "invert": "x",
             "mirror": False, "reads": 42, "holds": "look+r2"}, "stick_read: %s" % r)
    ok(pr.stick_read("finger 1 down") is None, "no stick words: None")
    ok(pr.stick_expect((255, 0), "x+y", True) == (255, 255), "x twice turned back, y once")
    ok(pr.stick_expect((0, 128), "x+y", False) == (255, 128), "the centre stays the centre")


SF_TEXT = """Display 4619827259835644672 (active) HWC layers:
-------------------------------------------------------------------------------------------
 Layer name
           Z |  Window Type |  Comp Type |  Transform |   Disp Frame (LTRB) |  Source Crop
-------------------------------------------------------------------------------------------
 SurfaceView[com.defnf.icopc/com.defnf.icopc.IcoActivity]#0
  rel      0 |            1 |     DEVICE |          0 |    0    0 1440 3040 |    0.0    0.0
-------------------------------------------------------------------------------------------
 ScreenDecorOverlay#0
  rel      0 |         2024 |     CLIENT |          0 |    0    0 1440  130 |    0.0    0.0
-------------------------------------------------------------------------------------------

Other text
"""


def case_platform(root):
    """--env (the start's switch file) and the compositor's dump
    (sf_layers, sf_words, the surfaceflinger command)"""
    rows = pr.sf_layers(SF_TEXT)
    ok(rows == [("SurfaceView[com.defnf.icopc/com.defnf.icopc.IcoActivity]#0", "DEVICE"),
                ("ScreenDecorOverlay#0", "CLIENT")], "sf: the HWC table read (%r)" % rows)
    words = pr.sf_words(rows)
    ok("IcoActivity]#0 DEVICE" in words and "(CLIENT): ScreenDecorOverlay#0" in words and
       "2 layers in all" in words, "sf: the words (%s)" % words)
    ok(pr.sf_words([]).startswith("no hardware composer layer table"), "sf: no table")
    f = Fake(root, {"sf": SF_TEXT, "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    out = os.path.join(f.dir, "runs")
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "surfaceflinger", "--label",
                      "sf1"], adb=f.adb())
    text = buf.getvalue()
    ok(rc == 0 and "SurfaceFlinger now: the game's layers: SurfaceView" in text and
       f.get().get("sf_reads") == 1, "sf: the command (%s)" % text.strip())
    with open(os.path.join(out, "sf1", pr.SF_FILE)) as fh:
        kept = fh.read()
    ok(kept.startswith("==== now (") and "ScreenDecorOverlay#0" in kept, "sf: the dump kept")
    # --env: refused before the phone is touched; written before a start
    f2 = Fake(root, {})
    for bad in ("PATH=/x", "ICO_VK_A=1 2", "ICO_VK_A", "ico_vk_a=1"):
        with redirect_stdout(io.StringIO()):
            with redirect_stderr(io.StringIO()):
                rc = pr.main(["--device", "10.0.0.5:5555", "run", "first-room-bench", "--label", "e",
                              "--env", bad], adb=f2.adb())
        ok(rc == 2 and not f2.get().get("calls"), "--env %s refused before adb" % bad)
    ph = f.phone()
    ph.env_lines = ["ICO_VK_PREROTATE=0", "ICO_VK_SWAP_USAGE=attach"]
    ph.put_env()
    ok(f.get()["files"].get("remote/env.txt") == "ICO_VK_PREROTATE=0\nICO_VK_SWAP_USAGE=attach\n",
       "--env: the switch file written (%r)" % f.get()["files"].get("remote/env.txt"))
    ph.env_lines = []
    ph.put_env()
    ok("remote/env.txt" not in f.get()["files"] and
       any(c.endswith("/remote/env.txt") for c in f.get().get("removed", [])),
       "--env: none, the file removed")


def case_restart(root):
    """the app restarting itself (graphics-api on Android): its process gone
    for a moment, the old run's status still there, then the new run's"""
    f = Fake(root, {"status": [status(1, run="r1"), status(2, run="r1"),
                               status(1, run="r2", main_tick=0), status(2, run="r2")],
                    "pidof": ["4242", "", "", "5151"]})
    st = f.phone().follow_restart("r1", 10)
    ok(st is not None and st.get("run") == "r2" and pr.num(st, "main_tick") > 0,
       "the new run followed: %s" % pr.brief(st))
    f.put({"status": [status(1, run="r1")], "pidof": ["4242"]})
    raises(lambda: f.phone().follow_restart("r1", 0.2), "timeout", "no new run")
    # a failure while the game still boots: stopped, never sent a quit
    f.put({"status": [status(1, main_tick=0, stage_no=0)], "pidof": ["4242"]})
    words = pr.stop_after_failure(f.phone())
    ok("still in its boot" in words and not f.get().get("sent"), "no quit in the boot: %s" % words)
    # keep is sent once the status says the countdown exists, once
    f.put({"status": [status(1, trial="waiting-title"), status(2, trial="opening"),
                      status(3, trial="waiting-button"), status(4, trial="waiting-button"),
                      status(5, trial="waiting-button", cmd_seen=1, cmd_last=1,
                             cmd_last_state="done", cmd_last_result="kept opengles")],
           "pidof": ["4242"]})
    st = pr.es_answer(f.phone(hung_after=60), "keep", 10)
    sent = f.get().get("sent", [])
    ok(len(sent) == 1 and sent[0]["line"].endswith("graphics-api keep") and
       st.get("cmd_last_result") == "kept opengles",
       "keep sent once, after trial=waiting-button: %s" % sent)
    # es-switch waits for the boot's first stage before its title command
    src = open(pr.__file__).read()
    plan = src.split("def plan_es_switch", 1)[-1].split("\ndef ", 1)[0]
    ok(plan.find("ph.wait(") >= 0 and plan.find("ph.wait(") < plan.find('["title"]'),
       "es-switch waits for the title by the status before its title command")


def case_verbs(root):
    """the tool's verbs are the game's (port/platform/remote_cmd.c k_verbs), each
    with a row in docs/port/ANDROID_REMOTE.md's commands; cmd refuses another
    before adb is called"""
    top = os.path.dirname(os.path.dirname(HERE))
    with open(os.path.join(top, "port", "platform", "remote_cmd.c")) as fh:
        src = fh.read()
    m = re.search(r"k_verbs\[ICO_RV_COUNT\] = \{(.*?)\};", src, re.S)
    verbs = re.findall(r'"([^"]+)"', m.group(1)) if m else []
    ok(verbs[:1] == ["?"] and sorted(verbs[1:]) == sorted(pr.REMOTE_VERBS),
       "REMOTE_VERBS are remote_cmd.c's: %s" % sorted(set(verbs[1:]) ^ set(pr.REMOTE_VERBS)))
    with open(os.path.join(top, "docs", "port", "ANDROID_REMOTE.md")) as fh:
        doc = fh.read()
    table = doc.split("\n## The commands\n", 1)[-1].split("\n## ", 1)[0]
    for v in pr.REMOTE_VERBS:
        ok("| `%s" % v in table or " / `%s" % v in table, "the doc's commands name %s" % v)
    f = Fake(root, {"connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    ok(pr.main(["--device", "10.0.0.5:5555", "cmd", "jump"], adb=f.adb()) == 2 and
       not f.get().get("calls"), "cmd jump refused before adb")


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
        case_thermal_gate(root)
        case_worst(root)
        case_settings(root)
        case_sequence(root)
        case_release(root)
        case_touch_look(root)
        case_restart(root)
        case_verbs(root)
        case_platform(root)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print("phone_run_test: %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
