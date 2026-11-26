#!/usr/bin/env python3
"""check_cmake_policy.py: every `cmake -P` script reads its conditions the same
way under every CMake the project runs.

The int build runs its tests with the system CMake (3.31 on the build host),
CI and the release with tools/toolchain's (4.x).  A script run with `-P`
starts with no policy set: CMake 3.31 then takes every policy unset (the OLD
behaviour), CMake 4 takes every policy of CMake 3.5 or earlier as NEW
(CMP0000-CMP0065).  So `if(expect STREQUAL "same")` after a
`RESULT_VARIABLE same` reads the quoted word as the variable on 3.31
(CMP0054 OLD) and as the word on 4.x: a check that covers less on one CMake
and passes there (rd_noplanes_ab's expect=same rule covered its first
fixture only under 3.31).  CMP0057 (IN_LIST) and CMP0007 (empty list fields)
differ the same way.

The rule: the first command of every script a CMake file or a tools/ shell
script runs with `-P` is `cmake_policy(VERSION 3.10)` (every policy of 3.10
or earlier NEW under both, nothing later: the two CMakes then agree) or a
cmake_minimum_required / cmake_policy(VERSION x) with x at least 3.10.  A
script that is also include()d at configure time (cmake/IcoVersion.cmake)
may open with `if(CMAKE_SCRIPT_MODE_FILE ...)` holding that line, so the
configure's own policies are not lowered.

A `-P` argument this guard cannot resolve to a file of the repository (a
variable it cannot follow) FAILS, so no script escapes the rule by its
spelling.  Resolution: ${CMAKE_SOURCE_DIR}, ${CMAKE_CURRENT_SOURCE_DIR}
(the CMakeLists.txt folder that includes the file, or the file's own),
${CMAKE_CURRENT_LIST_DIR}, and a variable the same file set() to a path.

  python3 -I tools/check_cmake_policy.py [ROOT]
Exit 0 clean, 1 on any script without the line or any -P not resolved.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MIN = (3, 10)
P_RE = re.compile(r"(?:^|\s)-P\s+(\"[^\"]*\"|[^\s)]+)")
SET_RE = re.compile(r"\bset\(\s*([A-Za-z_][A-Za-z0-9_]*)\s+\"(\$\{[^\"]*)\"\s*\)")
VAR_RE = re.compile(r"\$\{([A-Za-z_][A-Za-z0-9_]*)\}")
CMD_RE = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)\s*\(([^)]*)\)")
VER_RE = re.compile(r"^\s*VERSION\s+(\d+)\.(\d+)")


def tracked(root):
    out = subprocess.run(["git", "-C", root, "ls-files"], capture_output=True, text=True,
                         check=True).stdout.split("\n")
    return [f for f in out if f and not f.startswith("ico2/")]


def code_lines(text):
    """(line number, text) with CMake # comments taken out"""
    for n, line in enumerate(text.split("\n"), 1):
        yield n, re.sub(r"#.*$", "", line)


def cmakelists_dir(rel, files):
    """the folder of the nearest CMakeLists.txt at or above rel's folder"""
    d = os.path.dirname(rel)
    while True:
        cand = os.path.join(d, "CMakeLists.txt") if d else "CMakeLists.txt"
        if cand in files:
            return d
        if not d:
            return ""
        d = os.path.dirname(d)


def expand(value, rel, files, defs, depth=0):
    """every repo-relative spelling value can take in rel's context"""
    m = VAR_RE.search(value)
    if not m:
        return [value]
    v = m.group(1)
    if v in ("CMAKE_SOURCE_DIR",):
        reps = ["."]
    elif v in ("CMAKE_CURRENT_SOURCE_DIR", "CMAKE_CURRENT_LIST_DIR"):
        reps = sorted({os.path.dirname(rel) or ".", cmakelists_dir(rel, files) or "."})
    elif v in defs and depth < 4:
        reps = sorted(defs[v])
    else:
        return []
    out = []
    for r in reps:
        out += expand(value[:m.start()] + r + value[m.end():], rel, files, defs, depth + 1)
    return out


def resolve(arg, rel, files, defs):
    """the repo-relative scripts a -P argument can name (empty: not resolved)"""
    arg = arg.strip('"')
    got = set()
    for c in expand(arg, rel, files, defs):
        if not c.endswith(".cmake"):
            continue
        for base in (os.path.dirname(rel), ""):
            n = os.path.normpath(os.path.join(base, c))
            if n in files:
                got.add(n)
                break
    return sorted(got)


def definitions(root, scanned, files):
    """variable -> the repo-relative values a CMake file set() it to"""
    defs = {}
    for rel in scanned:
        if rel.endswith(".sh"):
            continue
        with open(os.path.join(root, rel), errors="replace") as fh:
            text = fh.read()
        for _, line in code_lines(text):
            for var, value in SET_RE.findall(line):
                for e in expand(value, rel, files, {}):
                    defs.setdefault(var, set()).add(os.path.normpath(e))
    return defs


def opens_with_policy(text):
    """None when the script's first command sets the policies, else a reason"""
    cmds = CMD_RE.findall("\n".join(t for _, t in code_lines(text)))
    if not cmds:
        return "no command"
    name, args = cmds[0][0].lower(), cmds[0][1]
    if name == "if" and "CMAKE_SCRIPT_MODE_FILE" in args and len(cmds) > 1:
        name, args = cmds[1][0].lower(), cmds[1][1]
    if name in ("cmake_policy", "cmake_minimum_required"):
        m = VER_RE.match(args)
        if m and (int(m.group(1)), int(m.group(2))) >= MIN:
            return None
    return "its first command is %s(%s), not cmake_policy(VERSION 3.10)" % (name, args.strip())


def check(root):
    files = set(tracked(root))
    scanned = [f for f in sorted(files)
               if f.endswith(".cmake") or os.path.basename(f) == "CMakeLists.txt"
               or (f.startswith("tools/") and f.endswith(".sh"))]
    defs = definitions(root, scanned, files)
    scripts = {}
    bad = []
    for rel in scanned:
        with open(os.path.join(root, rel), errors="replace") as fh:
            text = fh.read()
        shell = rel.endswith(".sh")
        for n, line in (enumerate(text.split("\n"), 1) if shell else code_lines(text)):
            for m in P_RE.finditer(line):
                arg = m.group(1)
                if shell:
                    mm = re.search(r"((?:port|cmake)/[A-Za-z0-9_/]+\.cmake)", arg)
                    if not mm:
                        continue
                    got = [mm.group(1)] if mm.group(1) in files else []
                else:
                    got = resolve(arg, rel, files, defs)
                if not got:
                    bad.append("%s:%d: -P %s: cannot tell which script it runs" % (rel, n, arg))
                for g in got:
                    scripts.setdefault(g, "%s:%d" % (rel, n))
    for s in sorted(scripts):
        with open(os.path.join(root, s), errors="replace") as fh:
            why = opens_with_policy(fh.read())
        if why:
            bad.append("%s (run with -P at %s): %s" % (s, scripts[s], why))
    for b in bad:
        print("check_cmake_policy: " + b)
    print("check_cmake_policy: %d -P scripts, %d problems" % (len(scripts), len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(check(sys.argv[1] if len(sys.argv) > 1 else ROOT))
