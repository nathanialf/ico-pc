#!/usr/bin/env python3
"""phone_asan_sweep.py: the AddressSanitizer build's stage-change sweep on a test phone.

The AddressSanitizer test build (docs/port/ANDROID_DIAGNOSTICS_ASAN.md, "The
AddressSanitizer build"; tools/package_android.sh ICO_PKG_VARIANT=asan)
installed on the phone, this drives one start per (graphics API, disc,
pair): the game starts in stage S ([dev] start_stage) and takes the
door-style change to stage T at Main tick --switch-at ([dev] switch_to,
switch_at: ico2/common/src/main.c ico_dev_switch_stage, the boy's exit to T
with the 1.0/8.0 fade), plays --after seconds in T, and is stopped. Each
pair's game log and sanitizer report are pulled and one verdict line is
printed:

    <api> <disc> r-S-T: clean (stage T up at tick N, X s)
    <api> <disc> r-S-T: ASAN <kind>: #0 ... | #1 ... | #2 ...
    <api> <disc> r-S-T: crashed, no ASan report: <the log's crash line>
    <api> <disc> r-S-T: did not reach stage T: <why>
    <api> <disc> r-S-T: timeout: <the last status>

The phone's config.toml is saved first and put back at the end (also after
an error or Ctrl-C): each pair's start reads a copy with [game] disc, [video]
backend, [audio] enabled and the [dev] keys set, nothing else changed. The
battery's temperature is read before each start and every 10 s; above
--max-temp (42 C) the sweep stops there (no waiting for a cool phone).

  python3 -I tools/phone_asan_sweep.py --device HOST:PORT --out DIR selftest
      a plain start, then the remote's `asan-check heap`: PASS when the
      sanitizer's report names a heap-buffer-overflow in asan_check_heap
  python3 -I tools/phone_asan_sweep.py --device HOST:PORT --out DIR sweep
          [--apis opengles,vulkan] [--discs pal,ntsc,jpn,kor,cn,aug6,jun26]
          [--pairs 3-5,4-5,5-3,5-4] [--pairs-dir DIR] [--switch-at 300]
          [--after 20] [--timeout 420] [--max-temp 42] [--keep-going]
          [--symbols LIBMAIN_SO]
      --pairs-dir: a folder of r-S-T folders (the transition sweep's), their
      pairs after --pairs' (repeats dropped); --keep-going: the sanitizer
      reports and the game runs on (halt_on_error=0 in the wrap script's
      options file); --symbols: the unstripped libmain.so the package staged
      (dist/stage/android-asan/libmain.so), the report's libmain.so frames
      named with the NDK's llvm-symbolizer
  python3 -I tools/phone_asan_sweep.py --selftest   the pure parts' cases

Never runs anything on the phone but the app, adb's file reads and writes,
dumpsys battery and run-as (the build is debuggable).
"""
import argparse
import os
import re
import shlex
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import phone_run  # noqa: E402  (the Phone, the config's copy and put)

APP = phone_run.APP
ASAN_DIR = "files/asan"  # in the app's data folder (the wrap script's DATA)
DISCS = ("pal", "ntsc", "jpn", "kor", "cn", "aug6", "jun26")
APIS = ("opengles", "vulkan")
FIRST_PAIRS = ((3, 5), (4, 5), (5, 3), (5, 4))
ASAN_ERROR = re.compile(r"ERROR: AddressSanitizer: ([A-Za-z0-9_-]+)")
FRAME = re.compile(r"^\s*#(\d+) 0x[0-9a-f]+(?: in ([^\s(]+))?(?:\s+\(?([^()\s]*?)\+0x([0-9a-f]+)\)?)?")
CRASH_LINE = re.compile(r"^(?:ico_pc: )?(CRASH: .*|the run ended: .*)$", re.M)


def parse_pairs(text):
    """"3-5,4-5" -> [(3, 5), (4, 5)]; ValueError on another form"""
    out = []
    for w in (text or "").split(","):
        w = w.strip()
        if not w:
            continue
        m = re.match(r"^(?:r-)?(\d+)-(\d+)$", w)
        if not m:
            raise ValueError("a pair is S-T (or r-S-T): %r" % w)
        out.append((int(m.group(1)), int(m.group(2))))
    return out


def pairs_of_dir(folder):
    """the r-S-T folders' pairs, in stage order"""
    out = []
    for n in os.listdir(folder):
        m = re.match(r"^r-(\d+)-(\d+)$", n)
        if m and os.path.isdir(os.path.join(folder, n)):
            out.append((int(m.group(1)), int(m.group(2))))
    return sorted(out)


def merged(*lists):
    seen, out = set(), []
    for lst in lists:
        for p in lst:
            if p not in seen:
                seen.add(p)
                out.append(p)
    return out


def set_keys(text, section, changes):
    """config.toml's text with each KEY of [section] set to its value (the
    key's own line rewritten, a missing key added at the section's end, a
    missing section added at the file's end); nothing else changed"""
    lines = text.splitlines(True)
    if lines and not lines[-1].endswith("\n"):
        lines[-1] += "\n"
    start = end = None
    for i, ln in enumerate(lines):
        t = ln.strip()
        if t.startswith("[") and t.endswith("]"):
            if start is not None and end is None:
                end = i
            if t[1:-1].strip() == section:
                start = i
    if start is None:
        lines.append("\n[%s]\n" % section)
        start, end = len(lines) - 1, len(lines)
    end = len(lines) if end is None else end
    adds = []
    for key, val in changes:
        at = [i for i in range(start + 1, end) if re.match(r"^\s*%s\s*=" % re.escape(key), lines[i])]
        if at:
            for i in at:
                lines[i] = "%s = %s\n" % (key, val)
        else:
            adds.append("%s = %s\n" % (key, val))
    if adds:
        at = end
        while at > start + 1 and not lines[at - 1].strip():
            at -= 1
        lines[at:at] = adds
    return "".join(lines)


def pair_config(base, disc, api, s, t, switch_at):
    text = set_keys(base, "game", [("disc", '"%s"' % disc)])
    text = set_keys(text, "video", [("backend", '"%s"' % api)])
    text = set_keys(text, "audio", [("enabled", "true")])
    return set_keys(text, "dev", [("start_stage", str(s)), ("switch_to", str(t)),
                                  ("switch_at", str(switch_at))])


def asan_summary(text):
    """(the error's kind, [(n, function, module, offset)]) of the first
    report in a sanitizer log; (None, []) when it holds none"""
    m = ASAN_ERROR.search(text or "")
    if not m:
        return None, []
    frames = []
    for ln in text[m.end():].splitlines():
        f = FRAME.match(ln)
        if f:
            if frames and int(f.group(1)) == 0:
                break  # the next stack (the block's allocation)
            frames.append((int(f.group(1)), f.group(2) or "", f.group(3) or "",
                           f.group(4) or ""))
        elif frames and not ln.strip():
            break
    return m.group(1), frames


def symbolize(frames, so, tool):
    """libmain.so's frames named by llvm-symbolizer (function and line);
    the others as they are"""
    if not so or not tool:
        return frames
    out = []
    for n, fn, mod, off in frames:
        if mod.endswith("libmain.so") and off:
            try:
                r = subprocess.run([tool, "--obj=" + so, "0x" + off], capture_output=True,
                                   text=True, timeout=60)
                words = [w for w in r.stdout.splitlines() if w.strip()]
                if words:
                    fn = "%s %s" % (words[0], os.path.basename(words[1]) if len(words) > 1 else "")
            except (OSError, subprocess.TimeoutExpired):
                pass
        out.append((n, fn.strip(), mod, off))
    return out


def frames_words(frames, n=3):
    return " | ".join("#%d %s (%s+0x%s)" % (i, fn or "?", os.path.basename(mod) or "?", off)
                      for i, fn, mod, off in frames[:n])


def find_symbolizer():
    ndk = os.environ.get("ANDROID_NDK_ROOT", "")
    env = os.path.join(phone_run.__file__.rsplit("/tools/", 1)[0], "tools", "toolchain",
                       "android.env")
    if not ndk and os.path.isfile(env):
        with open(env) as f:
            for ln in f:
                m = re.match(r'^ANDROID_NDK_ROOT="?([^"\n]*)"?$', ln)
                if m:
                    ndk = m.group(1)
    tool = os.path.join(ndk, "toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-symbolizer")
    return tool if os.path.isfile(tool) else None


class Sweep:
    def __init__(self, ph, args):
        self.ph = ph
        self.args = args
        self.tick = threading.Event()
        self.tool = find_symbolizer() if args.symbols else None

    def say(self, line):
        print(line, flush=True)
        with open(os.path.join(self.args.out, "verdicts.txt"), "a") as f:
            f.write(line + "\n")

    def run_as(self, command, timeout=30):
        return self.ph.shell("run-as %s sh -c %s" % (APP, shlex.quote(command)), timeout=timeout)

    def asan_prepare(self):
        """the reports of a run before removed, the options file as asked"""
        opts = "halt_on_error=0\n" if self.args.keep_going else ""
        cmd = "mkdir -p %s && rm -f %s/asan.*" % (ASAN_DIR, ASAN_DIR)
        cmd += (" && printf %s > %s/options.txt" % (shlex.quote(opts), ASAN_DIR) if opts
                else " && rm -f %s/options.txt" % ASAN_DIR)
        rc, out, err = self.run_as(cmd)
        if rc != 0:
            raise phone_run.PhoneError("failed", "run-as %s: %s (is the AddressSanitizer "
                                       "build installed? run-as needs a debuggable app)"
                                       % (APP, (err or out).strip()))

    def asan_reports(self):
        rc, out, _ = self.run_as("ls %s 2>/dev/null" % ASAN_DIR)
        return [n.strip() for n in out.split() if n.strip().startswith("asan.")] if rc == 0 else []

    def pull_reports(self, dest):
        texts = []
        for n in self.asan_reports():
            rc, out, _ = self.ph.run(["exec-out", "run-as", APP, "cat", "%s/%s" % (ASAN_DIR, n)],
                                     timeout=60)
            if rc == 0:
                with open(os.path.join(dest, n), "w") as f:
                    f.write(out)
                texts.append(out)
        return texts

    def pull_log(self, dest):
        path = os.path.join(dest, "ico-pc.log")
        self.ph.run(["pull", phone_run.LOG, path], timeout=60)
        if os.path.isfile(path):
            with open(path, errors="replace") as f:
                return f.read()
        return ""

    def phone_log_grep(self, pattern):
        rc, out, _ = self.ph.shell("grep -E %s %s 2>/dev/null" % (shlex.quote(pattern),
                                                                    phone_run.LOG), timeout=30)
        return out if rc == 0 else ""

    def too_warm(self):
        c = self.ph.battery()["temp"]
        if c is not None and c > self.args.max_temp:
            return c
        return None

    def asan_words(self, texts):
        for t in texts:
            kind, frames = asan_summary(t)
            if kind:
                return "ASAN %s: %s" % (kind, frames_words(symbolize(frames, self.args.symbols,
                                                                     self.tool)))
        return None

    def one(self, name, dest, t, prep):
        """a start, watched until stage t is up and --after s more, the
        process gone, a report written or the timeout; the verdict's words"""
        os.makedirs(dest, exist_ok=True)
        c = self.too_warm()
        if c is not None:
            raise phone_run.PhoneError("warm", "the battery at %.1f C (above %.1f C) before "
                                       "the start" % (c, self.args.max_temp))
        prep()
        self.asan_prepare()
        t0 = time.monotonic()
        try:
            self.ph.launch(timeout=self.args.timeout)
        except phone_run.PhoneError as e:
            return self.end(dest, "the start: %s" % e.msg, t0)
        up_at = None
        up_words = ""
        heat_at = 0.0
        while True:
            now = time.monotonic()
            if now - heat_at >= 10.0:
                heat_at = now
                c = self.too_warm()
                if c is not None:
                    self.ph.shell("am force-stop %s" % APP, timeout=30)
                    raise phone_run.PhoneError("warm", "the battery at %.1f C (above %.1f C)"
                                               % (c, self.args.max_temp))
            if self.asan_reports():
                self.tick.wait(2.0)  # the report's last lines written
                return self.end(dest, None, t0)
            if not self.ph.pid():
                return self.end(dest, None, t0)
            if t is not None and up_at is None:
                m = re.search(r"dev: stage %d up at tick (\d+)" % t,
                              self.phone_log_grep("dev: (stage|switch_to)"))
                if m:
                    up_at = now
                    up_words = "stage %d up at tick %s" % (t, m.group(1))
                elif "refused" in self.phone_log_grep("dev: switch_to"):
                    return self.end(dest, "did not reach stage %d: the switch was refused" % t, t0)
            if up_at is not None and now - up_at >= self.args.after:
                return self.end(dest, "clean (%s, %.0f s)" % (up_words, now - t0), t0, stop=True)
            if t is None and now - t0 >= self.args.after:
                return self.end(dest, "clean (%.0f s)" % (now - t0), t0, stop=True)
            if now - t0 >= self.args.timeout:
                st = self.ph.status()
                taken = re.search(r"dev: switch_to %d at tick (\d+)" % t,
                                  self.phone_log_grep("dev: switch_to"))
                if taken:
                    words = ("did not reach stage %d: the switch was taken at tick %s and the "
                             "stage was not up in %.0f s (%s)"
                             % (t, taken.group(1), self.args.timeout, phone_run.brief(st)))
                else:
                    words = "timeout: the switch to %d never fired (%s)" % (t, phone_run.brief(st))
                return self.end(dest, words, t0, stop=True)
            self.tick.wait(1.0)

    def end(self, dest, words, t0, stop=False):
        """the app stopped, the logs pulled; the verdict (a report or a
        crash first, whatever words came)"""
        if stop or self.ph.pid():
            self.ph.shell("am force-stop %s" % APP, timeout=30)
        texts = self.pull_reports(dest)
        log = self.pull_log(dest)
        a = self.asan_words(texts)
        if a:
            return a
        if words and words.startswith("clean"):
            return words
        crash = CRASH_LINE.findall(log)
        if crash or (words is None):
            return "crashed, no ASan report: %s" % (crash[0] if crash else
                                                     "the process ended with no crash line")
        return words

    def selftest(self):
        dest = os.path.join(self.args.out, "selftest")
        os.makedirs(dest, exist_ok=True)
        self.put_config(self.base)
        self.asan_prepare()
        self.ph.launch(timeout=self.args.timeout)
        self.ph.wait(lambda s: s.get("ready") == "1" and phone_run.num(s, "main_tick") > 0,
                     "the game's first ticks", self.args.timeout)
        self.ph.send(["asan-check", "heap"])
        t0 = time.monotonic()
        while time.monotonic() - t0 < 60 and self.ph.pid() and not self.asan_reports():
            self.tick.wait(1.0)
        self.tick.wait(2.0)
        words = self.end(dest, "no report in 60 s", t0, stop=True)
        ok = words.startswith("ASAN heap-buffer-overflow") and "asan_check_heap" in words
        self.say("selftest: %s: %s" % ("PASS" if ok else "FAIL", words))
        return 0 if ok else 1

    def put_config(self, text):
        phone_run.stop_app(self.ph)
        phone_run.config_put(self.ph, text.encode("utf-8", "surrogateescape"), self.args.out)

    def sweep(self, pairs):
        bad = 0
        for api in self.args.apis:
            for disc in self.args.discs:
                for s, t in pairs:
                    name = "%s %s r-%d-%d" % (api, disc, s, t)
                    dest = os.path.join(self.args.out, api, disc, "r-%d-%d" % (s, t))
                    text = pair_config(self.base, disc, api, s, t, self.args.switch_at)
                    words = self.one(name, dest, t, lambda text=text: self.put_config(text))
                    bad += not words.startswith("clean")
                    self.say("%s: %s" % (name, words))
        return 1 if bad else 0

    def main(self):
        os.makedirs(self.args.out, exist_ok=True)
        self.ph.connect()
        phone_run.stop_app(self.ph)
        saved = phone_run.config_copy(self.ph, self.args.out, "-owner")
        with open(saved, "rb") as f:
            self.base = f.read().decode("utf-8", "surrogateescape")
        self.say("the owner's config.toml saved as %s (put back at the end)" % saved)
        try:
            if self.args.what == "selftest":
                return self.selftest()
            pairs = merged(parse_pairs(self.args.pairs),
                           pairs_of_dir(self.args.pairs_dir) if self.args.pairs_dir else [])
            return self.sweep(pairs)
        except phone_run.PhoneError as e:
            self.say("stopped: %s: %s" % (e.kind, e.msg))
            return 1
        finally:
            try:
                self.put_config(self.base)
                self.say("the owner's config.toml put back (read back the same)")
            except phone_run.PhoneError as e:
                self.say("the owner's config.toml NOT put back (%s): put %s back by hand"
                         % (e.msg, saved))


def selftest():
    fails = []

    def ok(c, what):
        if not c:
            fails.append(what)

    ok(parse_pairs("3-5, r-4-5") == [(3, 5), (4, 5)], "pairs")
    ok(merged([(3, 5)], [(1, 2), (3, 5)]) == [(3, 5), (1, 2)], "merged")
    base = "[video]\nbackend = \"opengles\"\npreset = \"x\"\n\n[game]\ndisc = \"auto\"\n"
    out = pair_config(base, "jpn", "vulkan", 3, 5, 300)
    ok('backend = "vulkan"\npreset = "x"\n' in out and 'disc = "jpn"' in out and
       "[dev]\nstart_stage = 3\nswitch_to = 5\nswitch_at = 300\n" in out and
       "[audio]\nenabled = true\n" in out, "pair config:\n" + out)
    rep = ("=================================================================\n"
           "==123==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x0 at pc 0x1\n"
           "WRITE of size 1 at 0x0 thread T0\n"
           "    #0 0x7a in asan_check_heap (/data/app/x/lib/arm64/libmain.so+0x1234)\n"
           "    #1 0x7b  (/data/app/x/lib/arm64/libmain.so+0x5678) (BuildId: ab)\n"
           "\n0x0 is located 0 bytes after 16-byte region\nallocated by thread T0 here:\n"
           "    #0 0x7c in malloc (libclang_rt.asan-aarch64-android.so+0x9)\n")
    kind, frames = asan_summary(rep)
    ok(kind == "heap-buffer-overflow" and len(frames) == 2 and frames[0][1] == "asan_check_heap"
       and frames[1][3] == "5678", "report: %s %s" % (kind, frames))
    ok(asan_summary("nothing") == (None, []), "no report")
    ok(CRASH_LINE.findall("x\nico_pc: CRASH: SIGSEGV (0xb) at f+0x4\n") ==
       ["CRASH: SIGSEGV (0xb) at f+0x4"], "crash line")
    for f in fails:
        print("phone_asan_sweep: selftest FAIL: %s" % f)
    print("phone_asan_sweep: selftest %s" % ("ok" if not fails else "%d failures" % len(fails)))
    return 1 if fails else 0


def main(argv):
    if argv == ["--selftest"]:
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--device", default=os.environ.get("ICO_PHONE", ""))
    ap.add_argument("--adb", default=None)
    ap.add_argument("--out", required=True)
    ap.add_argument("--apis", default="opengles")
    ap.add_argument("--discs", default=",".join(DISCS))
    ap.add_argument("--pairs", default=",".join("%d-%d" % p for p in FIRST_PAIRS))
    ap.add_argument("--pairs-dir", default=None)
    ap.add_argument("--switch-at", type=int, default=300)
    ap.add_argument("--after", type=float, default=20.0)
    ap.add_argument("--timeout", type=float, default=420.0)
    ap.add_argument("--max-temp", type=float, default=42.0)
    ap.add_argument("--keep-going", action="store_true")
    ap.add_argument("--symbols", default=None)
    ap.add_argument("what", choices=("selftest", "sweep"))
    args = ap.parse_args(argv)
    args.apis = [a for a in args.apis.split(",") if a]
    args.discs = [d for d in args.discs.split(",") if d]
    for a in args.apis:
        if a not in APIS:
            ap.error("--apis: %s is not one of %s" % (a, ", ".join(APIS)))
    for d in args.discs:
        if d not in DISCS:
            ap.error("--discs: %s is not one of %s" % (d, ", ".join(DISCS)))
    if args.symbols and not os.path.isfile(args.symbols):
        ap.error("--symbols %s is not a file" % args.symbols)
    ph = phone_run.Phone(phone_run.find_adb(args.adb), args.device, max_temp=args.max_temp)
    return Sweep(ph, args).main()


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
