#!/usr/bin/env python3
"""andcc_test.py: tools/andcc.py's own rules, with a fake NDK and a fake cmake.

Written into the current folder (the build folder, ctest andcc_selftest):
  - no NDK (no variable, --ndk-env a missing file): "andcc: SKIP" and 77
  - an NDK without the Android libraries (--deps-dir a missing folder): the same
  - a fake NDK and a cmake on PATH that answers the configure with a
    database of its own: the configure asked for the android-arm64 preset
    into --out with the NDK, a file generated at build time checked from
    --host's copy with --host's include folder after the configure's, an
    error found (exit 1, the file named), a generated file --host lacks and
    a vendored file counted as not checked, a failed configure exit 1
The compiles are the host's cc, syntax only.  No Android, no build.
"""
import json
import os
import shutil
import stat
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, "tools/andcc.py")
HERE = os.path.abspath(os.path.join(os.getcwd(), "andcc_test"))
failures = 0


def check(cond, what, out=""):
    global failures
    if not cond:
        failures += 1
        print("FAIL: %s\n%s" % (what, out))


def write(path, text, mode=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)
    if mode:
        os.chmod(path, os.stat(path).st_mode | mode)


def run(args, env):
    r = subprocess.run([sys.executable, "-I", TOOL] + args, env=env, capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def main():
    if os.path.isdir(HERE):
        shutil.rmtree(HERE)
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if cc is None:
        print("andcc_test: no host C compiler")
        return 1
    base = {k: v for k, v in os.environ.items() if k not in ("ANDROID_NDK_ROOT", "ANDROID_NDK_HOME")}
    missing_env = os.path.join(HERE, "no-android.env")

    # no NDK: a visible skip
    rc, out = run(["--host", HERE, "--out", os.path.join(HERE, "out"), "--ndk-env", missing_env], base)
    check(rc == 77 and "andcc: SKIP: no Android NDK" in out, "no NDK: skip and 77", out)

    # a fake NDK, a host build with the generated files, a fake cmake
    ndk = os.path.join(HERE, "ndk")
    write(os.path.join(ndk, "build/cmake/android.toolchain.cmake"), "# fake\n")
    host = os.path.join(HERE, "host")
    out_dir = os.path.join(HERE, "out")
    write(os.path.join(host, "inc/gen_hdr.h"), "#define GEN_VALUE 3\n")
    write(os.path.join(host, "gen/good.c"), '#include "gen_hdr.h"\nint good(void) { return GEN_VALUE; }\n')
    write(os.path.join(host, "gen/bad.c"), "int bad(void) { return undeclared_name; }\n")
    entries = [
        {"directory": out_dir, "file": os.path.join(out_dir, "gen/good.c"),
         "command": "%s -I%s/inc -o gen/good.o -c %s/gen/good.c" % (cc, out_dir, out_dir)},
        {"directory": out_dir, "file": os.path.join(out_dir, "gen/bad.c"),
         "command": "%s -I%s/inc -o gen/bad.o -c %s/gen/bad.c" % (cc, out_dir, out_dir)},
        {"directory": out_dir, "file": os.path.join(out_dir, "gen/absent.c"),
         "command": "%s -o gen/absent.o -c %s/gen/absent.c" % (cc, out_dir)},
        {"directory": out_dir, "file": os.path.join(ROOT, "tools/toolchain/deps/vendored.c"),
         "command": "%s -o v.o -c %s/tools/toolchain/deps/vendored.c" % (cc, ROOT)},
    ]
    bindir = os.path.join(HERE, "bin")
    write(os.path.join(HERE, "db.json"), json.dumps(entries))
    write(os.path.join(bindir, "cmake"),
          "#!/bin/sh\n"
          "echo \"$@\" > '%s/cmake-args.txt'\n"
          "[ -f '%s/fail' ] && exit 3\n"
          "cp '%s/db.json' '%s/compile_commands.json'\n" % (HERE, HERE, HERE, out_dir),
          stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    env = dict(base, ANDROID_NDK_ROOT=ndk, PATH=bindir + os.pathsep + base.get("PATH", ""))
    # an NDK but not the Android libraries (a CI runner's image): said, and 77
    rc, out = run(["--host", host, "--out", out_dir, "--ndk-env", missing_env,
                   "--deps-dir", os.path.join(HERE, "no-deps")], env)
    check(rc == 77 and "andcc: SKIP: an Android NDK" in out and "not the Android libraries" in out,
          "an NDK without the libraries: skip and 77", out)
    args = ["--host", host, "--out", out_dir, "--ndk-env", missing_env, "--deps-dir", HERE,
            "--jobs", "2"]
    rc, out = run(args, env)
    said = open(os.path.join(HERE, "cmake-args.txt"), encoding="utf-8").read()
    check("--preset android-arm64" in said and "-B " + out_dir in said and "-DANDROID_NDK=" + ndk in said,
          "the configure: the preset, --out and the NDK", said)
    check(rc == 1, "an error found: exit 1", out)
    fails = [ln for ln in out.splitlines() if ln.startswith("andcc: FAIL")]
    check(len(fails) == 1 and "gen/bad.c" in fails[0], "the bad file alone named", out)
    check("undeclared_name" in out, "the compiler's words kept", out)
    check("2 files checked" in out, "good.c (its header from --host's include folder) and bad.c checked", out)
    check("1 vendored files not checked" in out and "1 generated files not in" in out and "gen/absent.c" in out,
          "the files not checked counted and named", out)

    # the bad file fixed: clean
    write(os.path.join(host, "gen/bad.c"), "int bad(void) { return 0; }\n")
    rc, out = run(args, env)
    check(rc == 0 and "0 findings" in out, "clean: exit 0", out)

    # a failed configure
    write(os.path.join(HERE, "fail"), "")
    rc, out = run(args, env)
    check(rc == 1 and "the configure failed" in out, "a failed configure: exit 1", out)

    if failures:
        print("andcc_test: %d failures" % failures)
        return 1
    print("andcc_test: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
