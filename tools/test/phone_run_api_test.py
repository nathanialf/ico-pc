#!/usr/bin/env python3
"""phone_run_api_test.py: tools/phone_run.py's --expect-api against the fake
adb of phone_run_test.py (no phone, no game; docs/port/ANDROID_REMOTE.md).

The cases:
  - new-game-through on OpenGL ES end to end (the start's log naming
    opengles, --expect-api opengles): every step of the plan as on Vulkan,
    run-manifest.txt's api= and api_expected= beside the cool-down gate's
    figures, kept by the gate's last write at the end;
  - --expect-api vulkan on an OpenGL ES start: the run fails at the start
    (kind api) with no command sent and nothing measured, the API written
    into run-manifest.txt all the same;
  - no --expect-api and no API line in the log: api=not named;
  - an automatic fallback's line after the chosen one: the last start line
    counts; a menu switch's line ("applied from the menu") is not a start
    line;
  - a plan with no start of its own (frame-file-bench without --restart):
    the API checked before its bench-file, a wrong one fails with no bench
    command sent, the right one goes on;
  - --expect-api with no line in the log fails after API_WAIT_TICKS reads
    (3 in the test), without it one read;
  - --expect-api takes vulkan or opengles alone.
"""
import io
import os
import shutil
import sys
import tempfile
from contextlib import redirect_stderr, redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import phone_run as pr  # noqa: E402
import phone_run_test as prt  # noqa: E402

fails = []


def ok(cond, what):
    if not cond:
        fails.append(what)
        print("FAIL: " + what)


ES_START = ("window: OpenGL ES window: the ES profile 3.2 asked of SDL's android driver (EGL)\n"
            "window: Graphics API opengles (chosen in the settings or the config file)\n")
VK_START = "window: Graphics API vulkan (chosen in the settings or the config file)\n"
SCENES = [[41, "scene", 0, 0, "11.2", "70.1"], [42, "scene", 0, 0, "10.5", "88.0"],
          [3, "scene", 0, 1, "13.0", "55.0"], [3, "play", 1, 1, "12.5", "56.0"]]


def state(log, **game):
    return {"game": prt.game(scenes=SCENES, held_after=[0], opening=prt.OPENING, **game),
            "files": {"logs/ico-pc.log": log, "logs/bench-1.csv": prt.TITLE_CSV,
                      "remote/status.txt": "seq=1\nend=1\n"},
            "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"}


def run(f, out, args):
    buf = io.StringIO()
    with redirect_stdout(buf), redirect_stderr(io.StringIO()):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run"] + args,
                     adb=f.adb())
    return rc, buf.getvalue()


def manifest(out, label):
    path = os.path.join(out, label, pr.RUN_MANIFEST)
    m = {}
    if os.path.isfile(path):
        with open(path) as fh:
            for line in fh:
                k, _, v = line.rstrip("\n").partition("=")
                m[k] = v
    return m


def case_es_through(root):
    f = prt.Fake(root, state(ES_START))
    out = os.path.join(f.dir, "runs")
    rc, text = run(f, out, ["new-game-through", "--label", "es1", "--walk", "0", "--pauses", "1",
                            "--paused-blocks", "0", "--play-seconds", "0", "--no-cool",
                            "--expect-api", "opengles"])
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs == ["new-game", "pause", "bench-run"],
       "new-game-through on OpenGL ES: the plan's commands as on Vulkan (%d): %s; %s"
       % (rc, verbs, text[-400:]))
    m = manifest(out, "es1")
    ok(m.get("api") == "opengles" and m.get("api_expected") == "opengles" and
       m.get("plan") == "new-game-through" and m.get("cool_gate", "").startswith("skipped") and
       m.get("thermal_end", "").find("not recorded") < 0 and m.get("end") == "1",
       "run-manifest.txt: the API beside the gate's figures, kept at the end: %s" % m)
    ok("Graphics API opengles (as --expect-api asked)" in text,
       "the API said in the run's lines: %r" % text[:600])


def case_wrong_api(root):
    f = prt.Fake(root, state(ES_START))
    out = os.path.join(f.dir, "runs")
    rc, text = run(f, out, ["new-game-through", "--label", "es2", "--no-cool",
                            "--expect-api", "vulkan"])
    st = f.get()
    ok(rc == 1 and "FAILED (api): the start's Graphics API is opengles, not vulkan "
       "(--expect-api): nothing measured" in text,
       "--expect-api vulkan on an OpenGL ES start fails at the start (%d): %r" % (rc, text[-500:]))
    ok(st["game"].get("verbs") == ["quit"] and
       [x["line"].split()[1] for x in st.get("sent", [])] == ["quit"],
       "nothing sent before the failure but the failure's quit: %s" % st["game"].get("verbs"))
    m = manifest(out, "es2")
    ok(m.get("api") == "opengles" and m.get("api_expected") == "vulkan" and
       m.get("plan") == "new-game-through",
       "run-manifest.txt names the API of a failed run too: %s" % m)


def api_read(root, log, expect=None):
    """Phone.api_check alone over a fake whose log is log: (the error or
    None, the manifest, the log's reads)"""
    f = prt.Fake(root, state(log))
    ph = f.phone()
    ph.run_dest = os.path.join(f.dir, "runs", "one")
    ph.expect_api = expect
    err = None
    try:
        ph.api_check()
    except pr.PhoneError as e:
        err = e
    reads = [c for c in f.get().get("calls", []) if c[:1] == ["shell"] and
             "Graphics API" in c[1]]
    return err, manifest(os.path.dirname(ph.run_dest), "one"), len(reads)


def case_not_named(root):
    err, m, reads = api_read(root, "log\n")
    ok(err is None and m.get("api") == "not named" and
       m.get("api_expected") == "any (no --expect-api)" and reads == 1,
       "no --expect-api, no API line: one read, the manifest says so: %s %s %d" % (err, m, reads))
    # with --expect-api: API_WAIT_TICKS reads (3 here), then failed
    keep = pr.API_WAIT_TICKS
    pr.API_WAIT_TICKS = 3
    try:
        err, m, reads = api_read(root, "log\n", "vulkan")
    finally:
        pr.API_WAIT_TICKS = keep
    ok(err is not None and err.kind == "api" and "not named in its log" in err.msg and
       reads == 3 and m.get("api") == "not named" and m.get("api_expected") == "vulkan",
       "--expect-api with no API line: every read, then failed: %s %s %d" % (err, m, reads))


def case_fallback(root):
    log = (VK_START + "ico_pc: no vulkan device; using opengles\n"
           "window: Graphics API opengles (automatic, after vulkan)\n"
           "window: Graphics API vulkan applied from the menu (was opengles), 2.0 s\n")
    err, m, reads = api_read(root, log, "opengles")
    ok(err is None and m.get("api") == "opengles",
       "the fallback's start line counts, a menu switch's does not: %s %s" % (err, m))


def case_no_start(root):
    frame = os.path.join(root, "f1.rddump")
    with open(frame, "wb") as fh:
        fh.write(b"RDDUMP" + bytes(64))
    # the running app's log names vulkan: checked before bench-file
    f = prt.Fake(root, state(VK_START))
    out = os.path.join(f.dir, "runs")
    rc, text = run(f, out, ["frame-file-bench", "--label", "ff1", "--frame", frame,
                            "--expect-api", "opengles"])
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 1 and "the start's Graphics API is vulkan, not opengles" in text and
       not any(v.startswith("bench") for v in verbs),
       "a plan with no start: the API checked before its bench-file (%d): %s %r"
       % (rc, verbs, text[-300:]))
    ok(manifest(out, "ff1").get("api") == "vulkan", "its manifest: %s" % manifest(out, "ff1"))
    # the same plan on the API asked: the bench-file sent
    f = prt.Fake(root, state(VK_START, header="frame,kind\n",
                             frames={"f1.rddump": {"rows": "1,0\n", "holds": "1 list"}}))
    rc, text = run(f, out, ["frame-file-bench", "--label", "ff3", "--frame", frame,
                            "--expect-api", "vulkan"])
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0 and verbs[:1] == ["bench-file room3 f1.rddump"],
       "the API asked: the bench goes on (%d): %s %r" % (rc, verbs, text[-300:]))


def case_choices(root):
    with redirect_stderr(io.StringIO()):
        try:
            rc = pr.main(["run", "new-game-through", "--label", "x", "--expect-api", "metal"],
                         adb=["false"])
        except SystemExit as e:
            rc = e.code
    ok(rc == 2, "--expect-api metal refused (%s)" % rc)


def main():
    root = tempfile.mkdtemp(prefix="phone_run_api_test-", dir=os.getcwd())
    try:
        case_es_through(root)
        case_wrong_api(root)
        case_not_named(root)
        case_fallback(root)
        case_no_start(root)
        case_choices(root)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print("phone_run_api_test: %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
