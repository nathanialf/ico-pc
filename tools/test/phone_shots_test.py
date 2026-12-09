#!/usr/bin/env python3
"""phone_shots_test.py: tools/phone_shots.py's scoring over made-up
pictures written into a folder of the current directory (the build folder
under ctest): the same picture scores 0 and is clean, a picture with a band
of 40 % of its pixels changed by 60 levels scores 0.4 and is streaks, a
change of 30 levels counts nothing, a picture of another size is scaled
first; the score command's summary line; a bad --env refused (2).  Skipped
(77) without Pillow.  Run with python3 -I.
"""
import contextlib
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
try:
    from PIL import Image
except ImportError:
    print("SKIP phone_shots_test: no Pillow")
    sys.exit(77)
import phone_shots  # noqa: E402

DIR = os.path.abspath("phone_shots_test")
os.makedirs(DIR, exist_ok=True)
fails = []


def check(what, ok):
    if not ok:
        fails.append(what)
        print("FAIL " + what)


def picture(name, size, band=0.0, by=0):
    im = Image.new("RGB", size, (100, 120, 140))
    w = int(size[0] * band)
    if w:
        im.paste((100 + by, 120, 140), (0, 0, w, size[1]))
    path = os.path.join(DIR, name)
    im.save(path)
    return path


ref = picture("ref.png", (3040, 1440))
same = picture("same.png", (3040, 1440))
streak = picture("streak.png", (3040, 1440), 0.4, 60)
faint = picture("faint.png", (3040, 1440), 0.4, 30)
small = picture("small.png", (760, 360), 0.4, 60)
s = phone_shots.score(ref, same)
check("the same picture scores 0 (%.3f)" % s, s == 0.0)
check("clean below 0.10", phone_shots.verdict(s, 0.10) == "clean")
s = phone_shots.score(ref, streak)
check("a 40 %% band 60 levels apart scores 0.4 (%.3f)" % s, abs(s - 0.4) < 0.01)
check("streaks above 0.10", phone_shots.verdict(s, 0.10) == "streaks")
s = phone_shots.score(ref, faint)
check("30 levels apart counts nothing (%.3f)" % s, s == 0.0)
s = phone_shots.score(ref, small)
check("another size scaled first (%.3f)" % s, abs(s - 0.4) < 0.01)
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["score", "--ref", ref, same, streak])
check("score exits 0", rc == 0)
check("the summary line (%s)" % out.getvalue().splitlines()[-1],
      out.getvalue().splitlines()[-1].startswith("phone_shots: score: streaks in 1 of 2 "
                                                 "(scores 0.000 0.400; the reference "))
err = io.StringIO()
with contextlib.redirect_stderr(err):
    rc = phone_shots.main(["run", "--label", "x", "--ref", ref, "--env", "ICO_GL_DEBUG=1"])
check("a switch outside ICO_VK_, ICO_RD_ and ICO_RHI_ refused (2)", rc == 2)
print("phone_shots_test: %s" % ("ok" if not fails else "%d failed" % len(fails)))
sys.exit(1 if fails else 0)
