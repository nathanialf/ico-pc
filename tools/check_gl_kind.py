#!/usr/bin/env python3
"""check_gl_kind.py: the OpenGL library's two kinds are told apart on purpose.

The OpenGL library (port/rhi/gl) runs as two backends: OpenGL
(RHI_BACKEND_OPENGL, "opengl") and OpenGL ES (RHI_BACKEND_OPENGL_ES,
"opengles").  Behaviour that belongs to the library as a whole (one context
current on one thread, the GL error codes, the deferred compiles, the depth
copies) tests rhi_backend_is_gl(kind) (port/rhi/rhi.h), so a comparison with
RHI_BACKEND_OPENGL alone outside port/rhi is either a site still to convert
or one that must tell the two apart (the shader column, the desktop
window's attributes): the latter are listed by hand.

Findings, in every C source under port/ but port/rhi/ (the library and its
dispatcher name their own kinds) and port/third_party/:
  compare   RHI_BACKEND_OPENGL on either side of == or !=
  case      `case RHI_BACKEND_OPENGL:` with no `case RHI_BACKEND_OPENGL_ES:`
            within CASE_WINDOW lines of it (a switch on the kind gives OpenGL
            ES its own answer, or OpenGL's by an adjacent case)
  automatic the automatic pick's fallback order (window_host.c
            s_fallbackOrder) names OpenGL ES, or is not found: the order
            every platform walks never holds it.  OpenGL ES is the player's
            choice, or Automatic's last resort on a Linux desktop alone,
            which is a rule of its own with its own test
            (gl_switch_rule.h ico_auto_last_resort; docs/port/BACKENDS.md)
Comments are not read.

tools/check_gl_kind_allow.txt lists the sites kept by hand, one a line:

    <file>  <category>  <snippet>  --  <reason>

<snippet> is a piece of the comment-stripped, space-collapsed line, so the
entry survives line moves; an entry that matches no finding is stale and an
error, so the list never outlives the code; every entry needs a reason.

  python3 -I tools/check_gl_kind.py [--root DIR] [--allow FILE] [--list]
  python3 -I tools/check_gl_kind.py --selftest   the rules on fixed sources
Exit 0 clean, 1 on an unlisted finding or a stale or malformed entry.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALLOW = "tools/check_gl_kind_allow.txt"
SKIP_DIRS = ("port/rhi/", "port/third_party/")
EXTS = (".c", ".h", ".m", ".cpp", ".inc")
# lines around a `case RHI_BACKEND_OPENGL:` searched for OpenGL ES's case
CASE_WINDOW = 6
FALLBACK_FILE = "port/platform/window_host.c"

KIND = r"RHI_BACKEND_OPENGL\b"
COMPARE_RE = re.compile(r"(?:==|!=)\s*" + KIND + r"|" + KIND + r"\s*(?:==|!=)")
CASE_RE = re.compile(r"\bcase\s+" + KIND + r"\s*:")
CASE_ES_RE = re.compile(r"\bcase\s+RHI_BACKEND_OPENGL_ES\s*:")
FALLBACK_RE = re.compile(r"\bs_fallbackOrder\s*\[\s*\]\s*=\s*\{([^}]*)\}")


def strip_comments(text):
    """the text with /* */ and // comments blanked (newlines kept), string
    and character literals left as they are"""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def collapse(line):
    return " ".join(line.split())


def findings_of(rel, text):
    """(rel, line number, category, collapsed line) for one file's text"""
    found = []
    if "RHI_BACKEND_OPENGL" not in text and rel != FALLBACK_FILE:
        return found
    lines = strip_comments(text).split("\n")
    for k, line in enumerate(lines):
        if COMPARE_RE.search(line):
            found.append((rel, k + 1, "compare", collapse(line)))
        if CASE_RE.search(line):
            lo, hi = max(0, k - CASE_WINDOW), min(len(lines), k + CASE_WINDOW + 1)
            if not any(CASE_ES_RE.search(lines[j]) for j in range(lo, hi)):
                found.append((rel, k + 1, "case", collapse(line)))
    if rel == FALLBACK_FILE:
        m = FALLBACK_RE.search("\n".join(lines))
        if not m:
            found.append((rel, 0, "automatic", "s_fallbackOrder not found"))
        else:
            names = re.findall(r'"([^"]*)"', m.group(1))
            for name in names:
                if name.lower() in ("opengles", "gles"):
                    line = text[:m.start()].count("\n") + 1
                    found.append((rel, line, "automatic",
                                  "s_fallbackOrder names %s" % name))
    return found


def scan(root):
    found = []
    have_fallback = False
    for dirpath, dirnames, filenames in os.walk(os.path.join(root, "port")):
        dirnames.sort()
        for fn in sorted(filenames):
            if not fn.endswith(EXTS):
                continue
            path = os.path.join(dirpath, fn)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            if rel.startswith(SKIP_DIRS):
                continue
            with open(path, encoding="latin-1") as f:
                text = f.read()
            have_fallback |= rel == FALLBACK_FILE
            found.extend(findings_of(rel, text))
    if not have_fallback:
        found.append((FALLBACK_FILE, 0, "automatic", "the file is missing"))
    return found


def read_allow(path):
    """[(file, category, snippet, reason, line number)], [errors]"""
    entries, errors = [], []
    with open(path, encoding="utf-8") as f:
        for k, raw in enumerate(f, 1):
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            head, sep, reason = line.partition("  --  ")
            parts = head.split(None, 2)
            if not sep or len(parts) != 3 or not reason.strip():
                errors.append("%s:%d: not `<file>  <category>  <snippet>  --  <reason>`" %
                              (path, k))
                continue
            entries.append((parts[0], parts[1], collapse(parts[2]), reason.strip(), k))
    return entries, errors


def judge(found, entries):
    """(unlisted findings, stale entries)"""
    used = [False] * len(entries)
    unlisted = []
    for f in found:
        hit = False
        for i, (file, cat, snip, _reason, _k) in enumerate(entries):
            if f[0] == file and f[2] == cat and snip in f[3]:
                used[i] = True
                hit = True
        if not hit:
            unlisted.append(f)
    stale = [e for i, e in enumerate(entries) if not used[i]]
    return unlisted, stale


def selftest():
    cases = [
        # (source, the categories found)
        ("if (rhi_backend() == RHI_BACKEND_OPENGL) {", ["compare"]),
        ("return k != RHI_BACKEND_OPENGL || x;", ["compare"]),
        ("return RHI_BACKEND_OPENGL == k;", ["compare"]),
        ("return rhi_backend_is_gl(k);", []),
        ("if (k == RHI_BACKEND_OPENGL_ES) {", []),
        ("/* k == RHI_BACKEND_OPENGL */ x = 1;", []),
        ("x = 1; // k == RHI_BACKEND_OPENGL", []),
        ("static RhiBackendKind s = RHI_BACKEND_OPENGL;", []),
        ("f(RHI_BACKEND_OPENGL, true);", []),
        ("switch (k) {\ncase RHI_BACKEND_OPENGL:\n    return 1;\ndefault:\n    return 0;\n}",
         ["case"]),
        ("switch (k) {\ncase RHI_BACKEND_OPENGL:\ncase RHI_BACKEND_OPENGL_ES:\n    return 1;\n}",
         []),
        ("switch (k) {\ncase RHI_BACKEND_OPENGL_ES:\n    return 2;\ncase RHI_BACKEND_OPENGL:\n"
         "    return 1;\n}", []),
        ('const char *s = "k == RHI_BACKEND_OPENGL";', ["compare"]),
    ]
    bad = 0
    for src, want in cases:
        got = [f[2] for f in findings_of("port/x.c", src)]
        if got != want:
            bad += 1
            print("selftest: %r: %s, expected %s" % (src, got, want))
    fb = [
        ('static const char *const s_fallbackOrder[] = {"d3d12", "opengl"};', []),
        ('static const char *const s_fallbackOrder[] = {"d3d12", "opengl", "opengles"};',
         ["automatic"]),
        ('static const char *const s_fallbackOrder[] = {"GLES"};', ["automatic"]),
        ("static int x;", ["automatic"]),
    ]
    for src, want in fb:
        got = [f[2] for f in findings_of(FALLBACK_FILE, src)]
        if got != want:
            bad += 1
            print("selftest: %r: %s, expected %s" % (src, got, want))
    # the allow list: a listed finding passes, an unused entry is stale
    found = [("port/a.c", 3, "compare", "if (k == RHI_BACKEND_OPENGL) {"),
             ("port/b.c", 9, "case", "case RHI_BACKEND_OPENGL:")]
    entries = [("port/a.c", "compare", "k == RHI_BACKEND_OPENGL", "why", 1),
               ("port/c.c", "compare", "k == RHI_BACKEND_OPENGL", "why", 2)]
    unlisted, stale = judge(found, entries)
    if [u[0] for u in unlisted] != ["port/b.c"] or [s[0] for s in stale] != ["port/c.c"]:
        bad += 1
        print("selftest: the allow list: unlisted %s, stale %s" % (unlisted, stale))
    total = len(cases) + len(fb) + 1
    print("check_gl_kind selftest: %d of %d cases right" % (total - bad, total))
    return 1 if bad else 0


def main(argv):
    if argv[1:2] == ["--selftest"]:
        return selftest()
    root, allow, list_all = ROOT, None, False
    args = argv[1:]
    while args:
        a = args.pop(0)
        if a == "--root" and args:
            root = args.pop(0)
        elif a == "--allow" and args:
            allow = args.pop(0)
        elif a == "--list":
            list_all = True
        else:
            print(__doc__)
            return 2
    allow = allow or os.path.join(root, ALLOW)
    found = scan(root)
    entries, errors = read_allow(allow)
    if list_all:
        for f in found:
            print("%s:%d: %s: %s" % f)
    unlisted, stale = judge(found, entries)
    for f in unlisted:
        print("%s:%d: %s: %s" % f)
    for file, cat, snip, _reason, k in stale:
        print("%s:%d: stale entry (no %s finding in %s holds \"%s\")" % (allow, k, cat, file, snip))
    for e in errors:
        print(e)
    if unlisted or stale or errors:
        print("check_gl_kind: %d unlisted, %d stale, %d malformed (use rhi_backend_is_gl, give "
              "OpenGL ES its case, or list the site with its reason in %s)" %
              (len(unlisted), len(stale), len(errors), ALLOW))
        return 1
    print("check_gl_kind: ok (%d sites kept by hand)" % len(found))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
