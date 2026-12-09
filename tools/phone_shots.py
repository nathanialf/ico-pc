#!/usr/bin/env python3
"""phone_shots.py: screenshots of the test phone's title menu, each scored
against a reference picture (docs/port/ANDROID_REMOTE.md, "Screenshots of
the title").

  phone_shots.py run --label LABEL --ref PNG [--count N] [--every S]
                 [--env NAME=VALUE]... [--no-start] [--screen 12]
  phone_shots.py score --ref PNG PNG...

run: a fresh start of the app with phone_run.py's own start (its stale
commands removed, --env's switches written for the start, skip-opening),
the title helper sent, then the status waited for until its screen is
--screen (12: the title menu); then --count screenshots (adb exec-out
screencap -p), one every --every seconds counted from the first, each into
<out>/<label>/shot-<n>.png, the status's screen read beside each; then the
app's log pulled into <out>/<label>/ico-pc.log.  Every shot is scored
against --ref (a picture of the same title menu that is right, the Vulkan
run's on the same phone): both scaled to 380x180 (bilinear), a pixel
counted where any of its red, green and blue values is more than 40 levels
apart, the score the counted pixels' fraction; a score above --streak-at
(0.10; a clean title scores near 0.003, a title with the streaks 0.3 and
more) is "streaks".  One line a shot, then the summary line last:
  phone_shots: LABEL: streaks in K of N (scores ...; the reference REF)
score: the same scoring of PNG files already taken, no phone.

Exits 0 when every shot was taken and scored, 1 when the run failed (the
reason named), 2 for a bad call.  Needs Pillow (PIL) for the scoring; the
phone part is phone_run.py's.
"""
import argparse
import os
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import phone_run  # noqa: E402  (beside this file; python3 -I leaves it off the path)

SIZE = (380, 180)
LEVELS = 40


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
    print("[phone_shots] at screen %s; %d shots, one every %.1f s"
          % (args.screen, args.count, args.every), flush=True)
    t0 = time.monotonic()
    rows = []
    for n in range(1, args.count + 1):
        due = t0 + (n - 1) * args.every
        left = due - time.monotonic()
        if left > 0:
            threading.Event().wait(left)
        st = ph.status() or {}
        path = os.path.join(dest, "shot-%d.png" % n)
        screencap(ph, path)
        s = score(args.ref, path)
        rows.append((n, time.monotonic() - t0, st.get("screen"), s))
        print("phone_shots: shot %d at %.1f s, screen %s: %.3f %s"
              % (n, rows[-1][1], st.get("screen"), s, verdict(s, args.streak_at)), flush=True)
    rc, out, err = ph.run(["pull", phone_run.LOG, os.path.join(dest, "ico-pc.log")],
                          timeout=120)
    if rc != 0:
        print("[phone_shots] ico-pc.log not pulled: %s" % (err or out).strip(), flush=True)
    return rows


def summary(label, rows, ref, at):
    k = sum(1 for r in rows if r[3] > at)
    return ("phone_shots: %s: streaks in %d of %d (scores %s; the reference %s)"
            % (label, k, len(rows), " ".join("%.3f" % r[3] for r in rows), ref))


def main(argv, adb=None):
    ap = argparse.ArgumentParser(prog="phone_shots.py")
    ap.add_argument("--device", default=os.environ.get("ICO_PHONE", ""))
    ap.add_argument("--adb", default="")
    ap.add_argument("--out", default=os.environ.get("ICO_PHONE_OUT", "phone-runs"))
    ap.add_argument("--streak-at", type=float, default=0.10)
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
    print(summary(args.label, rows, args.ref, args.streak_at))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
