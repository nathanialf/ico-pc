#!/usr/bin/env python3
"""phone_blind_test.py: the blind test's host side (docs/port/PICTURE_GATE.md,
"The blind test"; no phone, no game):
  - tools/phone_run.py run blind-ab against phone_run_test.py's fake adb:
    blind-ab NAME SECONDS+60 sent, the status recorded for --seconds,
    blind-ab stop, ico-pc.log pulled, the game's summary in the run's line;
    no --blind refused;
  - tools/phone_report.py blind over made-up logs in the game's line forms
    (read from port/platform/window_blind.c's format strings, so a change to
    them breaks this test): a test the owner spotted (hits above chance), one
    he did not (inputs at moments unrelated to the flips), one too short; the
    game's summary compared (a differing one said); the binomial tail by
    hand; a log without a test refused.
Run time: about 1 s (a few fake adb calls)."""
import io
import json
import os
import random
import re
import shutil
import sys
import tempfile
from contextlib import redirect_stderr, redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import phone_report as rp  # noqa: E402
import phone_run as pr  # noqa: E402
import phone_run_test as prt  # noqa: E402  (its fake adb)

fails = []


def ok(cond, what):
    if not cond:
        fails.append(what)
        print("FAIL: " + what)


def c_formats():
    """window_blind.c's blind line formats, keyed by their first word"""
    with open(os.path.join(TOP, "port", "platform", "window_blind.c")) as fh:
        src = fh.read()
    # adjacent literals joined, then each "window: remote: blind: ..." format
    joined = re.sub(r'"\s*\n\s*"', "", src)
    out = {}
    for m in re.finditer(r'"window: remote: blind: ([a-z]+)([^"]*)\\n"', joined):
        out[m.group(1)] = "window: remote: blind: " + m.group(1) + m.group(2)
    return out


def c_line(fmt, *vals):
    """a C format filled by Python (its %llu and %u read as %d)"""
    return fmt.replace("%llu", "%d").replace("%u", "%d") % vals


FMT = c_formats()


# blind_ab.c ico_blind_summary's words (case_formats checks them against the source)
SUMMARY_FMT = ("row %s, %.1f s, %u flips, %u taps, %u hits, %u false alarms, %u repeats; "
               "hit rate %.3f, chance %.3f; seed %llu")


def make_log(flips, taps, seed=99, row="glowhold", stop=True, summary_tweak=0):
    """a log of the game's lines: flips at the given seconds, inputs (taps)
    at the given seconds classified as the game does; the summary"""
    lines = ["ico_pc: other lines", c_line(FMT["begins"], row, "the glow's chain redrawn",
                                           "held", seed, "A", 4.0, 8.0, 300, 100, 50)]
    events = sorted([(t, "flip") for t in flips] + [(t, "seen") for t in taps])
    n, last, hit_done = 0, None, False
    hits = fa = rep = 0
    present = 100
    for t, kind in events:
        present += int(t * 45)
        if kind == "flip":
            n += 1
            last, hit_done = t, False
            lines.append(c_line(FMT["flip"], n, present, "B" if n % 2 else "A", 60 + int(t * 30),
                                t))
        else:
            since = t - last if last is not None else -1
            after = "%.3f s after flip %d" % (since, n) if since >= 0 else "before the first flip"
            if 0 <= since <= 1.5 and not hit_done:
                word, hit_done = "a hit", True
                hits += 1
            elif 0 <= since <= 1.5:
                word = "a repeat (not counted)"
                rep += 1
            else:
                word = "a false alarm"
                fa += 1
            lines.append(c_line(FMT["seen"], present, 60 + int(t * 30), t, after, word))
    length = (max(flips + taps) if flips or taps else 0) + 3.0
    covered = sum(min(1.5, length - f) for f in flips)
    taps_n = hits + fa
    if stop:
        lines.append(c_line(FMT["summary"],
                            c_line(SUMMARY_FMT, row, length, n + summary_tweak, taps_n, hits,
                                   fa, rep, hits / taps_n if taps_n else 0.0, covered / length,
                                   seed),
                            "ended by the stop command"))
    return "\n".join(lines) + "\n"


def flips_every(n, rnd):
    t, out = 0.0, []
    for _ in range(n):
        t += rnd.uniform(4.0, 8.0)
        out.append(round(t, 3))
    return out


def report(path, json_out=False):
    buf, err = io.StringIO(), io.StringIO()
    with redirect_stdout(buf), redirect_stderr(err):
        rc = rp.main((["--json"] if json_out else []) + ["blind", path])
    return rc, buf.getvalue(), err.getvalue()


def case_formats():
    ok(set(FMT) >= {"begins", "flip", "seen", "summary"},
       "window_blind.c's line formats found: %s" % sorted(FMT))
    with open(os.path.join(TOP, "port", "platform", "blind_ab.c")) as fh:
        src = re.sub(r'"\s*\n\s*"', "", fh.read())
    ok('"' + SUMMARY_FMT + '"' in src, "blind_ab.c's summary words are the test's")


def case_report(root):
    rnd = random.Random(7)
    # spotted: a tap 0.4 to 1.2 s after 30 of 40 flips, a repeat, two false alarms
    flips = flips_every(40, rnd)
    taps = [f + rnd.uniform(0.4, 1.2) for f in flips[:30]] + [flips[3] + 1.4, flips[5] + 3.0,
                                                               flips[9] + 2.5]
    path = os.path.join(root, "spotted.log")
    with open(path, "w") as f:
        f.write(make_log(flips, taps))
    rc, out, err = report(path)
    ok(rc == 0 and "blind: verdict: spotted" in out, "spotted: %d %s %s" % (rc, out, err))
    ok("40 flips, 32 taps: 30 hits, 2 false alarms (1 repeats not counted)" in out,
       "spotted: the counts: %s" % out)
    ok("the game's summary agrees" in out, "spotted: the summary agrees: %s" % out)
    rc, out, _ = report(path, json_out=True)
    d = json.loads(out)
    ok(d["p"] < 1e-6 and d["verdict"] == "spotted" and d["n_flips"] == 40,
       "spotted: the data (p %.3g)" % d["p"])
    # not spotted: ten inputs at moments unrelated to the flips: those that fall
    # in a window by chance, no more than chance gives
    flips = flips_every(42, rnd)
    taps = [13.0, 41.0, 77.7, 102.2, 133.3, 160.1, 188.8, 210.0, 230.4, 251.9]
    path = os.path.join(root, "unseen.log")
    with open(path, "w") as f:
        f.write(make_log(flips, taps))
    rc, out, _ = report(path, json_out=True)
    d = json.loads(out)
    ok(rc == 0 and d["verdict"] == "not spotted" and d["taps"] == 10 and d["p"] >= 0.05,
       "not spotted: %s, p %.3f, %d hits of %d" % (d["verdict"], d["p"], d["hits"], d["taps"]))
    ok(abs(d["chance"] - d["summary"]["chance"]) < 0.0015 and d["agrees"],
       "not spotted: the chance as the game's (%.4f, %.4f)" % (d["chance"],
                                                              d["summary"]["chance"]))
    # too short: ten flips, nothing tapped
    path = os.path.join(root, "short.log")
    with open(path, "w") as f:
        f.write(make_log(flips_every(10, rnd), []))
    rc, out, _ = report(path)
    ok(rc == 0 and "blind: verdict: too short" in out, "too short: %s" % out)
    # the game's summary differing from the lines; no summary (not stopped)
    path = os.path.join(root, "differs.log")
    with open(path, "w") as f:
        f.write(make_log(flips_every(40, rnd), [3.0], summary_tweak=1))
    rc, out, _ = report(path)
    ok("the game's summary DIFFERS" in out, "a differing summary said: %s" % out)
    path = os.path.join(root, "open.log")
    with open(path, "w") as f:
        f.write(make_log(flips_every(40, rnd), [3.0], stop=False))
    rc, out, _ = report(path)
    ok(rc == 0 and "no summary line" in out, "no summary said: %s" % out)
    # two tests in one log: the last read
    path = os.path.join(root, "two.log")
    with open(path, "w") as f:
        f.write(make_log(flips_every(5, rnd), [], seed=1) +
                make_log(flips_every(40, rnd), [], seed=2))
    rc, out, _ = report(path, json_out=True)
    ok(json.loads(out)["seed"] == 2, "the last test of a log read")
    # a log without one
    path = os.path.join(root, "none.log")
    with open(path, "w") as f:
        f.write("ico_pc: nothing\n")
    rc, out, err = report(path)
    ok(rc == 1 and "no blind test" in err, "a log without a test refused: %d %s" % (rc, err))
    # the binomial tail by hand
    ok(abs(rp.binom_tail(3, 3, 0.25) - 0.015625) < 1e-12, "P(3 of 3 | 0.25) = 1/64")
    ok(abs(rp.binom_tail(2, 10, 0.25) - (1 - 0.75 ** 10 - 10 * 0.25 * 0.75 ** 9)) < 1e-12,
       "P(2 or more of 10 | 0.25)")
    ok(rp.binom_tail(0, 5, 0.3) == 1.0 and rp.binom_tail(1, 5, 0.0) == 0.0, "the tail's ends")


def case_plan(root):
    fake_src = prt.FAKE
    hook = '''    g["last"], g["state"], g["result"] = cid, "done", "ok " + verb\n'''
    ok(hook in fake_src, "phone_run_test.py's fake takes a command where this test hooks it")
    log = make_log(flips_every(40, random.Random(3)), [5.0])
    summary = log.strip().splitlines()[-1].split("summary: ", 1)[1].split("; ended")[0]
    results = {"blind-ab glowhold": "blind test of glowhold begun (seed 99, its own end after "
                                    "62 s)", "blind-ab stop": summary}
    f = prt.Fake(root, {"game": prt.game(control=1), "files": {"logs/ico-pc.log": log},
                        "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    with open(f.script, "w") as fh:
        fh.write(fake_src.replace(hook, hook + '''    w2 = " ".join([verb] + rest[:1])
    if w2 in g.get("results", {}):
        g["result"] = g["results"][w2]
'''))
    st = f.get()
    st["game"]["results"] = results
    f.put(st)
    out = os.path.join(root, "runs")
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "blind-ab", "--label", "bl1", "--blind", "glowhold", "--seconds", "2"],
                     adb=f.adb())
    text = buf.getvalue()
    verbs = f.get()["game"].get("verbs", [])
    ok(rc == 0, "blind-ab ran (%d): %s" % (rc, text))
    ok(verbs == ["blind-ab glowhold 62", "blind-ab stop"], "the commands: %s" % verbs)
    ok(summary in text and "blind test of glowhold begun" in text,
       "the run's line carries the start and the summary: %s" % text)
    ok(os.path.isfile(os.path.join(out, "bl1", "ico-pc.log")) and
       os.path.isfile(os.path.join(out, "bl1", "scenes.csv")), "the log and scenes.csv kept")
    rc, rtext, _ = report(os.path.join(out, "bl1"))
    ok(rc == 0 and "blind: verdict: too short" not in rtext and "verdict:" in rtext,
       "the report reads the pulled run: %s" % rtext)
    # no --blind: refused, nothing sent
    f.put({"game": prt.game(), "connect_10.0.0.5:5555": "connected to 10.0.0.5:5555"})
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = pr.main(["--device", "10.0.0.5:5555", "--out", out, "--tick", "0.01", "run",
                      "blind-ab", "--label", "bl2"], adb=f.adb())
    ok(rc == 2 and "--blind NAME" in buf.getvalue() and not f.get()["game"].get("verbs"),
       "no --blind refused before anything is sent (%d): %s" % (rc, buf.getvalue()))
    ok("blind-ab" in pr.REMOTE_VERBS, "blind-ab is a remote verb")


def main():
    root = tempfile.mkdtemp(prefix="phone_blind_test-", dir=os.getcwd())
    try:
        case_formats()
        case_report(root)
        case_plan(root)
    finally:
        shutil.rmtree(root, ignore_errors=True)
    print("phone_blind_test: %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
