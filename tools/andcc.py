#!/usr/bin/env python3
"""andcc.py: every C file of the Android program through the NDK's clang.

The host builds are gcc (linux-x64) or clang for another target, so a
warning or an error only the NDK's clang gives (a tentative definition of an
incomplete type, a format on a 64-bit Android type) reached an APK build
before any check saw it.  This tool syntax-checks (-fsyntax-only) each C
file of the Android program with the flags the android-arm64 preset gives
it (the port's own -Werror, the game's own warnings kept as warnings: a
finding is what would stop the APK's build), and again with ICO_RC_TOOLS=1 (a release candidate's build) for
each file the switch reaches (the file, or a header it includes, names it).

The compile database is made fresh by each run: a configure only of the
android-arm64 preset (CMakePresets.json; no build) into --out.  A configure
generates no build-time header, so each include folder of that configure's
build folder is followed by the same folder of --host (a host build that
has built them: the shaders, the version header); a file generated at build
time is checked when --host has it at the same place and counted as not
checked otherwise.  The vendored libraries (tools/toolchain/deps) keep their
own warnings and are not checked.

  python3 -I tools/andcc.py --host BUILD --out DIR [FILE ...]
      FILEs (relative to the repository) alone, else every file
  python3 -I tools/andcc.py --host BUILD --db compile_commands.json [--db-root R]
      an existing database instead of the configure (R: the source folder
      its paths name, mapped to this repository)

The NDK: ANDROID_NDK_ROOT, else ANDROID_NDK_HOME, else
tools/toolchain/android.env (tools/fetch_android.sh), as
cmake/toolchains/android-arm64.cmake finds it.  With none, or with an NDK but without the
Android libraries tools/fetch_deps.sh fetches (a CI runner's image), "andcc: SKIP: ..."
and exit 77.  Exit 0 clean, 1 on a finding or a failed configure.
"""
import argparse
import concurrent.futures
import json
import os
import re
import shlex
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRESET = "android-arm64"
DEPS = "tools/toolchain/deps/"
RC = "ICO_RC_TOOLS"
MEM = 4 << 30  # one clang's address space cap
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.M)


def find_ndk(envfile):
    for var in ("ANDROID_NDK_ROOT", "ANDROID_NDK_HOME"):
        v = os.environ.get(var)
        if v and os.path.exists(os.path.join(v, "build/cmake/android.toolchain.cmake")):
            return v, var
    env = envfile
    if os.path.exists(env):
        for line in open(env, encoding="utf-8"):
            if line.startswith("ANDROID_NDK_ROOT="):
                v = line.split("=", 1)[1].strip().strip('"')
                if os.path.exists(os.path.join(v, "build/cmake/android.toolchain.cmake")):
                    return v, os.path.relpath(env, ROOT)
    return None, None


def configure(out, ndk):
    """the android-arm64 preset configured (no build) into out; its database"""
    os.makedirs(out, exist_ok=True)
    cache = os.path.join(out, "CMakeCache.txt")
    if os.path.exists(cache):
        os.remove(cache)  # a fresh configure: no cached answer from an older tree
    cmd = ["cmake", "--preset", PRESET, "-B", out, "-DANDROID_NDK=" + ndk,
           "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", "-DCMAKE_C_COMPILER_LAUNCHER="]
    r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stdout.write("andcc: the configure failed (%s)\n%s%s" % (" ".join(cmd), r.stdout[-3000:],
                                                                     r.stderr[-3000:]))
        return None
    return os.path.join(out, "compile_commands.json")


def rc_reach():
    """the files ICO_RC_TOOLS reaches: names it, or includes (by name, any
    depth) a header that does"""
    texts = {}
    for top in ("port", "ico2"):
        for d, _, fs in os.walk(os.path.join(ROOT, top)):
            for f in fs:
                if f.endswith((".c", ".h")):
                    p = os.path.join(d, f)
                    texts[p] = open(p, encoding="utf-8", errors="replace").read()
    hit = {p for p, t in texts.items() if RC in t}
    names = {os.path.basename(p) for p in hit if p.endswith(".h")}
    grown = True
    while grown:
        grown = False
        for p, t in texts.items():
            if p in hit:
                continue
            if any(os.path.basename(i) in names for i in INCLUDE_RE.findall(t)):
                hit.add(p)
                if p.endswith(".h"):
                    names.add(os.path.basename(p))
                grown = True
    return hit


def flags_of(entry, build, host):
    """the entry's compile line, syntax only: no output, no dependency file,
    each include folder of the configure's build folder followed by --host's"""
    args = entry["arguments"] if "arguments" in entry else shlex.split(entry["command"])
    out = [args[0]]
    skip = False
    for a in args[1:]:
        if skip:
            skip = False
            continue
        if a in ("-o", "-MF", "-MT", "-MQ"):
            skip = True
            continue
        if a in ("-c", "-MD", "-MMD") or a == entry["file"]:
            continue
        out.append(a)
        if a.startswith("-I") and a[2:].startswith(build + "/"):
            out.append("-I" + host + a[2 + len(build):])
    return out


def check_one(cmd, cwd, path):
    def cap():
        import resource
        resource.setrlimit(resource.RLIMIT_AS, (MEM, MEM))
    r = subprocess.run(cmd + ["-fsyntax-only", path], cwd=cwd, capture_output=True, text=True,
                       preexec_fn=cap)
    return r.returncode == 0, r.stderr


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--host", required=True, help="a host build that has built the generated headers")
    ap.add_argument("--out", help="the configure's folder (the database made fresh)")
    ap.add_argument("--db", help="an existing compile database instead of the configure")
    ap.add_argument("--db-root", help="the source folder the --db's paths name")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--ndk-env", default=os.path.join(ROOT, "tools/toolchain/android.env"),
                    help="the file tools/fetch_android.sh writes (tests: another)")
    ap.add_argument("--deps-dir", default=os.path.join(ROOT, "tools/toolchain/deps/sdl3/android-arm64"),
                    help="the Android libraries tools/fetch_deps.sh fetches (tests: another)")
    ap.add_argument("files", nargs="*")
    a = ap.parse_args(argv)
    t0 = time.time()
    ndk, where = find_ndk(a.ndk_env)
    if ndk is None:
        print("andcc: SKIP: no Android NDK (ANDROID_NDK_ROOT, ANDROID_NDK_HOME or "
              "tools/toolchain/android.env; tools/fetch_android.sh installs one)")
        return 77
    if a.db is None and not os.path.isdir(a.deps_dir):
        # an NDK alone is not the Android build's toolchain (a CI runner's image
        # has one): the preset's configure needs the fetched libraries too
        print("andcc: SKIP: an Android NDK (%s) but not the Android libraries the configure needs "
              "(%s; tools/fetch_deps.sh fetches them)" % (where, os.path.relpath(a.deps_dir, ROOT)))
        return 77
    if (a.out is None) == (a.db is None):
        ap.error("one of --out (configure) or --db")
    host = os.path.abspath(a.host)
    if a.db:
        db = a.db
        src = os.path.abspath(a.db_root or ROOT)
    else:
        db = configure(os.path.abspath(a.out), ndk)
        if db is None:
            return 1
        src = ROOT
    build = os.path.dirname(os.path.abspath(db))
    entries = json.load(open(db, encoding="utf-8"))
    print("andcc: NDK %s (%s), database %s (%d entries%s)" % (
        ndk, where, db, len(entries), ", configured now" if not a.db else ""))

    def here(p):
        return ROOT + p[len(src):] if p.startswith(src + "/") else p

    want = {os.path.join(ROOT, f) for f in a.files}
    jobs, vendored, missing = [], 0, []
    reach = rc_reach()
    for e in entries:
        f = e["file"]
        if not f.endswith(".c"):
            continue
        rel = f[len(src) + 1:] if f.startswith(src + "/") else None
        if rel is not None and rel.startswith(DEPS):
            vendored += 1
            continue
        if f.startswith(build + "/"):
            path = host + f[len(build):]  # generated at build time: --host's copy
            if not os.path.exists(path):
                missing.append(f[len(build) + 1:])
                continue
        elif rel is not None:
            path = os.path.join(ROOT, rel)
        else:
            continue
        if want and path not in want:
            continue
        cmd = [here(x) if x.startswith("/") else
               (x[:2] + here(x[2:]) if x.startswith(("-I", "-D")) else x) for x in flags_of(e, build, host)]
        jobs.append((path, cmd, e["directory"], False))
        if path in reach:
            jobs.append((path, cmd + ["-D%s=1" % RC], e["directory"], True))
    if want:
        found = {p for p, _, _, _ in jobs}
        for p in sorted(want - found):
            print("andcc: FAIL %s: not a file of the Android program's database" % os.path.relpath(p, ROOT))
        if want - found:
            return 1
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, a.jobs)) as ex:
        futs = {ex.submit(check_one, cmd, cwd, path): (path, rc) for path, cmd, cwd, rc in jobs}
        for fu in concurrent.futures.as_completed(futs):
            path, rc = futs[fu]
            ok, err = fu.result()
            if not ok:
                bad += 1
                print("andcc: FAIL %s%s\n%s" % (os.path.relpath(path, ROOT), " (ICO_RC_TOOLS=1)" if rc else "",
                                                err[-2000:]))
    files = len({p for p, _, _, _ in jobs})
    print("andcc: %d files checked (%d also with %s=1), %d findings; %d vendored files not checked; "
          "%d generated files not in %s, not checked%s; %.0f s" % (
              files, sum(1 for j in jobs if j[3]), RC, bad, vendored, len(missing), host,
              (" (" + ", ".join(sorted(missing)[:3]) + (", ..." if len(missing) > 3 else "") + ")") if missing else "",
              time.time() - t0))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
