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

    <api> <disc> r-S-T: clean (stage T up at tick N, X s[; known sites: K])
    <api> <disc> r-S-T: ASAN <kind>: #0 ... | #1 ... | #2 ...[; known sites: K]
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
      sanitizer's report names a heap-buffer-overflow in asan_check_heap;
      a second start and `asan-check arena` (the game's own blocks): PASS
      when it names a use-after-poison in asan_check_arena. With
      --keep-going the arena check makes two reports, the second the
      released block's
  python3 -I tools/phone_asan_sweep.py --device HOST:PORT --out DIR sweep
          [--apis opengles,vulkan] [--discs pal,ntsc,jpn,kor,cn,aug6,jun26]
          [--pairs 3-5,4-5,5-3,5-4] [--pairs-dir DIR] [--switch-at 300]
          [--after 20] [--timeout 420] [--max-temp 42] [--keep-going]
          [--run-on] [--known KIND:FUNCTION,...] [--symbols LIBMAIN_SO]
      --pairs-dir: a folder of r-S-T folders (the transition sweep's), their
      pairs after --pairs' (repeats dropped); --keep-going: the sanitizer
      reports and the game runs on (halt_on_error=0 in the wrap script's
      options file); --symbols: the unstripped libmain.so the package staged
      (dist/stage/android-asan/libmain.so), the report's libmain.so frames
      named with the NDK's llvm-symbolizer (found through
      tools/toolchain/android.env, else ANDROID_NDK_ROOT); --run-on (with
      --keep-going): a report does not end the run, and the verdict names
      every distinct site that is not a known one; --known: more known
      sites for this sweep (KIND a report's kind or *, FUNCTION the first
      libmain.so frame's)

Known sites (KNOWN_SITES and HEAP_SITES below; they need --symbols, since
they are told by the first libmain.so frame's function name): reads the
game has always made one row before a table or just past a block, which the
sanitizer reports as a global-buffer-overflow READ or, through the game
allocator's marking, a use-after-poison READ. A report at one is counted per
run ("known sites: K") and neither ends the run nor makes its verdict; every
other report does, and so does a line list's end mark that the build's log
places in a live block ("END MARK in a live block").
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
ACCESS = re.compile(r"^(READ|WRITE) of size", re.M)
# The game's own reads one row before a table, each read and classified
# (issue 247): objLayout[-1] for an object whose label is -1
# (bga_DispLightning and its USA twin), pts[i - 1] with i = 0
# (getNearestPosition, also inside sceVu0SubVector called from it),
# tex_GetTexExtData(-1) (prim_DispMesh3D). Told by function name: the
# offsets move with every build.
KNOWN_KIND = "global-buffer-overflow"
KNOWN_SITES = ("bga_DispLightning", "bga_DispLightning_ntsc", "getNearestPosition",
               "prim_DispMesh3D")
KNOWN_THROUGH = {"sceVu0SubVector": "getNearestPosition"}
# The same kind of read seen through the allocator's marking (the build's
# ICO_HEAP_ASAN): a use-after-poison READ of a block header or of the bytes
# after a block, each read and classified (issue 247, the second sweep):
# skel[-1].parent, the block's own header (CopyBlendMotionDataSource); the
# strip walk's look at the record after the list (reg_setShape); parts[i]
# for a chain's nodes past its one part, whose value the code then does not
# use (reg_dispMObj); a sound bank's size rounded up to 64 for its copy
# (soundBDDataSet, the copy made by sceSifSetDma); the sound library's
# table lookup (_SgTableEnvAdd); and the bit-field read that goes with the
# line list's end mark (pac_makePacket), whose writes the build's own log
# lines place (MARK_LINE below: one that lands in a live block is a
# verdict).
HEAP_KIND = "use-after-poison"
HEAP_SITES = ("CopyBlendMotionDataSource", "reg_setShape", "reg_dispMObj", "_SgTableEnvAdd",
              "pac_makePacket")
HEAP_THROUGH = {"sceSifSetDma": "soundBDDataSet"}
MARK_LINE = re.compile(r"^heap: line list end mark: (.*)$", re.M)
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


def reports_in(text):
    """a sanitizer log's reports, each from its ERROR line"""
    parts = re.split(r"(?=^==\d+==ERROR: AddressSanitizer)", text or "", flags=re.M)
    return [q for q in parts if ASAN_ERROR.search(q)]


def parse_known(text):
    """--known's KIND:FUNCTION list as [(kind, function)]"""
    out = []
    for w in (text or "").split(","):
        w = w.strip()
        if w:
            kind, sep, fn = w.partition(":")
            if not sep or not kind or not fn:
                raise ValueError("--known: %r is not KIND:FUNCTION" % w)
            out.append((kind, fn))
    return out


def known_site(kind, access, chains, extra=()):
    """whether a report is at a known site. chains: for each libmain.so
    frame in order, its function names (the inlined ones first, then the
    function holding them); an unnamed frame's is empty, so a report with
    no symbols is never known"""
    if not chains or not chains[0]:
        return False
    first = set(chains[0])
    for k, fn in extra:
        if k in ("*", kind) and fn in first:
            return True
    if access != "READ":
        return False
    for k, sites, through in ((KNOWN_KIND, KNOWN_SITES, KNOWN_THROUGH),
                              (HEAP_KIND, HEAP_SITES, HEAP_THROUGH)):
        if kind != k:
            continue
        if first & set(sites):
            return True
        for inner, outer in through.items():
            if inner in first and any(outer in c for c in chains[1:4]):
                return True
    return False


def marks_in_blocks(log):
    """the end marks of line lists (the build's own log lines) that did
    not land in a free area: each is a write into a live block"""
    return [m for m in MARK_LINE.findall(log or "") if "free area" not in m]


class Names:
    """libmain.so's offsets named by llvm-symbolizer, each asked once"""

    def __init__(self, so, tool):
        self.so = so
        self.tool = tool
        self.seen = {}

    def chain(self, off):
        """[(function, file:line)], the inlined frames first; [] unnamed"""
        if not self.so or not self.tool or not off:
            return []
        if off not in self.seen:
            got = []
            try:
                r = subprocess.run([self.tool, "--obj=" + self.so, "0x" + off],
                                   capture_output=True, text=True, timeout=60)
                words = [w for w in r.stdout.splitlines() if w.strip()]
                got = [(words[i], os.path.basename(words[i + 1]))
                       for i in range(0, len(words) - 1, 2) if words[i] != "??"]
            except (OSError, subprocess.TimeoutExpired):
                pass
            self.seen[off] = got
        return self.seen[off]

    def chains(self, frames):
        """known_site's chains for a report's frames"""
        return [[fn for fn, _ in self.chain(off)] for _, _, mod, off in frames
                if mod.endswith("libmain.so")]

    def named(self, frames):
        """the frames with libmain.so's named (the innermost function and
        its line); the others as they are"""
        out = []
        for n, fn, mod, off in frames:
            c = self.chain(off) if mod.endswith("libmain.so") else []
            if c:
                fn = "%s %s" % c[0]
            out.append((n, fn.strip(), mod, off))
        return out


def frames_words(frames, n=3):
    return " | ".join("#%d %s (%s+0x%s)" % (i, fn or "?", os.path.basename(mod) or "?", off)
                      for i, fn, mod, off in frames[:n])


def find_symbolizer():
    """the NDK's llvm-symbolizer: the NDK tools/toolchain/android.env names
    (tools/fetch_android.sh writes it), else ANDROID_NDK_ROOT's"""
    ndk = ""
    env = os.path.join(os.path.dirname(os.path.abspath(__file__)), "toolchain", "android.env")
    if os.path.isfile(env):
        with open(env) as f:
            for ln in f:
                m = re.match(r'^ANDROID_NDK_ROOT="?([^"\n]*)"?$', ln)
                if m:
                    ndk = m.group(1)
    if not ndk:
        ndk = os.environ.get("ANDROID_NDK_ROOT", "")
    tool = os.path.join(ndk, "toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-symbolizer")
    return tool if os.path.isfile(tool) else None


class Sweep:
    def __init__(self, ph, args):
        self.ph = ph
        self.args = args
        self.tick = threading.Event()
        self.tool = find_symbolizer() if args.symbols else None
        self.names = Names(args.symbols, self.tool)
        self.judged = {}  # a report's text -> (kind, words) or None when known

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

    def judge(self, rep):
        """None for a report at a known site, else (its kind, its words)"""
        if rep not in self.judged:
            kind, frames = asan_summary(rep)
            m = ACCESS.search(rep)
            if known_site(kind, m.group(1) if m else "", self.names.chains(frames),
                          self.args.known):
                self.judged[rep] = None
            else:
                self.judged[rep] = (kind, "%s: %s" % (kind,
                                                      frames_words(self.names.named(frames))))
        return self.judged[rep]

    def new_report(self):
        """whether the phone holds a report that is not at a known site"""
        for n in self.asan_reports():
            rc, out, _ = self.ph.run(["exec-out", "run-as", APP, "cat", "%s/%s" % (ASAN_DIR, n)],
                                     timeout=60)
            if rc != 0:
                continue
            reps = reports_in(out)
            # the last one may still be being written: judged when whole
            for r in reps[:-1] + [r for r in reps[-1:] if "SUMMARY: AddressSanitizer" in r]:
                if self.judge(r) is not None:
                    return True
        return False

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
        """(the verdict's words for the reports that are not known, or
        None; the count of known ones)"""
        known = 0
        sites = []
        for r in [r for t in texts for r in reports_in(t)]:
            j = self.judge(r)
            if j is None:
                known += 1
            elif j[1] not in sites:
                sites.append(j[1])
        if not sites:
            return None, known
        if not self.args.run_on:
            return "ASAN " + sites[0], known
        return "ASAN %d site%s: %s" % (len(sites), "" if len(sites) == 1 else "s",
                                       "; ".join(sites)), known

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
            if not self.args.run_on and self.new_report():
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
        a, known = self.asan_words(texts)
        tail = "; known sites: %d" % known if known else ""
        crash = CRASH_LINE.findall(log)
        hit = marks_in_blocks(log)
        if hit:
            m = "END MARK in a live block (%d): %s" % (len(hit), hit[0])
            a = "%s; %s" % (a, m) if a else m
        if a:
            # a report the game ran on from (--keep-going) and a crash
            # after it are two findings: both named
            if crash and not crash[0].startswith("CRASH: abort()"):
                a += "; then " + crash[0]
            return a + tail
        if crash or (words is None):
            # before "clean": a crash whose report was still being written
            # when the run's time was up is a crash
            return "crashed, no ASan report: %s%s" % (
                crash[0] if crash else "the process ended with no crash line", tail)
        if words.startswith("clean"):
            return words[:-1] + tail + ")" if tail and words.endswith(")") else words + tail
        return words + tail

    def selftest(self):
        """a start per check: the heap's, then the game's own blocks'"""
        bad = 0
        for what, kind, fn in (("heap", "heap-buffer-overflow", "asan_check_heap"),
                               ("arena", "use-after-poison", "asan_check_arena")):
            dest = os.path.join(self.args.out, "selftest", what)
            os.makedirs(dest, exist_ok=True)
            c = self.too_warm()
            if c is not None:
                raise phone_run.PhoneError("warm", "the battery at %.1f C (above %.1f C) "
                                           "before the start" % (c, self.args.max_temp))
            self.put_config(self.base)
            self.asan_prepare()
            self.ph.launch(timeout=self.args.timeout)
            self.ph.wait(lambda s: s.get("ready") == "1" and phone_run.num(s, "main_tick") > 0,
                         "the game's first ticks", self.args.timeout)
            if self.new_report():
                words = self.end(dest, "a report before the check", time.monotonic(), stop=True)
                self.say("selftest %s: FAIL: a report before the check: %s" % (what, words))
                bad += 1
                continue
            self.ph.send(["asan-check", what])
            t0 = time.monotonic()
            while time.monotonic() - t0 < 60 and self.ph.pid() and not self.new_report():
                self.tick.wait(1.0)
            self.tick.wait(2.0)
            words = self.end(dest, "no report in 60 s", t0, stop=True)
            ok = words.startswith("ASAN %s" % kind) and fn in words
            n = 0
            for name in sorted(os.listdir(dest)):
                if name.startswith("asan."):
                    with open(os.path.join(dest, name), errors="replace") as f:
                        n += sum(1 for r in reports_in(f.read())
                                 if any(fn in [x for x, _ in self.names.chain(off)]
                                        for _, _, mod, off in asan_summary(r)[1]
                                        if mod.endswith("libmain.so")))
            self.say("selftest %s: %s: %s (reports in %s: %d)"
                     % (what, "PASS" if ok else "FAIL", words, fn, n))
            bad += not ok
        return 1 if bad else 0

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
    ok(len(reports_in(rep + rep.replace("==123==", "==124=="))) == 2 and
       reports_in("nothing") == [], "reports")
    g = KNOWN_KIND
    ok(known_site(g, "READ", [["bga_DispLightning"], ["DispIcoMisc"]]), "known: the first frame")
    ok(known_site(g, "READ", [["sceVu0SubVector"], ["getNearestPosition"]]), "known: through")
    ok(known_site(g, "READ", [["sceVu0SubVector", "getNearestPosition"]]), "known: inlined")
    ok(not known_site(g, "READ", [["sceVu0SubVector"], ["other"]]), "through another caller")
    ok(not known_site(g, "WRITE", [["prim_DispMesh3D"]]), "a write at a known site")
    ok(not known_site("use-after-poison", "READ", [["prim_DispMesh3D"]]), "another kind")
    ok(not known_site(g, "READ", [["DispIcoMisc"], ["bga_DispLightning"]]), "a caller only")
    ok(not known_site(g, "READ", [[]]) and not known_site(g, "READ", []), "no names")
    h = HEAP_KIND
    ok(known_site(h, "READ", [["reg_setShape"], ["reg_dispCObj"]]), "heap: the first frame")
    ok(known_site(h, "READ", [["sceSifSetDma"], ["Ee2Iop"], ["soundBDDataSet"]]), "heap: through")
    ok(not known_site(h, "READ", [["sceSifSetDma"], ["Ee2Iop"], ["other"]]), "heap: another copy")
    ok(not known_site(h, "WRITE", [["reg_setShape"]]) and
       not known_site(g, "READ", [["reg_setShape"]]) and
       not known_site(h, "READ", [["prim_DispMesh3D"]]), "heap: kind and access")
    ok(marks_in_blocks("heap: line list end mark: 2 lines at 0x1, the mark at 0x2 (+440): in a "
                       "free area of 64 bytes, 8 bytes into it\n") == [] and
       len(marks_in_blocks("x\nheap: line list end mark: 1 lines at 0x1, the mark at 0x2 "
                           "(+440): 24 bytes into a block of 64 bytes\n")) == 1, "end marks")
    ok(known_site("use-after-poison", "WRITE", [["f"]], [("use-after-poison", "f")]) and
       known_site("x", "READ", [["f"]], [("*", "f")]) and
       not known_site("x", "READ", [["f"]], [("y", "f")]), "--known")
    ok(parse_known("a:b, *:c") == [("a", "b"), ("*", "c")], "--known's list")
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
    ap.add_argument("--run-on", action="store_true")
    ap.add_argument("--known", default="")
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
    try:
        args.known = parse_known(args.known)
    except ValueError as e:
        ap.error(str(e))
    if args.run_on and not args.keep_going:
        ap.error("--run-on needs --keep-going (the game must run on after a report)")
    if args.symbols and not os.path.isfile(args.symbols):
        ap.error("--symbols %s is not a file" % args.symbols)
    ph = phone_run.Phone(phone_run.find_adb(args.adb), args.device, max_temp=args.max_temp)
    return Sweep(ph, args).main()


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
