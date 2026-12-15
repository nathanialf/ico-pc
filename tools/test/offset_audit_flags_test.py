#!/usr/bin/env python3
"""tools/test/offset_audit_flags_test.py: offset_audit.split_flags.

The audits (tools/offset_audit.py, tools/template_audit.py) preprocess each
game unit again with the flags of its compile command.  A preprocessor option
written as two arguments (`-include FILE`, `-isystem DIR`) must stay with its
value: once the value went to the other list, `-include` took the option after
it for a file name and every unit failed to preprocess.  Then the real thing:
a file preprocessed with a force-included header through the split flags.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import offset_audit as oa  # noqa: E402

fails = 0


def check(name, cond, detail=""):
    global fails
    if not cond:
        fails += 1
        print("FAIL %s %s" % (name, detail))


def main():
    src = "/src/ico2/common/src/DObj.c"
    args = ["-DICO_HOST=1", "-I/src/ico2/common/include", "-isystem", "/sdl/include", "-g", "-O2",
            "-std=gnu11", "-Wall", "-Wno-error=format", "-fsigned-char", "-include",
            "/src/port/platform/glibc_floor.h", "-fmacro-prefix-map=/src/ico2/common/=", "-MD",
            "-MT", "CMakeFiles/ico_common.dir/DObj.c.o", "-MF", "DObj.c.o.d", "-o",
            "CMakeFiles/ico_common.dir/DObj.c.o", "-c", src]
    pp, opts = oa.split_flags(args, src, "/build")
    check("two-argument options keep their value, in order",
          pp == ["-DICO_HOST=1", "-I/src/ico2/common/include", "-isystem", "/sdl/include",
                 "-include", "/src/port/platform/glibc_floor.h",
                 "-fmacro-prefix-map=/src/ico2/common/="], repr(pp))
    check("the others: kept options only", opts == ["-std=gnu11", "-Wno-error=format",
                                                    "-fsigned-char"], repr(opts))
    pp, opts = oa.split_flags(["-I", "inc", "-D", "A=1", "-U", "B", "-includepre.h", "-imacros",
                               "m.h", "-idirafter", "after", "-c", "x.c", "-o", "x.o"],
                              "/build/x.c", "/build")
    check("every spelling", pp == ["-I", "inc", "-D", "A=1", "-U", "B", "-includepre.h",
                                   "-imacros", "m.h", "-idirafter", "after"] and opts == [],
          repr((pp, opts)))
    pp, opts = oa.split_flags(["-include"], "/x.c", "/")
    check("a dangling option does not raise", pp == ["-include"] and opts == [])

    # the real thing: the compiler, a force-included header, a prefix map after it
    cc = os.environ.get("CC", "cc")
    with tempfile.TemporaryDirectory(prefix="oaflags.", dir=os.environ.get("TMPDIR") or None) as d:
        with open(os.path.join(d, "pre.h"), "w") as f:
            f.write("#define FROM_PRE 42\n")
        with open(os.path.join(d, "u.c"), "w") as f:
            f.write("int v = FROM_PRE;\n")
        u = os.path.join(d, "u.c")
        pp, opts = oa.split_flags(["-DX=1", "-include", os.path.join(d, "pre.h"),
                                   "-fmacro-prefix-map=%s/=" % d, "-std=gnu11", "-o", "u.o", "-c",
                                   u], u, d)
        try:
            text = oa.preprocess(u, {"cc": cc, "dir": d, "pp": pp, "opts": opts}, audit=False)
        except RuntimeError as e:
            text = ""
            check("the unit preprocesses with its force-included header", False, str(e)[-300:])
        check("the header's macro reached the unit", "int v = 42;" in text, text[-200:])
        # the form before the fix, to show the test can fail: the value in the other list
        r = subprocess.run([cc, "-E", "-include", "-fmacro-prefix-map=%s/=" % d,
                            os.path.join(d, "pre.h"), u], capture_output=True, text=True)
        check("the split form fails as CI's did (the test's own control)", r.returncode != 0)
    if fails:
        print("offset_audit_flags_test: %d failure(s)" % fails)
        return 1
    print("offset_audit_flags_test: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
