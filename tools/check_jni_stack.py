#!/usr/bin/env python3
"""check_jni_stack.py: Java calls on Android stay off the game's fiber stacks.

Android's runtime refuses a Java call made from a game fiber's stack (the
fiber pool, outside the thread's own stack): the call returns null with a
StackOverflowError left pending on the thread.  SDL's own Java calls never
clear it, and the thread then ends as a crash in Java code
(docs/port/PLATFORM.md, "Java calls and the game's fibers").  The game code
runs on fibers, so a Java call is made from the window's pump (the host
loop's own stack) or before the boot, never from anything the game calls.

The rules, read from the sources (no build, no game):

  locale   SDL_GetPreferredLocales (a Java call on Android: SDL's
           Android_JNI_GetLocale) appears only in port/config/sysconf.c's
           ico_sysconf_host_language and ico_sysconf_host_japanese, each
           answering from host_primed before it, and main_host.c calls
           ico_sysconf_host_prime before ico_host_init (the game's
           sceScfGetLanguage runs on a fiber)
  chain    each Java-reaching call named below is called only from the
           functions listed, down to the host loop: ico_android_restart from
           ask_restart; ask_restart from restart_step and start_back;
           restart_step from window_gfx_restart_pump; start_back from
           window_gfx_start_result; window_gfx_restart_pump from
           ico_window_switch_pump; window_gfx_start_result from
           ico_window_open; ico_window_switch_pump from ico_window_pump;
           ico_window_pump from ico_host_main's loop (main_host.c)
  guard    ico_android_restart checks the stack (jni_on_thread_stack) and
           a pending exception (jni_pending) before its first Java call

  python3 -I tools/check_jni_stack.py [--root DIR]
  python3 -I tools/check_jni_stack.py --selftest   the rules on fixed texts
Exit 0 clean, 1 on a finding.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# callee -> {file: [the functions allowed to call it]}
CHAIN = {
    "ico_android_restart": {"port/platform/window_gfx_restart.c": ["ask_restart"]},
    "ask_restart": {"port/platform/window_gfx_restart.c": ["restart_step", "start_back"]},
    "restart_step": {"port/platform/window_gfx_restart.c": ["window_gfx_restart_pump"]},
    "start_back": {"port/platform/window_gfx_restart.c": ["window_gfx_start_result"]},
    "window_gfx_restart_pump": {"port/platform/window_switch.c": ["ico_window_switch_pump"]},
    "window_gfx_start_result": {"port/platform/window_host.c": ["ico_window_open"]},
    "ico_window_switch_pump": {"port/platform/window_host.c": ["ico_window_pump"]},
    "ico_window_pump": {"port/platform/main_host.c": ["host_main"]},
}
# the files searched for callers (every C file under port/ and ico2/)
SEARCH = ("port", "ico2")
# read whatever they name (the locale and guard rules)
KEEP = ("port/config/sysconf.c", "port/platform/main_host.c",
        "port/platform/android/host_android.c")

FUNC = re.compile(r"^(?:static\s+)?(?:inline\s+)?[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\(([^;{]*?)\)\s*\n\{",
                  re.M)


def functions(text):
    """{name: body} of the top-level function definitions (a body from its
    opening brace at a line's start to the next closing brace at a line's
    start)"""
    out = {}
    for m in FUNC.finditer(text):
        start = m.end() - 1
        end = text.find("\n}", start)
        out.setdefault(m.group(1), text[start:end + 2 if end >= 0 else len(text)])
    return out


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def calls(body, name):
    return re.search(r"(?<![\w.>])%s\s*\(" % re.escape(name), body) is not None


def check_chain(sources):
    """sources: {relative path: text}; the findings"""
    found = []
    for callee, allowed in sorted(CHAIN.items()):
        for rel, text in sorted(sources.items()):
            for fn, body in functions(text).items():
                if fn == callee or not calls(body, callee):
                    continue
                if fn not in allowed.get(rel, []):
                    found.append("%s: %s calls %s (only %s may: the host loop's own stack)"
                                 % (rel, fn, callee, "; ".join(
                                     "%s in %s" % (", ".join(v), k) for k, v in allowed.items())))
        for rel, names in allowed.items():
            fns = functions(sources.get(rel, ""))
            for fn in names:
                if fn in fns and not calls(fns[fn], callee):
                    if not any(calls(fns.get(f, ""), callee) for f in names):
                        found.append("%s: none of %s calls %s any more: the rule is stale"
                                     % (rel, ", ".join(names), callee))
                        break
    return found


def check_locale(sysconf, main_host):
    found = []
    fns = functions(sysconf)
    for fn, body in fns.items():
        if not calls(body, "SDL_GetPreferredLocales"):
            continue
        if fn not in ("ico_sysconf_host_language", "ico_sysconf_host_japanese"):
            found.append("port/config/sysconf.c: %s calls SDL_GetPreferredLocales (a Java call "
                         "on Android; only the two host answers may, primed)" % fn)
            continue
        p = body.find("host_primed(")
        if p < 0 or p > body.find("SDL_GetPreferredLocales"):
            found.append("port/config/sysconf.c: %s calls SDL_GetPreferredLocales without "
                         "answering from host_primed first (the game asks from a fiber)" % fn)
    mains = functions(main_host)
    body = mains.get("host_main", "")
    p, q = body.find("ico_sysconf_host_prime("), body.find("ico_host_init(")
    if p < 0 or q < 0 or p > q:
        found.append("port/platform/main_host.c: ico_sysconf_host_prime is not called before "
                     "ico_host_init (the boot's first sceScfGetLanguage would ask Java from a "
                     "fiber)")
    return found


def check_guard(host_android):
    body = functions(host_android).get("ico_android_restart", "")
    first = body.find("SDL_GetAndroidActivity(")
    stack, pend = body.find("jni_on_thread_stack("), body.find("jni_pending(")
    if not body or first < 0 or stack < 0 or pend < 0 or stack > first or pend > first:
        return ["port/platform/android/host_android.c: ico_android_restart does not check the "
                "stack and a pending exception before its first Java call"]
    return []


def read(root, rel):
    try:
        with open(os.path.join(root, rel), encoding="utf-8", errors="replace") as f:
            return strip_comments(f.read())
    except OSError:
        return ""


def run(root):
    sources = {}
    for top in SEARCH:
        for d, _, files in os.walk(os.path.join(root, top)):
            if os.sep + "third_party" in d or os.sep + "test" in d:
                continue
            for f in files:
                if f.endswith(".c"):
                    rel = os.path.relpath(os.path.join(d, f), root).replace(os.sep, "/")
                    text = read(root, rel)
                    # only a file naming a rule's call is parsed (the time)
                    if any(name in text for name in CHAIN) or rel in KEEP:
                        sources[rel] = text
    found = check_chain(sources)
    found += check_locale(sources.get("port/config/sysconf.c", ""),
                          sources.get("port/platform/main_host.c", ""))
    found += check_guard(sources.get("port/platform/android/host_android.c", ""))
    for f in found:
        print("check_jni_stack: " + f)
    print("check_jni_stack: %s (%d C files, %d chain rules)"
          % ("ok" if not found else "%d finding(s)" % len(found), len(sources), len(CHAIN)))
    return 1 if found else 0


def selftest():
    bad = 0

    def expect(cond, what):
        nonlocal bad
        if not cond:
            bad += 1
            print("check_jni_stack selftest: FAIL " + what)

    sys_ok = ("int ico_sysconf_host_language(void)\n{\n    if (host_primed(0, &a, &b)) {\n"
              "        return a;\n    }\n    SDL_GetPreferredLocales(&n);\n}\n")
    sys_bad = ("int ico_sysconf_host_language(void)\n{\n    SDL_GetPreferredLocales(&n);\n}\n"
               "int sceScfGetLanguage(void)\n{\n    SDL_GetPreferredLocales(&n);\n}\n")
    main_ok = "int host_main(int argc, char **argv)\n{\n    ico_sysconf_host_prime();\n" \
              "    ico_host_init();\n}\n"
    main_bad = "int host_main(int argc, char **argv)\n{\n    ico_host_init();\n" \
               "    ico_sysconf_host_prime();\n}\n"
    expect(check_locale(sys_ok, main_ok) == [], "the primed form passes")
    expect(len(check_locale(sys_bad, main_ok)) == 2, "unprimed and a fiber caller: 2 findings")
    expect(len(check_locale(sys_ok, main_bad)) == 1, "the prime after the boot: a finding")
    fiber = {"port/platform/window_gfx_restart.c":
             "static int ask_restart(char *w, size_t n)\n{\n    return ico_android_restart(w, n);\n}\n",
             "port/ui/settings_graphics.c":
             "static void apply(void)\n{\n    (void)ico_android_restart(w, 4);\n}\n"}
    out = check_chain(fiber)
    expect(any("settings_graphics.c: apply calls ico_android_restart" in f for f in out),
           "a call from the Settings page (a fiber) is a finding: %s" % out)
    guard_ok = ("int ico_android_restart(char *why, size_t n)\n{\n    jni_on_thread_stack(w, 1);\n"
                "    jni_pending(env, w, 1);\n    act = SDL_GetAndroidActivity();\n}\n")
    guard_bad = ("int ico_android_restart(char *why, size_t n)\n{\n"
                 "    act = SDL_GetAndroidActivity();\n    jni_pending(env, w, 1);\n}\n")
    expect(check_guard(guard_ok) == [], "the guarded form passes")
    expect(len(check_guard(guard_bad)) == 1, "a call before the guard: a finding")
    print("check_jni_stack selftest: %s" % ("ok" if not bad else "%d failure(s)" % bad))
    return 1 if bad else 0


def main(argv):
    if "--selftest" in argv:
        return selftest()
    root = argv[argv.index("--root") + 1] if "--root" in argv else ROOT
    return run(root)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
