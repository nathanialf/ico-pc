#!/usr/bin/env python3
"""phone_shots.py: screenshots of the test phone's title menu, each scored
against a reference picture (docs/port/ANDROID_REMOTE.md, "Screenshots of
the title").

  phone_shots.py run --label LABEL --ref PNG [--count N] [--every S]
                 [--env NAME=VALUE]... [--no-start] [--screen 12]
                 [--expect-api vulkan|opengles] [--settle 10]
                 [--load-state [--state-wait 20]]
  phone_shots.py score --ref PNG PNG...

run: a fresh start of the app with phone_run.py's own start (its stale
commands removed, --env's switches written for the start, skip-opening),
the title helper sent, then the status waited for until its screen is
--screen (12: the title menu); then the run's log read for its Graphics
API (the last "window: Graphics API NAME" line; the status file names
none) and, on OpenGL ES, the VU record's path (the pre-pass self-test
line's "record stores|targets ..." part, else the "rd: VU record:" line):
with --expect-api the run fails here, before any shot, when the API is
not the one asked (or the log names none), naming what it found; then
--count screenshots (adb exec-out
screencap -p), one every --every seconds counted from the first, each into
<out>/<label>/shot-<n>.png, the status's screen read beside each; then the
app's log pulled into <out>/<label>/ico-pc.log.  Every shot is scored
against --ref (a picture of the same title menu that is right, the Vulkan
run's on the same phone): both scaled to 380x180 (bilinear), a pixel
counted where any of its red, green and blue values is more than 40 levels
apart, the score the counted pixels' fraction; a score above --streak-at
(0.10; a clean title scores near 0.003, a title with the streaks 0.3 and
more) is "streaks".  One line a shot, then the summary line last, which
counts the title's pictures only (a shot whose screen is 12 or 13, the
title menu and its options, taken --settle seconds (10) or more after the
tool first saw that screen in the status; any shot of the score command)
and gives the settling shots' and the other screens' scores apart (the
title fades in from black, its menu rows first and the logo glowing in
after them: rc13's first three shots, at 0, 3.5 and 7 s, scored 0.99,
0.1-0.66 and 0.92 against a settled title on every API, the fourth at
10.5 s the settled title):
  phone_shots: LABEL: streaks in K of N title pictures (scores ...;
  settling, the first S s of a title screen: none | SCORE ...; other
  screens: none | screen S SCORE ...); API NAME[, record ...]; the
  reference REF
With --load-state, after the shots: the title's last "window: where: stage"
line kept, F9 pressed (adb input keyevent 139: the state of the quick slot
loaded), the log waited for a new "state: loaded slot" line (120 s at
most; none fails the run), Escape pressed (keyevent 111), --state-wait
seconds (20) sampled there, and the last "window: where: stage" line
written after the load kept; the log is pulled after that, and the summary
line gets both: "; title: <where line>; loaded state: <where line>" (each
"none" when the log has no such line).
score: the same scoring of PNG files already taken, no phone.

Exits 0 when every shot was taken and scored, 1 when the run failed (the
reason named), 2 for a bad call.  Needs Pillow (PIL) for the scoring; the
phone part is phone_run.py's.
"""
import argparse
import os
import re
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import phone_run  # noqa: E402  (beside this file; python3 -I leaves it off the path)

SIZE = (380, 180)
LEVELS = 40
# the status's screens of the title (its menu, its options)
TITLE_SCREENS = ("12", "13")
APIS = ("vulkan", "opengles")
R_API = re.compile(r"^window: Graphics API (\w+)", re.M)
R_PREPASS = re.compile(r"^rd: VU pre-pass: (?:on|off) \(self-test.*?, (record [a-z]+(?:, the [a-z ,]+ "
                       r"failed the self-test)?)\s*$", re.M)
R_RECORD = re.compile(r"^rd: VU record: ([^(;\n]*)", re.M)
WHERE = "window: where: stage"
# the log's 10 s title blocks: pictures, keep frames, triangles and draws a
# picture, the GPU's span a picture
R_TITLE = re.compile(r"^window: compare: stage 1 title [^:]*: (\d+) pictures \((\d+) keep frames\); "
                     r"a picture ([\d.]+)k triangles, (\d+) draws[^;]*; GPU ms a picture: "
                     r"span ([\d.]+)", re.M)
LOADED = "state: loaded slot"
REFUSED = "state: refused load"
# adb input keyevent codes: F9 (load the quick slot's state), Escape
KEY_F9 = 139
KEY_ESCAPE = 111


def score(ref_path, shot_path):
    """the fraction of pixels more than LEVELS apart in any of R, G and B,
    both pictures scaled to SIZE"""
    from PIL import Image, ImageChops
    a = Image.open(ref_path).convert("RGB").resize(SIZE, Image.BILINEAR)
    b = Image.open(shot_path).convert("RGB").resize(SIZE, Image.BILINEAR)
    d = ImageChops.difference(a, b).split()
    m = ImageChops.lighter(ImageChops.lighter(d[0], d[1]), d[2])
    over = m.point(lambda v: 255 if v > LEVELS else 0).histogram()[255]
    return over / float(SIZE[0] * SIZE[1])


def verdict(s, at):
    return "streaks" if s > at else "clean"


def screencap(ph, path):
    cmd = ph.adb + (["-s", ph.serial] if ph.serial else []) + ["exec-out", "screencap", "-p"]
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=60)
    except subprocess.TimeoutExpired:
        raise phone_run.PhoneError("timeout", "screencap gave no picture in 60 s")
    if r.returncode != 0 or not r.stdout.startswith(b"\x89PNG"):
        raise phone_run.PhoneError("failed", "screencap: %s"
                                   % (r.stderr.decode(errors="replace").strip() or "not a PNG"))
    with open(path, "wb") as f:
        f.write(r.stdout)


def api_of(text):
    """the last "window: Graphics API NAME" line's NAME, None without one"""
    names = R_API.findall(text or "")
    return names[-1] if names else None


def record_of(text):
    """the VU record's path the log names: the pre-pass self-test line's
    "record ..." part, else the "rd: VU record:" line's words, None
    without either"""
    m = R_PREPASS.findall(text or "")
    if m:
        return m[-1]
    m = R_RECORD.findall(text or "")
    return "record: " + m[-1].strip() if m else None


def api_words(api, record):
    """the summary's API part"""
    if api is None:
        return ""
    return "; API %s%s" % (api, ", " + record if api == "opengles" and record else "")


def read_log_lines(ph):
    """the run's log lines the API check reads (grep on the phone)"""
    rc, out, err = ph.shell("grep -e 'window: Graphics API' -e 'rd: VU pre-pass: o' "
                            "-e 'rd: VU record: ' %s" % phone_run.LOG, timeout=60)
    return out if rc == 0 else ""


def check_api(want, text):
    """None when the log's API is want, else why not (the run fails)"""
    api = api_of(text)
    if api == want:
        return None
    return ("the run's Graphics API is %s, not %s (--expect-api)"
            % (api if api else "not named in its log (no \"window: Graphics API\" line)", want))


def run(args, adb=None):
    dest = os.path.join(args.out, args.label)
    os.makedirs(dest, exist_ok=True)
    ph = phone_run.Phone(adb or phone_run.find_adb(args.adb), args.device)
    ph.env_lines = list(args.env)
    ph.connect()
    if not args.no_start:
        ph.launch([["skip-opening"]], timeout=args.start_timeout)
        ph.wait(lambda s: s.get("stage") in ("opening", "title", "menu", "movie"),
                "the boot reaching the opening or the title", args.start_timeout)
        ph.cmd(["title"], timeout=args.start_timeout)
    ph.wait(lambda s: str(s.get("screen")) == args.screen,
            "the status's screen %s (the title menu)" % args.screen, args.start_timeout)
    # the screen's start as the tool saw it (at most one status read late)
    began = {args.screen: time.monotonic()}
    text = read_log_lines(ph)
    args.api, args.record = api_of(text), record_of(text)
    if args.expect_api:
        why = check_api(args.expect_api, text)
        if why:
            raise phone_run.PhoneError("failed", why)
    print("[phone_shots] at screen %s; %d shots, one every %.1f s; API %s%s"
          % (args.screen, args.count, args.every, args.api or "not named",
             ", " + args.record if args.record else ""), flush=True)
    t0 = time.monotonic()
    rows = []
    for n in range(1, args.count + 1):
        due = t0 + (n - 1) * args.every
        if getattr(args, "load_state", False) and \
                due - began[args.screen] > args.title_timeout - args.state_margin:
            # F9 is taken at the title only: the shots stop before it times out
            print("[phone_shots] shots stopped at %d of %d: shot %d would fall %.1f s into the "
                  "title, past --title-timeout %g less --state-margin %g"
                  % (n - 1, args.count, n, due - began[args.screen], args.title_timeout,
                     args.state_margin), flush=True)
            break
        left = due - time.monotonic()
        if left > 0:
            threading.Event().wait(left)
        st = ph.status() or {}
        scr = str(st.get("screen"))
        if rows and str(rows[-1][2]) != scr:
            began.pop(scr, None)  # left and entered again: a new start
        now = time.monotonic()
        since = now - began.setdefault(scr, now)
        path = os.path.join(dest, "shot-%d.png" % n)
        screencap(ph, path)
        s = score(args.ref, path)
        rows.append((n, now - t0, st.get("screen"), s, since))
        print("phone_shots: shot %d at %.1f s, screen %s (%.1f s into it): %.3f %s"
              % (n, rows[-1][1], st.get("screen"), since, s, verdict(s, args.streak_at)),
              flush=True)
    if getattr(args, "load_state", False):
        load_state(ph, args)
    rc, out, err = ph.run(["pull", phone_run.LOG, os.path.join(dest, "ico-pc.log")],
                          timeout=120)
    if rc != 0:
        print("[phone_shots] ico-pc.log not pulled: %s" % (err or out).strip(), flush=True)
    else:
        try:
            with open(os.path.join(dest, "ico-pc.log"), errors="replace") as f:
                args.phases = title_phases(f.read())
        except OSError:
            args.phases = None
    return rows


def title_phases(text):
    """the title's phases from the log's 10 s title blocks without keep
    frames: consecutive blocks with the same thousands of triangles a
    picture whose draws a picture stay within a twentieth of the phase's
    first are one phase (the title's camera shows more of the castle later:
    more triangles and draws a picture, more GPU time; a run may start in
    either, and a block of 31k triangles and 273 draws between them is a
    phase of its own, not the 34k one's), in the log's order; each (draws, k
    triangles, GPU span ms, blocks), the blocks' mean.  A phase is named by
    its draws and triangles: two runs compare only where those match"""
    blocks = [(int(m.group(4)), float(m.group(3)), float(m.group(5)))
              for m in R_TITLE.finditer(text or "") if m.group(2) == "0"]
    groups = []
    for b in blocks:
        if groups and b[1] == groups[-1][0][1] and \
                abs(b[0] - groups[-1][0][0]) <= groups[-1][0][0] / 20.0:
            groups[-1].append(b)
        else:
            groups.append([b])
    out = []
    for g in groups:
        n = len(g)
        out.append((round(sum(b[0] for b in g) / n), sum(b[1] for b in g) / n,
                    sum(b[2] for b in g) / n, n))
    return out


def phase_words(phases):
    """the summary's title phases part, "" without the log's title blocks"""
    if not phases:
        return ""
    return "; title phases (the log's 10 s title blocks, apart by triangles and draws a picture): " + "; ".join(
        "%d draws, %.0fk triangles: GPU %.1f ms (%d block%s)"
        % (p[0], p[1], p[2], p[3], "" if p[3] == 1 else "s") for p in phases)


def log_matches(ph, words):
    """the run's log lines that hold words, in order (grep -F on the phone)"""
    rc, out, err = ph.shell("grep -F -e '%s' %s" % (words, phone_run.LOG), timeout=60)
    return [l for l in out.splitlines() if words in l] if rc == 0 else []


def to_title(ph, args):
    """back to the title menu when the status's screen has left it (the
    title times out into the attract movie): Escape, then the screen waited for"""
    st = ph.status() or {}
    if str(st.get("screen")) in TITLE_SCREENS:
        return
    print("[phone_shots] the screen is %s, not the title: Escape pressed, screen %s waited for"
          % (st.get("screen"), args.screen), flush=True)
    ph.shell("input keyevent %d" % KEY_ESCAPE, timeout=30)
    ph.wait(lambda s: str(s.get("screen")) == args.screen,
            "the status's screen %s (the title menu) after Escape" % args.screen,
            args.start_timeout)


def load_state(ph, args):
    """F9 at the title, the load waited for, args.state_wait seconds on the
    pause menu when the state loaded paused, the helper's unpause, the status
    waited for in play, args.state_wait seconds there: the title's last
    where line and the loaded place's (paused, in play) into args.where.  A refused load is tried once more at the title, then the
    run fails naming the refusal."""
    title = log_matches(ph, WHERE)
    for attempt in (1, 2):
        to_title(ph, args)
        loads = len(log_matches(ph, LOADED))
        refusals = len(log_matches(ph, REFUSED))
        ph.shell("input keyevent %d" % KEY_F9, timeout=30)
        print("[phone_shots] F9 pressed at the title: waiting for a new \"%s\" line" % LOADED,
              flush=True)
        end = time.monotonic() + 120.0
        refused = None
        while len(log_matches(ph, LOADED)) <= loads:
            now = log_matches(ph, REFUSED)
            if len(now) > refusals:
                refused = now[-1]
                break
            if time.monotonic() > end:
                raise phone_run.PhoneError("timeout", "no \"%s\" line in 120 s after F9" % LOADED)
            threading.Event().wait(2.0)
        if refused is None:
            break
        if attempt == 2:
            raise phone_run.PhoneError("failed", "the load refused twice at the title: %s"
                                       % refused)
        print("[phone_shots] the load refused (%s): tried once more at the title" % refused,
              flush=True)
    # a state saved on the pause menu loads paused: sampled there, then the
    # helper's unpause and the status waited for in play, sampled again
    paused = None
    seen = len(title)
    if (ph.status() or {}).get("stage") == "pause":
        print("[phone_shots] state loaded on the pause menu: %.0f s there" % args.state_wait,
              flush=True)
        threading.Event().wait(args.state_wait)
        now = log_matches(ph, WHERE)
        paused = now[-1] if len(now) > seen else None
        seen = len(now)
        ph.cmd(["unpause"], timeout=60)
        ph.wait(lambda st: st.get("stage") == "play", "the status's stage play after unpause",
                args.start_timeout)
    print("[phone_shots] state loaded, in play: %.0f s there" % args.state_wait, flush=True)
    threading.Event().wait(args.state_wait)
    after = log_matches(ph, WHERE)
    args.where = (title[-1] if title else None, paused,
                  after[-1] if len(after) > seen else None)


def where_words(where):
    """the summary's where part (--load-state), "" without it: the title's,
    the loaded state's on its pause menu (when it loaded paused) and in play"""
    if not where:
        return ""
    return "; title: %s%s; loaded state in play: %s" % (
        where[0] or "none", "; loaded state paused: %s" % where[1] if where[1] else "",
        where[2] or "none")


def summary(label, rows, ref, at, api=None, record=None, settle=10.0):
    """the title's pictures counted (rows whose screen is a title screen
    taken settle seconds or more into it, or not known: the score command),
    the settling ones' and the other screens' scores apart; a row is (n,
    time, screen, score[, seconds into its screen])"""
    def into(r):
        return r[4] if len(r) > 4 and r[4] is not None else None
    on_title = [r for r in rows if str(r[2]) in TITLE_SCREENS or r[2] in ("", None)]
    settling = [r for r in on_title if into(r) is not None and into(r) < settle]
    title = [r for r in on_title if r not in settling]
    other = [r for r in rows if r not in on_title]
    k = sum(1 for r in title if r[3] > at)
    others = ("none" if not other
              else " ".join("screen %s %.3f" % (r[2], r[3]) for r in other))
    return ("phone_shots: %s: streaks in %d of %d title pictures (scores %s; settling, the first "
            "%g s of a title screen: %s; other screens: %s)%s; the reference %s"
            % (label, k, len(title), " ".join("%.3f" % r[3] for r in title) or "none", settle,
               " ".join("%.3f" % r[3] for r in settling) or "none", others,
               api_words(api, record), ref))


def main(argv, adb=None):
    ap = argparse.ArgumentParser(prog="phone_shots.py")
    ap.add_argument("--device", default=os.environ.get("ICO_PHONE", ""))
    ap.add_argument("--adb", default="")
    ap.add_argument("--out", default=os.environ.get("ICO_PHONE_OUT", "phone-runs"))
    ap.add_argument("--streak-at", type=float, default=0.10)
    ap.add_argument("--settle", type=float, default=10.0,
                    help="a title screen's first seconds, its fade-in: not counted")
    sub = ap.add_subparsers(dest="what")
    r = sub.add_parser("run")
    r.add_argument("--label", required=True)
    r.add_argument("--ref", required=True)
    r.add_argument("--count", type=int, default=12)
    r.add_argument("--every", type=float, default=3.0)
    r.add_argument("--screen", default="12")
    r.add_argument("--env", action="append", default=[], metavar="NAME=VALUE")
    r.add_argument("--no-start", action="store_true")
    r.add_argument("--start-timeout", type=float, default=600.0)
    r.add_argument("--expect-api", choices=APIS, default=None)
    r.add_argument("--load-state", action="store_true",
                   help="after the shots: F9 at the title, the load waited for, --state-wait s paused "
                        "(a state saved paused) and in play")
    r.add_argument("--state-wait", type=float, default=20.0)
    r.add_argument("--title-timeout", type=float, default=22.0,
                   help="with --load-state: seconds from the title's start to its attract movie")
    r.add_argument("--state-margin", type=float, default=5.0,
                   help="with --load-state: no shot this close to --title-timeout")
    s = sub.add_parser("score")
    s.add_argument("--ref", required=True)
    s.add_argument("shots", nargs="+")
    args = ap.parse_args(argv)
    if args.what is None:
        ap.print_usage(sys.stderr)
        return 2
    try:
        import PIL  # noqa: F401
    except ImportError:
        print("phone_shots: Pillow (PIL) is needed for the scoring", file=sys.stderr)
        return 2
    if not os.path.isfile(args.ref):
        print("phone_shots: --ref %s is not a file" % args.ref, file=sys.stderr)
        return 2
    if args.what == "score":
        rows = []
        for n, p in enumerate(args.shots, 1):
            v = score(args.ref, p)
            rows.append((n, 0.0, "", v))
            print("phone_shots: %s: %.3f %s" % (p, v, verdict(v, args.streak_at)))
        print(summary("score", rows, args.ref, args.streak_at))
        return 0
    bad = [e for e in args.env if not phone_run.ENV_LINE.match(e) or len(e) > 95]
    if bad or not phone_run.TOKEN.match(args.label) or args.count < 1 or args.every < 0:
        print("phone_shots: --env takes NAME=VALUE (ICO_VK_, ICO_RD_ or ICO_RHI_), --label "
              "letters, digits and _.,+-, --count at least 1", file=sys.stderr)
        return 2
    try:
        rows = run(args, adb)
    except phone_run.PhoneError as e:
        print("phone_shots: %s: failed (%s): %s" % (args.label, e.kind, e.msg))
        return 1
    print(summary(args.label, rows, args.ref, args.streak_at, args.api, args.record,
                  args.settle) + where_words(getattr(args, "where", None)) +
          phase_words(getattr(args, "phases", None)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
