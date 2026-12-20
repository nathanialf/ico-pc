#!/usr/bin/env bash
# tools/package_diagnose.sh <label>
#
# Builds the diagnostic program's download for HEAD, on its own (not part of
# the release's packages: tools/release_assets.py does not list it; it is
# attached to an issue by hand): a clean worktree of HEAD under
# build-host/pkg-diagnose-wt, preset linux-x64 with the window build, the
# target ico_pc_diagnose only, archived as
# dist/ico-pc-diagnose-<label>-linux-x64.tar.gz (root dir
# ico-pc-diagnose-<label>/) with the same libSDL3.so.0 as the game's Linux
# package, the licences, the player's page (docs/DIAGNOSE.md as README.md)
# and VERSION.txt, and its .sha256 beside it. The same gates as the game's
# Linux package: SDL3 and system libraries only, an $ORIGIN run path, the
# glibc 2.35 floor (tools/check_elf_floor.py; docs/BUILDING.md, "The Linux
# packages' system floor"). Quiet; the log is
# build-host/pkg-diagnose-<label>.log. Builds only: it never runs the program.
# x86-64 hosts only (the Chromebooks of issue 243 are x86-64).
#
# ICO_PKG_FILES="path ..." copies those working-tree files over the HEAD
# worktree before the build, as tools/package_linux.sh does.
#
# What the program does: docs/port/DIAGNOSE.md.
set -euo pipefail

pkg_name=package_diagnose
# shellcheck source=package_common_lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/package_common_lib.sh"
pkg_begin "${1:-}"
[[ "$(uname -m)" == x86_64 ]] || {
    echo "package_diagnose: x86-64 hosts only" >&2
    exit 1
}
preset=linux-x64
ldso=ld-linux-x86-64.so.2
log="$root/build-host/pkg-diagnose-$label.log"
wt="$root/build-host/pkg-diagnose-wt"
name="ico-pc-diagnose-$label"
tgz="$root/dist/$name-linux-x64.tar.gz"
cmake="$root/tools/toolchain/cmake/bin/cmake"
[[ -x "$cmake" ]] || cmake="$(command -v cmake || true)"
: > "$log"

trap cleanup EXIT

[[ -n "$cmake" ]] || fail "no cmake: run tools/fetch_toolchain.sh"
sdl="$root/tools/toolchain/deps/sdl3/linux-x64/lib/libSDL3.so.0"
[[ -f "$sdl" ]] || fail "no SDL3 for linux-x64: run tools/fetch_toolchain.sh"

commit="$(git rev-parse HEAD)"
echo "package_diagnose: $label from $commit" >>"$log"
pkg_make_worktree "$commit"

export PATH="$wt/.venv/bin:$PATH"
cd "$wt"
# the game's Linux package's configuration (tools/package_linux.sh), without
# the rc tools (the program has no rc rows)
run "$cmake" --preset "$preset" -DICO_HEADLESS=OFF -DICO_LINK_EXE=ON "-DICO_VERSION_LABEL=$label" \
    -DICO_PACKAGE_GLIBC_FLOOR=ON \
    -DCMAKE_SKIP_BUILD_RPATH=ON "-DCMAKE_EXE_LINKER_FLAGS=-Wl,-rpath,'\$ORIGIN'"
run "$cmake" --build "build-host/$preset" --target ico_pc_diagnose
prog="$wt/build-host/$preset/port/diagnose/ico_pc_diagnose"
[[ -f "$prog" ]] || fail "$preset did not produce ico_pc_diagnose"
cd "$root"

needed="$(readelf -d "$prog" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')"
echo "package_diagnose: NEEDED: $needed" >>"$log"
for n in $needed; do
    case "$n" in
        libSDL3.so.0 | libc.so.6 | libm.so.6 | libdl.so.2 | libpthread.so.0 | librt.so.1 | "$ldso") ;;
        *) fail "unexpected shared library dependency $n" ;;
    esac
done
readelf -d "$prog" | grep -E 'RUNPATH|RPATH' | grep -q '\$ORIGIN' || fail "no \$ORIGIN run path"
if readelf -d "$prog" | grep -E 'RUNPATH|RPATH' | grep -q "$root"; then
    fail "the run path names the build tree"
fi
for n in libpipewire-0.3.so.0 libpulse.so.0 libasound.so.2 libX11.so.6 libwayland-client.so.0 xdg_wm_base; do
    grep -aqF "$n" "$sdl" || fail "libSDL3.so.0 has no $n backend: run tools/fetch_deps.sh"
done

pkgroot="$root/build-host/tmp/tar-$name"
top="$pkgroot/$name"
rm -rf "$pkgroot"
mkdir -p "$top"
# the debug sections out (the symbols stay: a probe's end words name its
# functions)
objcopy --strip-debug "$prog" "$top/ico_pc_diagnose" || fail "objcopy --strip-debug"
chmod 755 "$top/ico_pc_diagnose"
cp -L "$sdl" "$top/libSDL3.so.0"
chmod 755 "$top/libSDL3.so.0"
python3 -I "$wt/tools/check_elf_floor.py" --glibc 2.35 --glibcxx none \
    "$top/ico_pc_diagnose" "$top/libSDL3.so.0" >>"$log" 2>&1 ||
    fail "a shipped ELF needs a newer system than glibc 2.35: tools/check_elf_floor.py names it in the log"
cp "$wt/LICENSE" "$top/LICENSE"
run python3 "$wt/tools/gen_notices.py" --platform linux --arch x64 --root "$wt" --out "$top/NOTICES.txt"
cp "$wt/docs/THIRD_PARTY.md" "$top/THIRD_PARTY.md"
cp "$wt/docs/DIAGNOSE.md" "$top/README.md"
printf 'ico-pc-diagnose %s\nbuilt %s\ncommit %s\n' "$label" "$(date +%Y-%m-%d)" "$commit" >"$top/VERSION.txt"
rm -f "$tgz" "$tgz.sha256"
tar -C "$pkgroot" --sort=name --owner=0 --group=0 --numeric-owner -czf "$tgz" "$name" >>"$log" 2>&1 ||
    fail "tar"
rm -rf "$pkgroot"
got="$(tar -tzf "$tgz" | LC_ALL=C sort | tr '\n' ' ')"
want="$name/ $name/LICENSE $name/NOTICES.txt $name/README.md $name/THIRD_PARTY.md $name/VERSION.txt $name/ico_pc_diagnose $name/libSDL3.so.0 "
[[ "$got" == "$want" ]] || fail "the archive's files: $got"
(cd "$root/dist" && sha256sum "${tgz##*/}" >"${tgz##*/}.sha256")
echo "package_diagnose: $tgz ($(stat -c %s "$tgz") bytes)" >>"$log"
echo "$tgz"
echo "built from $commit"
