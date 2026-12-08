#!/usr/bin/env python3
"""check_android_build.py: the Android build's renderers agree in its three places.

The APK's native code is configured twice: by the android-arm64 preset of
CMakePresets.json (the compile check without Gradle) and by the CMake
arguments of android/app/build.gradle (the APK).  Its renderers decide what
the app's manifest says to the store.  The three must agree:

  preset    every ICO_RHI_* and ICO_SHADERS_* cache variable of the
            android-arm64 preset (its own and the presets it inherits)
  gradle    the same names among build.gradle's -DICO_...=... arguments,
            with the same value; a name in one and not the other is a
            finding (OFF written out counts: the option's default is not
            read here)
  manifest  android/app/src/main/AndroidManifest.xml: the Vulkan version
            feature required; with ICO_RHI_OPENGL_ES ON an
            android:glEsVersion feature of GLES_VERSION, not required (the
            store must not hide the game from a phone without it: OpenGL ES
            is a manual choice), and none without it

  python3 -I tools/check_android_build.py [--root DIR]
  python3 -I tools/check_android_build.py --selftest   the rules on fixed texts
Exit 0 clean, 1 on a finding.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PRESETS = "CMakePresets.json"
GRADLE = "android/app/build.gradle"
MANIFEST = "android/app/src/main/AndroidManifest.xml"
PRESET = "android-arm64"
# OpenGL ES 3.1: the oldest the OpenGL ES renderer starts on (3.2, or 3.1
# with extensions; port/rhi/gl/gl_device.c)
GLES_VERSION = "0x00030001"
KEY_RE = re.compile(r"^ICO_(RHI|SHADERS)_[A-Z0-9_]+$")
GRADLE_RE = re.compile(r"-D(ICO_(?:RHI|SHADERS)_[A-Z0-9_]+)=([A-Za-z0-9_]+)")
FEATURE_RE = re.compile(r"<uses-feature\b(.*?)/>", re.S)
ATTR_RE = re.compile(r'android:(\w+)\s*=\s*"([^"]*)"')


def preset_vars(presets_text, name):
    """the cache variables of preset name with those it inherits (the
    preset's own win), the ICO_RHI_* and ICO_SHADERS_* ones"""
    data = json.loads(presets_text)
    by = {p["name"]: p for p in data.get("configurePresets", [])}
    if name not in by:
        return None
    out = {}

    def walk(n, seen):
        if n in seen or n not in by:
            return
        seen.add(n)
        p = by[n]
        inh = p.get("inherits", [])
        for parent in reversed([inh] if isinstance(inh, str) else inh):
            walk(parent, seen)
        for k, v in p.get("cacheVariables", {}).items():
            if KEY_RE.match(k):
                out[k] = (v.get("value") if isinstance(v, dict) else v).upper()

    walk(name, set())
    return out


def gradle_vars(gradle_text):
    """build.gradle's -DICO_RHI_* / -DICO_SHADERS_* arguments (comments
    skipped)"""
    out = {}
    for line in gradle_text.splitlines():
        code = line.split("//", 1)[0]
        for k, v in GRADLE_RE.findall(code):
            out[k] = v.upper()
    return out


def features(manifest_text):
    """the manifest's uses-feature elements as attribute dicts (comments
    skipped)"""
    text = re.sub(r"<!--.*?-->", "", manifest_text, flags=re.S)
    return [dict(ATTR_RE.findall(m.group(1))) for m in FEATURE_RE.finditer(text)]


def check(presets_text, gradle_text, manifest_text):
    """the findings, one text each"""
    found = []
    pv = preset_vars(presets_text, PRESET)
    if pv is None:
        return ["preset: no configure preset %s" % PRESET]
    gv = gradle_vars(gradle_text)
    for k in sorted(set(pv) | set(gv)):
        if k not in gv:
            found.append("gradle: no -D%s=%s (the %s preset sets it)" % (k, pv[k], PRESET))
        elif k not in pv:
            found.append("preset: %s does not set %s (build.gradle: %s)" % (PRESET, k, gv[k]))
        elif pv[k] != gv[k]:
            found.append("%s: preset %s, build.gradle %s" % (k, pv[k], gv[k]))
    feats = features(manifest_text)
    vk = [f for f in feats if f.get("name") == "android.hardware.vulkan.version"]
    if len(vk) != 1 or vk[0].get("required") != "true":
        found.append("manifest: the Vulkan version feature is missing or not required")
    es = [f for f in feats if "glEsVersion" in f]
    want_es = pv.get("ICO_RHI_OPENGL_ES") == "ON"
    if want_es:
        if len(es) != 1:
            found.append("manifest: ICO_RHI_OPENGL_ES is ON but there are %d glEsVersion "
                         "features (one wanted)" % len(es))
        else:
            if es[0]["glEsVersion"].lower() != GLES_VERSION:
                found.append("manifest: glEsVersion %s, wanted %s"
                             % (es[0]["glEsVersion"], GLES_VERSION))
            if es[0].get("required") != "false":
                found.append("manifest: the glEsVersion feature must say "
                             "android:required=\"false\" (OpenGL ES is a manual choice)")
    elif es:
        found.append("manifest: a glEsVersion feature without ICO_RHI_OPENGL_ES")
    return found


def read(root, rel):
    with open(os.path.join(root, rel), encoding="utf-8") as f:
        return f.read()


PRESETS_OK = json.dumps({"configurePresets": [
    {"name": "base", "cacheVariables": {"ICO_HEADLESS": "ON"}},
    {"name": PRESET, "inherits": "base", "cacheVariables": {
        "ICO_RHI_OPENGL": "OFF", "ICO_RHI_OPENGL_ES": "ON", "ICO_SHADERS_GLSL_ES": "ON"}}]})
GRADLE_OK = """arguments '-DICO_HEADLESS=OFF',
    '-DICO_RHI_OPENGL=OFF', // the desktop one
    '-DICO_RHI_OPENGL_ES=ON',
    "-DICO_SHADERS_GLSL_ES=ON"
"""
MANIFEST_OK = """<manifest>
<uses-feature android:name="android.hardware.vulkan.version"
    android:version="0x400003" android:required="true" />
<!-- <uses-feature android:glEsVersion="0x00020000" /> -->
<uses-feature android:glEsVersion="0x00030001" android:required="false" />
</manifest>"""


def selftest():
    cases = [
        ("clean", PRESETS_OK, GRADLE_OK, MANIFEST_OK, 0),
        ("gradle lacks ES", PRESETS_OK, GRADLE_OK.replace("'-DICO_RHI_OPENGL_ES=ON',", ""),
         MANIFEST_OK, 1),
        ("gradle differs", PRESETS_OK, GRADLE_OK.replace("GLSL_ES=ON", "GLSL_ES=OFF"),
         MANIFEST_OK, 1),
        ("only in a gradle comment", PRESETS_OK,
         GRADLE_OK.replace("'-DICO_RHI_OPENGL=OFF', // the desktop one",
                           "// '-DICO_RHI_OPENGL=OFF',"), MANIFEST_OK, 1),
        ("gradle has more", PRESETS_OK, GRADLE_OK + "'-DICO_RHI_D3D11=OFF',\n", MANIFEST_OK, 1),
        ("ES required", PRESETS_OK, GRADLE_OK,
         MANIFEST_OK.replace('android:required="false"', 'android:required="true"'), 1),
        ("ES missing", PRESETS_OK, GRADLE_OK,
         MANIFEST_OK.replace('<uses-feature android:glEsVersion="0x00030001" '
                             'android:required="false" />', ""), 1),
        ("ES version", PRESETS_OK, GRADLE_OK, MANIFEST_OK.replace("0x00030001", "0x00030002"), 1),
        ("Vulkan optional", PRESETS_OK, GRADLE_OK,
         MANIFEST_OK.replace('android:required="true"', 'android:required="false"', 1), 1),
        ("ES off, feature kept", PRESETS_OK.replace('"ICO_RHI_OPENGL_ES": "ON"',
                                                    '"ICO_RHI_OPENGL_ES": "OFF"'),
         GRADLE_OK.replace("OPENGL_ES=ON", "OPENGL_ES=OFF"), MANIFEST_OK, 1),
        ("no preset", PRESETS_OK.replace(PRESET, "other"), GRADLE_OK, MANIFEST_OK, 1),
    ]
    bad = 0
    for name, p, g, m, want in cases:
        got = check(p, g, m)
        if len(got) != want:
            bad += 1
            print("selftest: %s: %d findings %s, expected %d" % (name, len(got), got, want))
    print("check_android_build selftest: %s" % ("ok" if bad == 0 else "%d failed" % bad))
    return 1 if bad else 0


def main(argv):
    if "--selftest" in argv:
        return selftest()
    root = ROOT
    if "--root" in argv:
        root = argv[argv.index("--root") + 1]
    found = check(read(root, PRESETS), read(root, GRADLE), read(root, MANIFEST))
    for f in found:
        print("check_android_build: %s" % f)
    if found:
        print("check_android_build: %d finding(s)" % len(found))
        return 1
    pv = preset_vars(read(root, PRESETS), PRESET)
    print("check_android_build: ok (%d renderer and shader variables the same in %s and %s; "
          "the manifest's features agree)" % (len(pv), PRESETS, GRADLE))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
