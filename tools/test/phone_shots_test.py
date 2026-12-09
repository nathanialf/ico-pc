#!/usr/bin/env python3
"""phone_shots_test.py: tools/phone_shots.py's scoring over made-up
pictures written into a folder of the current directory (the build folder
under ctest): the same picture scores 0 and is clean, a picture with a band
of 40 % of its pixels changed by 60 levels scores 0.4 and is streaks, a
change of 30 levels counts nothing, a picture of another size is scaled
first; the score command's summary line; the summary's title pictures
(screens 12 and 13) counted apart from the others; the log's Graphics API
and VU record path read from made-up lines; run --expect-api against a
made-up phone (another API fails before any shot, the asked one shoots and
names the API and record in its summary); a bad --env refused (2); flicker
against a made-up phone (plain starts with ICO_RD_BENCH_OFF=1, the A run
and a B run per --ab switch, the log's lone and event counts summed, the
lone lines, the state loaded through the remote's title and state-load
with the attract movie up, the lone kinds and the swap peek's presents
summed (--peek adds its switch), a run whose bench started failing, a bad
--ab or --peek refused).  Skipped (77) without Pillow.  Run with python3 -I.
"""
import contextlib
import io
import re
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
      out.getvalue().splitlines()[-1].startswith("phone_shots: score: streaks in 1 of 2 title "
                                                 "pictures (scores 0.000 0.400; settling, the "
                                                 "first 10 s of a title screen: none; other "
                                                 "screens: none); the reference "))
# the summary counts the title's pictures (screens 12 and 13) only
line = phone_shots.summary("t", [(1, 0.0, "12", 0.4), (2, 3.0, "13", 0.0), (3, 6.0, "7", 0.5)],
                           "r.png", 0.10, "opengles", "record targets, the stores failed the "
                           "self-test")
check("the title's pictures apart (%s)" % line,
      line == "phone_shots: t: streaks in 1 of 2 title pictures (scores 0.400 0.000; settling, "
              "the first 10 s of a title screen: none; other screens: screen 7 0.500); API "
              "opengles, record targets, the stores failed the self-test; the reference r.png")
# the title's fade-in (rc13: 0.99, 0.1-0.66 and 0.92 at 0, 3.5 and 7 s on every API) apart:
# shots under --settle seconds into their screen are not counted
line = phone_shots.summary("t", [(1, 0.0, "12", 0.99, 0.2), (2, 3.5, "12", 0.66, 3.7),
                                 (3, 7.0, "12", 0.92, 7.2), (4, 10.5, "12", 0.003, 10.7),
                                 (5, 14.0, "12", 0.4, 14.2), (6, 17.0, "13", 0.0, 0.1)],
                           "r.png", 0.10, settle=10.0)
check("the fade-in's shots apart (%s)" % line,
      line == "phone_shots: t: streaks in 1 of 2 title pictures (scores 0.003 0.400; settling, "
              "the first 10 s of a title screen: 0.990 0.660 0.920 0.000; other screens: none); "
              "the reference r.png")
line = phone_shots.summary("t", [(1, 0.0, "12", 0.0)], "r.png", 0.10, "vulkan", "record stores")
check("Vulkan's summary names the API alone (%s)" % line,
      line.endswith("other screens: none); API vulkan; the reference r.png"))
# the log's API and record path (made-up lines in the log's form)
LOG = ("window: Graphics API vulkan (chosen in the settings or the config file)\n"
       "window: Graphics API opengles kept\n"
       "rd: VU record: drawn into 3 RGBA32_UINT render targets and copied (the stores off)\n"
       "rd: VU pre-pass: on (self-test: prelit, lit and particles byte for byte over 4 replays) "
       "in 9.0 ms, record targets, the stores failed the self-test\n")
check("the last Graphics API line", phone_shots.api_of(LOG) == "opengles")
check("the pre-pass line's record (%s)" % phone_shots.record_of(LOG),
      phone_shots.record_of(LOG) == "record targets, the stores failed the self-test")
check("the record line without a pre-pass line",
      phone_shots.record_of(LOG.split("rd: VU pre-pass")[0]).startswith(
          "record: drawn into 3 RGBA32_UINT render targets and copied"))
check("the API asked passes", phone_shots.check_api("opengles", LOG) is None)
check("another API named", "is opengles, not vulkan" in (phone_shots.check_api("vulkan", LOG) or ""))
check("no API line named", "not named in its log" in (phone_shots.check_api("vulkan", "") or ""))


# run --expect-api against a made-up phone: it fails before any shot
class FakePhone:
    def __init__(self, adb, device):
        self.env_lines = []

    def connect(self):
        return "fake"

    def launch(self, cmds, timeout=0):
        pass

    def wait(self, pred, what, timeout=0):
        return pred({"stage": "title", "screen": "12"})

    def cmd(self, words, timeout=0):
        pass

    def status(self):
        return {"screen": "12"}

    def shell(self, command, timeout=60, check=False):
        return 0, LOG, ""

    def run(self, args, timeout=60, serial=True, check=False):
        return 0, "", ""


shots = []
phone_shots.phone_run.Phone = FakePhone
phone_shots.screencap = lambda ph, path: shots.append(path)
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "run", "--label", "api", "--ref", ref, "--count", "1",
                           "--expect-api", "vulkan"], adb=["adb"])
check("--expect-api vulkan on an OpenGL ES run fails (1), no shot taken (%d, %d)"
      % (rc, len(shots)), rc == 1 and not shots)
check("its line names the API found (%s)" % out.getvalue().strip(),
      "Graphics API is opengles, not vulkan" in out.getvalue())
phone_shots.score = lambda a, b: 0.0
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "run", "--label", "api", "--ref", ref, "--count", "1",
                           "--every", "0", "--expect-api", "opengles"], adb=["adb"])
check("--expect-api opengles passes and shoots (%d, %d)" % (rc, len(shots)), rc == 0 and shots)
check("a shot under 10 s into the title settling, none counted (%s)"
      % out.getvalue().splitlines()[-1],
      "streaks in 0 of 0 title pictures (scores none; settling, the first 10 s of a title "
      "screen: 0.000;" in out.getvalue().splitlines()[-1])
check("its shot line names the time into the screen (%s)" % out.getvalue(),
      re.search(r"phone_shots: shot 1 at [0-9.]+ s, screen 12 \([0-9.]+ s into it\): 0\.000 "
                r"clean", out.getvalue()) is not None)
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "--settle", "0", "run", "--label", "api", "--ref", ref,
                           "--count", "1", "--every", "0", "--expect-api", "opengles"],
                          adb=["adb"])
check("--settle 0 counts it (%s)" % out.getvalue().splitlines()[-1],
      "streaks in 0 of 1 title pictures (scores 0.000;" in out.getvalue().splitlines()[-1])
check("the summary names the API and the record (%s)" % out.getvalue().splitlines()[-1],
      out.getvalue().splitlines()[-1].endswith(
          "; API opengles, record targets, the stores failed the self-test; the reference " + ref))


# --load-state: F9, the load's line waited for, Escape, the wait, both where lines
class StatePhone(FakePhone):
    lines = ["window: Graphics API opengles",
             "window: where: stage 1 title (logo): limit GPU-bound; 19.2 of 90.0 fps"]
    keys = []

    def shell(self, command, timeout=60, check=False):
        if command.startswith("input keyevent "):
            key = int(command.split()[-1])
            StatePhone.keys.append(key)
            if key == phone_shots.KEY_F9:
                StatePhone.lines += ["state: loaded slot 1 (saved at Main tick 16180, stage 3)",
                                     "window: where: stage 3 castle: limit GPU-bound; 24.0 of "
                                     "90.0 fps"]
            return 0, "", ""
        if command.startswith("grep -F -e "):
            words = command.split("'")[1]
            return 0, "\n".join(l for l in StatePhone.lines if words in l), ""
        return 0, "\n".join(StatePhone.lines), ""


phone_shots.phone_run.Phone = StatePhone
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "--settle", "0", "run", "--label", "state", "--ref",
                           ref, "--count", "1", "--every", "0", "--load-state", "--state-wait",
                           "0"], adb=["adb"])
last = out.getvalue().splitlines()[-1]
check("--load-state presses F9 alone in play (%s)" % StatePhone.keys,
      rc == 0 and StatePhone.keys == [phone_shots.KEY_F9])
check("its summary names the title's and the loaded place's where lines (%s)" % last,
      last.endswith("; title: window: where: stage 1 title (logo): limit GPU-bound; 19.2 of 90.0 "
                    "fps; loaded state in play: window: where: stage 3 castle: limit GPU-bound; "
                    "24.0 of 90.0 fps"))


# a state saved on the pause menu: sampled paused, unpaused, sampled in play
class PausePhone(StatePhone):
    stage = "title"
    cmds = []

    def status(self):
        return {"screen": "12"} if PausePhone.stage == "title" else {"stage": PausePhone.stage,
                                                                      "screen": "56"}

    def cmd(self, words, timeout=0):
        PausePhone.cmds.append(words)
        if words == ["unpause"]:
            PausePhone.stage = "play"
            StatePhone.lines.append("window: where: stage 3 play: limit GPU-bound; 28.2 of "
                                    "90.0 fps")

    def shell(self, command, timeout=60, check=False):
        r = StatePhone.shell(self, command, timeout, check)
        if command == "input keyevent %d" % phone_shots.KEY_F9:
            PausePhone.stage = "pause"
        return r


StatePhone.keys = []
StatePhone.lines = StatePhone.lines[:2]
phone_shots.phone_run.Phone = PausePhone
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "--settle", "0", "run", "--label", "state", "--ref",
                           ref, "--count", "1", "--every", "0", "--load-state", "--state-wait",
                           "0"], adb=["adb"])
last = out.getvalue().splitlines()[-1]
check("loaded paused: the helper's unpause after the paused sample (%d, %s)"
      % (rc, PausePhone.cmds), rc == 0 and PausePhone.cmds == [["title"], ["unpause"]])
check("its summary names the paused and the in-play where lines (%s)" % last,
      last.endswith("; loaded state paused: window: where: stage 3 castle: limit GPU-bound; 24.0 "
                    "of 90.0 fps; loaded state in play: window: where: stage 3 play: limit "
                    "GPU-bound; 28.2 of 90.0 fps"))


# the title timed out into the attract movie (screen 55) and the first F9
# refused: Escape back to the title, F9 again there
class MoviePhone(StatePhone):
    screens = ["55"]
    refuse = 1

    def status(self):
        return {"screen": MoviePhone.screens.pop(0) if MoviePhone.screens else "12"}

    def shell(self, command, timeout=60, check=False):
        if command == "input keyevent %d" % phone_shots.KEY_F9 and MoviePhone.refuse:
            MoviePhone.refuse -= 1
            MoviePhone.keys.append(phone_shots.KEY_F9)
            StatePhone.lines += ["state: refused load slot 1: the disc is busy"]
            return 0, "", ""
        return StatePhone.shell(self, command, timeout, check)


StatePhone.keys = []
StatePhone.lines = StatePhone.lines[:2]
MoviePhone.screens = ["12", "55"]  # the shot's status read, then the movie at the load
phone_shots.phone_run.Phone = MoviePhone
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "--settle", "0", "run", "--label", "state", "--ref",
                           ref, "--count", "1", "--every", "0", "--load-state", "--state-wait",
                           "0"], adb=["adb"])
check("off the title: Escape, F9 refused, F9 again (%d, %s)" % (rc, StatePhone.keys),
      rc == 0 and StatePhone.keys == [phone_shots.KEY_ESCAPE, phone_shots.KEY_F9,
                                      phone_shots.KEY_F9])
check("the refusal named (%s)" % out.getvalue(),
      "the load refused (state: refused load slot 1: the disc is busy): tried once more at "
      "the title" in out.getvalue())
StatePhone.keys = []
StatePhone.lines = StatePhone.lines[:2]
MoviePhone.screens, MoviePhone.refuse = [], 2
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "--settle", "0", "run", "--label", "state", "--ref",
                           ref, "--count", "1", "--every", "0", "--load-state", "--state-wait",
                           "0"], adb=["adb"])
check("refused twice: the run fails naming the refusal (%d, %s)" % (rc, out.getvalue()),
      rc == 1 and "the load refused twice at the title: state: refused load slot 1: the disc "
      "is busy" in out.getvalue())
shots.clear()
StatePhone.lines = StatePhone.lines[:2]
phone_shots.phone_run.Phone = StatePhone
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "--settle", "0", "run", "--label", "state", "--ref",
                           ref, "--count", "3", "--every", "2", "--load-state", "--state-wait",
                           "0", "--title-timeout", "5", "--state-margin", "2"], adb=["adb"])
check("--load-state: no shot within --state-margin of --title-timeout (%d shots)" % len(shots),
      len(shots) == 2 and "shots stopped at 2 of 3: shot 3 would fall 4.0 s into the title"
      in out.getvalue())
# the title's two phases from the log's 10 s blocks (keep-frame blocks left out)
TITLE_LOG = "\n".join([
    "window: compare: stage 1 title (logo): 254 pictures (0 keep frames); a picture 30k "
    "triangles, 241 draws, 11.0 passes, 3.0 breaks; GPU ms a picture: span 34.5, before list 0 0.2",
    "window: compare: stage 1 title (logo): 257 pictures (0 keep frames); a picture 30k "
    "triangles, 242 draws, 11.0 passes, 3.0 breaks; GPU ms a picture: span 34.5, before list 0 0.2",
    "window: compare: stage 1 title (logo): 40 pictures (48 keep frames); a picture 26k "
    "triangles, 296 draws, 77.6 passes, 1.9 breaks; GPU ms a picture: span 35.4, before list 0 0.4",
    "window: compare: stage 1 title (logo): 250 pictures (0 keep frames); a picture 34k "
    "triangles, 293 draws, 11.0 passes, 3.0 breaks; GPU ms a picture: span 38.2, before list 0 0.1",
    "window: compare: stage 1 title (logo): 227 pictures (0 keep frames); a picture 31k "
    "triangles, 273 draws, 11.9 passes, 3.0 breaks; GPU ms a picture: span 42.8, before list 0 0.1",
])
ph = phone_shots.title_phases(TITLE_LOG)
words = phone_shots.phase_words(ph)
check("three title phases apart by triangles and draws a picture (%s)" % words,
      words == "; title phases (the log's 10 s title blocks, apart by triangles and draws a "
      "picture): 242 draws, 30k triangles: GPU 34.5 ms (2 blocks); 293 draws, 34k triangles: "
      "GPU 38.2 ms (1 block); 273 draws, 31k triangles: GPU 42.8 ms (1 block)")
check("no title block: no phases part", phone_shots.phase_words(phone_shots.title_phases("")) == "")
phone_shots.phone_run.Phone = FakePhone
err = io.StringIO()
with contextlib.redirect_stderr(err):
    rc = phone_shots.main(["run", "--label", "x", "--ref", ref, "--env", "ICO_GL_DEBUG=1"])
check("a switch outside ICO_VK_, ICO_RD_ and ICO_RHI_ refused (2)", rc == 2)
# flicker: a plain start with ICO_RD_BENCH_OFF=1 and the run's switches, the
# title, F9, the log pulled and read: the lone pictures' and the events'
# counts summed over the 10 s lines, the lone lines, the API, the bench
FLICK_LOG = "\n".join([
    "window: Graphics API opengles",
    "window: flicker watch in 10.0 s: 600 pictures watched (35x16 tiles, 2240 bytes read back a "
    "picture, 0.020 ms of the render thread a picture), 0 not watched; 1 jumps (0 armed, 1 past "
    "the bounds), 1 events, 0 pictures kept in the jump, 0 let go",
    "window: flicker watch: lone picture 1: frame 812 (replay 2000, stage 3), 40 tiles 0,0-35,16 "
    "of 35x16, steps of 30 levels each way (the channels summed), along the top-left to "
    "bottom-right diagonal, shown once",
    "window: flicker watch: lone pictures in 10.0 s: 1 of 598 pictures looked at (1 along the "
    "top-left to bottom-right diagonal, 0 along the top-right to bottom-left diagonal, 0 filling "
    "one triangle of the top-left to bottom-right diagonal, 0 filling one triangle of the "
    "top-right to bottom-left diagonal, 0 elsewhere; the largest 40 tiles); 0 of them two "
    "pictures shown in turn, 1 shown once; 300 of the pictures looked at in motion (a picture "
    "shown once not judged there)",
    "window: flicker watch: lone pictures in 10.0 s: 2 of 600 pictures looked at (0 along the "
    "top-left to bottom-right diagonal, 0 along the top-right to bottom-left diagonal, 0 filling "
    "one triangle of the top-left to bottom-right diagonal, 1 filling one triangle of the "
    "top-right to bottom-left diagonal, 1 elsewhere; the largest 40 tiles); 2 of them two "
    "pictures shown in turn, 0 shown once; 250 of the pictures looked at in motion (a picture "
    "shown once not judged there)",
    "rhi_gl: swap peek: present 900 (window 1, 1 of 3, 33.0 ms after the present before): mean "
    "80,70,60; luma from the present before -, from the one before it - (the mean over the "
    "cells); the same picture as the present before: -; 64x36 luma: 00",
    "rhi_gl: swap peek: present 901 (window 1, 2 of 3, 33.0 ms after the present before): mean "
    "80,70,60; luma from the present before 12.0, from the one before it - (the mean over the "
    "cells); the same picture as the present before: no; 64x36 luma: 00",
    "rhi_gl: swap peek: present 902 (window 1, 3 of 3, 33.0 ms after the present before): mean "
    "80,70,60; luma from the present before 12.0, from the one before it 1.5 (the mean over the "
    "cells); the same picture as the present before: no; 64x36 luma: 00",
    "rhi_gl: swap peek: present 1900 (window 2, 1 of 3, 33.0 ms after the present before): mean "
    "80,70,60; luma from the present before 4.0, from the one before it 7.5 (the mean over the "
    "cells); the same picture as the present before: no; 64x36 luma: 00",
    "rhi_gl: swap peek: present 1901 (window 2, 2 of 3, 33.0 ms after the present before): mean "
    "80,70,60; luma from the present before 0.0, from the one before it 4.0 (the mean over the "
    "cells); the same picture as the present before: yes; 64x36 luma: 00",
])


class FlickPhone(StatePhone):
    envs = []
    boots = []
    bench = False
    cmds = []

    # the title has given way to the attract movie by the time the wait
    # at it ends: a key press there loads nothing (the game refuses a load
    # during the movie); the remote's title brings the title menu back and
    # its state-load names the load's result
    def status(self):
        return {"stage": "movie", "screen": "12"}

    def shell(self, command, timeout=60, check=False):
        if command.startswith("input keyevent "):
            StatePhone.keys.append(int(command.split()[-1]))
            return 0, "", ""
        return StatePhone.shell(self, command, timeout, check)

    def cmd(self, words, timeout=0):
        FlickPhone.cmds.append(list(words))
        return 1, {"load": "exact"} if words[:1] == ["state-load"] else {}

    def launch(self, cmds, timeout=0):
        FlickPhone.boots.append(list(cmds))
        FlickPhone.envs.append(list(self.env_lines))

    def run(self, args, timeout=60, serial=True, check=False):
        if args and args[0] == "pull":
            with open(args[2], "w") as f:
                f.write(FLICK_LOG + ("\nwindow: bench: starts at the title: 2 frames"
                                     if FlickPhone.bench else ""))
        return 0, "", ""


StatePhone.lines = StatePhone.lines[:2]
StatePhone.keys = []
phone_shots.phone_run.Phone = FlickPhone
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = phone_shots.main(["--out", DIR, "flicker", "--label", "fl", "--env",
                           "ICO_RD_SCENE_HOLD=0", "--ab", "ICO_RHI_GL_LOCAL_READ=0",
                           "--title-wait", "0", "--play", "0", "--state-wait", "0",
                           "--peek", "60,20"], adb=["adb"])
lines = out.getvalue().splitlines()
summ = [l for l in lines if l.startswith("phone_shots: fl")]
check("flicker: two runs, the A run and one B run (%d, %s)" % (rc, summ),
      rc == 0 and len(summ) == 2 and summ[1].startswith("phone_shots: fl +ICO_RHI_GL_LOCAL_READ=0:"))
check("flicker: plain starts (no skip-opening) with the bench off and the switches (%s, %s)"
      % (FlickPhone.boots, FlickPhone.envs),
      FlickPhone.boots == [[], []] and
      FlickPhone.envs == [["ICO_RD_BENCH_OFF=1", "ICO_RD_SCENE_HOLD=0",
                           "ICO_RHI_GL_SWAP_PEEK=60,20"],
                          ["ICO_RD_BENCH_OFF=1", "ICO_RD_SCENE_HOLD=0",
                           "ICO_RHI_GL_SWAP_PEEK=60,20", "ICO_RHI_GL_LOCAL_READ=0"]])
check("flicker: its line sums the 10 s lines (%s)" % summ[:1],
      summ and summ[0] == "phone_shots: fl: lone pictures 3 of 1198 looked at (along the "
      "top-left to bottom-right diagonal 1, along the top-right to bottom-left 0, one triangle of "
      "the first 0, of the second 1, elsewhere 1; two shown in turn 2; looked at in motion "
      "550); events 1 of 600 pictures watched; API opengles; the bench: not started; swap "
      "peek: 5 presents read in 2 windows, 1 stepping from the present before at least twice "
      "as far as from the one before it (two pictures in turn), 2 the other way (motion), 1 "
      "the same as the present before")
check("flicker: the lone picture's line after it (%s)" % lines,
      "  lone picture 1: frame 812 (replay 2000, stage 3), 40 tiles 0,0-35,16 of 35x16, steps "
      "of 30 levels each way (the channels summed), along the top-left to bottom-right "
      "diagonal, shown once" in lines)
check("flicker: the state loaded through the remote's title then state-load 1, each run, no "
      "key pressed (%s, %s)" % (FlickPhone.cmds, StatePhone.keys),
      [c for c in FlickPhone.cmds if c[:1] != ["stick"]] ==
      [["title"], ["state-load", "1"], ["title"], ["state-load", "1"]] and
      phone_shots.KEY_F9 not in StatePhone.keys)
check("flicker: the load's result printed (%s)" % lines,
      "[phone_shots] slot 1 loaded: exact" in lines)
FlickPhone.bench = True
with contextlib.redirect_stdout(io.StringIO()) as o2:
    rc = phone_shots.main(["--out", DIR, "flicker", "--label", "fl", "--no-state",
                           "--title-wait", "0"], adb=["adb"])
check("flicker: a run whose bench started fails (1) and says so (%d, %s)"
      % (rc, o2.getvalue()), rc == 1 and "the bench: STARTED" in o2.getvalue())
with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
    rc = phone_shots.main(["--out", DIR, "flicker", "--label", "fl", "--ab", "BAD=1"],
                          adb=["adb"])
check("flicker: a bad --ab refused (2, %d)" % rc, rc == 2)
with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
    rc = phone_shots.main(["--out", DIR, "flicker", "--label", "fl", "--peek", "6 0"],
                          adb=["adb"])
check("flicker: a bad --peek refused (2, %d)" % rc, rc == 2)

print("phone_shots_test: %s" % ("ok" if not fails else "%d failed" % len(fails)))
sys.exit(1 if fails else 0)
