#!/usr/bin/env bash
# tools/package_android.sh <label>
#
# Builds the signed Android package for HEAD: a clean worktree of HEAD under
# build-host/pkg-android-wt (no baserom, no uncommitted work), the Gradle
# release build (android/, arm64-v8a), zip-aligned for 16 KB pages and signed
# with the upload keystore, as dist/ico-pc-<label>-android.apk. The APK
# carries assets/libmain.syms.gz (nm -n of the unstripped libmain.so, its
# code symbols and its data symbols with their sizes, gzip-compressed and
# stored as it is), from which a crash or watchdog report names its
# functions on the phone (port/platform/symmap.h) and save states carry over
# to a later version (port/platform/state_syms.h).
# The unstripped libmain.so, the link map (ico_pc.map) and libmain.syms.gz
# are staged under dist/stage/android/ with VERSION.txt, for turning crash
# offsets into function names (llvm-symbolizer), and carry.txt, the save
# states' carry-over guard's report (tools/state_carry_check.py: the package
# fails when a state of this library could not carry over to a later one). Quiet; the log is
# build-host/pkg-android-<label>.log. Safe to re-run. Builds only: it never
# runs the game.
#
# The keystore is not in the repository. It is read from
# $root/../android-keystores/upload.jks (alias upload), and its password from
# the first line of $root/../android-keystores/readme.txt that starts with
# "password" (as "password: <value>"), else the first non-empty line. The
# password is handed to apksigner through the environment, never printed,
# never logged, and the keystore is never copied.
#
# ICO_PKG_VARIANT=diag179 builds issue 179's test build in place of the
# candidate (docs/port/ANDROID_DIAGNOSTICS.md, "The test build for one
# report"; Gradle -PicoDiag179=true, CMake ICO_DIAG179): an rc label alone
# (refused otherwise), the same package name and signing, as
# dist/ico-pc-<label>-android-diag179.apk with its symbols under
# dist/stage/android-diag179, checked to hold the test build's marks
# (tools/check_rc_text.py --diag present); every other package is checked
# to hold none of them (--diag absent).
#
# ICO_PKG_VARIANT=asan builds the AddressSanitizer test build
# (docs/port/ANDROID_DIAGNOSTICS_ASAN.md, "The AddressSanitizer build"; Gradle
# -PicoAsan=true, CMake ICO_SANITIZE=address): an rc label alone, the same
# package name and signing, debuggable, versionName "<label>-asan", as
# dist/ico-pc-<label>-android-asan.apk with its symbols under
# dist/stage/android-asan, checked to hold the sanitizer's marks
# (tools/check_rc_text.py --asan present); every other package is checked
# to hold none of them (--asan absent). Save states are off in a sanitizer
# build, so the save states' gates (the carry-over guard, the layout and
# legacy gates) are not run for it: the sanitizer's padding around each
# global moves the game's data, which they would judge.
#
# ICO_PKG_FILES="path ..." copies those working-tree files over the HEAD
# worktree before the build, to try a change before it is committed (the
# package then names HEAD but holds the change; the log lists the files).
set -euo pipefail
set +x

pkg_name=package_android
# shellcheck source=package_common_lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/package_common_lib.sh"
pkg_begin "${1:-}"
variant="${ICO_PKG_VARIANT:-}"
case "$variant" in
"") vsuf="" ;;
diag179) vsuf="-diag179" ;;
diag179-dry) vsuf="-diag179-dry" ;; # the owner's dry run (the loss steps), never the reporter's
asan) vsuf="-asan" ;;
*) fail "ICO_PKG_VARIANT=$variant is not a variant this script builds (diag179, diag179-dry, asan)" ;;
esac
log="$root/build-host/pkg-android-$label$vsuf.log"
wt="$root/build-host/pkg-android-wt"
stage="$root/dist/stage/android$vsuf"
apk="$root/dist/ico-pc-$label-android$vsuf.apk"
ksdir="$root/../android-keystores"
ks="$ksdir/upload.jks"
ksreadme="$ksdir/readme.txt"
: > "$log"

cleanup() {
    pkg_remove_worktree
    rm -f "$root/build-host/tmp/android-$label-aligned.apk" "$root/build-host/tmp/android-$label-syms.apk"
    rm -rf "$root/build-host/tmp/android-$label-syms"
}
trap cleanup EXIT

[[ -x "$root/tools/toolchain/cmake/bin/cmake" ]] ||
    fail "no toolchain: run tools/fetch_toolchain.sh and tools/fetch_android.sh"
[[ -f "$ks" ]] || fail "no keystore at $ks (it lives outside the repository)"
[[ -f "$ksreadme" ]] || fail "no password file at $ksreadme"

# the password: the first "password" line (password: <value>), else the first
# non-empty line; nothing here is echoed
pw=""
while IFS= read -r line || [[ -n "$line" ]]; do
    line="${line%$'\r'}"
    if [[ "$line" =~ ^password[\ :=]+(.*)$ ]]; then
        pw="${BASH_REMATCH[1]}"
        break
    fi
done < "$ksreadme"
if [[ -z "$pw" ]]; then
    while IFS= read -r line || [[ -n "$line" ]]; do
        line="${line%$'\r'}"
        if [[ -n "${line//[[:space:]]/}" ]]; then pw="$line"; break; fi
    done < "$ksreadme"
fi
[[ -n "$pw" ]] || fail "no password in $ksreadme"

commit="$(git rev-parse HEAD)"
echo "package_android: $label from $commit" >>"$log"

# clean worktree of HEAD; only the untracked toolchain and venv are shared
pkg_make_worktree "$commit"

export PATH="$wt/.venv/bin:$PATH"
cd "$wt"
# android/local.properties for this checkout, and tools/toolchain/android.env
run tools/fetch_android.sh
# shellcheck disable=SC1091
. "$wt/tools/toolchain/android.env"
bt="$ICO_ANDROID_BUILD_TOOLS"
for t in zipalign apksigner; do
    [[ -x "$bt/$t" ]] || fail "no $t in $bt: run tools/fetch_android.sh"
done

# ICO_GRADLE_ARGS: extra Gradle properties (e.g. a diagnostic switch) for a
# diagnostic package that still carries the release signature (an unsigned
# debug build cannot be installed over the release without losing the saves).
# The rc-only tooling (icoRcTools) is the label's alone: on for a label ending
# in -rc<N> (tools/check_rc_text.py; docs/BUILDING.md, "Release candidate
# tools"), never from ICO_GRADLE_ARGS.
[[ "${ICO_GRADLE_ARGS:-}" != *icoRcTools* ]] ||
    fail "ICO_GRADLE_ARGS names icoRcTools: the rc tooling follows the label alone"
[[ "${ICO_GRADLE_ARGS:-}" != *icoDiag179* ]] ||
    fail "ICO_GRADLE_ARGS names icoDiag179: the test build follows ICO_PKG_VARIANT alone"
[[ "${ICO_GRADLE_ARGS:-}" != *icoAsan* ]] ||
    fail "ICO_GRADLE_ARGS names icoAsan: the sanitizer build follows ICO_PKG_VARIANT alone"
rc_flag="$(python3 -I "$wt/tools/check_rc_text.py" --gradle-flag "$label")" ||
    fail "tools/check_rc_text.py --gradle-flag"
echo "package_android: $rc_flag" >>"$log"
diag_flag="-PicoDiag179=false"
diag_expect="absent"
dry_flag="-PicoDiag179Dry=false"
dry_expect="absent"
asan_flag="-PicoAsan=false"
asan_expect="absent"
if [[ "$variant" == "asan" ]]; then
    [[ "$rc_flag" != *=false ]] ||
        fail "ICO_PKG_VARIANT=asan with $label: the sanitizer build is an rc's variant (-rc<N>)"
    asan_flag="-PicoAsan=true"
    asan_expect="present"
fi
# the installs over the test build: Android takes an update only with a
# versionCode at least the installed one's (the commit count, build.gradle),
# so the test build's commit and count are kept under build-host/ (not
# dist/, which a clean empties), and a later package must descend from that
# commit (an update over it then installs). A package that must not (a
# hotfix off another line, a throwaway merge) goes through with
# ICO_DIAG179_DESCENT_OK="<the reason>", said in the log; remove the mark
# once the reporter is on a release
diag_mark="$root/build-host/diag179-installed-base.txt"
if [[ "$variant" == "diag179" || "$variant" == "diag179-dry" ]]; then
    [[ "$rc_flag" != *=false ]] ||
        fail "ICO_PKG_VARIANT=$variant with $label: the test build is an rc's variant (-rc<N>)"
    diag_flag="-PicoDiag179=true"
    diag_expect="present"
    if [[ "$variant" == "diag179-dry" ]]; then
        dry_flag="-PicoDiag179Dry=true"
        dry_expect="present"
    fi
elif [[ -f "$diag_mark" ]]; then
    read -r diag_count diag_commit <"$diag_mark" || true
    if [[ -n "${diag_commit:-}" && -n "${ICO_DIAG179_DESCENT_OK:-}" ]]; then
        echo "package_android: not checked against the test build's $diag_commit: ICO_DIAG179_DESCENT_OK=$ICO_DIAG179_DESCENT_OK" >>"$log"
    elif [[ -n "${diag_commit:-}" ]]; then
        git merge-base --is-ancestor "$diag_commit" "$commit" ||
            fail "$label from $commit does not descend from the test build's $diag_commit ($diag_mark): its versionCode may be lower, and Android would refuse it over the test build. Package from a commit that contains $diag_commit, or set ICO_DIAG179_DESCENT_OK=\"<why>\" for a package the reporter will not install over it"
        count="$(git rev-list --count "$commit")"
        ((count >= diag_count)) ||
            fail "$label's versionCode $count is under the test build's $diag_count ($diag_mark); set ICO_DIAG179_DESCENT_OK=\"<why>\" if the reporter will not install it over the test build"
        echo "package_android: descends from the test build's $diag_commit (versionCode $count >= $diag_count)" >>"$log"
    fi
fi
echo "package_android: $diag_flag $dry_flag $asan_flag" >>"$log"
# shellcheck disable=SC2086
(cd android && run ./gradlew --no-daemon assembleRelease "-PicoLabel=$label" "$rc_flag" "$diag_flag" "$dry_flag" "$asan_flag" ${ICO_GRADLE_ARGS:-})
unsigned="$wt/android/app/build/outputs/apk/release/app-release-unsigned.apk"
[[ -f "$unsigned" ]] || fail "Gradle did not produce app-release-unsigned.apk"
# a release's APK holds no rc row (libmain.so, classes.dex and the resources,
# each entry inflated), an rc's does
run python3 -I "$wt/tools/check_rc_text.py" --label "$label" "$unsigned"
# the test build's marks in its own package alone
run python3 -I "$wt/tools/check_rc_text.py" --diag "$diag_expect" "$unsigned"
# the dry run's loss steps in the owner's package alone
run python3 -I "$wt/tools/check_rc_text.py" --dry "$dry_expect" "$unsigned"
# the sanitizer's marks (the instrumented library, wrap.sh, its runtime) in
# the asan variant alone
run python3 -I "$wt/tools/check_rc_text.py" --asan "$asan_expect" "$unsigned"
if [[ "$variant" == "diag179" ]]; then
    mkdir -p "$root/build-host"
    echo "$(git rev-list --count "$commit") $commit" >"$diag_mark"
    echo "package_android: the test build's versionCode and commit kept in $diag_mark" >>"$log"
fi
so="$(ls "$wt"/android/app/build/intermediates/cxx/*/*/obj/arm64-v8a/libmain.so 2>/dev/null | head -n 1 || true)"
map="$(ls "$wt"/android/app/build/intermediates/cxx/*/*/obj/arm64-v8a/ico_pc.map "$wt"/android/app/.cxx/*/*/arm64-v8a/ico_pc.map 2>/dev/null | head -n 1 || true)"
[[ -n "$so" && -f "$so" ]] || fail "no unstripped libmain.so under android/app/build/intermediates/cxx"
[[ -n "$map" && -f "$map" ]] || fail "no ico_pc.map beside libmain.so (android/app/build/intermediates/cxx) or under android/app/.cxx"
cd "$root"

# the crash report's symbol table (port/platform/symmap.h): nm -n of the
# unstripped libmain.so, its code symbols ("<address> T|t|W|w <name>", the
# addresses from the library's start), then its data symbols with their
# sizes ("<address> <size> D|d|B|b|R|r|V|v <name>": four columns, which the
# crash report's reader passes over; the save states' table,
# port/platform/state_syms.h, reads them for the game's data layout and the
# port's variables), gzip-compressed and added to the APK stored (not
# deflated again), so the program reads it straight out of the APK file with
# a descriptor (host_android.c ico_android_open_symbols): a report reads it
# when it is written, save states at the first save, load or listing.
# Two more kinds of line for the save states' table, which the crash reader
# passes over: the library's allocated output sections from its section
# headers ("section <address> <size> <ELF flags> <name>": the code range is
# where the X sections are, whatever the segments say; the library has one
# read and execute segment holding .rodata with .text, -Wl,--no-rosegment
# below API 30, issue 217), and a fifth column on a local data symbol whose
# name is not unique: its source file, from the symbol table's FILE entries
# (lld writes each object's locals after its FILE symbol), so the table
# names it "<file>:<name>"
llvm_nm="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-nm"
llvm_readelf="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
[[ -x "$llvm_nm" ]] || fail "no llvm-nm in the NDK ($llvm_nm)"
[[ -x "$llvm_readelf" ]] || fail "no llvm-readelf in the NDK ($llvm_readelf)"
symdir="$root/build-host/tmp/android-$label-syms"
rm -rf "$symdir"
mkdir -p "$symdir"
"$llvm_nm" -n --defined-only "$so" > "$symdir/nm.txt" 2>>"$log" || fail "llvm-nm $so"
"$llvm_nm" -n -S --defined-only "$so" > "$symdir/nm-sized.txt" 2>>"$log" || fail "llvm-nm -S $so"
"$llvm_readelf" -S -W "$so" > "$symdir/sections.txt" 2>>"$log" || fail "llvm-readelf -S $so"
"$llvm_readelf" -s -W "$so" > "$symdir/symtab.txt" 2>>"$log" || fail "llvm-readelf -s $so"
awk 'NF == 3 && $2 ~ /^[TtWw]$/' "$symdir/nm.txt" > "$symdir/libmain.syms"
awk 'NF == 4 && $3 ~ /^[DdBbRrVv]$/' "$symdir/nm-sized.txt" > "$symdir/data.txt"
# the data lines, a repeated local name with its file
awk 'FNR == NR {
        if ($0 ~ /^Symbol table /) { insym = index($0, ".symtab") > 0; next }
        if (!insym || NF < 8) next
        if ($4 == "FILE") { cur = $8; next }
        if ($5 == "LOCAL" && $4 != "SECTION" && cur != "") {
            v = $2; sub(/^0+/, "", v); file[v SUBSEP $8] = cur
        }
        next
     }
     { n++; line[n] = $0; nm[n] = $4; v = $1; sub(/^0+/, "", v); key[n] = v SUBSEP $4; cnt[$4]++ }
     END {
        for (i = 1; i <= n; i++) {
            if (cnt[nm[i]] > 1 && (key[i] in file)) {
                split(line[i], f, " ")
                print f[1], f[2], f[3], f[4], file[key[i]]
            } else {
                print line[i]
            }
        }
     }' "$symdir/symtab.txt" "$symdir/data.txt" >> "$symdir/libmain.syms"
# the compiler's private objects in .data.rel.ro and .rodata (switch tables,
# relative lookup tables, aggregate initialisers, compound literals), which nm
# cannot name, from the link map (port/state_legacy/README.md, the object rule)
python3 -I "$wt/tools/android_syms_lines.py" relro "$map" >> "$symdir/libmain.syms" 2>>"$log" ||
    fail "tools/android_syms_lines.py relro $map"
# the merged constant pools: a save names a pointer into one by its whole
# piece (port/platform/state_xbuild.c XW_PIECE)
python3 -I "$wt/tools/android_syms_lines.py" pools "$map" >> "$symdir/libmain.syms" 2>>"$log" ||
    fail "tools/android_syms_lines.py pools $map: the link map names no merged constant pool"
# each static's source file ("local" lines), then the release's data this
# build names otherwise ("was" lines: the load finds a state's variable by
# them) and the data a state holds by construction ("held" lines: the next
# release's package gate judges this release's states by them)
python3 -I "$wt/tools/android_syms_lines.py" locals "$so" >> "$symdir/libmain.syms" 2>>"$log" ||
    fail "tools/android_syms_lines.py locals $so: no local data object after a FILE symbol"
# (the sanitizer build has no save states: none of the states' lines and
# gates below, its log says so)
states=1
if [[ "$variant" == "asan" ]]; then
    states=0
    echo "package_android: asan: the save states' lines and gates not run (save states are off in a sanitizer build)" >>"$log"
fi
: > "$symdir/was.txt"
: > "$symdir/held.txt"
if ((states)); then
python3 -I "$wt/tools/state_legacy_table.py" was --syms "$symdir/libmain.syms" --git "$wt" \
    > "$symdir/was.txt" 2>>"$log" ||
    fail "tools/state_legacy_table.py was: the last release's tree cannot be read (the log says why)"
fi
# the allocated sections but thread-local storage (its addresses are offsets);
# worked out before the held step, which reads the code's range from them
# (the file keeps its order: the was and held lines, then the sections)
awk 'sub(/^ *\[ *[0-9]+\] */, "") && $7 ~ /A/ && $7 !~ /T/ && $3 ~ /^[0-9a-f]+$/ &&
     $5 ~ /^[0-9a-f]+$/ && $5 !~ /^0+$/ { print "section", $3, $5, $7, $1 }' \
    "$symdir/sections.txt" > "$symdir/section_lines.txt"
[ -s "$symdir/section_lines.txt" ] || fail "no allocated section read from $symdir/sections.txt"
cat "$symdir/libmain.syms" "$symdir/section_lines.txt" > "$symdir/held_in.syms"
if ((states)); then
python3 -I "$wt/tools/state_legacy_table.py" held --so "$so" --syms "$symdir/held_in.syms" --map "$map" \
    --git "$wt" > "$symdir/held.txt" 2>>"$log" ||
    fail "tools/state_legacy_table.py held: the held data could not be computed (the log says why)"
fi
cat "$symdir/was.txt" "$symdir/held.txt" "$symdir/section_lines.txt" >> "$symdir/libmain.syms"
rm -f "$symdir/held_in.syms"
grep -q ' [DdBb] systemStatus$' "$symdir/libmain.syms" ||
    fail "libmain.syms lacks the game's data symbols (systemStatus)"
grep -q ' T ico_diag_init$' "$symdir/libmain.syms" ||
    fail "libmain.syms lacks ico_diag_init (the symbol lines' anchor)"
grep -q '^section [0-9a-f]* [0-9a-f]* [A-Z]*X[A-Z]* \.text$' "$symdir/libmain.syms" ||
    fail "libmain.syms lacks the .text section line (the save states' code range)"
grep -q '^section [0-9a-f]* [0-9a-f]* A[A-Z]* \.rodata$' "$symdir/libmain.syms" ||
    fail "libmain.syms lacks the .rodata section line"
if ((states)); then
# the game's data sections hold the game's objects only: a save state copies
# them whole by offset, and their layout hash covers every item in them
python3 -I "$wt/tools/android_syms_lines.py" gamesec "$map" "$wt" >>"$log" 2>&1 ||
    fail "tools/android_syms_lines.py gamesec: a port object holds bytes in the game's data sections (the log names it)"
# a state that cannot resume where it was saved continues from the checkpoint
# it holds, by its own record of where the game keeps it (port/save/state_checkpoint.h):
# those globals must lie in the game's data sections, and the table of the
# released builds before such records must be whole
python3 -I "$wt/tools/state_checkpoint_table.py" guard "$so" >>"$log" 2>&1 ||
    fail "tools/state_checkpoint_table.py guard: a checkpoint global is outside the game's data, or the table lost a release (the log names it)"
# a writable data name that repeats could never be told apart in a save state
python3 -I "$wt/tools/android_syms_lines.py" check "$symdir/libmain.syms" >>"$log" 2>&1 ||
    fail "tools/android_syms_lines.py check: writable data names repeat in libmain.so (the log names them)"
fi
gzip -9 -n -c "$symdir/libmain.syms" > "$symdir/libmain.syms.gz"
echo "package_android: libmain.syms: $(wc -l < "$symdir/libmain.syms") lines ($(grep -c '^section ' "$symdir/libmain.syms") sections, $(awk 'NF == 5 && $1 != "section"' "$symdir/libmain.syms" | wc -l) data symbols with their file), $(wc -c < "$symdir/libmain.syms.gz") bytes gzipped" >>"$log"
if ((states)); then
# save states carry over (issue 217): every initialised pointer of the game's
# data in this library must be one the save can name with this symbol table,
# or every state the package saves is pinned to it. The guard runs the
# tree's own save code (port/platform/state_xbuild.c, built with the host
# compiler) over the library as the loader maps it (tools/state_carry_check.py;
# docs/port/PLATFORM.md "The carry-over guard"); its report is staged.
run python3 -I "$wt/tools/state_carry_check.py" check --binary "$so" --syms "$symdir/libmain.syms.gz" \
    --workdir "$symdir/carry" --cc "${CC:-cc}" --report "$symdir/carry.txt"
# the earlier Android versions' states (the legacy tables, port/state_legacy)
# resume exactly only under their layout hash: a package of another one fails
python3 -I "$wt/tools/android_syms_lines.py" layout "$symdir/carry.txt" "$wt" >>"$log" 2>&1 ||
    fail "tools/android_syms_lines.py layout: the game data layout hash is not the legacy tables' (the log says which and what to do)"
# the previous release's states resume exactly only where every game function
# that can hold a paused frame hashes as it did there: one that hashes apart
# while its source did not change fails the package (v0.11.16-rc8's
# subBirdBrainMain: a linker patch the code hash counted as code); so do the
# port functions a paused game thread can sit in, the save state blocks, the
# port's named data a game thread's code reaches, the read-only contents and
# the read-only windows (texts, constants) its states hold by construction:
# each the load would not find again here fails, named (the table's rohold.z)
python3 -I "$wt/tools/state_legacy_table.py" gate --so "$so" --syms "$symdir/libmain.syms.gz" \
    --map "$map" --git "$wt" >>"$log" 2>&1 ||
    fail "tools/state_legacy_table.py gate: a change that sends the last release's save states to their checkpoint is not recorded (game or port functions that hash apart, a save state block gone, resized or new and not FRESH, port data resized or gone, read-only contents, a text or read-only window the load cannot find again): the log's FAIL lines name each and the line to add to port/state_legacy/code_changes.txt ('changed|block|resized|gone|rodata|pieces|window <table> ...') if it is on purpose"
else
    echo "asan: the carry-over guard not run (save states are off in a sanitizer build)" > "$symdir/carry.txt"
fi
withsyms="$root/build-host/tmp/android-$label-syms.apk"
cp "$unsigned" "$withsyms"
run python3 - "$withsyms" "$symdir/libmain.syms.gz" <<'PY'
import sys, zipfile
apk, gz = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(apk, "a") as z:
    if "assets/libmain.syms.gz" in z.namelist():
        sys.exit("the APK already holds assets/libmain.syms.gz")
    z.write(gz, "assets/libmain.syms.gz", compress_type=zipfile.ZIP_STORED)
PY

# 16 KB zip alignment, then the signature (v2 and v3; zipalign first, because
# signing must come last)
aligned="$root/build-host/tmp/android-$label-aligned.apk"
rm -f "$aligned" "$apk"
run "$bt/zipalign" -P 16 -f 4 "$withsyms" "$aligned"
# the password goes in through the environment: a command line (and the
# failure message above) would show it
ICO_KS_PASS="$pw" run "$bt/apksigner" sign --ks "$ks" --ks-key-alias upload \
    --ks-pass env:ICO_KS_PASS --key-pass env:ICO_KS_PASS \
    --v2-signing-enabled true --v3-signing-enabled true --out "$apk" "$aligned"
unset pw
rm -f "$apk.idsig"

# the legacy tables in the signed APK by the names the game asks for
# (state_legacy.c), with the repository's bytes: v0.11.9-rc5 shipped "syms"
# for "syms.gz" (the packaging un-gzips a .gz asset)
# a release candidate is a label ending in -rc and its number, the one rule
# android/app/build.gradle uses for the tables it puts in (==~ /.*-rc[0-9]+/)
legacy_rc=
if [[ "$label" =~ -rc[0-9]+$ ]]; then legacy_rc=--rc; fi
python3 -I "$wt/tools/state_legacy_table.py" apkcheck "$apk" $legacy_rc >>"$log" 2>&1 ||
    fail "tools/state_legacy_table.py apkcheck: the APK's legacy tables are not the repository's (the log names the file)"
# the load's own code judges every release's states against this library:
# the signed APK's tables read as the phone reads them (state_legacy.c), every
# function start and compiler-private window those states can hold judged by
# state_xbuild.c's own verdicts, built with the host compiler (the gate above
# restates the rules in Python; v0.12.7-rc4 passed it while the phone's load
# could not read v0.12.6's symbol file and refused group_select; rc5 read it,
# but no earlier release's table had one, so every state of v0.11.9 to v0.12.5
# took its checkpoint for group_select): a line per release
if ((states)); then
python3 -I "$wt/tools/state_carry_check.py" legacy --binary "$so" --syms "$symdir/libmain.syms.gz" \
    --apk "$apk" --records "$wt/port/state_legacy" --workdir "$symdir/legacy" --cc "${CC:-cc}" >>"$log" 2>&1 ||
    fail "tools/state_carry_check.py legacy: the load would refuse a state of the last release that the gate passed, every state of an earlier release, or cannot read a release's table (the log's FAIL lines name each)"
fi

"$bt/apksigner" verify --verbose --print-certs "$apk" >>"$log" 2>&1 ||
    fail "apksigner verify"
run "$bt/zipalign" -c -P 16 -v 4 "$apk"
# the symbol table is in the signed APK, stored, so it can be read in place
run python3 - "$apk" <<'PY'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as z:
    i = z.getinfo("assets/libmain.syms.gz")
    if i.compress_type != zipfile.ZIP_STORED:
        sys.exit("assets/libmain.syms.gz is compressed in the APK")
PY
certs="$("$bt/apksigner" verify --print-certs "$apk" 2>&1 | grep -E 'certificate SHA-(1|256) digest' || true)"
[[ -n "$certs" ]] || fail "apksigner printed no certificate digest"
echo "package_android: signer: $certs" >>"$log"

# stage: the unstripped library and the link map next to the APK
commit8="${commit:0:8}"
date_str="$(date +%Y-%m-%d)"
mkdir -p "$stage"
rm -f "$stage"/libmain.so "$stage"/ico_pc.map "$stage"/libmain.syms.gz "$stage"/VERSION.txt "$stage"/carry.txt
cp "$so" "$stage/libmain.so"
cp "$symdir/carry.txt" "$stage/carry.txt"
cp "$map" "$stage/ico_pc.map"
cp "$symdir/libmain.syms.gz" "$stage/libmain.syms.gz"
printf 'ico-pc %s\nbuilt %s\ncommit %s\n' "$label" "$date_str" "$commit" > "$stage/VERSION.txt"

echo "$apk"
echo "built from $commit ($commit8)"
echo "$certs"
echo "symbols: $stage/libmain.so, $stage/ico_pc.map, $stage/libmain.syms.gz (also in the APK)"
