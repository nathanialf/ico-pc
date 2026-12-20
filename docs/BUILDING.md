# Building

How to build, test and package the PC port. The build is CMake with Ninja. It compiles the game's C
under `ico2/` for the host, with `port/` standing in for the PS2 hardware and Sony's libraries. The
PS2 ELF build belongs to the decompilation (<https://github.com/nathanialf/ico>); this repository
has none ([port/GAME_CODE.md](port/GAME_CODE.md)). How the port works, module by module, is in the
developer documents: start at [port/README.md](port/README.md) for the index and
[port/ARCHITECTURE.md](port/ARCHITECTURE.md) for the whole picture.

## Quickstart (Debian 13, Ubuntu 24.04)

```sh
sudo apt-get install build-essential curl xz-utils python3 python3-venv \
    libx11-dev libxext-dev libxrandr-dev libxi-dev libxcursor-dev \
    libxfixes-dev libxrender-dev libasound2-dev libdbus-1-dev libxss-dev
python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt
tools/fetch_toolchain.sh          # about 1.6 GB under tools/toolchain/, no root
CMAKE=tools/toolchain/cmake/bin
$CMAKE/cmake --preset linux-x64 -DICO_HEADLESS=OFF -DICO_LINK_EXE=ON
$CMAKE/cmake --build build-host/linux-x64 --target all tests
$CMAKE/ctest --test-dir build-host/linux-x64 -j4
```

The test programs are not part of the default target: `--target all tests`
builds the game and every test, plain `--build` only the game and the tools
(see ["Building a few targets"](#building-a-few-targets)).

`tools/setup.sh` does the venv step and installs the git pre-commit hook
([port/CONVENTIONS.md](port/CONVENTIONS.md#the-pre-commit-hook)).

The build needs no disc image and no `baserom/`: the program holds no disc
data. The game reads the player's own PAL disc image (SCES-50760) at run
time. The first run extracts it into the archive [`ico.o2r`](port/ARCHITECTURE.md#terms), and the
data tables load from that archive at boot (`port/platform/main_host.c` (`mount_game_data`);
`port/data/extract.h`; [port/DATA.md](port/DATA.md#the-first-run)).

## Toolchains: `tools/fetch_toolchain.sh`

Run it once. It needs `curl`, `tar`, `sha256sum` and `dpkg-deb`, no root,
and fills `tools/toolchain/` (gitignored, about 1.6 GB):

| directory | what | from |
| --- | --- | --- |
| `llvm-mingw/` | clang 23, lld and the mingw-w64 UCRT runtime for x86-64 Windows; the same clang targets Linux | [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) release 20260922, `ucrt-ubuntu-22.04-x86_64`, SHA-256 pinned (not fetched on an arm64 host unless `SKIP_LLVM_MINGW=0`, which takes the pinned `-aarch64` build) |
| `mingw-gcc/` | mingw-w64 gcc 14, g++ and binutils for x86-64 Windows (x86-64 hosts only) | Debian 13 `gcc-mingw-w64-*-win32` and `g++-mingw-w64-x86-64-win32` 14.2.0-19+27+b1, `binutils-mingw-w64-*` 2.44-3+12+b1, `mingw-w64-*-dev` 12.0.0-5, SHA-256 pinned |
| `cmake/` | CMake 4.4.4 (`cmake`, `ctest`) | [Kitware's release](https://github.com/Kitware/CMake/releases/tag/v4.4.4) `cmake-4.4.4-linux-x86_64.tar.gz` (`-linux-aarch64` on an arm64 host), SHA-256 pinned |
| `ccache/` | ccache 4.11.3, the compiler launcher every preset names (`tools/toolchain/ccache/bin/ccache`) | [ccache's release](https://github.com/ccache/ccache/releases/tag/v4.11.3) `ccache-4.11.3-linux-x86_64.tar.xz`, SHA-256 pinned (no arm64 build exists: that host builds without it; `SKIP_CCACHE=1` skips it elsewhere) |
| `deps/` | SDL3, volk, the Vulkan headers, the validation layer, DXC, SPIRV-Cross, libmpeg2, libchdr, the FidelityFX SDK with glslang (`deps/fidelityfx/<tag>/`, x86-64 hosts, [below](#fidelityfx-upscaler-fsr-31)) and the AppImage tools (`deps/appimage/<x86_64\|aarch64>/`: appimagetool unpacked, and the AppImage runtime) | `tools/fetch_deps.sh`, which `fetch_toolchain.sh` runs last ([`THIRD_PARTY.md`](THIRD_PARTY.md)) |

The pins the fetch scripts share (the SDL3 version and its SHA-256,
`DEB_SNAPSHOT`, and the `fetch_deb` helper that downloads a Debian package
into the caller's temporary directory) are in `tools/fetch_common.sh`. The
Debian packages come from `deb.debian.org`, falling back to
`snapshot.debian.org` once a version is superseded. `SKIP_MINGW_GCC=1` and
`SKIP_CMAKE=1` skip the mingw-gcc tree and CMake; the header of each script
lists its other overrides. The toolchain files take `ICO_LLVM_MINGW` and
`ICO_MINGW_GCC` from the environment to use copies elsewhere.

The Linux SDL3 (`deps/sdl3/linux-<arch>/`) is built with OpenGL, GLX and EGL for the OpenGL
renderer: `tools/fetch_deps.sh` unpacks the headers of Debian 13's `libgl-dev`, `libglx-dev` and
`libegl-dev` (SHA-256 pinned) when the host has none, configures SDL with `SDL_OPENGL` and
`SDL_OPENGLES`, and stops when GLX or EGL did not come out. SDL loads `libGL`, `libEGL` and the
driver at run time, so the program links no GL library. Its stamp (`.ico-release`) ends in `+gl`; a
tree whose stamp lacks it is built again by the next run.

It is also built with two video backends on x86-64, X11 and Wayland (arm64 adds KMSDRM): a desktop
whose environment asks SDL for `wayland` by name opens no window with a library that lacks that
backend ([port/BACKENDS.md](port/BACKENDS.md#the-video-driver)). The Wayland backend needs
`wayland-client`, `wayland-egl`, `wayland-cursor`, `egl` and `xkbcommon` from pkg-config, the
`wayland-scanner` program and, for the window's frame on desktops that draw none, `libdecor-0`.
When the host lacks any of them (`/usr/include/wayland-client.h`, `xkbcommon/xkbcommon.h`,
`libdecor-0/libdecor.h`, `wayland-scanner` on the `PATH`), `tools/fetch_deps.sh` unpacks Debian
13's `libwayland-dev`, `libwayland-bin`, `libwayland-cursor0`, `libwayland-egl1`,
`libxkbcommon-dev`, `libdecor-0-dev` and `libdecor-0-0` (SHA-256 pinned, both architectures) for the
build, with no root; the unpacked `wayland-scanner` needs the host's `libexpat` and `libxml2`. With
root, `sudo apt-get install libwayland-dev libxkbcommon-dev libdecor-0-dev` does the same from the
system, which is what CI's Linux jobs do (`tools/ci_host_packages.sh`). The unpacked headers are
searched after the compiler's own (`-idirafter`), because SDL generates a newer
`wayland-client-protocol.h` than Debian 13's and must find its own first. The script stops when
SDL's configure leaves X11 or Wayland out, when a backend would be linked instead of loaded at run
time (`SDL_<backend>_SHARED` not `ON`), and when the built `libSDL3.so.0` needs any library besides
`libc` and `libm`; `tools/package_linux.sh` checks the same on the library it ships. The stamp
holds `+wayland+wlnotices`, so a tree built without the backend is built again by the next run of
`tools/fetch_deps.sh`. `SDL3_LINUX_DIR=<dir> tools/fetch_deps.sh` installs the library into
`<dir>` instead, for a trial beside the one in use (`-DSDL3_DIR=<dir>/lib/cmake/SDL3` builds
against it). The script's temporary directory is `deps/.fetch-<random>`: SDL's CMake takes any
library whose path holds `.a` for a static one and links it, so the name has no dot before its
random part.

The Linux presets use the host's `gcc` and glibc (`CMAKE_C_COMPILER` `gcc`, `CMakePresets.json`):
gcc 14 on Debian 13. On Ubuntu 24.04, whose `gcc` is 13, add `-DCMAKE_C_COMPILER=gcc-14` (package
`gcc-14`) as CI does (`.github/workflows/ci.yml`, `ICO_CC`); gcc 13 also builds, since
`cmake/IcoFlags.cmake` drops the warning flags a compiler does not know. Ninja comes from
`.venv/bin` (`tools/requirements.txt`) or the `PATH`. Any CMake 3.25 or later
on the `PATH` works in place of the pinned one.

The host is x86-64 or arm64 (aarch64) Linux; `tools/fetch_common.sh` names it
(`ICO_HOST_ARCH`) and picks the pin of each pair. An arm64 host is described
under ["Linux arm64"](#linux-arm64).

## Linux arm64

The `linux-arm64` preset builds on an arm64 Linux host with its own gcc 14
(no cross toolchain): a Raspberry Pi 5 class machine, an arm64 container
(`docker run --platform linux/arm64 ubuntu:24.04`, native on Apple silicon,
under qemu-user elsewhere) or GitHub's `ubuntu-24.04-arm` runner. The program
loads on glibc 2.35 or newer whatever the build host's
([The Linux packages' system floor](#the-linux-packages-system-floor)). Besides the quickstart's
packages it needs the Wayland and KMSDRM headers and `wayland-scanner`:

```sh
sudo apt-get install build-essential gcc-14 g++ git curl xz-utils python3 python3-venv \
    libx11-dev libxext-dev libxrandr-dev libxi-dev libxcursor-dev \
    libxfixes-dev libxrender-dev libasound2-dev libpulse-dev \
    libpipewire-0.3-dev libspa-0.2-dev \
    libdbus-1-dev libxss-dev \
    libwayland-dev wayland-protocols libxkbcommon-dev libdecor-0-dev \
    libdrm-dev libgbm-dev libegl-dev
python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt
tools/fetch_toolchain.sh          # builds DXC from source: a few minutes
CMAKE=tools/toolchain/cmake/bin
$CMAKE/cmake --preset linux-arm64 -DCMAKE_C_COMPILER=gcc-14
$CMAKE/cmake --build --preset linux-arm64 --target all tests
$CMAKE/ctest --preset linux-arm64
```

Use a separate clone for an arm64 host or container, not the checkout an
x86-64 host uses: `tools/toolchain/`, `.venv/` and `build-host/` hold
programs for the machine that made them, and `tools/fetch_toolchain.sh` on
one architecture replaces the other's CMake and DXC in place.

What differs from an x86-64 host:

- `tools/fetch_toolchain.sh` takes the aarch64 build of the same CMake
  release and leaves out `llvm-mingw/` and `mingw-gcc/`: the presets that
  use them (`win-x64`, `win-x64-clang`, `linux-x64-clang`) build for x86-64
  and are for x86-64 hosts, and mingw-gcc's Debian packages are amd64
  programs. `SKIP_LLVM_MINGW=0` and `SKIP_MINGW_GCC=0` fetch them anyway.
- `tools/fetch_deps.sh` builds SDL3 into `deps/sdl3/linux-arm64/` with the
  KMSDRM video backend as well as X11 and Wayland (it stops when SDL's
  configure leaves any out), writes the Wayland protocol files' notices
  beside it for the package's `NOTICES.txt` (as on x86-64), and takes the arm64 builds of
  the pinned Debian packages (the X11, audio, D-Bus and GL headers when the
  host has none, the validation layer). SDL picks the backend at run time.
- Microsoft publishes no aarch64 Linux DXC, so `tools/fetch_deps.sh` builds
  the pinned release's tag from source (the commit id and the SHA-256 of its
  `git archive` checked, as libmpeg2's and libchdr's, and the same two checks
  on each of its three submodules) into `deps/dxc/` with the
  host's g++: a few minutes on 8 cores. It builds the `dxc` program and
  `libdxcompiler.so` only; there is no `libdxil.so`, and the arm64 preset
  compiles no DXIL (`ICO_SHADERS_DXIL=OFF`).
- The preset is the [window build](port/ARCHITECTURE.md#terms) with the program linked, Vulkan and OpenGL
  (`ICO_RHI_D3D12=OFF`, `ICO_RHI_D3D11=OFF`), where `android-arm64` is Vulkan and OpenGL ES (`ICO_RHI_OPENGL=OFF`, `ICO_RHI_OPENGL_ES=ON`; the same in `android/app/build.gradle`, ctest `android_build_check`); `linux-arm64` adds OpenGL ES to Vulkan and OpenGL. The movie decoder uses
  libmpeg2's NEON routines, as on Android.

## Android: `tools/fetch_android.sh`

Run it once after `tools/fetch_toolchain.sh` (it uses the pinned CMake and the
dependencies that script fetched). It needs the Android SDK
(`ANDROID_HOME`, else `ANDROID_SDK_ROOT`, else `~/Android/Sdk`) and installs
the packages below with `sdkmanager`; `SKIP_SDK_INSTALL=1` only checks them.

| what | pin |
| --- | --- |
| NDK | `ndk;28.2.13676358` (r28c; arm64 libraries get 16 KB pages by default) |
| platform, build-tools | `platforms;android-35`, `build-tools;35.0.0` (`aapt2`, `zipalign`, `apksigner`) |
| SDL3 for arm64 | built from the release source with the NDK into `tools/toolchain/deps/sdl3/android-arm64/` |
| `tools/toolchain/android.env` | the paths and versions above, read by the CMake toolchain file and `android/app/build.gradle` |
| `android/local.properties` | `sdk.dir` and `cmake.dir` for this checkout (gitignored); every checkout runs the script once |

The Gradle project is `android/` (arm64-v8a only, `minSdk` 26, `targetSdk`
35: Android 8, issue 158; the native code is built for `android-26`). `cd android && ./gradlew --no-daemon assembleDebug [-PicoLabel=<label>]`
builds the debug APK into `android/app/build/outputs/apk/debug/`;
`assembleRelease` builds `app-release-unsigned.apk`. `-PicoLabel` sets the
version name (default: `git describe`); `icoNativeJobs` sets the native build
parallelism. `cmake --preset android-arm64` configures the native code alone,
for a compile check without Gradle. The unstripped `libmain.so` is under
`android/app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a/`
and the link map `ico_pc.map` under
`android/app/.cxx/RelWithDebInfo/<hash>/arm64-v8a/`.

## Apple Vulkan renderer (MoltenVK)

Xcode, CMake and Ninja are required on the Mac building these targets. `tools/fetch_moltenvk.sh`
installs the SHA-256-pinned MoltenVK 1.4.2, builds SDL3 3.4.18 as a static library for the selected
SDK, and runs `tools/fetch_deps.sh --game-only` for the pinned libchdr and libmpeg2 source trees:

```sh
tools/fetch_moltenvk.sh ios
cmake --preset ios-moltenvk
cmake --build --preset ios-moltenvk
```

Use `macos` and the `macos-moltenvk` preset for a native Apple silicon renderer build. That preset
builds `ico_rhi`, with the Vulkan backend linked to MoltenVK (`ICO_RHI_MOLTENVK`). The iOS package
targets ARM64 devices, iOS 15 or newer; the macOS target is ARM64, macOS 12 or newer. The pinned iOS
package has no simulator slice.

To compile the renderer and its HLSL shaders too, supply a **macOS host** DXC executable (it runs
during the build, even for iOS):

```sh
cmake --preset ios-moltenvk -DICO_DXC=/absolute/path/to/dxc
cmake --build build-host/ios-moltenvk --target ico_render
```

The app includes `SDL3/SDL_main.h` and creates an `SDL_WINDOW_VULKAN` window. SDL uses the
exported, linked `vkGetInstanceProcAddr` to create its Metal-backed Vulkan surface; the backend
enables portability enumeration and the device's portability subset (`port/rhi/vk/vk_device.c`). There is no Metal backend of
its own. `ICO_MOLTENVK_ROOT` overrides the extracted release root. Apple package notices come from
`tools/gen_notices.py --platform ios --out NOTICES.txt` (or `macos`).

For a Mac without a host DXC, build it once from source (Git, Xcode, CMake and Ninja; a substantial
LLVM build). The `ios-app` and `macos-app` presets default `ICO_DXC` to the result,
`tools/toolchain/deps/dxc-build/bin/dxc`; these are the steps the Apple packages workflow runs:

```sh
git clone --depth 1 --branch v1.9.2602 --recurse-submodules \
  https://github.com/microsoft/DirectXShaderCompiler tools/toolchain/deps/dxc-src
cmake -S tools/toolchain/deps/dxc-src -B tools/toolchain/deps/dxc-build -G Ninja \
  -C tools/toolchain/deps/dxc-src/cmake/caches/PredefinedParams.cmake \
  -DCMAKE_BUILD_TYPE=Release -DENABLE_SPIRV_CODEGEN=ON \
  -DHLSL_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_TESTS=OFF -DSPIRV_BUILD_TESTS=OFF \
  "-DCMAKE_CXX_FLAGS=-Wno-unknown-warning-option -Wno-invalid-specialization"
cmake --build tools/toolchain/deps/dxc-build --target dxc --parallel 6
```

### Checking out on a Mac

The game sources `.gitattributes` checks out as EUC-JP ([port/GAME_CODE.md](port/GAME_CODE.md#euc-jp-sources)) need
macOS's `EUC-JP-MS` instead: macOS's iconv does not keep their ASCII backslashes under `EUC-JP`. For
these files `EUC-JP-MS` gives the same bytes as `EUC-JP` does on Linux. Set it in the clone's own
attributes, which take precedence over the tracked file, and check the files out again:

```sh
attrs="$(git rev-parse --git-path info/attributes)"
mkdir -p "$(dirname "$attrs")"
sed -n 's/ working-tree-encoding=EUC-JP$/ working-tree-encoding=EUC-JP-MS/p' .gitattributes >>"$attrs"
files=$(sed -n 's/ working-tree-encoding=EUC-JP$//p' .gitattributes)
rm -f $files && git checkout -- $files
```

### macOS application

With a macOS host DXC (above), build the native Apple silicon application bundle with:

```sh
tools/fetch_moltenvk.sh macos
cmake --preset macos-app
cmake --build --preset macos-app
```

The result is `build-host/macos-app/ICO.app`, an unsigned ARM64 app bundle that starts from Finder
or the command line. On the first start it asks for the player's own PAL SCES-50760 disc image; the
verified game data goes to the user's Application Support folder, and no image is bundled with the
app.

`tools/package_macos.sh <label> [CMake arguments...]` builds the distributable, ad-hoc-signed
bundle with its notices: `dist/ICO.app`, `dist/ico-pc-<label>-macos-arm64.zip`,
`dist/ico-pc-<label>-macos-arm64.dmg` and the link map `dist/ico-pc-<label>-macos-arm64.map`, which
turns a crash offset into a function name. The label (`vX.Y.Z`) gives the bundle its version, as
`tools/package_win.sh` does; without one the version is all zeros and the files are
`ico-pc-macos-arm64.*`. The package is not notarized.

### iPhone IPA for LiveContainer

Build the checkout into an unsigned IPA:

```sh
tools/package_ios.sh <label> -DICO_DXC=/absolute/path/to/macos/host/dxc
```

The label (`vX.Y.Z`) gives the bundle its version, as for macOS, and the files their names. Omit
`-DICO_DXC` when the `ios-app` preset's default DXC exists. The script writes
`dist/ico-pc-<label>-ios-unsigned.ipa`, with the licences inside the bundle, and the link map
`dist/ico-pc-<label>-ios.map`. No provisioning profile or signing identity is needed.

iOS and macOS blend through the fixed-function path by default, because the renderer takes that
path on MoltenVK (`rd__dst_init` in `port/render/rd_dst_read.c`; `[dev] blend` or `ICO_RD_BLEND`
still forces any mode); every other platform picks its blend path from the device. The iOS entry
point (`port/platform/ios/main_ios.c`) sets nothing for it. It runs the game on a guarded 32 MB [fiber](port/ARCHITECTURE.md#terms) stack on SDL's
UIKit main thread.

Import the IPA into LiveContainer. Copy your own extracted `ico.o2r` into the guest app's
**Documents** folder through LiveContainer's data-folder access, then start ICO; an `Ico_PAL.iso`,
`.chd`, `.bin` or `.cue` in that folder is extracted on the first start instead
([port/DATA.md](port/DATA.md#the-first-run)). The IPA holds no game data. Settings
(`config.toml`), saves and logs also live in Documents. The app takes touch and controller input,
runs full screen in landscape, and pauses audio and rendering in the background. iOS takes the
mobile defaults (`port/game/video_options.c` (`ico_video_default_framerate`); the mobile rules
apply under `__ANDROID__` and `ICO_IOS`): a 60 FPS cap and automatic resolution for the Enhanced
preset; a fixed Resolution
such as 2x stays as chosen (2x draws about four times the pixels of 1x). iOS builds write no
benchmark CSV and no per-effect GPU timings (`port/platform/window_host.c`, `rd__perf_post` in
`port/render/rd_perf.c`). A problem report needs the log, the device and iOS
versions, the app build and the graphics settings.

## Presets

```sh
CMAKE=tools/toolchain/cmake/bin
$CMAKE/cmake --preset linux-x64
$CMAKE/cmake --build --preset linux-x64 --target all tests
$CMAKE/ctest --preset linux-x64   # the tests run on the Linux presets only
$CMAKE/cmake --preset win-x64
$CMAKE/cmake --build --preset win-x64 --target all tests   # the test programs are built, not run
```

The test presets are `linux-x64`, `linux-arm64`, `asan`, `linux-x64-asan`, `fptrap` and `linux-x64-clang`
(`CMakePresets.json`, `testPresets`); a build preset's targets are `all` unless it names others, so
`--target all tests` is what builds the test programs.

`-B <dir>` after `--preset` builds a preset into another directory, which is
how several configurations of one preset live side by side under
`build-host/`. The build writes nothing outside its build directory but ccache's cache
(`~/.cache/ccache`).

| preset | target | compiler |
| --- | --- | --- |
| `linux-x64` | Linux x86-64, headless by default | host `gcc` |
| `win-x64` | Windows x64, window build | `mingw-gcc` x86-64 |
| `asan` | Linux x86-64, `-fsanitize=address,undefined`, `-O1` | host `gcc` |
| `linux-x64-asan` | `asan` as CI's asan suite configures it: the program linked (`ICO_LINK_EXE`), `-fno-sanitize-recover=undefined` (from `ICO_SANITIZE`, as every sanitizer build); its build preset builds `all` and `tests` | `gcc-14` |
| `fptrap` | `linux-x64` with float divide-by-zero and invalid unmasked in the simulation | host `gcc` |
| `linux-x64-clang`, `win-x64-clang` | the same two targets, headless | llvm-mingw clang 23 (the host glibc for Linux) |
| `linux-arm64` | Linux arm64 (aarch64), built on an arm64 host ([below](#linux-arm64)); window build, `ICO_LINK_EXE=ON`, no Direct3D 12, no Direct3D 11 and no DXIL shaders | host `gcc` |
| `android-arm64` | Android arm64-v8a, `libmain.so` alone: a compile check without Gradle (`tools/fetch_android.sh` first); window build, `ICO_LINK_EXE=ON`, Vulkan and OpenGL ES (`ICO_RHI_OPENGL_ES=ON`, `ICO_SHADERS_GLSL_ES=ON`; no Direct3D 12, Direct3D 11 or desktop OpenGL) and no DXIL shaders | NDK clang |
| `ios-moltenvk`, `macos-moltenvk` | iOS 15 and macOS 12 arm64, the renderer libraries over MoltenVK, built on a Mac ([above](#apple-vulkan-renderer-moltenvk)) | Xcode clang |
| `ios-app`, `macos-app` | the iOS app (unsigned) and the macOS app bundle, `ICO_LINK_EXE=ON` | Xcode clang |

The port targets x86-64 (Windows and Linux) and arm64 (Linux, Android, iOS
and macOS).

### Options

| cache variable | default | effect |
| --- | --- | --- |
| `ICO_HEADLESS` | `ON` on every preset except `win-x64`, `linux-arm64`, `android-arm64` and the four Apple presets (`OFF` without a preset) | `OFF` is the window build: the game draws through `port/render` (`ICO_RD=1`) into an SDL3 window. `ON` is the [headless build](port/ARCHITECTURE.md#terms) for trace and test runs: no window and no renderer, `ICO_HEADLESS=1`. Both compile the same game sources |
| `ICO_LINK_EXE` | `OFF` | links `ico_pc` (`port/platform/main_host.c`), the game's program. Without it only the libraries and the tests are built |
| `ICO_STRICT_WARNINGS` | `OFF` | makes `-Wreturn-type`, `-Wimplicit-function-declaration` and `-Wstrict-prototypes` errors. While it is off, the C89-era diagnostics that modern compilers make errors by default (implicit declarations and int, int/pointer conversions, incompatible pointers, return mismatches) are warnings |
| `ICO_BUILD_BLOCKED` | `OFF` | also compiles the sources `cmake/IcoExclusions.cmake` leaves out (the lists are empty; they are the place to park a game source that stops compiling) |
| `ICO_HEAP_STATS` | `OFF` | the game's allocator (`fumi/ios/memory.c`) reports to `port/platform/arena.c`, which logs each heap [partition](port/ARCHITECTURE.md#terms)'s high-water mark |
| `ICO_FPTRAP` | `OFF` | set by the `fptrap` preset |
| `ICO_SANITIZE` | empty | the `-fsanitize=` list; the `asan` preset sets `address,undefined` |
| `ICO_RHI_VULKAN` | `ON` | builds the Vulkan renderer backend |
| `ICO_RHI_D3D12` | `ON` for 64-bit Windows | builds the Direct3D 12 renderer backend next to the Vulkan one |
| `ICO_RHI_D3D11` | `ON` for 64-bit Windows | builds the Direct3D 11 renderer backend next to the others (it compiles; it has not run on any Windows machine). It needs the toolchain's `d3d11.h`, `d3d11_1.h`, `dxgi1_6.h` and `d3dcompiler.h`, and turns `ICO_SHADERS_HLSL_SOURCE` on, which embeds the HLSL sources the backend compiles at run time |
| `ICO_RHI_OPENGL` | `ON` except on Android and Apple targets (their presets set it `OFF`) | builds the OpenGL 4.3 renderer backend (also on a 4.2 core context with the extensions [port/BACKENDS.md](port/BACKENDS.md#opengl-42) lists; `ico_rhi_opengl`, [port/RHI.md](port/RHI.md#opengl)) where SDL3 is found; its context and entry points come through SDL3, so nothing links a GL library. It also turns `ICO_SHADERS_GLSL` on |
| `ICO_RHI_OPENGL_ES` | `ON` where `ICO_RHI_OPENGL` is on by default; `OFF` on Android and Apple targets without a preset (the `android-arm64` and `linux-arm64` presets and `android/app/build.gradle` set it `ON`) | builds the same library's OpenGL ES profile, `opengles`, a manual Graphics API choice ([port/BACKENDS.md](port/BACKENDS.md#opengl-es)); either option builds `ico_rhi_opengl` |
| `ICO_RHI_MOLTENVK` | `ON` on Apple | links the Vulkan backend to MoltenVK |
| `ICO_SHADERS_DXIL` | `ON` | also compiles the shaders to DXIL for the Direct3D 12 backend; the arm64 and Apple presets turn it off |
| `ICO_SHADERS_GLSL` | `ON` with `ICO_RHI_OPENGL` when `tools/fetch_deps.sh` fetched SPIRV-Cross, else `OFF` | also translates the shaders to GLSL 4.30 with SPIRV-Cross for the OpenGL backend (`ICO_SPIRV_CROSS` names another executable; `SKIP_SPIRV_CROSS=1` skips the fetch). With `ICO_RHI_OPENGL` on and this and `ICO_SHADERS_GLSL_ES` off, the configure step warns: the OpenGL backend is built but has no shaders and cannot draw |
| `ICO_SHADERS_GLSL_ES` | the same as `ICO_SHADERS_GLSL` (the `android-arm64` and `linux-arm64` presets set it `ON`) | also translates the shaders to ESSL 3.20 with SPIRV-Cross, the table's OpenGL ES column ([port/SHADERS.md](port/SHADERS.md#the-opengl-es-column)); on or off independently of `ICO_SHADERS_GLSL`; `ICO_SHADERS_NO_GLSL_ES` is defined for the table's users when it is off |
| `ICO_VERSION_LABEL` | empty | with `ICO_LINK_EXE`: the package label (`vX.Y.Z` or `vX.Y.Z-rcN`). Its numbers go into the Windows version information and the Apple bundles' Info.plist; the label itself, written to `generated/ico_version.h`, is shown in the log header and on the Settings menu's Main page, and is empty (nothing shown) when it does not parse as a version (`CMakeLists.txt`, `ICO_VERSION_LABEL_C`). The package scripts and `android/app/build.gradle` pass it; a build without it has an all-zero version |
| `ICO_STATE_FIXED_IMAGE` | `ON` in `linux-x64`, `linux-x64-clang`, `win-x64`, `win-x64-clang` (and `asan`, `fptrap`, which inherit `linux-x64`); `OFF` otherwise | links the programs at a fixed image address ([Fixed image](#fixed-image)); `ICO_STATE_FIXED_IMAGE=1` in every source |
| `ICO_FFX` | `ON` in `linux-x64` (and `asan`, `linux-x64-asan`, `fptrap`, which inherit it) and `win-x64`; `OFF` otherwise | builds the FidelityFX FSR 3.1 upscaler from the fetched SDK source: `ico_ffx_sc`, the Vulkan permutation headers, `ico_ffx_upscaler` (linked into the renderer, so into the program: Options > Picture > Upscaling: FSR 3.1) and `ffx_link_test` ([FidelityFX upscaler](#fidelityfx-upscaler-fsr-31)). `ICO_FFX_DIR` and `ICO_FFX_GLSLANG` name another SDK install or glslangValidator |
| `ICO_DIAG179_HOST_TEST` | `OFF` | `ICO_DIAG179` allowed in a Linux test build folder for its host tests alone ([ANDROID_DIAGNOSTICS_TEST_BUILD.md](port/ANDROID_DIAGNOSTICS_TEST_BUILD.md#the-test-build-for-one-report)); refused with a version label, on Android, Windows and Apple |
| `ICO_DIAG179` | `OFF` | issue 179's test build, an Android release candidate's variant ([Release candidate tools](#release-candidate-tools)); refused without `ICO_RC_TOOLS` on Android; `ON` defines `ICO_DIAG179=1` for every source |
| `ICO_RC_TOOLS` | `OFF` | the release candidates' own tooling, for rc packages alone ([Release candidate tools](#release-candidate-tools)); `ON` defines `ICO_RC_TOOLS=1` for every source, and a non-empty `ICO_VERSION_LABEL` that does not end in `-rcN` is refused |
| `ICO_BASE_ELF` | `baserom/pal/baseelf.elf` | the base ELF the data loader's reference tests read; without it they are not built |
| `ICO_BASE_ELF_JPN` | `baserom/jpn/baseelf.elf` | the Japanese disc's base ELF (SCPS-11003), for the same tests on that disc |
| `ICO_BASE_ELF_KOR` | `baserom/kor/baseelf.elf` | the Korean disc's base ELF (SCPS-56001), for the same tests on that disc |
| `ICO_DISC_IMAGE`, `ICO_DISC_IMAGE_JPN`, `ICO_DISC_IMAGE_KOR`, `ICO_TEXPACK_DIR` | see [Tests](#tests) | the disc images and the texture pack folder the tests read |
| `ICO_DXC`, `ICO_DEPS_DIR` | the fetched copies | the shader compiler and the dependency tree |
| `ICO_MOLTENVK_ROOT`, `ICO_LIBCHDR_DIR` | the fetched copies | MoltenVK's extracted release and the libchdr source tree (`cmake/IcoMoltenVK.cmake`, `port/data/CMakeLists.txt`) |

### Fixed image

Save states put the game's memory back byte for byte, and that memory holds the program's own
addresses: return addresses on the game threads' stacks, function pointers in the game's tables.
With `ICO_STATE_FIXED_IMAGE` the Linux and Windows programs always load at the address they were
linked at, so those addresses mean the same thing in the next run and a load needs no
relocation of code pointers. On Linux the code is compiled `-fno-pie` (targets that ask for
position-independent code keep it) and the programs link `-no-pie`; on Windows both mingw linkers
(GNU ld and lld) take `-Wl,--disable-dynamicbase`, which clears the PE header's `DYNAMIC_BASE`
flag (`CMakeLists.txt`, `ICO_STATE_FIXED_IMAGE`). It costs no speed. What it gives up is address
space layout randomisation for the program image itself (the libraries, the stacks and the
heap stay randomised), which is a hardening measure against memory-corruption exploits and
matters little for an offline game; `-DICO_STATE_FIXED_IMAGE=OFF` turns it back on, and save
states then move the code pointers as Android and the Apple builds always do
([port/PLATFORM.md](port/PLATFORM.md#fibers)). The same reason pins the game's memory arena and
the game threads' stacks at fixed addresses when the system has them free.

### Apple image base

Apple's linker puts a 64-bit program's `__TEXT` just above the 4 GB `__PAGEZERO`, at 0x100000000,
and the kernel slides it by up to 80 MB in every run (arm64 programs are always position
independent). Every address of the program then has the upper half 1, and in a later run a save
state's scan cannot tell them from the game's own pairs of 32-bit numbers, an EE offset or a float
next to the integer 1 (issue 218; [port/PLATFORM.md](port/PLATFORM.md#relocation)). Neither Apple program can be
linked out of that range. Linking the macOS program's `__TEXT` alone at a high address
(`-Wl,-segaddr,__TEXT,0x2A1D60000000`) fails: the other segments stay low and the code cannot reach
them ("ADRP out of range", CI run 44165235932); `-image_base` is ignored for a position-independent
program and `-pagezero_size` is held to 4 GB with chained fixups (ld64's `Options.cpp`). So on macOS,
as on iOS, a state resumes exactly within a run and continues from its checkpoint in a later one.
`tools/macho_image_check.py show PROGRAM` prints a program's segments, the linker's version and the
chained fixups' pointer format, and `check` judges a base, for the day a whole image can be placed
high. The iOS program keeps the default: the kernel maps a program only below
0x458000000 on the largest devices (XNU's `ARM64_MAX_OFFSET_DEVICE_LARGE`; the shared cache fills
0x180000000 to 0x300000000), and the linker ignores `-pagezero_size` for iOS, so no base reaches
the bound; its save states resume exactly within one run and continue from their checkpoint in a
later one ([port/SAVES.md](port/SAVES.md)).

### Game data sections

Save states also copy the game's own globals, so every build puts the game library's writable
data in sections of its own ([port/PLATFORM.md](port/PLATFORM.md#game-data-ranges);
`cmake/IcoStateSections.cmake`). With GCC (`linux-x64`, `linux-arm64`, `win-x64` and the presets
inheriting them) the archive `libico_game.a` is rewritten by the toolchain's `objcopy` as the last
step of making it: the system's binutils on Linux (installed with gcc), and
`x86_64-w64-mingw32-objcopy` from `tools/toolchain/mingw-gcc` for Windows (CMake finds both as
`CMAKE_OBJCOPY`; configuring stops when there is none). The clang presets (`linux-x64-clang`,
`win-x64-clang`, Android, macOS, iOS) need no tool: a pragma in a header forced into every game
source names the sections (`port/platform/game_data_sections.h`), since llvm-objcopy cannot rename
PE sections and Apple's toolchain has no objcopy. The Windows programs carry the game's
zero-filled data in the `.exe` (about 5.5 MB more), because neither Windows linker keeps a
renamed zero-filled section between the markers that bound the range. A build where the sections
did not come out right turns save states off at start-up with a line in the log, and the
`game_data_range` and `game_data_ranges_binary` tests fail.

### Run-time switches

The environment variable `ICO_TTY` (any value) turns on the
game's `scePrintf` output on stdout, which the retail game sent to the
development kit's TTY; it is off otherwise (`port/platform/kernel_host.c`,
`scePrintf`). Release programs have no console, so use it with `--console` on a program started
from a terminal.

## Building a few targets

A change builds only the targets it touches.

```sh
tools/dev_build.sh . ico_pc rd_present_test -- -R '^rd_present$'
tools/dev_build.sh /path/to/worktree ico_pc tests -- -L render -j4
```

`tools/dev_build.sh` configures one build tree per checkout, builds exactly the named targets under
a shared lock, runs `ctest` with the arguments after `--` and prints one summary line
([port/TESTING.md](port/TESTING.md#the-developer-build-helper)). The full build and the full `ctest`
stay the gate on `main`.

- **Tests.** `cmake --build <dir>` builds the game and the tools (`rd_replay_tool`, `mc_import`);
  `--target tests` builds every test program, `--target rd_present_test` one, and CI builds
  `--target all tests`. `ctest` on a tree whose test programs were not built reports each of those
  tests as "Not Run" and fails. The gate runs `ctest -j4` (CI passes `--parallel 4`; the tests use
  well under 1 GB each, `rd_pixel` the most at about 0.8 GB, so four at once fit in 12 GB).
  `ctest -L render` runs one area, `ctest -N -L <label>` lists it, and `-R '^rd_blur\.'` selects
  all of one sharded test's shards. How the `tests` target, the labels and the shards work is
  [port/TESTING.md](port/TESTING.md#the-framework)'s.
- **ccache.** Every preset sets `CMAKE_C_COMPILER_LAUNCHER` to
  `${sourceDir}/tools/toolchain/ccache/bin/ccache`, installed by
  `tools/fetch_toolchain.sh`. The cache is `~/.cache/ccache` (no `base_dir`):
  the compiler's `-g` records the absolute source directory, so each checkout
  (and the package worktree `build-host/pkg-wt`) fills its own entries and a
  rebuild of unchanged files in the same directory is served from the cache.
  The object files are the ones the compiler writes; `ccache -s` shows the
  hit rate. Where the file is missing (an arm64 host, a toolchain not yet
  fetched) configure prints a line and the build runs without it. A worktree
  shares the main checkout's toolchain by a link:
  `ln -s <main>/tools/toolchain <worktree>/tools/toolchain`.
- **Shaders.** Each of the HLSL shader steps lists the headers it includes
  from the compiler itself (`dxc -MF` depfile), so editing one header
  rebuilds only the shaders that include it.
- **Packages.** `tools/package_win.sh` and `tools/package_linux.sh` build
  `ico_pc mc_import` (and `package_win.sh` the exe's icon helper `ico_icon_stamp`, a Windows-only
  target); the
  Android package goes through Gradle, which builds `ico_pc` and the three
  libadrenotools hook libraries (`main_hook`, `hook_impl`, `file_redirect_hook`).

## Compilers

GCC is the primary compiler, and the clang presets build the same sources; CI builds both so neither
drifts. Every game source compiles with both (`cmake/IcoExclusions.cmake` blocks none). llvm-mingw
ships no Linux sanitizer runtimes, so the `asan` preset is GCC either way.

Windows builds target mingw (gcc or llvm-mingw), never MSVC (clang-cl or a `*-windows-msvc`
triple): the presets and toolchain files are the GNU ABI ones (`CMakePresets.json`,
`cmake/toolchains/`), and only those are built and tested in CI.

## FidelityFX upscaler (FSR 3.1)

The temporal upscaler is AMD's FidelityFX SDK built from source (MIT; tag `v1.1.4`, FSR 3.1.4;
[THIRD_PARTY.md](THIRD_PARTY.md) has the pins and why this release), never the SDK's prebuilt
Windows DLLs. Only the upscaler is built: ffx-api, the FSR 3.1 component, the SDK's shared code and
its Vulkan backend; not frame generation, optical flow or the other effects (the release has no
FSR 4). `port/rhi/ffx/CMakeLists.txt` holds the build and says why each piece is there.

**The fetch.** `tools/fetch_deps.sh` (section 10, x86-64 hosts; `SKIP_FFX=1` skips it) fetches the
tag with git, checks the commit and the SHA-256 of its `git archive`, installs the source subset
the port compiles into `tools/toolchain/deps/fidelityfx/v1.1.4/src/` and applies
`tools/ffx/patches/*.patch` in name order:

| patch | what |
| --- | --- |
| `0001-shader-compiler-posix.patch` | the shader compiler (`FidelityFX_SC`) on Linux: its Windows-only headers, path calls (`PathAllocCanonicalize`, `CreateDirectoryW`, `_wfopen_s`) and `wmain` get POSIX equivalents, its DXC/FXC compilers (Windows COM) are left out off Windows, glslang's output is split into lines once the process has exited (a pipe read could split a line) |
| `0002-runtime-gcc-clang.patch` | the library under gcc and clang, and three faults found running it on lavapipe: `ffx_api.h`'s entry points without `__declspec(dllexport)` (`FFX_API_STATIC`), the `FidelityFx/` include spelling (Linux file names are case-sensitive), the message callback called outside Windows, a `ui64` literal, `ffx_api_vk.h` usable from C; the FSR 3.1 context's opaque size doubled outside Windows (4-byte `wchar_t` makes the private context 837848 bytes, past the 512 KiB default) and aligned to 16 bytes (ffx-api embeds it at a 4-byte offset; gcc's vector copies fault there); the Vulkan backend's scratch arrays started on 32-byte boundaries (its `alignas(32)` effect contexts were packed at 4-byte offsets); and a device-local memory type that is also host-visible accepted when the device has no other (unified-memory GPUs and lavapipe: the backend refused every texture) |
| `0003-vk-depth-stencil-barrier-luma-history.patch` | two Vulkan faults the upscale dispatch shows under the validation layer (`ffx_link_test`): the backend's image barriers on a depth/stencil input (the port's `D32_SFLOAT_S8_UINT` scene depth, read through its depth aspect) named the depth aspect alone, which Vulkan forbids without `separateDepthStencilLayouts` (`VUID-VkImageMemoryBarrier-image-03320`): they name the stencil aspect too, the views keep the depth aspect; and the GLSL declared the luma history storage image `rgba8` while the context makes it `R16G16B16A16_FLOAT` (the layer: "loads or stores ... produce undefined values"): declared `rgba16f`, as the HLSL's untyped `RWTexture2D<float4>` reads it |
| `0004-vk-fp32-default.patch` | the port's full-precision default (issue 203): `GetDeviceCapabilitiesVK` reports fp16 only when `ICO_RD_FSR3_FP16` is `1` or `on` (`[dev] fsr3_fp16 = on`, [CONFIG.md](port/CONFIG.md)), so by default the upscaler builds every pass's fp32 permutation on every device |

The SDK's own files are never edited by hand: a change is a new patch (made with `git diff` in a
copy of the installed tree, `-p1` paths from the tree's root) or a line in
`port/rhi/ffx/ico_ffx_compat.h`, the header forced into every SDK source for the MSVC library
names (`wcscpy_s`, `strcpy_s`, `sprintf_s`, `_countof`) and the C and C++ headers the SDK
expects `<Windows.h>` to include. The install's stamp carries the patches' SHA-256, so a changed patch re-installs the
tree. The same section builds glslang (`vulkan-sdk-1.4.363.0`, with SPIRV-Tools for its `-Os`)
at `-j2` into `deps/fidelityfx/v1.1.4/glslang/bin/glslangValidator`, about 15 minutes once.

**The build** (`ICO_FFX=ON`): `ico_ffx_sc` is compiled for the build host (an ExternalProject
with the host's compilers when the preset cross-compiles); it runs glslang on the ten FSR 3.1
passes in upstream's 64 option permutations and four variants (wave32/wave64, 32/16-bit), drops
duplicate modules and writes the permutation headers into the build directory's
`port/rhi/ffx/vk/`: 200 headers, 160 unique SPIR-V modules, 3.3 MB of SPIR-V as 17.7 MB of C
text, in about a minute at `-j2`. `ico_ffx_upscaler` compiles them into the static library;
volk's function pointers stand in for the few Vulkan entry points the backend calls by name, and
on Linux its users link the C++ runtime statically (`tools/package_linux.sh` allows no
`libstdc++.so.6`). `ffx_link_test` creates the backend and an upscale context on the first Vulkan
1.2 device (lavapipe here) and skips (77) when there is none. On this container (gcc 14, lavapipe)
it passes, with the validation layer and synchronisation validation on and under the sanitizers:
the context takes 32.3 MB of GPU memory at 640x480 to 1280x960. The library's code and data are
3.3 MB (the SPIR-V nearly all of it); the test program, stripped, is 4.3 MB with the static C++
runtime, and needs only `libc`, `libm` and the loader.

The device the backend is given must have every extension the backend reads enabled when the device
lists it: it decides from the device's extension list, not from what was enabled. Those are
`VK_KHR_shader_float16_int8` (with `shaderFloat16`), `VK_EXT_subgroup_size_control`,
`VK_KHR_synchronization2`, `VK_EXT_descriptor_indexing`, `VK_KHR_dedicated_allocation` with
`VK_KHR_get_memory_requirements2` (left off, the backend calls a NULL
`vkGetBufferMemoryRequirements2KHR`), `VK_AMD_buffer_marker` and `VK_AMD_device_coherent_memory`;
`ffx_link_test.c` is the reference, and the port's device does it in an `ICO_FFX` build
(`port/rhi/vk/vk_device.c`; [RHI.md](port/RHI.md#native-handles-for-external-compute)).
`ffx_link_test` also runs the upscale dispatch with the textures the port hands it (an RGBA8 colour,
the `D32_SFLOAT_S8_UINT` scene depth through its depth aspect, an RGBA16F motion, 640x480 into an
RGBA8 storage image at 960x720) and fails on any validation error or warning: with patch 0003, none.

**The link into the program.** `port/render/CMakeLists.txt` links `ico_ffx_upscaler` into
`ico_render` when `ICO_FFX` is on (with `ICO_FFX=1` for `rd_fsr3.c`), so the program (`ico_pc`,
Linux and Windows) and every test and tool that links the renderer carry FSR 3.1; the library stays
`EXCLUDE_FROM_ALL` and is built because they need it (a build that links none, such as a target of
its own, does not run the shader compiler). Its C++ is linked into those C programs with the static
C++ runtime on Linux (the library's interface link options) and by the Windows program's `-static`;
its calls to the Vulkan entry points are volk's pointers, defined once by `ico_rhi_vulkan`'s
`volk.c`. Without `ICO_FFX` `port/render/rd_fsr3.c` compiles its "not in this build" answer alone and
the Upscaling row shows FSR 3.1 as "(off: not available)" ([DISPLAY.md](port/DISPLAY.md#fsr-31-upscaling)).

**When the shader compiler fails on a host.** Its output names the shader, the permutation and
glslang's message. Check `deps/fidelityfx/v1.1.4/glslang/bin/glslangValidator --version` runs
(else re-run `tools/fetch_deps.sh`), then run the failing command from `ninja -v` by hand in the
build directory; `-debugcmdline` prints the arguments it parsed. A host where it cannot be made to
work builds with `-DICO_FFX=OFF`: the FSR 3.1 row is then not offered, and nothing else changes.

**Windows (Vulkan only).** `win-x64` builds it with `ICO_FFX=ON`: the library is compiled by the
mingw-w64 g++ that `tools/fetch_toolchain.sh` unpacks into `tools/toolchain/mingw-gcc` (Debian
`g++-mingw-w64-x86-64-win32` 14.2.0-19+27+b1, the revision of the gcc beside it; the stamp ends in
`/g++`, so a tree unpacked without it fetches again, and CI's toolchain cache key, which hashes the
script, rebuilds). `cmake/toolchains/mingw-gcc-common.cmake` sets `CMAKE_CXX_COMPILER` when the g++
is there; without it `ICO_FFX=ON` stops at configure with the command to run. The shader compiler
is a build-host tool: `ico_ffx_sc` is an ExternalProject built with the host's gcc and g++ (found by
`find_program`; `ICO_FFX_HOST_CC` and `ICO_FFX_HOST_CXX` name others, no toolchain file), and it
runs on Linux during the cross build, so the permutation headers are the host build's, and the glslang
it drives is the Linux `glslangValidator` of the deps tree. The program links `-static`, which takes
libstdc++ and libgcc in; `tools/package_win.sh` fails when `ico_pc.exe` imports `libstdc++-6.dll`,
`libgcc_s_seh-1.dll` or `libwinpthread-1.dll`, so no DLL joins the zip. `ffx_link_test` is not built
for Windows (the Vulkan loader there is the player's; the cross build proves the compile and the
link). The llvm-mingw presets (`win-x64-clang`) keep `ICO_FFX=OFF`.

**Direct3D 12.** Not built: the SDK makes its Direct3D 12 permutations (DXIL) with DXC through
Windows COM, which the POSIX shader compiler leaves out; llvm-mingw's clang++ compiles the Vulkan
sources (checked with `-fsyntax-only` only).

## How the game is compiled

The game's C under `ico2/` is compiled for the host from source lists generated from the retail
link order, with the semantics options and warnings policy, audits and data tables that
[port/GAME_CODE.md](port/GAME_CODE.md#what-is-compiled) describes.

## EUC-JP sources

Some game sources are checked out as EUC-JP and must keep their bytes
([port/GAME_CODE.md](port/GAME_CODE.md#euc-jp-sources); on a Mac,
[Checking out on a Mac](#checking-out-on-a-mac)). The formatting, naming and hook rules are in
[port/CONVENTIONS.md](port/CONVENTIONS.md).

## Tests

`ctest` runs the unit tests on the Linux presets; the Windows presets build the test programs
without running them. The test programs are in the `tests` target, not in `all`
([Building a few targets](#building-a-few-targets)), and each test carries its area's label
(`ctest -L render`). A test that needs something the machine may lack is reported as skipped,
which passes ([port/TESTING.md](port/TESTING.md#the-framework)): the disc (`vfs_disc`,
`archive_disc`, `texpack_disc` and the other disc tests), a Vulkan device (most `rd_*` tests,
`rhi_vk`, `shaders_pixel`, `vu1`), Pillow or saved frame dumps. Which tests a change needs is
[port/TESTING.md](port/TESTING.md#which-tests-a-change-needs)'s.

- `ICO_DISC_IMAGE` (cache variable, default `baserom/Ico_PAL.iso`) is the PAL disc image the disc
  tests read, and `ICO_DISC_IMAGE_JPN` (default `baserom/Ico_JPN.iso`) the Japanese one
  (SCPS-11003) and `ICO_DISC_IMAGE_KOR` (default `baserom/Ico_KOR.iso`) the Korean one
  (SCPS-56001). A worktree without `baserom/` configures with `-DICO_DISC_IMAGE=/nonexistent
  -DICO_BASE_ELF=/nonexistent` and the same for `ICO_DISC_IMAGE_JPN`, `ICO_BASE_ELF_JPN`, `ICO_DISC_IMAGE_KOR` and `ICO_BASE_ELF_KOR`
  (`tools/dev_build.sh` does), so no test can start the game.
- `ICO_TEXPACK_DIR` (cache variable, default `build-host/tmp/texpack/SCES-50760/replacements`; the
  environment variable of the same name sets the default at the first configure) is a PCSX2 texture
  pack's replacements folder. When it exists, `texpack_disc`, `texpack_e2e` and `texpack_pack_files`
  match the pack's files against the disc's textures. No pack file is ever committed.
- `ICO_BASE_ELF` adds the data loader's reference tests
  ([Appendix](#appendix-maintainers-the-base-elf)).
- `ICO_BOOT_DUMP_DIR` (cache variable, default empty) is a start-up's frame dumps for
  `rd_boot_present`; `ICO_BOOT_DUMP_OLD` (default `OFF`) says they come from a build whose frames 118
  to 120 draw stage 1 (`port/render/CMakeLists.txt`).

The Android code is tested on Linux where it can be: `android_paths` (the files folder layout),
`iso_import` (the first start's copy of the chosen disc image), `lifecycle` (background and
foreground on fake operations) and `touch` (the touch overlay's mapping). On a device the log is
mirrored to logcat: `adb logcat -s ico-pc`.

The GPU paths a desktop driver does not take are tested on the Linux Vulkan device (lavapipe in
CI) by forcing them; each variant runs the same tests and expectations again under an environment
variable:

| tests | environment | read in | what it forces |
| --- | --- | --- | --- |
| `*_nodual` (`rd_pixel`, `rd_present`, `rd_fog`, `rd_shadow`, `rd_water`, ..., `shaders_pixel`) | `ICO_RD_NO_DUAL=1` | `port/render/rd_core.c` | blending in two passes, for GPUs without dual-source blending |
| `rhi_vk_nodual` | `ICO_VK_FAKE_NO_DUAL=1` | `port/rhi/vk/vk_device.c` | the dual-source feature cleared at device creation |
| `rhi_vk_vk10_nod32f`, `rd_pixel_vk10_nod32f`, `rd_present_vk10_nod32f`, `rd_interp_vk10_nod32f` | `ICO_VK_FAKE_NO_D32F_ATTACHMENT=1` (with `ICO_VK_FAKE_API=1.0`) | `port/rhi/vk/vk_device.c` | the D32F depth-attachment bit hidden: the device is picked, the effects depth and its two start-up keys are off |
| `rhi_vk_d24s8` | `ICO_VK_FAKE_D24S8=1` | `port/rhi/vk/vk_device.c` | the D24S8 depth fallback when D32F_S8 is missing |
| `*_mali` (`rd_layout`, `rd_tex`, `rd_gsbase`, `rd_shadow`, `rd_fog`, `rd_water`, `rd_raw`, `rd_interp`, `rd_mirror`, `rd_perf`, `rd_pixel`, `rd_debug`, `rd_present`, `rd_crt`, `rd_mesh` sharded, `shaders_pixel`, `vu1`, `rd_video`, `rhi_vk`; `port/render/CMakeLists.txt`, `_ico_mali_tests`) | `ICO_VK_FAKE_LIMITS=mali` | `port/rhi/vk/vk_device.c` | a Mali-G68's limits (four descriptor sets, 16 sampled images a stage, 256-byte storage offsets, 4096 memory allocations); `rhi_vk_mali` checks that what goes past them is refused by the limit's name, and `rd_perf_mali` creates the whole reachable pipeline set |
| `*_minlimits` (`rd_pixel`, `rd_present`, `rd_mesh`, `rd_interp`) | `ICO_VK_FAKE_LIMITS=min` | `port/rhi/vk/vk_device.c` | the limits every Vulkan device must meet |
| `*_storage` (`rd_pixel`, `rd_fog`, `rd_present`) | `ICO_RD_BLEND=storage` | `port/render/rd_dst_read.c` | the exact blend through a storage-image read |
| `*_fixed` (`rd_pixel`, `rd_fog`, `rd_present`, `rd_crt`) | `ICO_RD_BLEND=fixed` | `port/render/rd_dst_read.c` | the fixed-function blend (it rounds up); `rd_present` and `rd_crt` compare that blend's recorded hashes |

`ICO_VK_FAKE_NO_DST=1` and `ICO_DX_FAKE_NO_DST=1` report a device that cannot read the pixel it
draws over. The start-up log names the blend path [rd](port/ARCHITECTURE.md#terms) took on the device (`rd: blend: exact (attachment
read)`, `exact (interlock)`, `exact (rov)` or `fixed-function (rounds up)`; `rd__blend_exact_name`
in `port/render/rd_dst_read.c`).

How the VU programs treat a triangle outside the GS region is in
[port/VU1_PROGRAMS.md](port/VU1_PROGRAMS.md). The frame-dump checks, the coverage corpus, F12
captures and `rd_replay_tool` are in [port/TESTING.md](port/TESTING.md), every test program in
[port/TESTING_PROGRAMS.md](port/TESTING_PROGRAMS.md).

## Continuous integration

The Apple builds are one reusable workflow, `.github/workflows/apple-build.yml`
(`workflow_call`, input `platform`: `macos` or `ios`), called from two places, so the steps exist
once. On `macos-15` it selects Xcode 16.4 (`ICO_XCODE`, the Xcode the releases so far were
built with: the macOS 15.5 and iOS 18.5 SDKs; a runner image without it fails the
step naming the ones it has, on main's push before any release), logs the image, Xcode, SDK, CMake
and Ninja versions, installs CMake and Ninja with Homebrew only when the image lacks them (no
Homebrew self-update; the downloads tried three times), checks out the source (the Japanese sources as `EUC-JP-MS`, [Checking out on
a Mac](#checking-out-on-a-mac)), restores two caches, builds the pinned host DXC from source when
its cache misses ([Apple Vulkan renderer](#apple-vulkan-renderer-moltenvk)), runs
`tools/package_macos.sh` or `tools/package_ios.sh` (with the version label when one is given) and
fails unless every package file exists: the macOS zip, dmg and link map, or the IPA and its link
map. It writes nothing to the repository or a release.

| cache | key | holds |
| --- | --- | --- |
| host DXC | `apple-dxc-macos15-arm64-<tag>-<commit>`, the DXC pin alone, shared by both platforms | `tools/toolchain/deps/dxc-build/{bin,lib}` |
| MoltenVK and SDL3 | `apple-deps-<platform>-macos15-arm64-<hash>`, the hash of `tools/fetch_moltenvk.sh` and `tools/fetch_common.sh` | `tools/toolchain/deps/moltenvk/<platform>`, `tools/toolchain/deps/sdl3/<platform>-arm64` |

GitHub lets a run restore the caches of its own branch or tag and of main; a release's run cannot
save into main's, a cache no run has read for 7 days is dropped, and the least recently read ones
go first when the repository's caches pass 10 GB ([GitHub's cache
rules](https://docs.github.com/en/actions/reference/workflows-and-actions/dependency-caching)).
So main's pushes save the Apple caches and keep them read, and a release's run, on its tag,
restores them. A cold host DXC build is 16 to 18 minutes of a job (measured on the release runs
that missed the cache); a warm job is estimated at 4 to 5 minutes in all (the packaging step alone
measured about 3.5 minutes).

`ci.yml`'s `apple` job calls it for `macos` and `ios` (a matrix of two jobs, `fail-fast` off) on
every push to main and every pull request, beside the other jobs, with no
label and nothing kept: an Apple compile, link or packaging error fails main's run before a release
is made. No test runs on the Mac.

`.github/workflows/ios.yml` (the "Apple packages" workflow) runs only when dispatched; no release
event starts it ([Packages](#packages) says why). It calls `apple-build.yml` four ways:

- **A release's draft.** `tools/release_assets.py build <tag>` (the release script) dispatches it
  on the tag (`--ref <tag>`, input `tag`) while the release is still a draft. `build-ios` and
  `build-macos` build the tag with the tag as the label (it must be `vX.Y.Z`) and keep the files
  as the run's artifacts (`ico-pc-ios-<run number>-a1`, `ico-pc-macos-<run number>-a1`, 30 days).
  A platform whose first build did not succeed builds once more in the same run (`build-ios-2`,
  `build-macos-2`, artifacts `-a2`): GitHub can fail to find a macOS runner for a job at all (a
  release's run 45685575562: "The job was not acquired by Runner of type hosted even after
  multiple attempts", with "Due to capacity constraints, jobs targeting macOS arm64 runners may
  experience longer queue times"), and the second build needs no one to re-run anything.
  `publish-ios` on Ubuntu then attaches `ico-pc-<tag>-ios-unsigned.ipa` from whichever build
  succeeded and `publish-macos` attaches `ico-pc-<tag>-macos-arm64.zip` and `.dmg`
  (`tools/release_assets.py attach`: each file a listed name, the release waited for up to 20
  minutes, on a draft `gh release upload --clobber` so a second run replaces them, three tries 30 s
  apart, each file's size on the release checked against the built one; the app is ad-hoc signed,
  not notarized; the link maps stay in the artifacts). Each platform is its own chain of jobs, so
  a failure of one never touches the other's files. The last job, `assets`, fails the run unless
  the release holds the three Apple files (`release_assets.py check <tag> --group apple`); a run
  whose first build was lost ends red with its files attached, so the files are the verdict, and
  `release_assets.py build` reads the draft, not the run's colour. A second build starts even when
  the run is being cancelled (it runs on `always()`, the only way to follow a lost runner): cancel
  again to stop it.
- **By hand for a published release that lacks its Apple files**
  (`gh workflow run ios.yml -R nathanialf/ico-pc -f tag=<tag>`): the same, but `attach` uploads
  only the files absent, empty or unfinished on that release and never replaces a good one, so the
  run is harmless on a release that has them.
- **A rehearsal** (`rehearse` with the `tag` of a throwaway draft; `tools/release_assets.py
  rehearse` makes the draft, dispatches and deletes the draft after): the release path end to end
  from the dispatched branch. Each platform's first build stops at its first step on purpose, so
  the second build runs; the publish jobs attach to the throwaway draft for real (`attach
  --draft-only`: never to a published release); `assets` checks that draft. See
  [Packages](#packages) for the command.
- **A check, no release** (`check_only`): builds the dispatched branch for both platforms and
  keeps the packages as the run's artifacts; nothing is attached and no release is needed. `tag`
  is optional there and only labels the files (`vX.Y.Z` or `vX.Y.Z-rcN`). The branch must be on
  GitHub; pushing a branch other than main starts no workflow (`ci.yml` runs for main and pull
  requests alone), so this is the way to see a branch's Apple builds before it reaches main:

  ```sh
  git push origin <branch>
  gh workflow run ios.yml -R nathanialf/ico-pc --ref <branch> -f check_only=true
  gh run list -R nathanialf/ico-pc -w "Apple packages" -L 1
  gh run download <run id> -R nathanialf/ico-pc
  ```

  A dispatched run uses the workflow file of the ref it is dispatched on (`--ref`, [the gh
  manual](https://cli.github.com/manual/gh_workflow_run)), and GitHub only dispatches a workflow
  whose file is also on the default branch ([Events that trigger
  workflows](https://docs.github.com/en/actions/reference/workflows-and-actions/events-that-trigger-workflows#workflow_dispatch)):
  `ios.yml` is there, so a branch carrying a changed copy of it can be checked before main has it.

The two publish jobs and `assets` alone may write to the repository (`contents: write`: GitHub
lists a draft release only to a token with push access, [REST
releases](https://docs.github.com/en/rest/releases/releases#list-releases)). No secret, signing
identity or game data is used.

`tools/apple_precheck.py` is the early look on a Linux host, before a push: it compiles the Vulkan
backend's sources (`port/rhi/CMakeLists.txt`'s list) the way the Apple builds do, linked to
MoltenVK (`ICO_RHI_MOLTENVK`: every `vk*` entry point a declared function, not a pointer), with the
host's clang, the vendored Vulkan headers and the port's warnings as errors, and fails on what only
the Apple builds see there (a function compared with `NULL`, assigned, or tested as a pointer).
`--symbols-against <tag>` also lists the entry points the backend now calls directly that the
tag's tree did not, each one MoltenVK must export for the Apple link. It needs no Apple SDK and
covers neither Apple's own clang, nor code under `__APPLE__` or `ICO_IOS`, nor the link: the
`apple` jobs are the gate.

`.github/workflows/ci.yml` runs on every push to main and every pull request.
`tools/ci_watch.sh <full sha>` follows a commit's run from a terminal: a line for every job that starts, ends or fails, and the failed jobs re-run up to twice once the run has completed. Dispatched with `tag` (by the release script, on the tag) it runs the `linux-arm64` job alone, which builds without its
tests, packages for arm64 and attaches the files to the release's draft (see [Packages](#packages)): main's run on the
same commit is the gate, and a release is cut only after it is green. A pushed tag starts no run. On main
and pull requests: the `linux` job (`ubuntu-24.04`), the `tests` matrix
of twenty `ubuntu-24.04` runners (five suites in 2 to 8 shards each), the `extra` job, the `bench` job (the rc bench's own tests on the
`linux-x64` build, not gating), the
`linux-arm64` job, the `linux-arm64-filtered` job (two shards) and the `linux-arm64-fixtures` job
(four shards) on `ubuntu-24.04-arm`, the
`android` job and the two `apple` jobs on `macos-15` (above) side by side, then the `windows` job
(`windows-2022`) after `linux`, no secrets, no disc image. `linux` runs the
hygiene checks and the `win-x64` cross build below in order. Each `tests`
runner builds one preset and runs one shard of its `ctest` suite; `extra`
cross-builds `win-x64-clang`. Both have `linux`'s host packages and venv and
the (restored, never saved) toolchain cache; `linux-arm64` and `android` are
described after the table.

| step | what |
| --- | --- |
| host packages, venv | `.github/actions/host-packages` runs `tools/ci_host_packages.sh <x64\|arm64\|android>` in every Linux job: the downloaded package files and the package index they were installed with are cached between runs (the cache's key ends in a hash of the file names, so only a run that downloaded an updated package saves a new entry), and the first try installs from them without the network (two runners of run 44480916957 could not use Ubuntu's servers at all); where that does not install, the index update and the downloads are tried three times under their own time limits (45 s and 100 s), the second and third try on other mirrors (where the runner's list names Ubuntu's EC2 mirror, which trickles, the main archive is the first try and the runner's own list the last), each cached package file is checked against the index's SHA-256 before it is installed (a file that does not match is removed and fetched again), and the unpack runs once after them; the step's limit is 12 minutes. The runner's mirror was slow enough on 2026-11-18 that a plain install ran past that limit in six of eleven runs. The packages: gcc 14 (the runner's default gcc 13 also configures, since `cmake/IcoFlags.cmake` drops warning flags a compiler does not know), the X11, ALSA, PulseAudio and PipeWire (`libpipewire-0.3-dev`, `libspa-0.2-dev`) headers SDL3 builds against, lavapipe (`mesa-vulkan-drivers`, `libvulkan1`) so the render tests run on a CPU Vulkan device, the GL headers (`libgl-dev`, `libglx-dev`, `libegl-dev`) and llvmpipe (`libgl1-mesa-dri`, `libgl1`, `libegl1`) so the OpenGL tests run on a CPU OpenGL device, `tools/requirements.txt` |
| cache and `tools/fetch_toolchain.sh` | `tools/toolchain/` is cached on the hash of `fetch_toolchain.sh`, `fetch_deps.sh`, `fetch_common.sh` and `fetch_android.sh`, restored and saved as separate steps so a cold fetch is saved even when a later step fails |
| ccache | `~/.cache/ccache` is restored before the builds and saved after them (also when a build fails), keyed by the job or suite and the same four scripts' hash, with the commit as the last part so every run saves its entries, each capped at 5 GiB (`CCACHE_MAXSIZE` in the workflow's `env`; `tools/fetch_toolchain.sh` sets the same cap for a local ccache); a suite's shard 1 saves its cache, the other shards only restore it, and a suite with no entry of its own yet starts from `linux`'s; the three arm64 job kinds link the runner's own ccache (a host package there) at `tools/toolchain/ccache/bin/ccache` and share one cache that the `linux-arm64` job saves. The steps that download (the venv's pip, the toolchain fetch, the Android build tools) have limits of 10, 45 and 30 minutes, and every `curl` of the fetch scripts gives up on a server silent for 20 s or under 20 kB/s for 30 s and tries again, five times (`CURL_LIMITS`, `tools/fetch_common.sh`) |
| `tools/check_no_rom.sh` | the IP scan over every tracked file |
| `tools/format.sh --check` | clang-format over the tracked C |
| `tools/strip_host_gates.py --check` | no `ICO_HOST` conditional in `ico2/` or `sce/` |
| `tools/region_blocks.py` (`--selftest`, then `check`) | no compile-time region block (`#ifdef VERSION_JPN`) or conditional on the region in `ico2/` or `sce/`, the run-time region forms legal, `ico2/common/include/region.h`, `port/core/region_table.c` and the per-region glue fresh against `config/regions.txt`; exit 0 required ([GAME_CODE.md](port/GAME_CODE.md#regions)) |
| `tools/stack_overread_audit.py` (`--selftest`, then the tree) | no game code in `ico2/` that relies on the PS2's stack layout: a matrix or vector call that reads or writes past the local it is given, or a local that is only written; checked exceptions are in `tools/stack_overread_allow.txt` |
| `tools/struct_cast_audit.py` (`--selftest`, then the tree) | no fixed array, buffer or smaller record in `ico2/` cast to a struct whose host size is larger (records holding pointers are wider on the host than the [EE](port/ARCHITECTURE.md#terms)'s 4-byte pointers: `ClipWork` is 0xF0 bytes, not 0xC0), sized by compiling the file with the host compiler; checked exceptions are in `tools/struct_cast_allow.txt` |
| `tools/check_call_types.py` | no call through a function-pointer cast that passes fewer arguments than the function it reaches reads, and no `extern` in an `ico2/` `.c` file that differs from its definition in parameter count, integer width or return width; checked exceptions are in `tools/check_call_types_allow.txt` |
| `tools/ci_shard.py --selftest` | the shard split runs every test once, keeps a fixture's tests together, gives the same split twice, estimates a shard at `--parallel 4`, and the selection switches and the cost guard work |
| `gen_data_desc.py`, `gen_layout_asserts.py`, `gen_sources.py` with `--check` | the generated files are fresh |
| `win-x64` | cross-compile the window build; `ico_pc.exe` and `SDL3.dll` must exist; the tests are built, and the renderer's Direct3D 11 set with `SDL3.dll` is uploaded as the artifact `win-x64-warp-tests` (`tools/ci_d3d11_warp.sh stage`) for the `windows` job |
| `tests`: `linux-x64`, 6 shards | headless, configure with `-DICO_LINK_EXE=ON`, build `all tests` (the targets `all` and `tests`), `ctest` on the shard's tests; shard 1 also builds `shaders_d3d11_check` |
| `tests`: `linux-x64-window`, 2 shards | `-DICO_HEADLESS=OFF -DICO_LINK_EXE=ON` into `build-host/linux-x64-window`, build, `ctest` on the shard's tests (without the tests that replay the committed fixtures) |
| `tests`: `linux-x64-clang`, 2 shards | build, `ctest` on the shard's tests (without the tests that replay the committed fixtures) |
| `tests`: `asan`, 8 shards | AddressSanitizer + UBSan (Debug, `-O1`), headless with `-DICO_LINK_EXE=ON`, build, `ctest` on the shard's tests |
| `tests`: `fptrap`, 2 shards | float divide-by-zero and invalid trap, headless with `-DICO_LINK_EXE=ON`, build, `ctest` on the shard's tests (without the tests that replay the committed fixtures) |
| `extra`: `win-x64-clang` | cross-compile the window build (`-DICO_HEADLESS=OFF`) with llvm-mingw clang; `ico_pc.exe` and `SDL3.dll` must exist |

A shard's tests: `ctest --show-only=json-v1` lists the build's tests, `tools/ci_shard.py check`
fails the job when a test has no line in the suite's own table `tools/ci_costs/<suite>.txt` (or a
test that replays the committed fixtures has 0 s there; `tools/ci_costs_update.py` adds the
lines), `tools/ci_shard.py split` divides the tests into the suite's N shards by those seconds
(heaviest first to the shard whose estimated time at `--parallel 4` grows least; tests that share
a fixture, such as `rd_pixel` and the `rd_replay_tool` tests that read its dump, in one shard; the
matrix line's `fixture_tests` says whether the tests that replay the committed fixtures run: `run`
in `linux-x64` and `asan`, `skip` in the window, clang and fptrap suites; the workflow's
`ICO_CI_EXCLUDE` names tests left out of every suite, today `rd_lamps_lowres_ab`) and writes the shard's `CTestCostData.txt` so ctest starts the costliest first,
and `ctest --tests-from-file` runs this shard's part at `--parallel 4`. A `tests` job's timeout, and a `linux-arm64-fixtures` job's, is
360 minutes ([TESTING.md](port/TESTING.md#the-ci-shards) has the estimates, the tables' refresh
and the guard).

The `windows` job (`windows-2022`) starts when `linux` has finished: it downloads
`win-x64-warp-tests`, tries to add the Direct3D 11 debug layer (Windows' optional feature
Graphics Tools; not gating) and runs the renderer's tests on Direct3D 11 through WARP with
`tools/ci_d3d11_warp.sh run` (Git Bash), keeping the logs as the artifact `d3d11-warp-logs`
([TESTING.md](port/TESTING.md#the-render-suite-on-direct3d-11-warp)). Nothing is built on it.

The `linux-arm64` job builds the `linux-arm64` preset on GitHub's arm64
runner and runs its tests, with its own toolchain cache
(`toolchain-arm64-...`, the same four scripts; a cold fetch builds DXC from
source) that it saves. Its host packages are `linux`'s (the Wayland headers among them, on
both architectures) plus the KMSDRM headers, `g++` and `git` ([Linux arm64](#linux-arm64)). Of the hygiene
checks it runs only `tools/check_no_rom.sh`. The gating `ctest` leaves out the render tests
that compare filtered pixels with a tolerance of 1 or 2 (`rd_pixel`,
`rd_gsbase`, `rd_present`, `rd_crt` and every variant of them, such as
`rd_present_depth_copy` and the `_nodual`, `_minlimits` and `_mali` runs, and
`rd_replay_tool` and `rd_replay_tool_list`, which need `rd_pixel`'s dump):
lavapipe on an arm64 host filters a step differently from lavapipe on
x86-64 and misses them by an LSB or two. A second step runs those tests
alone, in the `linux-arm64-filtered` job (two shards of `ci_shard.py split --include`, the
cost table `tools/ci_costs/linux-arm64.txt`, a build on each), and does not gate
(`continue-on-error`), so their output is still in the log. The tests that replay the committed
fixtures are left out of the `linux-arm64` job too (`ci_shard.py split --fixture-tests skip`) and
run gating in the `linux-arm64-fixtures` job (four shards of `--fixture-tests only` without the
filtered-pixel names, a build on
each, never for a dispatched package), so the `linux-arm64` job itself (build, the gating tests,
or, dispatched for a release, the package in their place) stays about 25 minutes before the packaging. The rest gate as on `linux`: `fog_lut` runs natively,
`fog_lut_arm64` skips (it looks for an x86-64 NDK and qemu), and the tests
that need the disc or saved frames skip (`fmv_fields`, `rd_boot_present`) or
run only their synthetic part (`shadow_spawn`, `sndn2`, `fmv`).

The `android` job (90 minutes at most) builds the debug APK and checks its
structure; the game is not run:

| step | what |
| --- | --- |
| Java, wrapper validation | Temurin 17; `gradle/actions/wrapper-validation` checks `gradle-wrapper.jar` |
| host packages, venv, cache | as `linux`, with its own cache key (`toolchain-android-...`, the same four scripts) that this job saves |
| `tools/fetch_toolchain.sh` | with `SKIP_SDL3_LINUX=1 SKIP_SDL3_MINGW=1 SKIP_VALIDATION_LAYER=1` |
| `tools/fetch_android.sh` | NDK, platform, build-tools and SDL3 for arm64, in the runner's preinstalled SDK |
| `tools/check_no_rom.sh` | the IP scan |
| `./gradlew --no-daemon assembleDebug -PicoLabel=ci` | the debug APK |
| `tools/check_android_flags.sh` | the game's semantics options reach the NDK clang for every `ico2/` and `port/` source; no game unit writes an object it declares const (`tools/check_const_writes.py`: clang deletes such stores where gcc keeps them; the `const_write_audit` test runs it on native clang builds); no game or `port/math` object holds a fused multiply-add; no object stores onto its stack protector's guard (`tools/check_stack_guard.py`: only the Android build has `-fstack-protector-strong`, so a write past a local array ends the run on a phone alone) |
| APK checks | `lib/arm64-v8a/libmain.so`, `libSDL3.so`, `assets/VERSION.txt` and `assets/NOTICES.txt` are in the APK; `assets/state_legacy/index.txt` is there with every release table `port/state_legacy/index.txt` lists and no release candidate's (the earlier releases' legacy tables, `port/state_legacy/README.md`; a release candidate's table goes only into an APK whose label ends in `-rcN`); `libSDL3.so` and exactly three libadrenotools hook libraries (`libmain_hook.so`, `libhook_impl.so`, `libfile_redirect_hook.so`) are there; every `LOAD` segment of every library has alignment `0x4000` (`llvm-readelf -lW`); `zipalign -c -P 16 -v 4`; `aapt2 dump badging` shows `minSdkVersion:'26'` and `targetSdkVersion:'35'`; the manifest (`aapt2 dump xmltree`) has `resizeableActivity` true, a theme, `extractNativeLibs` true and a `configChanges` list that includes `density`; `libmain.so` exports `SDL_main` (`llvm-nm -D`); `strings libmain.so` finds no `DXBC` |
| artifact `ico-pc-android-debug` | the APK, the unstripped `libmain.so` and `ico_pc.map`, kept 14 days |

Run the same steps locally before pushing.

`.github/workflows/pages.yml` publishes the download page,
<https://nathanialf.github.io/ico-pc/>, on every push to main that touches
`site/` and by hand (`workflow_dispatch`). The page is one static file,
`site/index.html`, with no build step: in the visitor's browser it reads the
releases list from GitHub's API (unauthenticated, kept ten minutes in the
tab), picks the file for the visitor's device and shows the chosen version's
release notes, so a new release needs no change to the page. The job uploads
`site/` with `actions/upload-pages-artifact` and deploys it with
`actions/deploy-pages` (permissions `pages: write` and `id-token: write`, the
`github-pages` environment, one deployment at a time). It only works once
the repository's Pages source is set to GitHub Actions (Settings > Pages >
Build and deployment > Source: **GitHub Actions**), a one-time setting.

A push to a branch named `ci/...` starts the whole `ci` run on that branch, as a push to `main`
does: a change is proved on these runners before `main` moves. `main`'s own run is still the one a
release waits for.

`.github/workflows/repeat-tests.yml` repeats a named set of tests on the same runners, for a test
whose outcome may depend on a runner's scheduling. It starts on a push to a branch named
`repeat/<name>` (`ci.yml` runs on main and on pull requests only, so such a push starts nothing
else; no pull request is opened for it) and by hand (`workflow_dispatch`, inputs `tests`, a regex
of ctest names, and `count`, 20 by default); a pushed branch may carry a file `repeat-tests.txt`
at its root with the lines `tests=<regex>` and `count=<n>`, else the workflow's defaults are used
(the tests that failed on a runner's timing). One job matrix, `repeat`: the `linux-x64` headless
build and the `linux-x64` window build on `ubuntu-24.04` and `linux-arm64` on `ubuntu-24.04-arm`,
with `ci.yml`'s host packages, presets, arguments and read-only caches; a name the regex matches
that a configuration does not have is left out there (the window build runs `start_music_host`,
which only a window build has). Each configuration's runs are spread over six jobs side by side
(one for the window build), each a plain job (every test `ceil(count / 6)` times in a row with
`ctest --repeat until-fail`, one test at a time) or a loaded one (the same beside four busy loops
started and stopped in the step, five runs over the six jobs), so a job stays inside its 45
minutes. A job builds only the programs its tests run, read from `ctest --show-only=json-v1` (the
whole `tests` target when a test's command is not a built program or it needs a fixture's set-up).
No secrets, no disc, `contents: read`, nothing saved or attached: the result is the run's colour
and its logs.

## Packages

`tools/package_win.sh <label>` and `tools/package_linux.sh <label>` build the packages for HEAD in a
clean worktree (`dist/ico-pc-<label>-win.zip`, `dist/ico-pc-<label>-linux.tar.gz`, and the
AppImage below). Neither contains
game data; both carry the README, the player guides, the licence files and the save importer
(`x64/tools/mc_import.exe` with its `SDL3.dll` and a short `README.txt`; the Windows zips also
`x64/tools/ico_icon_stamp.exe`, below), and a make-portable script
(`x64/make_portable.cmd` in the zip, `make_portable.sh` in the tar; the sources are
`tools/portable/`). Each script also writes a second archive from the same stage, the portable
download: `dist/ico-pc-<label>-win-portable.zip` and `dist/ico-pc-<label>-linux-portable.tar.gz`. It
differs in three ways: its `ico-pc.ini` has `portable=1` on (the game makes `userdata` beside the
program at the first start), the README has a paragraph saying so, and it has no make-portable
script. Both scripts check each archive's entries afterwards, and
`tools/test/package_textures_test.sh` (ctest `package_textures`) covers the helpers. The archives
hold no developer programs: no `rhi_d3d12_test`, `rd_replay_tool` or `compare_backends`
(developer programs in a download make browsers and Windows flag it; the scripts assert their
absence). The link map ships beside the program in both archives (`x64/ico_pc_x64.map`,
`ico_pc.map`; the scripts assert it is there): a crash or watchdog report names its functions from
it on the player's machine ([PLATFORM.md](port/PLATFORM_DIAGNOSTICS.md#the-symbol-lines)). It stays in
`dist/stage` too, and `tools/package_win.sh` builds only `ico_pc`, `mc_import` and `ico_icon_stamp`. The
Windows program carries version information (company, product, file version `x.y.z.N`: N is the
release candidate's number for a label `vX.Y.Z-rcN`, 0 for `vX.Y.Z`; `ico_version_from_label` in
`cmake/IcoVersion.cmake`), from `-DICO_VERSION_LABEL=<label>` which `package_win.sh` passes
(`port/platform/win/ico_pc.rc`; a build without the label has an all-zero version). It has no icon
and no signature as built: the game's icon is made from the player's disc at run time
(`docs/port/APP_ICON.md`) and set on the window, so there is nothing to put in a resource at build
time. The exe's own icon comes later, on the player's machine: `x64/tools/ico_icon_stamp.exe`
(`tools/ico_icon_stamp.c`, CMake target `ico_icon_stamp`, built on Windows only: C on the Windows
API, a program with no window, no SDL3.dll and no mingw runtime DLL, which `package_win.sh` checks
in its imports) is started by the game as it exits and writes the captured `.ico` into the exe's
icon resources ([APP_ICON.md](port/APP_ICON.md#the-exes-icon)). The package's exe is the unstamped
one; `check_rc_text.py` reads it at package time, before any stamp. `ico_pc.manifest` has no `dpiAwareness`: SDL3 sets the process's DPI awareness
itself when the window system starts. `tools/package_linux.sh` packages for the host's architecture:
on an arm64 host it builds `linux-arm64` into `dist/ico-pc-<label>-linux-arm64.tar.gz` (stage
`dist/stage/linux-arm64/`, log `build-host/pkg-linux-arm64-<label>.log`) and the portable
`dist/ico-pc-<label>-linux-arm64-portable.tar.gz`, the same contents with the aarch64 program and
SDL3. On either architecture `NOTICES.txt` carries the notices of the Wayland protocol files SDL3
is built with, and the script fails when `libSDL3.so.0` lacks the X11 or the Wayland backend or
needs a library besides `libc` and `libm`. On
either architecture it fails when a shipped ELF is above the system floor (next section).

### The Linux packages' system floor

The Linux packages load on **glibc 2.35 or newer**: Ubuntu 22.04 (2.35), Debian 12 (2.36), Fedora
36, and everything after them, ChromeOS's Linux environment on Debian 12 included
([port/BACKENDS.md](port/BACKENDS.md#chromeos)). They need no libstdc++ of the system's (the one
C++ library of the program, FidelityFX, links it statically).

It is a gate, not a habit of the build host. `tools/package_linux.sh` runs
`tools/check_elf_floor.py --glibc 2.35 --glibcxx none` (the floor is the script's `glibc_floor`
line) on the program, `mc_import` and `libSDL3.so.0` as soon as they are built, then on every ELF
file under the stage (found by their first bytes, so a file added later is checked too), on every
ELF inside the unpacked AppImage and on the AppImage's runtime, and fails when one needs a
`GLIBC_` version above the floor or any `GLIBCXX_` or `CXXABI_` version. The script reads the
ELF's version needs itself (no binutils; any architecture) and its line names each version above
the floor with the functions that need it:
`ico_pc: needs glibc 2.38 (floor 2.35), libstdc++ none: ABOVE THE FLOOR: GLIBC_2.38: __isoc23_strtol, fmod`.
The AppImage's runtime is a static program: `needs glibc none`.

A build host newer than the floor (Debian 13 has glibc 2.41, CI's Ubuntu 24.04 2.39) would bind a
few functions to newer versions. The package build alone keeps them down: `tools/package_linux.sh`
configures with `-DICO_PACKAGE_GLIBC_FLOOR=ON`, an option that is `OFF` by default and in every
preset. No other build takes the bindings:

| Build | Bindings |
|---|---|
| `tools/package_linux.sh` (the `linux-x64` preset as a window build, or `linux-arm64`, with the option) | yes: the program, `mc_import` and every library compiled with them; SDL3 from `tools/fetch_deps.sh` always |
| the presets as CI and developers build them: `linux-x64`, `linux-arm64`, `fptrap`, `linux-x64-clang`, `asan`, `linux-x64-asan` | no |
| `win-x64`, `win-x64-clang`, `android-arm64`, the Apple presets; `tools/package_win.sh`, `package_android.sh`, `package_macos.sh`, `package_ios.sh` | no (not glibc; the option is refused off Linux) |

The option is refused together with `ICO_SANITIZE`: the bindings are `.symver` directives, and a
sanitizer's interceptors of `strtol` and the rest do not link against a reference bound to an old
version (gcc 14: `unresolvable R_X86_64_PLT32 relocation against symbol 'strtol'`). The binding
is still tested in every plain Linux build: `glibc_floor_probe` compiles its own small program
with the header asked for explicitly, the package build's flag pair. What the option does,
x86-64 and arm64 alike (the base version is the one difference: `GLIBC_2.2.5` or `GLIBC_2.17`):

| What a newer glibc gives | Since | What the build does | Why nothing changes |
|---|---|---|---|
| `__isoc23_strtol`, `strtoul`, `strtoll`, `strtoull`, `strtoimax`, `strtoumax`, `wcstol`, `wcstoul`, `wcstoll`, `wcstoull` and the `scanf` family: the C23 twins the headers pick with `_GNU_SOURCE` | 2.38 | `port/platform/glibc_floor.h`, force-included into every C and C++ file of a package build (`ICO_PACKAGE_GLIBC_FLOOR`, below) and into SDL's build (`tools/fetch_deps.sh`), binds each reference to the classic function at the version every glibc has (`GLIBC_2.2.5` on x86-64, `GLIBC_2.17` on arm64) with a `.symver` line | The twins differ only in taking a `0b` binary prefix with base 0 or 2 (`%i` in scanf). The port passes base 0 once, for a tests-only environment number, has no `%i`, and SDL parses no binary literal; ctest `glibc_floor_same` runs the bound and unbound forms on the port's kinds of input and compares the output |
| `fmod`, `fmodf`: a second version that sets `errno` without the old error wrapper | 2.38 | the same header | The value is the same (fmod is exact); nothing reads `errno` after them |
| `strlcpy`, `strlcat`, `wcslcpy`, `wcslcat` | 2.38 | SDL's configure is told the system has none (`-DLIBC_HAS_STRLCPY=` and the three others) | SDL uses its own, as on every glibc before 2.38; the port calls none of them |
| `arc4random`, and the C23 `strtol` twins again | 2.36, 2.38 | The build host's own `libstdc++.a` refers to them, and the header cannot reach a library compiled elsewhere: `port/platform/glibc_floor.c`, an object of the program in a package build, defines `arc4random` (from `getrandom`) and `__isoc23_strtol`, `strtoul`, `strtoll`, `strtoull` (the classic functions) with hidden visibility: those references bind in the program, the names are not in its dynamic symbol table, so no library in the process binds to them and glibc's own of the same name are no clash | `arc4random` is wanted under `std::random_device`, which nothing calls; the twins as in the first row. Another host's `libstdc++.a` may refer to something else newer: the gate names it |
| `hypot`, `hypotf`, libgcc's `_dl_find_object` | 2.35 | nothing: at the floor | |
| `__libc_start_main`, `pthread_create`, `dlopen` and the rest of what moved into `libc.so` | 2.34 | nothing | This is why the floor is not lower: a program linked on glibc 2.34 or newer starts through `__libc_start_main@GLIBC_2.34`, and libgcc's unwinder needs 2.35 |

A fortified build (Ubuntu's gcc turns `_FORTIFY_SOURCE` on) takes `__*_chk` forms of the same
functions; the only ones newer than the floor are those of the `strlcpy` family, which neither the
port nor this SDL build calls. The gate decides: it has not been run on an Ubuntu build host yet.

Tests (Linux, under a second each): `elf_floor_selftest` (the gate on ELF images it makes:
at, above and under a floor, numeric order, libstdc++ needs, a static file, a non-ELF),
`glibc_floor_probe` (a program that calls every bound function, compiled with the header:
at or under the floor), `glibc_floor_probe_unbound` (the same program with the header's
lines off must be above it, on a host with glibc 2.38 or newer), `glibc_floor_same` (both print
the same lines); the three probe tests are not registered in a sanitizer build.
`offset_audit_flags` checks that the audits (`tools/offset_audit.py`, `tools/template_audit.py`)
keep a two-argument preprocessor option such as `-include <file>` with its value when they
preprocess a unit again, so they run on a package configuration's compile commands too.

Last, from the same stage, `tools/package_linux.sh` writes the AppImage,
`dist/ico-pc-<label>-linux-x86_64.AppImage` (`-linux-aarch64.AppImage` on arm64), with its
`.sha256` beside it, written by the script on both architectures. The AppDir is `AppRun` (a link to
`usr/bin/ico_pc`), `usr/bin/` with `ico_pc`, `ico_pc.map`, `libSDL3.so.0` and `mc_import`,
`usr/share/doc/ico-pc/` with the README, the guides, `LICENSE`, `NOTICES.txt`, `THIRD_PARTY.md`
and `VERSION.txt`, and `com.defnf.icopc.desktop`, `com.defnf.icopc.svg` and `.DirIcon` (a link to the icon) from
`tools/appimage/`; no `ico-pc.ini`, folder notes or make-portable script, because the program
keeps all of those beside the AppImage file ([PLATFORM.md](port/PLATFORM.md#folders-ico-pcini-and-the-user-folder)).
appimagetool runs unpacked from `tools/toolchain/deps/appimage/<arch>/squashfs-root` with its own
`mksquashfs` and `--runtime-file` pointing at the pinned runtime, so packaging needs no FUSE and
downloads nothing; `SOURCE_DATE_EPOCH` is the commit's time, so the same commit and stage give the
same file. The script then unpacks the result with its own `--appimage-extract` (no FUSE either)
into `build-host/tmp/`, fails unless the file list is exactly the one above, the two links point
where they should and `usr/bin/ico_pc` is the staged program, and runs the `readelf -d` checks on
it as on the archive's. The icon is the Android launcher's placeholder disc
(`android/app/src/main/res/drawable/ic_launcher_foreground.xml`), the same path data. Both tools
are pinned in `tools/fetch_deps.sh` (section 2b; `SKIP_APPIMAGE=1` skips it), to tagged releases
rather than the projects' moving `continuous` ones; when a download does not match its pin, the
fetch fails with "refresh the pin".

The release's arm64 archive is built by CI on GitHub's arm64 runner. `ci.yml` dispatched with
`tag` (by `tools/release_assets.py build`, on the tag: [Packages](#packages)) runs its
`linux-arm64` job alone, without the tests (main's run on the same commit ran them), which runs
`tools/package_linux.sh <tag>`, uploads both archives (normal and portable), the aarch64 AppImage,
their `.sha256` files and the packaging log as the artifact `ico-pc-<tag>-linux-arm64` (kept 30
days), and attaches the six files to the release's draft (`tools/release_assets.py attach`, as the
Apple workflow does). Pushes to main, pull requests and pushed tags never package. Dispatched on a
branch instead of the tag, it builds the branch labelled with the tag after checking that the
branch differs from the tag only under the tests, `docs/` and `.github/` (the game's sources are
the tag's; `VERSION.txt` names the branch's commit). To fetch the artifact (it keeps the `dist/`
and `build-host/` folders):

```sh
gh run list --workflow ci.yml --event workflow_dispatch --branch <tag> --limit 1   # the run id
gh run download <run-id> -n ico-pc-<tag>-linux-arm64 -D build-host/tmp/ci-arm64
mv build-host/tmp/ci-arm64/dist/ico-pc-<tag>-linux-arm64*.tar.gz* build-host/tmp/ci-arm64/dist/ico-pc-<tag>-linux-aarch64.AppImage* dist/
(cd dist && sha256sum -c ico-pc-<tag>-linux-arm64.tar.gz.sha256 ico-pc-<tag>-linux-arm64-portable.tar.gz.sha256 ico-pc-<tag>-linux-aarch64.AppImage.sha256)
tar -xzOf dist/ico-pc-<tag>-linux-arm64.tar.gz ico-pc-<tag>/VERSION.txt  # the tag's commit
```

Before the draft is published the archive can be tried on an arm64
handheld (from the run's artifact): first start from a disc image, play, sound, gamepad, quit. Its `ico_pc.map` symbolizes aarch64 crash addresses with a
symbolizer that reads aarch64, such as llvm-mingw's `llvm-symbolizer` or
`llvm-addr2line` on the x86-64 host.
The three package scripts share `tools/package_common_lib.sh` (the label
check, the log, `fail` and `run`, and the clean worktree with the
`ICO_PKG_FILES` overlay); the guides and the package's `ico-pc.ini` (its
text is `pkg_write_ini`) come from `tools/package_docs_lib.sh`, and the
folder notes and the archive checks from `tools/package_textures_lib.sh`.

The documents: `README.md` is the players' front page, and the player
guides it links are `docs/FAQ.md`, `CONTROLS.md`, `OPTIONS.md`,
`TEXTURE_PACKS.md`, `MODEL_PACKS.md`, `RESHADE.md`, `ANDROID.md`,
`PORTABLE_MODE.md` and `TROUBLESHOOTING.md`. They link each other with
relative links, so they read the same on GitHub and in a package. Both
package scripts copy them unchanged into a `docs/` folder at the package
root, beside `README.md` (the list is `pkg_player_docs` in
`tools/package_docs_lib.sh`; a new guide goes there too, and the scripts
fail when one is missing from the archive). `BUILDING.md`, `LEGAL.md`,
`THIRD_PARTY.md` and `docs/port/` are for developers and are linked from the README by their
GitHub address; only the Linux package carries `THIRD_PARTY.md`, at its
root. The APK carries no documents besides `assets/VERSION.txt` and
`assets/NOTICES.txt`: Android players read the guides on GitHub. Release
notes are drafted in `docs/RELEASE_NOTES_<tag>.md`.

`tools/package_android.sh <label>` does the same for Android
(`dist/ico-pc-<label>-android.apk`, log `build-host/pkg-android-<label>.log`):
`tools/fetch_android.sh`, `assembleRelease -PicoLabel=<label>`,
`zipalign -P 16 -f 4`, then `apksigner sign` (v2 and v3) and
`apksigner verify --print-certs` (the certificate digests go in the log and on
screen) and `zipalign -c -P 16 -v 4`. Before the alignment it adds
`assets/libmain.syms.gz` to the APK, stored: `llvm-nm -n --defined-only` of the unstripped
`libmain.so`, its code symbols (`T`, `t`, `W`, `w`), gzip-compressed, from which a crash or
watchdog report names its functions on the phone
([PLATFORM.md](port/PLATFORM_DIAGNOSTICS.md#the-symbol-lines)), then its data symbols with their
sizes (a local whose name is not unique with its source file in a fifth column, from
`llvm-readelf -s`'s FILE entries) and its allocated sections from `llvm-readelf -S`
(`section <address> <size> <flags> <name>`; the package fails without the `.text` and `.rodata`
lines) and the compiler's private `.data.rel.ro` objects from `ico_pc.map`
(`tools/android_syms_lines.py relro`), which the save states' table reads; the package fails when
two writable data symbols share a name (`tools/android_syms_lines.py check`: a save state could not
tell them apart)
([SAVE_STATE_VERSIONS.md](port/SAVE_STATE_VERSIONS.md#across-versions)); the signed APK is checked to hold it stored.
Before the APK takes the table, `tools/state_carry_check.py` judges the library with it and the
package fails unless every initialised pointer of the game's data is one a save state can name
([PLATFORM.md](port/PLATFORM.md#the-carry-over-guard); `package_win.sh` runs it on the staged
program and map, `package_linux.sh` logs it). The unstripped `libmain.so`, `ico_pc.map`,
`libmain.syms.gz`, `VERSION.txt` and the guard's report `carry.txt` are left in
`dist/stage/android/`.

The signing key is never in the repository. The script reads it from
`android-keystores/` next to the repository folder (`../android-keystores/`
from the root): the upload keystore (a `.jks` file, key alias `upload`) and
`readme.txt` beside it, whose first line starting with `password` (as
`password: <value>`) holds the password; without such a line the first
non-empty line is used. The script stops at once when either file is
missing. The password goes to `apksigner` through the environment and is
never printed or logged, and the keystore is never copied. `tools/check_no_rom.sh`
fails on a tracked key file or keystore password. To turn a crash offset from
a release build into a function name, run
`llvm-symbolizer --obj=dist/stage/android/libmain.so <offset>` (from the NDK's
`toolchains/llvm/prebuilt/linux-x86_64/bin/`) with the stage folder of the same
build.

Before publishing, scan each desktop archive on [VirusTotal](https://www.virustotal.com/)
and read the result. The game is unsigned, so a few engines may flag it
anyway; for a flag from Microsoft Defender or Chrome's Safe Browsing, send
the file to the false-positive forms: Microsoft
(https://www.microsoft.com/en-us/wdsi/filesubmission) and Google
(https://safebrowsing.google.com/safebrowsing/report_error/). The release
notes may link the VirusTotal results (the FAQ tells players they can check
there).

A release carries sixteen files, listed in one place, `tools/release_assets.txt`, each with the
group that attaches it: `local`, seven made on the maintainer's host and given to
`gh release create` (the Windows and Linux x86-64 archives each with its portable twin, the x86-64
AppImage and its `.sha256`, the APK); `arm64`, six from `ci.yml`'s `linux-arm64` job (above: the
arm64 archives, the aarch64 AppImage, each with its `.sha256`); `apple`, three from the Apple
packages workflow (the IPA and the macOS zip and dmg, [Continuous
integration](#continuous-integration)).

A release is never visible before all sixteen are on it. It is made as a draft, which only those
with push access see (the API lists drafts to them alone, [REST
releases](https://docs.github.com/en/rest/releases/releases#list-releases); the download page reads
the public list and skips drafts besides), the two workflows build their files onto the draft,
and it is published last. The workflows are dispatched, not started by a release event: a draft's
`created` event starts no workflow, and `published` would come only after the release is visible
([Events that trigger
workflows](https://docs.github.com/en/actions/reference/workflows-and-actions/events-that-trigger-workflows#release)).
A dispatch names the tag as its ref, so the workflow file and the code are the tag's, and GitHub
answers it with the run's id ([REST: create a workflow dispatch
event](https://docs.github.com/en/rest/actions/workflows#create-a-workflow-dispatch-event)), which
the script follows. The release is made only once main's run is green with its two Apple jobs among
the green ones (the `apple` matrix, `macos` and `ios`): they build and package what the release's
Apple run will, so an Apple compile error is seen before the tag. In order:

```sh
git tag -a <tag> <commit> -m <tag> && git push origin <tag>
gh release create <tag> --draft --verify-tag --title <tag> --notes-file docs/RELEASE_NOTES_<tag>.md \
  $(python3 -I tools/release_assets.py list <tag> --group local | sed 's|^|dist/|')
python3 -I tools/release_assets.py build <tag>          # ci.yml and ios.yml onto the draft
python3 -I tools/release_assets.py check <tag> --draft  # all sixteen, uploaded, not empty
python3 -I tools/release_assets.py publish <tag>        # the check again, then --draft=false
```

`build` dispatches `ci.yml` (the arm64 files) and `ios.yml` (the Apple files) on the tag with
`tag=<tag>`, looks at both runs and the draft every minute, and dispatches a workflow again when
its run ended without its files, at most twice (runner weather; `ios.yml`'s own second build
covers a single lost macOS runner inside one run). A group is done when its files are on the draft
and its run has ended. It exits 1 after 180 minutes or when a group is still missing files after
its third run, naming each missing file and each run's address. Nothing is published then: the
draft stays hidden and the maintainer decides (run `build` again later, which dispatches only what
is missing and follows a run still going; or look at the runs). `publish` publishes
(`gh release edit <tag> --draft=false`; the release becomes the latest, GitHub's default for a
newly published release) only when the git tag is on GitHub, the draft holds all sixteen files
uploaded and not empty, and no dispatched `ci.yml` or `ios.yml` run on the tag is still going
(it could replace a file after publication); then it checks the published release again.
`release_assets.py check <tag> [--group G] [--draft]` is the one look, without waiting.

The rehearsal proves the draft path on GitHub's runners without a release: a throwaway draft
(by default the tag `REHEARSAL_TAG` of `tools/release_assets.py`, an all-zero version; it must be no
git tag and no published release) aimed at main, both
workflows dispatched on main with `rehearse` (the Apple first builds stop on purpose so the second
builds run; `ci.yml` builds main as it is), their nine files attached to that draft, the draft
checked and deleted. It never publishes. The workflows must be on main to be dispatched:

```sh
python3 -I tools/release_assets.py rehearse            # --ref <branch>, --keep to inspect the draft
```

## Release candidate tools

A release candidate (a label ending in `-rcN`) carries tooling a release never does. Today that is
three things, all on Android alone:

- Settings > Main > **Share a bug report**, directly below Save a picture for a bug report, which
  opens the system's share menu with `logs/ico-pc.log`, `logs/ico-pc-previous.log`, every
  `dumps/*.zip` written or changed since the run began (the newest four, oldest first; the newest
  zip of any run when this one has none), the newest `dumps/*-present.png` and the newest
  `logs/report-*.zip`, each when it is there (`port/platform/share_report.c`
  `ico_share_report_collect_run`; a phone's files folder cannot be reached without a computer).
- **The opening's frames, saved by themselves.** The game's opening (stage 1 with the disc's scene
  layout in front, menu screen 55 on the European disc) plays for about 80 s before the title and
  cannot be paused, so no picture can be asked for there. The rc build takes the bug-report
  picture's dump itself at up to three moments a run, read from the glow's light plan of each
  replay: the first LAMPS picture after 60 in a row, the first WHOLE picture after 20 in a row (the
  sun's fans), and the first DARK picture after 60 in a row counted from the first dump
  (`port/platform/capture_trigger.c` decides, `window_capture.c` takes it; the lines and the cost
  are in [ANDROID_DIAGNOSTICS.md](port/ANDROID_DIAGNOSTICS.md#the-openings-frames-in-a-release-candidate)).
  Share a bug report then sends all of them.
- **The bench** (off unless the build's `WINDOW_BENCH_DEFAULT` is 1, a variant's define): four
  frames of the opening and a paused picture kept and drawn again and again at the title or the
  pause with parts of them left out, to rank what each part of a picture costs on the phone
  (`port/platform/window_bench.c`, `bench_plan.c`, `port/render/rd_bench_run.c`,
  `port/render/rd_bench.c`; the lines, the variants and the time in
  [ANDROID_DIAGNOSTICS.md](port/ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate)). Share a
  bug report sends its `logs/bench-*.csv`.
- **The remote**: a build host drives the game over adb with command files in the app's own
  folder and reads a status file, the bench's manifest and the system log's `IcoRemote` lines
  (`port/platform/window_remote.c`, `remote_cmd.c`, `remote_status.c`,
  `port/render/rd_rc_paths.c`; `tools/phone_run.py` is the host's side;
  [ANDROID_REMOTE.md](port/ANDROID_REMOTE.md)). No component of the app is exported for it. The
  remote's held frames (`port/platform/window_held.c`, `bench_held.c`) keep named moments and each
  stage's slowest picture for the bench ([held frames](port/ANDROID_REMOTE.md#held-frames)).

The gate is mechanical at every step:

- The switch is CMake's `ICO_RC_TOOLS` (default `OFF`) and Gradle's `icoRcTools` (default `false`;
  it passes `-DICO_RC_TOOLS` to the native build, sets `BuildConfig.RC_TOOLS` and enables the
  report `FileProvider` in `AndroidManifest.xml` through the `icoRcTools` manifest placeholder; the
  provider entry is always in the manifest but disabled, so the system never starts it).
- Every package script takes it from `tools/check_rc_text.py --cmake-flag <label>` (or
  `--gradle-flag`), which gives `ON` for a label matching `-rc[0-9]+$` and `OFF` for every other
  label, and passes it explicitly every time, so a reused build folder keeps no `ON`.
  `tools/package_android.sh` refuses an `ICO_GRADLE_ARGS` that names `icoRcTools`. CMake (with
  `ICO_LINK_EXE`) and Gradle refuse the switch with a non-empty label that is not an rc's.
- After the build, each script runs `tools/check_rc_text.py --label <label>` on what it built (the
  Linux and Windows program, the unsigned APK with every entry inflated, the macOS and iOS
  executables): for a release label the row's English text, "Share a bug report", must be absent
  (UTF-8 and UTF-16), and so must the bench's line marks `window: bench: ` and `bench: frame `
  and the remote's `window: remote: ` and `IcoRemote`;
  for an rc label the row's text must be present; for either, the native draw's start line
  (`native draw: on: the build's default, on in a release`) must be present, as the native draw
  is on by default in every build; the script fails otherwise. CI's debug APK is
  checked the same way with the label `ci`.
- In the sources, the row, its strings in all seven tables, the host's handler and the JNI call are
  inside `#if ICO_RC_TOOLS` (`port/ui/settings.h` and `strings.h` default it to 0);
  `ui_settings_set_share_report_handler` exists in every build and keeps nothing at 0. The
  opening's capture is all inside `#if ICO_RC_TOOLS && defined(__ANDROID__)` (`window_capture.c`
  and `.h`, and each of its calls in `window_host.c`), and `CMakeLists.txt` adds
  `window_capture.c` and `capture_trigger.c` to the program inside `if(ICO_RC_TOOLS AND ANDROID)`
  alone; its start line holds the row's text, so the binary check covers it too. The bench the
  same: `window_bench.c` and `.h` and its calls in `window_host.c` inside that `#if`,
  `window_bench.c`, `bench_plan.c` and `rd_bench_run.c` added inside that `if()` (`rd_bench.c` is in
  the renderer's library, which a release program links only for what it calls: nothing of it).
- ctests: `rc_tools_gate` (the checker's own cases, and the scripts, `CMakeLists.txt`,
  `build.gradle` and the manifest using it), `rc_tools_binary` (this build's `ico_pc` holds the text
  exactly when `ICO_RC_TOOLS` is on, and in a release none of the bench rows' or the rc defaults'
  words; Android and cross builds included), `settings_extra` (`testShareReport`: at 0 the Main page has
  its sixteen rows and no string is the row's text), `share_report` (the files picked) and
  `capture_trigger` (the capture's moments), `bench_plan`, `rd_bench` and `rd_bench_ab` (the
  bench), `bench_held` (the held frames); `rc_tools_gate` also scans the capture's and the bench's sources and CMake lines for
  anything outside the rc conditions.

The other settings tests pin the Main page's sixteen rows of the default build; ctest is run on a
build with `ICO_RC_TOOLS` off.

One variant of an Android candidate has a switch of its own: issue 179's test build
(`ICO_PKG_VARIANT=diag179 tools/package_android.sh <label>-rcN`, Gradle `-PicoDiag179=true`, CMake
`ICO_DIAG179`, refused without `ICO_RC_TOOLS` on Android) writes
`dist/ico-pc-<label>-rcN-android-diag179.apk` with its symbols under
`dist/stage/android-diag179`; `check_rc_text.py --diag present` checks it holds the test build's
marks and `--diag absent` that every other package holds none; `ICO_PKG_VARIANT=diag179-dry`
(`-PicoDiag179Dry=true`, CMake `ICO_DIAG179_DRYLOSS`) is the owner's dry run of it,
`dist/ico-pc-<label>-rcN-android-diag179-dry.apk`, with its loss steps (`--dry present`; every
other package `--dry absent`)
([ANDROID_DIAGNOSTICS_TEST_BUILD.md](port/ANDROID_DIAGNOSTICS_TEST_BUILD.md#the-test-build-for-one-report)). Android
installs an update only with a versionCode at least the installed one's (the commit count), so
the test build's count and commit are kept in `build-host/diag179-installed-base.txt`, and every
later Android package refuses to build from a commit that does not descend from it (an update over
the test build then installs). A package the reporter will not install over it (a hotfix off
another line) goes through with `ICO_DIAG179_DESCENT_OK="<the reason>"`, said in the package's
log; the mark is removed once the reporter is on a release. The test build is packaged from a
commit the release line will contain.

## Appendix, maintainers: the base ELF

What stays in the tree besides the host build, and why:

| kept | for |
| --- | --- |
| `sce/`, `ico2/vusrc/` | the game includes `sce/`'s headers under the SDK names; the [VU1](port/ARCHITECTURE.md#terms) sources are the shaders' reference. Only `sce/libsndn2/sound.c` is in a host target (`ico_sndn2`) |
| `config/link_order.<slug>.txt`, `config/data_*.pal.txt`, `config/link.pal.ld` | the source list `gen_sources.py` reads, the data members' schema, and the retail link script as a record of the PS2 layout. Nothing links with them |
| `config/symbol_addrs.pal*.txt`, `config/struct_classes.txt`, `config/tables_manifest.txt` | the generators' inputs (`tools/gen_data_desc.py`, `tools/gen_data_c.py`, `tools/gen_layout_asserts.py`) |
| `config/ico.pal.yaml` | the PS2 build's splat layout, a record; nothing reads it (its first line) |
| `tools/extract_elf.sh`, `tools/extract_elf.py` | the maintainer step below |

Nothing here compiles for the PS2, links a PS2 ELF or assembles the VU1
programs; the decompilation keeps that build.

The loader's reference test and `gen_data_desc.py --manifest` read the boot
ELF from `baserom/pal/baseelf.elf`, which `tools/extract_elf.sh` writes from
`baserom/Ico_PAL.iso` (the disc's `SCES_507.60`, SHA-1
`da3644c54c26fe760f3b6a591a5fc2eab396ed2b`, checked against
`config/sha1sums.<slug>.txt`; it needs pycdlib, from `tools/requirements.txt`, and no MIPS tools).
Nothing under `baserom/` is committed ([`LEGAL.md`](LEGAL.md)). Without it
those two tests are not built, and CI never has it.
