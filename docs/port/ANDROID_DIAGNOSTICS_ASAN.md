# Android diagnostics: the AddressSanitizer build

## The AddressSanitizer build

A release candidate's variant for the test phone (issue 247: a crash on Windows with no report
right after a door's stage change, with no defect found by reading the code). It builds the whole
native library, the game's code (`ico2/`) and the port alike, with AddressSanitizer, so a
memory error on any path the phone plays stops the game with a report naming the access and
its stack. It is never a release's: it is debuggable and carries a wrap script and the sanitizer's
runtime.

**Building it.** `ICO_PKG_VARIANT=asan tools/package_android.sh <label>-rc<N>` (an rc label
alone; refused otherwise). Gradle gets `-PicoAsan=true` (`android/app/build.gradle`, refused
without `-PicoRcTools=true` or with `-PicoDiag179=true`), which:

- passes `-DICO_SANITIZE=address` to CMake: `-fsanitize=address -fno-omit-frame-pointer` on
  every target of the build (`cmake/IcoFlags.cmake`), plus `-fsanitize-recover=address` on
  Android so a report can let the game run on when asked (below). libadrenotools' folder is
  added without the sanitizer's options (`CMakeLists.txt`): its hook libraries are loaded into a
  linker namespace of their own when the player's own driver is chosen, where the sanitizer's
  runtime is not. CMake refuses `ICO_SANITIZE` on Android without `ICO_RC_TOOLS`;
- makes the app debuggable (`buildTypes.release.debuggable`): Android runs an app's
  `lib/<abi>/wrap.sh` only in a debuggable app ([Wrap shell script](https://developer.android.com/ndk/guides/wrap-script));
- copies the NDK's own `libclang_rt.asan-aarch64-android.so` (the clang that compiled the
  library) into the APK's `lib/arm64-v8a/` and adds
  `android/app/src/asan/resources/lib/arm64-v8a/wrap.sh`
  ([Address Sanitizer, Run](https://developer.android.com/ndk/guides/asan)); the
  libraries are unpacked at install already (`useLegacyPackaging`);
- names the version `<label>-asan`.

CMake also defines `ICO_HEAP_ASAN` for the game's allocator in this build
(`port/platform/CMakeLists.txt`, `ico2/fumi/ios/memory.c`), and the wrap script sets
`ICO_HEAP_ASAN_FREE=1`: the game's own blocks are marked for the sanitizer (the table below).

The package is `dist/ico-pc-<label>-android-asan.apk`, its unstripped library under
`dist/stage/android-asan/libmain.so`. The script checks the unsigned APK with
`tools/check_rc_text.py --asan present`; every other package is checked with `--asan absent` (an
instrumented library's `__asan_init`, the runtime's name, an entry named `wrap.sh` or the runtime),
so neither a release nor an ordinary rc can carry it. A release's own checks refuse it twice more:
its rc tooling fails `--label` for a release label, and its file name is not one of
`tools/release_assets.txt`. Save states are off in a sanitizer build (`port/game/state_host.c`),
so the package does not run the save states' gates (the carry-over guard, the layout and legacy
gates): the sanitizer's padding around each global moves the game's data, which they judge.

**The wrap script.** It preloads the runtime (`LD_PRELOAD`), sets `ICO_HEAP_ASAN_FREE=1` for
the game's allocator (the app's process inherits the script's environment, so `getenv` reads it)
and sets `ASAN_OPTIONS`:
`log_to_syslog=false`, `allow_user_segv_handler=1`, `detect_stack_use_after_return=0`,
`abort_on_error=1`, `detect_leaks=0` (leak checking is not supported on Android), `log_path`
into `files/asan/asan` in the app's own data folder (`/data/data/com.defnf.icopc`; the report is
`asan.<pid>`), and `include_if_exists=files/asan/options.txt`, a file of more options one a line
(`halt_on_error=0` lets the game run on after a report).

**Installing it over a release and back.** The same package name and signing as the release.
Its version code is the commit count like every package, so it installs over any release or rc
its commit contains (`adb install -r`, the data kept). Back to a release: a release built later
has a higher count and installs over it with `adb install -r`; one with a lower count needs
`adb install -r -d`, which Android allows because the installed app is debuggable
(`PackageManagerServiceUtils.isDowngradePermitted`, Android 13: a downgrade is allowed on a
user build when the installed version is debuggable). No uninstall either way.

**What was checked against the port's own machinery.**

| Part | With the sanitizer |
| --- | --- |
| the game threads' fibers (minicoro) | minicoro tells the sanitizer each stack switch (`__sanitizer_start_switch_fiber` / `__sanitizer_finish_switch_fiber`, `port/third_party/minicoro/minicoro.h`), and `fiber.c` clears a released slot's poison; with `detect_stack_use_after_return=0` a use of a returned frame's local is not caught (the fake stacks it needs are off) |
| the fibers' stacks | 1 MB each in this build (256 KB in every other, `fiber.h` `ICO_FIBER_STACK_SIZE`): the sanitizer's zones around locals make frames larger. A frame that would overflow 256 KB but fits 1 MB is not seen here |
| the arena (0x3C00000000) and the fiber pool (0x3C10000000) | the runtime's arm64 shadow is at a fixed offset (`asan_mapping.h`, `0x1000000000`): with a 39-bit address space the application's high memory is `0x2000000000` to `0x7fffffffff`, so both pins are ordinary memory; with a wider address space the shadow covers them, and the arena and the pool are reserved without replacing a mapping (`vm_reserve.c`, `MAP_FIXED_NOREPLACE`), so they go elsewhere with their one log line each (save states, which use the pins, are off). The runtime's 128 GB allocator space is placed at start-up wherever it fits; the same rule applies |
| the game's heap inside the arena | marked: `iosMalloc`'s blocks are carved out of the arena (`ico2/fumi/ios/memory.c`), which the sanitizer sees as one block, so the allocator itself poisons each block's header, the bytes between a block's asked size and its rounded end, and every free area's header (`ICO_HEAP_ASAN`); with `ICO_HEAP_ASAN_FREE=1` (the wrap script's) a free area's body too, so a read or write of a released block is a report (`use-after-poison`). The allocator keeps no stack of who allocated or released a block: a report names the access alone. A released block handed out again is not told from its new owner's. After each report whose address is in the arena the game's log gets a `heap:` line saying what the address is to the allocator (`arena.c` `ico_heap_asan_describe`: in a block's header, past the size a block's caller asked for with the allocating file and line, or in a free area), and `seki/src/Packet.c` notes each line list's end mark the same way (`heap: line list end mark:`; the game writes the mark at twice the list's length, outside its block, and the sanitizer reports only the first such write of a run) |
| the save states' start-up copy | `state_host.c` copies the game's data at start for the save states of other builds; a sanitizer build skips the copy (it would read the poison between the game's globals, and save states are off there) |
| the crash handlers | `allow_user_segv_handler=1` keeps the port's SIGSEGV handler (`diag_host.c` `install_handlers`): a wild access writes the port's crash report as in a release. A sanitizer report is written to its own file, then `abort_on_error=1` raises SIGABRT, which the port's handler reports in the game's log too. The report's stack scans read the crashed thread's frames whole, poison between locals included, through a copy the sanitizer does not check (`diag_libs.c` `ico_diag_raw_copy`) |
| the stack protector | unchanged: the canary is read through the thread pointer, which a fiber switch does not move; its relocation is a save state's (off) |
| UBSan | not built: the game's code holds many shifts and signed sums the checks would report on every frame, and each report would stop the run |
| C++ exceptions | the library links `c++_static`, with which the sanitizer cannot unwind a thrown exception ([NDK issue 988](https://github.com/android-ndk/ndk/issues/988)); neither libadrenotools' source nor the port's C++ holds a `throw` |

**The check before a run.** The remote's `asan-check heap`
([ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-commands)) writes one byte past a 16-byte block; the
build passes when the report names a `heap-buffer-overflow` in `asan_check_heap`. Another build
refuses the command. `asan-check arena` checks the game's own blocks: a 24-byte block from the
game's allocator read one byte past its end, then read after its release; the build passes when
the report names a `use-after-poison` in `asan_check_arena` (two reports with
`halt_on_error=0`: the second is the released block's).

**The stage-change sweep.** `tools/phone_asan_sweep.py` drives the phone: one start per graphics
API, disc and pair, the game started in stage S and taken through the door to stage T with the
`[dev]` keys `start_stage`, `switch_to` and `switch_at` (`ico2/common/src/main.c`
`ico_dev_switch_stage`), a fresh process per pair so each report belongs to one change. The
phone's `config.toml` is saved first and put back at the end; each start reads a copy with
`[game] disc`, `[video] backend`, `[audio] enabled` and the `[dev]` keys set. The verdicts:
`clean`, `ASAN <kind>` with the report's first frames, `crashed, no ASan report`, `did not
reach stage T`, `timeout`. With `--symbols`, a report at a known site is counted on its run's
line (`known sites: K`) and neither ends the run nor makes its verdict. The known sites are
reads the game has always made one row before a table, reported as a `global-buffer-overflow`
READ and told by the first `libmain.so` frame's function: `bga_DispLightning` and
`bga_DispLightning_ntsc` (`objLayout[-1]` for an object whose label is -1),
`getNearestPosition` (`pts[i - 1]` with `i` 0, also inside `sceVu0SubVector` called from it)
and `prim_DispMesh3D` (`tex_GetTexExtData(-1)`). Through the allocator's marking the same kind
of read is a `use-after-poison` READ of a block's header or of the bytes after a block, known at
`CopyBlendMotionDataSource` (`skel[-1].parent`, the block's own header), `reg_setShape` (the
strip walk's look at the record after the list), `reg_dispMObj` (`parts[i]` for a chain's nodes
past its one part; the value is not used), `soundBDDataSet` through `sceSifSetDma` (a sound
bank's size rounded up to 64 for its copy), `_SgTableEnvAdd` (the sound library's table lookup)
and `pac_makePacket` (the read that goes with a line list's end mark). The end mark itself is a
write outside the list's block: the build's log places each one, and one that lands in a live
block makes the run's verdict (`END MARK in a live block`). `--known KIND:FUNCTION,...` adds sites for one
sweep; `--run-on` (with `--keep-going`) lets a run go on after a report and names every
distinct site on its line. A sanitizer report on the phone names frames as
`(.../libmain.so+0x<offset>)`; `--symbols dist/stage/android-asan/libmain.so` names them with
the NDK's `llvm-symbolizer` (the NDK `tools/toolchain/android.env` names), by hand:

```sh
$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-symbolizer \
    --obj=dist/stage/android-asan/libmain.so 0x<offset>
```
