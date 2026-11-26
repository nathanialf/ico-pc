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

The scan reads a whole file, not a line at a time, so a `-P` that ends its
line and names its script on the next is followed.  In a tools/ shell
script (backslash-continued lines joined), a `-P` whose argument holds a
literal port/ or cmake/ ....cmake path names that script.  In a command
that runs CMake (a word `cmake`, `cmake.exe`, a `$CMAKE...` variable, or a
variable the file assigned from one, as cm="$(command -v cmake)"), any
other `-P` argument is resolved from the file's own `name=...` assignment
of such a path (`-P "$name"`), and FAILS when it cannot be.  A `-P` in a
command that runs no CMake (`pwd -P`, `zipalign -P 16`) is not a script.

Every run first runs the guard's self-test (in-memory trees: the line-end
`-P`, the shell `-P "$var"`, an unresolved shell `-P`, the commands that
are not CMake, and a clean control), and fails when the guard misjudges any.

  python3 -I tools/check_cmake_policy.py [ROOT]
  python3 -I tools/check_cmake_policy.py --selftest
Exit 0 clean, 1 on any script without the line, any -P not resolved, or a
self-test case misjudged.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MIN = (3, 10)
P_RE = re.compile(r"(?:^|\s)-P\s+(\"[^\"]*\"|[^\s)]+)")
# a shell word that runs CMake: cmake, cmake.exe, a path ending in one, or
# a $CMAKE... / ${CMAKE...} variable (not an assignment CMAKE=...)
SH_CMAKE_RE = re.compile(r"(?:^|[\s\"'/(])(?:cmake(?:\.exe)?|\$\{?CMAKE[A-Za-z0-9_]*\}?)(?=[\s\"')]|$)")
SH_PATH_RE = re.compile(r"((?:port|cmake)/[A-Za-z0-9_/.-]+\.cmake)")
SH_VAR_RE = re.compile(r"^\s*\"?\$\{?([A-Za-z_][A-Za-z0-9_]*)\}?\"?\s*$")
SH_SET_RE = re.compile(r"(?:^|[\s;])(?:local\s+|export\s+)?([A-Za-z_][A-Za-z0-9_]*)=(.*)$")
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


def code_text(text):
    """the file with CMake # comments taken out, its lines kept"""
    return "\n".join(t for _, t in code_lines(text))


def shell_commands(text):
    """(first line number, logical command): shell # comment lines dropped,
    backslash-continued lines joined"""
    out = []
    cur, start = [], 0
    for n, line in enumerate(text.split("\n"), 1):
        if not cur and line.lstrip().startswith("#"):
            continue
        if not cur:
            start = n
        if line.endswith("\\"):
            cur.append(line[:-1])
            continue
        cur.append(line)
        out.append((start, " ".join(cur)))
        cur = []
    if cur:
        out.append((start, " ".join(cur)))
    return out


def shell_sets(text):
    """(variable -> the repo paths (port/, cmake/ ....cmake) a shell file
    assigns it, the variables it assigns a CMake program: cm="$(command -v
    cmake)")"""
    sets, progs = {}, set()
    for _, cmd in shell_commands(text):
        m = SH_SET_RE.search(cmd)
        if m:
            paths = SH_PATH_RE.findall(m.group(2))
            for p in paths:
                sets.setdefault(m.group(1), set()).add(p)
            if not paths and SH_CMAKE_RE.search(m.group(2)):
                progs.add(m.group(1))
    return sets, progs


def runs_cmake(cmd, progs):
    """whether a shell command runs CMake"""
    if SH_CMAKE_RE.search(cmd):
        return True
    return any(re.search(r"\$\{?%s\b" % re.escape(v), cmd) for v in progs)


SH_P_RE = re.compile(r"(?:^|\s)-P\s+")


def shell_word(cmd, i):
    """the shell word that starts at cmd[i]: quotes and $( ) kept whole"""
    j, depth, quote = i, 0, None
    while j < len(cmd):
        c = cmd[j]
        if quote:
            if c == quote:
                quote = None
            elif c == "$" and cmd.startswith("$(", j) and quote == '"':
                depth += 1
                j += 1
        elif c in "\"'":
            quote = c
        elif cmd.startswith("$(", j):
            depth += 1
            j += 1
        elif c == ")" and depth > 0:
            depth -= 1
        elif depth == 0 and (c.isspace() or c in ";|&)"):
            break
        j += 1
    return cmd[i:j]


def shell_targets(text, files):
    """(line, argument, scripts) for every -P of a command that runs CMake"""
    sets, progs = shell_sets(text)
    out = []
    for n, cmd in shell_commands(text):
        cmake = runs_cmake(cmd, progs)
        for m in SH_P_RE.finditer(cmd):
            arg = shell_word(cmd, m.end())
            paths = SH_PATH_RE.findall(arg)
            if not paths and not cmake:
                continue
            if not paths:
                v = SH_VAR_RE.match(arg)
                paths = sorted(sets.get(v.group(1), ())) if v else []
            out.append((n, arg, sorted(p for p in paths if p in files)))
    return out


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


def definitions(texts, scanned, files):
    """variable -> the repo-relative values a CMake file set() it to"""
    defs = {}
    for rel in scanned:
        if rel.endswith(".sh"):
            continue
        for _, line in code_lines(texts(rel)):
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


def scan(files, texts):
    """(the -P scripts with where each is run, the problems) of a tree:
    files the repo-relative paths, texts(rel) a file's text"""
    scanned = [f for f in sorted(files)
               if f.endswith(".cmake") or os.path.basename(f) == "CMakeLists.txt"
               or (f.startswith("tools/") and f.endswith(".sh"))]
    defs = definitions(texts, scanned, files)
    scripts = {}
    bad = []
    for rel in scanned:
        text = texts(rel)
        if rel.endswith(".sh"):
            found = shell_targets(text, files)
        else:
            body = code_text(text)
            found = [(body.count("\n", 0, m.start()) + 1 + (body[m.start()] == "\n"),
                      m.group(1), resolve(m.group(1), rel, files, defs))
                     for m in P_RE.finditer(body)]
        for n, arg, got in found:
            if not got:
                bad.append("%s:%d: -P %s: cannot tell which script it runs" % (rel, n, arg))
            for g in got:
                scripts.setdefault(g, "%s:%d" % (rel, n))
    for s in sorted(scripts):
        why = opens_with_policy(texts(s))
        if why:
            bad.append("%s (run with -P at %s): %s" % (s, scripts[s], why))
    return scripts, bad


def check(root):
    files = set(tracked(root))

    def texts(rel):
        with open(os.path.join(root, rel), errors="replace") as fh:
            return fh.read()

    scripts, bad = scan(files, texts)
    for b in bad:
        print("check_cmake_policy: " + b)
    print("check_cmake_policy: %d -P scripts, %d problems" % (len(scripts), len(bad)))
    return 1 if bad else 0


GOOD = "cmake_policy(VERSION 3.10)\nmessage(STATUS ok)\n"
BARE = "message(STATUS no policy line)\n"

# (name, tree, the -P scripts the scan must find, the problems it must report)
SELFTEST = [
    ("a -P that ends its line, in a CMakeLists.txt", {
        "CMakeLists.txt": 'add_custom_command(OUTPUT x\n'
                          '    COMMAND "${CMAKE_COMMAND}" "-DIN=a" -P\n'
                          '            "${CMAKE_CURRENT_SOURCE_DIR}/port/ui/embed.cmake"\n'
                          '    DEPENDS a)\n',
        "port/ui/embed.cmake": BARE}, ["port/ui/embed.cmake"], 1),
    ("a -P that ends its line before a comment line", {
        "port/ui/CMakeLists.txt": 'add_custom_command(OUTPUT x\n'
                                  '    COMMAND "${CMAKE_COMMAND}" -P # the script:\n'
                                  '    # (it embeds the font)\n'
                                  '            "${CMAKE_CURRENT_SOURCE_DIR}/embed.cmake")\n',
        "port/ui/embed.cmake": BARE}, ["port/ui/embed.cmake"], 1),
    ("a shell -P \"$var\" assigned a port/ path", {
        "tools/run.sh": '#!/bin/sh\n'
                        's="$(winpath "$SRC/port/render/test/a.cmake")"\n'
                        '"$CMAKE_BIN" -DMODE=on \\\n'
                        '    -P "$s"\n',
        "port/render/test/a.cmake": BARE}, ["port/render/test/a.cmake"], 1),
    ("a shell -P ${var} in a local assignment", {
        "tools/run.sh": 'f() {\n'
                        '    local vst\n'
                        '    vst=port/render/test/a.cmake\n'
                        '    cmake -P ${vst}\n'
                        '}\n',
        "port/render/test/a.cmake": BARE}, ["port/render/test/a.cmake"], 1),
    ("a shell -P the guard cannot resolve", {
        "tools/run.sh": 'cmake -P "$somewhere_else"\n'}, [], 1),
    ("a shell -P in a command through a variable holding cmake", {
        "tools/run.sh": 'cm="$(command -v cmake || true)"\n'
                        'v="$("$cm" -DX=1 -P "$s" 2>&1)"\n'}, [], 1),
    ("commands that run no CMake", {
        "tools/run.sh": 'TC="$(cd "$ROOT/tools/toolchain" && pwd -P)"\n'
                        'CMAKE="$(cd "$ROOT" && pwd -P)"\n'
                        'run "$bt/zipalign" -P 16 -f 4 in out\n'}, [], 0),
    ("control: the same calls, scripts with the line", {
        "CMakeLists.txt": 'add_custom_command(OUTPUT x\n'
                          '    COMMAND "${CMAKE_COMMAND}" -P\n'
                          '            "${CMAKE_CURRENT_SOURCE_DIR}/port/ui/embed.cmake")\n',
        "tools/run.sh": 's="$SRC/port/render/test/a.cmake"\n"$CMAKE_BIN" -P "$s"\n',
        "port/ui/embed.cmake": GOOD,
        "port/render/test/a.cmake": GOOD},
     ["port/render/test/a.cmake", "port/ui/embed.cmake"], 0),
    ("control: the path on the -P line", {
        "CMakeLists.txt": 'execute_process(COMMAND "${CMAKE_COMMAND}" -P '
                          '"${CMAKE_SOURCE_DIR}/cmake/x.cmake")\n',
        "cmake/x.cmake": BARE}, ["cmake/x.cmake"], 1),
]


def selftest():
    wrong = 0
    for name, tree, want_scripts, want_bad in SELFTEST:
        scripts, bad = scan(set(tree), lambda rel, t=tree: t[rel])
        if sorted(scripts) != sorted(want_scripts) or len(bad) != want_bad:
            wrong += 1
            print("check_cmake_policy: self-test FAIL: %s: scripts %s want %s, %d problems "
                  "want %d" % (name, sorted(scripts), sorted(want_scripts), len(bad), want_bad))
            for b in bad:
                print("check_cmake_policy:   " + b)
    print("check_cmake_policy: self-test %d of %d cases right" % (len(SELFTEST) - wrong,
                                                                  len(SELFTEST)))
    return 1 if wrong else 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        sys.exit(selftest())
    rc = selftest()
    sys.exit(check(sys.argv[1] if len(sys.argv) > 1 else ROOT) | rc)
