# Platform layer

The host side of the [EE](ARCHITECTURE.md#terms): the program's entry point on each operating
system, the game's threads as [fibers](ARCHITECTURE.md#terms) under the EE kernel's scheduling
rules, the [vsync](ARCHITECTURE.md#terms)-driven host loop, the [arena](ARCHITECTURE.md#terms) that
stands in for EE RAM, the folders the port reads and writes, and the diagnostics that make a failed
run explain itself. [ARCHITECTURE.md](ARCHITECTURE.md) places this layer among the others.

## Files

| path | what it holds |
| --- | --- |
| `port/platform/main_host.c` | the program's `main` (desktop) or `ico_host_main` (Android, iOS): log, ini, game data, tables, window, the vsync loop |
| `port/platform/host_loop.c`, `host_loop.h` | `ico_host_init`, `ico_host_step`, the step profile |
| `port/platform/vsync_hooks.c` | the on-vsync callback list |
| `port/platform/fiber.c`, `fiber.h` | the context switch over minicoro (`port/third_party/minicoro`), the slot pool with guarded stacks, a suspended fiber's save state image |
| `port/platform/sched.c`, `sched.h` | the EE thread and semaphore model; `ico_sched_call_on_host`; the scheduler's save state image |
| `port/platform/vm_reserve.c`, `vm_reserve.h` | address space reserved at a chosen address, committed and decommitted (the pinned arena, the fiber pool) |
| `port/platform/state_reloc.c`, `state_reloc.h` | a save state's address ranges and their deltas; the relocation word functions and the scan ([Save states](#save-states)) |
| `port/platform/state_check.c` | the program's image range and a load's typed self-checks (the game heap's walk, the threads, the interrupt handlers) |
| `port/platform/state_file.c`, `state_file.h` | the save state file: the header, the build id, the validity, the writer thread, the reader |
| `port/platform/state_hash.c`, `state_hash.h` | the hash of the game's state a round trip compares, the host's words left out ([Save states](#saving-and-loading), the hash rule) |
| `port/platform/state_registry.c`, `state_registry.h` | the registry of the port's globals a save state carries |
| `port/platform/state_port.c`, `state_port.h` | which port globals are registered, by owner (linked into `ico_pc` only) |
| `port/platform/sim_keys.c`, `sim_keys.h` | the config keys that change the simulation (the pad recording's header, the save state's settings hash; compiled into `ico_config`) |
| `port/platform/state.h` | the save states' interface (`state_host.c` implements it) |
| `port/platform/game_data_range.c`, `game_data_range.h` | where the game's `.data` and `.bss` lie in the running program, and the check that they hold the game's globals and none of the port's ([Game data ranges](#game-data-ranges)) |
| `port/platform/game_data_verify.c` | the program's own check of those ranges against named game and port globals (linked into `ico_pc` only) |
| `port/platform/game_data_sections.h` | the section names clang gives the game's writable globals (forced into every game source by `cmake/IcoStateSections.cmake`) |
| `port/platform/kernel_host.c`, `kernel_host.h` | the EE kernel calls of `port/compat/eekernel.h`; the INTC table |
| `port/platform/arena.c`, `arena.h` | the EE RAM arena and the heap statistics |
| `port/platform/hwregs.c` | the EE I/O and GS privileged register pages as plain memory |
| `port/platform/fpenv.c`, `fpenv.h` | the simulation's FP mode and the host's |
| `port/platform/clock.c`, `clock.h` | the wall clock behind `sceCdReadClock`; the EE timers T0 to T3 |
| `port/platform/host_config.c`, `host_config.h` | the executable's folder, the user folder, portable mode, `ico-pc.ini`, the TOML reader and writer, SHA-1, message boxes, the log redirect |
| `port/platform/host_fs.c`, `host_fs.h` | file calls on UTF-8 paths (wide calls on Windows), the folder walk and listing, a folder's removal with everything below it |
| `port/platform/diag_host.c`, `diag_host.h` | crash handlers, heartbeat, watchdog, milestones, float faults, the summary line |
| `port/platform/diag_bisect.c` | the loss bisect's second level: its state file and its steps (`ico_diag_loss_bisect2`) |
| `port/platform/diag_os.c` | the process's and the device's memory (`ico_diag_process_memory`, `ico_diag_device_memory`, `ico_diag_memory_text`); Windows: the exception codes' names and a code module's name from its export table |
| `port/platform/diag_log_limit.c` | the rate-limited lines (`ico_log_limited`) and their end-of-run summary |
| `port/platform/diag_internal.h` | what `diag_host.c` shares with the three files above (not for the rest of the program) |
| `port/platform/symmap.c`, `symmap.h` | the crash and watchdog reports' symbolizer: a GNU ld link map or an nm table (plain or gzip), no allocation |
| `port/platform/report.c`, `report.h` | the report file of an abnormal end, `logs/report-<date>-<time>.zip`, no allocation |
| `port/platform/trace_host.c`, `trace_host.h` | the Main tick count, the heartbeat's state line, the trace file |
| `port/platform/assert_host.c` | newlib's `__assert` as the game calls it |
| `port/platform/window_host.c`, `window_host.h` | the SDL3 window, the renderer device, the real-time pacing, the stats lines (window build) |
| `port/platform/window_pictures.c`, `window_pictures.h` | F12's frame dump, Settings' picture for a bug report, an rc build's Share a bug report, photo mode's captures, a save state's picture (window build) |
| `port/platform/window_pump.c`, `window_pump.h` | the event pump's long calls: SDL_PollEvent (and SDL_UpdateJoysticks on Windows) timed and marked as waits the system holds, the slow-pump lines, the system events' lines (window build) |
| `port/platform/window_present.c`, `window_present.h` | the presentation loop: the pace after each step under the vsync lock or on the timer path, the one present it makes at a time, the state it shares with `window_host.c` (window build) |
| `port/platform/render_thread.c`, `render_thread.h` | the render thread: the submit and the present of the pictures the game thread records, park and unpark, the drain, the heartbeat, `[dev] render_thread` ([The render thread](#the-render-thread); window build) |
| `port/platform/frame_mailbox.c`, `frame_mailbox.h` | what the game thread and the render thread hand each other, free of SDL and locks (the latest frame, the lock grid, the last present, slot pins, the job queue and its handshake, park and quit, the heartbeat, the mode); `frame_mailbox_test` |
| `port/platform/window_video.c`, `window_video.h` | window mode requests and their readback |
| `port/platform/window_soft.c`, `window_soft.h` | a start whose device draws with the processor: its log line, the one notice of the run, the summary clause (issue 243, window build) |
| `port/platform/gpu_access_linux.c`, `gpu_access_linux.h` | whether the process can use the graphics device on a Linux desktop, and why not ([Graphics device access on Linux](#graphics-device-access-on-linux)) |
| `port/platform/window_switch.c`, `window_switch.h` | Options > Graphics > Apply: the renderer switched to another backend or graphics card in the process, the Graphics page's host and its card names |
| `port/platform/window_lifecycle.c`, `window_lifecycle.h` | the steps run when a mobile system moves the app |
| `port/platform/ico_thread.c`, `ico_thread.h` | one OS thread, mutex and condition wrapper (pthreads, Win32) for code that must not need SDL; the achievements file writer, the texture decode pool, the VFS's per-mount mutex and the disc reader thread ([DATA.md](DATA.md#the-disc-reader-thread)) use it (`ico_thread_test.c`); `ico_thread_test_hooks` (NULL in the program) tells a test of threads made and ended, condition waits begun and ended and broadcasts, for a simulated clock that moves only when every thread is at rest ([TESTING.md](TESTING.md#time-in-tests)) |
| `port/platform/cpu_place.c`, `cpu_place.h`, `cpu_keep.c`, `cpu_keep.h` | which core a thread runs on (one sample a step, a picture or a submit job, for the 10 s line's cores), the cores' top speeds (Linux and Android), the calling thread's priority and allowed cores, keeping a thread to some cores and who keeps to which (`cpu_place_plan`: Android's game, render and submit threads, `[dev] big_cores`; `cpu_keep`: kept after the start, ico_platform); in `ico_thread`'s library, which the renderer links ([The render thread](#the-render-thread); `cpu_place_test.c`) |
| `port/platform/pump_watch.c`, `pump_watch.h` | the event pump's recent window messages and SDL events, the controllers that came and went (name, GUID, SDL driver), SDL's own log ring, and the names of the messages (pure C, tested everywhere) |
| `port/platform/window_pump_win.c`, `window_pump_win.h` | Windows: the window's messages recorded for the slow-pump lines, the display and the computer kept awake |
| `port/platform/pace_policy.c`, `pace_policy.h` | the pacing decisions, free of SDL: the vsync lock, slow presents, the gap between presents |
| `port/platform/display_clock.h`, `display_clock_win.c`, `display_clock_none.c`, `perf_block.c`, `perf_block.h` | the vsync lock's vblank clock and the replay blocks ([DISPLAY.md](DISPLAY.md#files)) |
| `port/platform/startup_retry.c`, `startup_retry.h` | the steps the relaunch takes after a graphics driver crash or a lost graphics device |
| `port/platform/hotkeys.c`, `hotkeys.h` | F11 and F12 |
| `port/platform/dump_zip.c`, `dump_zip.h` | F12's zip and the aspect sweep's zip |
| `port/platform/dump_auto.c`, `window_dump_auto.c`, `window_keep_block.c`, `slow_arm.c` | the automatic dumps' worker, the blocks it makes before a slow-scene dump's copy and for the renderer's loss-keep copies, and which replay an armed slow-scene dump takes ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md)) |
| `port/platform/backup.c`, `backup.h` | Options > Extras > Back up your data and Restore from a backup: the zip of the user folder's data, its manifest and checks, the unpacking and the start's swap ([Backups](#backups); pure C, tested everywhere) |
| `port/platform/backup_host.c`, `backup_host.h` | the two rows' host in the window build: the file dialogs, the work on its own thread, the end of the run after a restore (not on iOS) |
| `port/platform/steam_shortcut.c`, `steam_shortcut.h` | Settings > Extras > Add to Steam (Windows and Linux; not offered on macOS) |
| `port/platform/app_icon.c`, `app_icon.h` | the application icon's files under `<user folder>/icon/` (paths, stamp, the wanted test, the atomic writes); the header is the interface the capture and the window host use |
| `port/platform/app_icon_image.c`, `app_icon_image.h` | the icon's image maths: the two-frame matte, the letter's box, the square crop, resampling |
| `port/platform/app_icon_ico.c` | the `.ico` writer and the `.tmp` + rename file write the icon files share |
| `port/platform/app_icon_host.c` | the window build's wrappers: the user folder, the disc and the package label, the PNG, the "icon changed" flag |
| `port/platform/app_icon_exe.c`, `icon_stamp.c`, `tools/ico_icon_stamp.c` | Windows: the exe's icon, stamped after the run by the helper `tools\ico_icon_stamp.exe` ([APP_ICON.md](APP_ICON.md#the-exes-icon)) |
| `port/platform/gpu_driver.c`, `gpu_driver.h` | Android graphics driver packages (pure C, tested everywhere) |
| `port/platform/thermal_text.c`, `thermal_text.h` | the thermal status names and the thermal and screen recording lines, the pure part (tested everywhere); the Java bridge is `ico_host_thermal` in `android/host_android.c` |
| `port/platform/gpu_sysfs.c`, `gpu_sysfs.h` | the kernel GPU driver's nodes for the log, the pure part (tested everywhere; [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md)) |
| `port/platform/perf_hint.c`, `perf_hint.h` | Android's performance hints, the pure part: the target from the pacer's plan, a picture's work, the session's life against a backend, the lines (tested everywhere; [Performance hints](#performance-hints-android)) |
| `port/platform/window_perf_hint.c`, `window_perf_hint.h` | the window's side of the hints: the hint thread, the target and the threads' ids, the pictures, the lifecycle, the 10 s line (Android; nothing elsewhere) |
| `port/platform/clock_trap.c`, `clock_trap.h` | one picture a tick behind the step rule: the seconds' pictures, frames, asks and holds, the one-a-tick rule, the block's worst second, the CPU clusters' dip against the blocks before, the lines (pure, tested everywhere; [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#one-picture-a-tick-and-the-worst-second-the-owners-pixel)) |
| `port/platform/window_clock_trap.c`, `window_clock_trap.h` | the window's side: each drained picture and each ask of the step rule into its second, the pins let go and taken again (`pin_release.h`, the keeper told through `render_thread.c`), the pin trace, the worst-second line and the ranked line's clock clause (the clocks on Android only) |
| `port/platform/pin_release.c`, `pin_release.h` | the render and game threads' single-core pins let go at one picture a tick and taken again after 10 s without: the rule, the threads' cores a second and a block, the lines (pure, tested everywhere; [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#one-picture-a-tick-and-the-worst-second-the-owners-pixel)) |
| `port/platform/perf_secs.c`, `perf_secs.h` | pictures a second by stage, one line a 10 s block (in a block that holds a stage change, each second under its own stage); pure, tested everywhere ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#pictures-a-second)) |
| `port/platform/last_run.c`, `last_run.h` | `logs/last-run.txt`: where a run was when it ended without a word, its slots, check, parse and the previous run's lines (pure, tested everywhere), and the run's own file ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-last-run-file)) |
| `port/platform/last_run_skin.c`, `last_run_skin.h` | the skin check's run counts in words for `last-run.txt`'s pipelines field and the system's summary (issue 217; pure, tested everywhere) |
| `port/platform/mem_breakdown.c`, `mem_breakdown.h`, `mem_watch.c`, `mem_watch.h` | where the device's memory is (issue 215): `/proc/meminfo`, `/proc/self/status` and the kernel GPU driver's, dma-buf and zram nodes read once each a call, the memory in use split into its parts, the lines before, on the batch lines of and after the start-up set, at each `onTrimMemory` and in the 10 s block line, and last-run.txt's part ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#where-the-memory-is)) |
| `port/platform/set_size.c`, `set_size.h` | the start-up set sized by the device's own memory fall (issue 215): each family's fall of free memory a pipeline measured over the set's batches, the rest of each family against the headroom above the floor, a family that does not fit left to first use for that start, the lines, the first picture's free memory ([PIPELINES.md](PIPELINES.md#sized-by-the-memory-fall)); the window's side in `window_pipe_finish.c` |
| `port/platform/ahead_mark.c`, `ahead_mark.h` | the next picture submitted ahead, its mark on the install (`logs/ahead-mark.txt`: on, or blocked for a version after a run of it that ended badly with the order in effect; an ordinary close never blocks): the state table (pure, tested everywhere) and the start's step, read once a process by `render_thread.c` ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-last-run-file)) |
| `port/platform/vu_zero_mark.c`, `vu_zero_mark.h` | the zero-area cull's mark on the install (`logs/vu-zero-mark.txt`: trying, counting, on or failed, each with its version), a record of the run before, never a gate: the previous run's end kind from last-run.txt and Android's exit record for the line's words, the stage table kept for the rate card's start rule (pure, tested everywhere), the line every mark ends with, and the start's step (called by `diag_host.c`; it removes the file and sets `ICO_VU_ZERO_MARK` and `_VERSION` for the renderer) ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-last-run-file)) (`vu_zero_mark`) |
| `port/platform/compact_mark.c`, `compact_mark.h` | the index compaction's mark on the install, for its Mali-G52 form (`logs/compact-mark.txt`), a record, never a gate: the line's words (pure) and the start's step (called by `diag_host.c` first of the marks; it removes the file and sets `ICO_COMPACT_MARK` and `_VERSION`) (`compact_mark`) |
| `port/platform/fastps_mark.c`, `fastps_mark.h` | the fast pixel build's mark on the install (`logs/fastps-mark.txt`), a record, never a gate: the line's words (pure) and the start's step (called by `diag_host.c` after the twins'; it removes the file and sets `ICO_FASTPS_MARK` and `_VERSION`) (`fastps_mark`) |
| `port/platform/onepass_mark.c`, `onepass_mark.h` | the one-pass blend's mark on the install (`logs/onepass-mark.txt`), a record, never a gate: the line's words (pure) and the start's step (called by `diag_host.c` after the fast pixel build's; it removes the file and sets `ICO_ONEPASS_MARK` and `_VERSION`) (`onepass_mark`) |
| `port/platform/nodiscard_mark.c`, `nodiscard_mark.h` | the discard-free twins' mark on the install (`logs/nodiscard-mark.txt` with its clipper line), a record, never a gate: the line's words (pure) and the start's step (called by `diag_host.c` after the cull's; it removes the file and sets `ICO_NODISCARD_MARK` and `_VERSION`) (`nodiscard_mark`) |
| `port/platform/ratecard_env.c`, `ratecard_env.h` | the rate card's results file for the renderer: `logs/ratecard.txt` beside the activity file and the version, set as `ICO_RATECARD_FILE` and `ICO_RATECARD_VERSION` by `diag_host.c` after the attempts' marks ([RENDER_PERF.md](RENDER_PERF.md#the-rate-card)); the start-up self-tests' record `logs/checks.txt` beside it as `ICO_CHECKS_FILE` ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-five-exact-units-on-in-a-release)) |
| `port/platform/exit_info.c`, `exit_info.h` | how the previous run ended: Android's exit records' text parsed, the reasons in plain words and the verdict line (pure, tested everywhere), and the start's part (`exit_info_begin`: the log lines, `logs/exit-info.txt`, the seen file, the report's verdict) ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#how-the-previous-run-ended)) |
| `port/platform/android/` | `main_android.c`, `host_android.c`, `android_paths.c`, `iso_import.c`, `gpu_driver_android.c`, `gpu_sysfs_android.c`, `perf_hint_android.c` (the NDK's hint calls looked up at run time), `last_run_android.c` (the last-run summary to the system's exit record), `exit_info_android.c` (the system's exit records through `IcoActivity.exitRecords`) |
| `port/platform/ios/main_ios.c`, `ios/Info.plist.in` | the iOS entry point and bundle |
| `port/platform/macos/Info.plist.in` | the macOS bundle |
| `port/platform/win/` | the Windows manifest and resource script (`ico_pc.manifest`, `ico_pc.rc`) |
| `port/platform/ico_version.h.in`, `build_commit.cmake` | the package label and the commit, generated into `<build>/generated/` for the log header, the Options menu and the Windows version information |
| `port/platform/test/` | the platform unit tests |
| `port/platform/fpenv_test.c` | the FP-mode test (`fpenv`, `fpenv_trap`) |
| `port/compat/eekernel.h`, `port/compat/eeregs.h` | the game-side declarations of the kernel calls and register names |
| `port/null/gfx_null.c`, `libgcc_null.c` | the graphics floor (libgraph, libdma) and `fptodp` |
| `ico2/fumi/ios/ios.c` | the game's partitions, with the [host extras](ARCHITECTURE.md#terms) |

## Entry points

On Windows, Linux and macOS the program's `main` is in `port/platform/main_host.c` and calls
`host_main`. It attaches a console when started from one, parses the developer options
(`--iso`, `--pad-script`, `--trace`, `--ticks`, `--no-verify`, `--console`), opens the log, reads
`ico-pc.ini`, writes a first `config.toml`, mounts the game data, loads the data tables, opens
the window, starts the watchdog, calls `ico_host_init` and then loops on `ico_host_step`
(`port/platform/main_host.c` (`host_main`, `parse_args`)). An error that stops the run is logged,
shown in a message box on Windows, and exits 1; a bad option exits 2 (`port/platform/main_host.c`
(header comment); `port/platform/host_config.h` (`ico_host_fatal`)). On macOS the program is an app
bundle (`CMakeLists.txt` (`MACOSX_BUNDLE`); `port/platform/macos/Info.plist.in`).

On Android the program is `libmain.so`, which SDL's Java side loads. `SDL_main`
(`port/platform/android/main_android.c`) sets the hints and runs `ico_host_main` on an SDL thread
with a 32 MB stack (`ICO_MAIN_STACK_BYTES`), because the [replay](ARCHITECTURE.md#terms), the
[present](ARCHITECTURE.md#terms) and the movie decoder run on the host stack. `ico_host_main` runs
the end-of-run steps itself (`ico_host_shutdown`) before returning, since returning finishes the
activity (`port/platform/main_host.c` (`ico_host_main`)). The window opens before the game data is
mounted, because SDL has one window there and the first start's picker, copy and extraction progress
are drawn in it (`port/platform/main_host.c` (`host_main`, `ICO_ANDROID_UI`);
`port/platform/android/iso_import.h`). The log is mirrored to logcat and a fatal error shows SDL's
message box (`port/platform/android/host_android.h`).

On iOS, `main` (`port/platform/ios/main_ios.c`) keeps UIKit and the renderer on the main thread:
it changes to the Documents folder and runs `ico_host_main` on a fiber with a guarded 32 MB stack.
It also sets `ICO_RD_BLEND=fixed`, the fixed-function blend path, because storage interlock
costs rendering and speed on MoltenVK there (`port/platform/ios/main_ios.c` (`main`)).

## Fibers

Each [fiber](ARCHITECTURE.md#terms) is an asymmetric coroutine over minicoro: `ico_fiber_resume`
runs it on its own stack until it calls `ico_fiber_yield` (`port/platform/fiber.h`). The scheduler
is the only resumer, so every switch between two game threads goes fiber, scheduler, fiber. Stacks
are 256 KB (`ICO_FIBER_STACK_SIZE`). Every preset uses minicoro's assembly backend (x86-64 Linux
and Windows, arm64); a no-access guard page below each stack makes an overflow fault instead of
corrupting the control block (`ico_fiber_has_guard_page`; the `fiber_guard` test). On Windows each
stack also has a one-shot guard page (`PAGE_GUARD`) `ICO_FIBER_GUARD_BAND` (16 KB) above its
bottom, so an overflow faults with room under it for the system's exception record and the crash
report (an overflow straight into the no-access page ended the process with 0xC0000005 and no
report, issue 247); a save never reads through it (`past_guard`) and a restore sets it again
(`port/platform/fiber.h`). iOS runs UIKit's
main thread as a host fiber (`ico_fiber_create_host`): a guarded 32 MB stack outside the pool,
touching no game thread's slot or save image.

### The pool

Every pooled fiber lives in one of 256 slots (`ICO_FIBER_POOL_SLOTS`) of one address space reservation
(`port/platform/fiber.c` (the pool section)). A slot is a header page (the `IcoFiber` record, then
minicoro's `mco_coro` and switch context, placed where minicoro's `_mco_create_context` puts them
in its one-block layout), the guard page (minicoro's storage area, one page long), the stack and
minicoro's 16 spare bytes, rounded up to 64 KB, the Windows reservation granularity (320 KB with
4 KB pages, about 80 MB for the pool). A slot is committed when a fiber is created in it and
decommitted when it is destroyed (a fresh no-access mapping on POSIX, `MEM_DECOMMIT` on Windows), so
a long session keeps only the live fibers' pages (`port/platform/vm_reserve.c`). `ico_fiber_create_in_slot(slot, fn, arg)` takes a given slot and
refuses a used one; `ico_fiber_create` takes the highest free slot, for the tests and tools, so it
stays clear of the scheduler's slots, which count up from 1.

The pool is reserved at `ICO_FIBER_POOL_BASE` (0x3C10000000, 256 MB above the arena's pinned base)
when that address is free: `mmap` with `MAP_FIXED_NOREPLACE` on Linux and Android (an older
kernel takes the flag as a hint: the address is checked, a miss unmapped), `mmap` with the address
as a hint on Apple (checked), `VirtualAlloc` at the address on Windows. Taken, the pool goes
anywhere, with one line: `fiber: pool reserved at <address> (the pinned base was taken)`.
`ico_fiber_pool_pinned` says which; `ico_fiber_pool_init_at` moves an empty pool (the tests).

### Save state images

A save state (`port/platform/state.h`) holds each game thread's fiber as its slot's header
page and its stack from the deepest word it ever held to its top, and at least from the saved
stack pointer minus 128 bytes (the System V red zone) (`ico_fiber_slot_save` points into the live
slot and copies nothing). A slot's stack is committed zeroed and a restore commits
it zeroed again, so the bytes below the first nonzero word need no saving and the restored stack
is the saved one byte for byte, the dead frames under the stack pointer included: the game's code
reads them when it reads a local it never set, so a save that dropped them would change the loaded
run. `ico_fiber_slot_restore` commits the same slot of the current pool and copies both back at the
same offsets, then moves the addresses they hold (`port/platform/state_reloc.h`):

- typed: the saved return address (`rip`; `lr` and `x30` on arm64) by the module delta; the stack
  pointer (`rsp`; `sp`) and, on Windows, the TEB stack words minicoro's switch swaps
  (`stack_base`, `stack_limit`, `dealloc_stack`) by the pool delta, each checked to land in the
  slot's stack; minicoro's own pointers (`context`, `stack_base`, `storage`, `user_data`,
  `allocator_data`, `func`, `dealloc_cb`) and the record's `co` set for the slot, each checked
  against its old value plus its delta; the record's `fn` by the module delta;
- the conservative scan (`ico_state_reloc_word`): the other callee-saved registers (`rbx`, `rbp`,
  `r12` to `r15`, and `rdi`, `rsi` on Windows; `x19` to `x29` on arm64; `rbp` and `x29` are
  scanned, not typed, since code built without frame pointers keeps anything in them), the
  record's `arg`, and every 8-byte word of the restored stack; the same step rewrites the saving
  process's thread pointer and stack guard to this process's ([Relocation](#relocation)), which a
  protected frame keeps in a callee-saved register and in its stack slot;
- never: the vector registers (`xmm6` to `xmm15`, `d8` to `d15`); `back_ctx` is cleared (the next
  resume writes it).

A check that fails frees the slot again and the restore returns -1. `ico_fiber_slot_discard`
drops a slot without running its fiber (a load replaces every live thread). The calls work on
the host context only, with the assembly backend on x86-64 and arm64.

The game's own thread stacks (`mainThreadStack`, the stacks `iosThreadCreate` is handed) are
still allocated and stamped with `<THREAD_SP>` marks by the game, so its memory use is the PS2's
(`ico2/fumi/ios/thread.c`); the scheduler records them, and every fiber runs on a host stack of
`ICO_FIBER_STACK_SIZE` (`port/platform/sched.c` (`ico_sched_create_thread`,
`ico_sched_start_thread`)).

A thread's fiber lives from `StartThread` to the thread's exit. `CreateThread` records a dormant
thread (`ico_sched_create_thread`); `StartThread` creates its fiber and puts it on the tail of its
ready queue (`ico_sched_start_thread`); `ExitThread` and `ExitDeleteThread` mark the thread to be
reaped and yield, and `ico_sched_run` destroys the fiber once it has yielded, freeing the id too
for `ExitDeleteThread` (`port/platform/sched.c` (`exit_current`, `ico_sched_run`)). Thread ids and
semaphore ids each run from 1 to 255 (`port/platform/sched.h` (`ICO_SCHED_MAX_THREADS`,
`ICO_SCHED_MAX_SEMAS`)).

## Scheduler

`port/platform/sched.h` states the rules, which follow Play!'s EE kernel HLE (read for its
semantics only) and the game's use:

- strict priority from 0 (highest) to 127, no time slice;
- one FIFO ready queue per priority; the running thread stays at the head of its queue, so a
  thread preempted by a higher priority resumes before its peers;
- a thread made ready (`StartThread`, `WakeupThread`, `SignalSema`, `ResumeThread`) goes to the
  tail of its queue and preempts the caller at once when its priority is higher;
- `ChangeThreadPriority` and `RotateThreadReadyQueue` move a ready thread to the tail of its
  queue;
- `SleepThread`/`WakeupThread` keep a wakeup count, so a wakeup before the sleep is remembered;
- semaphores keep their waiters in FIFO order.

Every switch goes through the dispatcher, `ico_sched_run`: a thread that must give up the CPU yields
to it, and it resumes the highest-priority ready thread until none is ready or the highest one
busy-waits for the next vsync (`port/platform/sched.c` (`ico_sched_run`, `pick`)). Code runs either
on a fiber (a game thread) or on the [host context](ARCHITECTURE.md#terms) (the dispatcher's caller,
the vsync callbacks). A call that would block is a fatal error on the host context; a call that
wakes a thread from the host context never switches, and the next `ico_sched_run` picks the thread
up, as the EE does on return from an interrupt (`port/platform/sched.h` (Contexts)).

A wait (`WaitSema` on a zero count, `SleepThread` with no wakeup counted) takes the thread off its
ready queue, marks it waiting and yields its fiber to the dispatcher. A call from a fiber that
readies a higher-priority thread yields the caller the same way, so the dispatcher's next pick is
the readied thread (`port/platform/sched.c` (`ico_sched_wait_sema`, `ico_sched_sleep`,
`reschedule`)).

The EE's busy waits (`VSync`, `VSync2`, libgraph's `sceGsSyncV`, the game's idle loop) are
`ico_sched_spin_vsync`: the thread stays ready at the head of its queue, lower priorities do not
run, higher ones woken by an interrupt do, and `ico_sched_run` returns to the host once that
thread is the highest ready one, until the next vsync (`port/platform/sched.h` (Busy waits);
`port/platform/kernel_host.c` (`VSync`); `port/null/gfx_null.c` (`sceGsSyncV`);
`ico2/common/src/main.c` (`idle`)).

Thread id N runs in pool slot N (`ico_sched_start_thread` calls `ico_fiber_create_in_slot`), so a
loaded state's threads get their stacks back at the same offsets. `ico_sched_state_save` and
`ico_sched_state_restore` (`port/platform/sched.h`) work at the host loop's quiescent point only
(no thread on the CPU, the dispatcher idle, no interrupt open, no host call pending): the
scheduler's simulation state is one block (the thread and semaphore tables, the ready queues, the
current and last thread, the vsync and switch counts) plus every started thread's fiber image.
The restore checks the image against itself before it changes anything, discards every live
fiber, copies the block, moves its host pointers (`entry`, `note`, `note_caller` typed by the
module delta; `arg`, `stack`, `gp` by the scan) and restores each saved fiber into its slot; a
failure after the discard leaves the scheduler empty for the caller to put its backup back.

Host work too deep for a 256 KB fiber stack (the GPU driver's replay, pipeline creation, present)
goes through `ico_sched_call_on_host`: from a fiber the thread yields, the dispatcher runs the
function on the host stack in the host FP mode and resumes the same thread at once, with no other
thread running in between (`port/platform/sched.c` (`ico_sched_call_on_host`)).
[rd](ARCHITECTURE.md#terms) reaches it through `rd_set_host_call` (`port/platform/window_host.c`
(`ico_window_open`)).

## Kernel calls

`port/platform/kernel_host.c` defines the EE kernel calls `port/compat/eekernel.h` declares, with
the signatures of `sce/libkernl/eekernel.h` and the 64-bit [GS](ARCHITECTURE.md#terms) registers as
`unsigned long long`. Threads and semaphores map onto the scheduler (`CreateThread` to
`ico_sched_create_thread`, `WaitSema` to `ico_sched_wait_sema`, ...); each call notes itself for the
diagnostics (`ico_sched_note`). On Windows six of the names (`CreateThread`, `ExitThread`,
`GetThreadId`, `ResumeThread`, `SuspendThread`, `TerminateThread`) are kernel32 calls as well, and
the kernel32 import library defines each as a call thunk; the header gives those six the linker
symbols `ico_ps2_<name>` (an `__asm__` label, `ICO_PS2_SYM`) so that the game's definition and a
thunk pulled in by a library (libgcc's thread shim imports `GetThreadId`) never meet in one link;
the C names stay as the game wrote them. Interrupts are a table: `AddIntcHandler` and `AddDmacHandler` build
handler lists per [INTC](ARCHITECTURE.md#terms) cause and [DMA](ARCHITECTURE.md#terms) channel,
`EnableIntc` and `DisableIntc` set masks, and `ico_kernel_raise_intc` runs an enabled cause's
handlers in order as [interrupt code](ARCHITECTURE.md#terms); for vblank start it first completes a
pending `SetVSyncFlag` (`port/platform/kernel_host.c` (`ico_kernel_raise_intc`, `SetVSyncFlag`)).
`DIntr`/`EIntr` report interrupts enabled, `FlushCache`, `SyncDCache` and `SetGsCrt` do nothing,
`SetAlarm` fails (its one user, the PS2 movie player, is not compiled), `Exit` logs and exits, and
`scePrintf` writes to stdout only when the `ICO_TTY` environment variable is set
(`port/platform/kernel_host.c` (`SetAlarm`, `Exit`, `scePrintf`)).

## Host loop and vsync callbacks

`ico_host_init` puts the FPU in simulation mode, allocates the arena, starts the audio host and
the port's music gallery and credits engines, ties the EE timers to the game's video mode word,
resets the scheduler, installs the fiber start hook, boots the game's `main` as thread 1 at
priority 1 (libkernl's `InitThread` value) and runs it until every thread waits
(`port/platform/host_loop.c` (`ico_host_init`, `BOOT_PRIORITY`)). If `main` ever returns, the
program exits (`boot_main`).

The game then makes its own threads; the priority is the last argument of `iosThreadCreate`, and a
lower number runs first. `main` drops the boot thread to 14 and runs `boot`, which starts `idle`
(27) and `scheduler` (15) and then sleeps. `idle` starts the disc manager (28), the stage manager
(27), the memory card manager (27), the subtitle manager (27), the sound manager (16) and `Main`
(27), lowers itself to 32 and spins on `ico_sched_spin_vsync` (`ico2/common/src/main.c` (`main`,
`boot`, `idle`); `ico2/fumi/ios/thread.c` (`iosThreadCreate`)). `scheduler` waits on the vblank
event: the game's vblank handler wakes an event thread at priority 11, whose message wakes
`scheduler`, which wakes `Main` every `systemStatus[1]` vsyncs, the sound manager every vsync, and
the memory card, disc and stage manager threads when they wait for it (`ico2/fumi/ios/message.c`
(`iosMsgSetEvent`, `signal_handler`); `ico2/common/src/main.c` (`scheduler`, `ico_vsync`)).

`ico_host_step` is one simulated vsync (`port/platform/host_loop.c` (`ico_host_step`)):

1. the simulation's FP mode again (host work between steps may leave anything in MXCSR or FPCR);
2. `ico_sched_vsync_advance`, then `ico_vsync(field)` in the game (`ico2/common/src/main.c`), which
   sets `GS_CSR.FIELD` and raises the vblank-start cause, the field alternating from 0;
3. the on-vsync callbacks, as interrupt code (`ico_host_run_vsync_hooks`);
4. on the game's clock, the vsync's audio from the [SPU2](ARCHITECTURE.md#terms) state the last
   sound tick left; on the device's clock nothing is rendered here, only the watchdog and the
   voices-cut line run (`port/audio/audio_host.h` (`ico_audio_host_vsync`));
5. `ico_sched_run`: every thread that became ready runs until all wait again;
6. the achievements' poll (once per new [Main tick](ARCHITECTURE.md#terms), reading game state only)
   and the Extras credits' poll (nothing unless a credits playback runs);
7. the step profile: the real time of each phase, fiber switches, disc reads and sectors, a pending
   memory card command, the stage and the loading flag (`ico_host_step_profile`).

The callbacks live in `port/platform/vsync_hooks.c`, apart from the loop so device code and its
tests link them without the game: at most 16, run in registration order between
`ico_sched_interrupt_begin` and `ico_sched_interrupt_end` (`ico_host_on_vsync_register`). Disc
reads (`port/data/cdvd_host.c` (`ico_cdvd_host_vsync`)), memory card requests
(`port/save/mc_host.c` (`sceMcInit`)) and the EE timers (`port/platform/clock.c`
(`ico_clock_timers_attach`)) complete or advance there, so a request issued during one tick
completes at the next vsync.

The vsync rate is the game's: 50 when `systemStatus[0]` is nonzero (PAL), else 60
(`ico_host_vsync_hz`); the window build paces an NTSC vsync at 16.683 ms ([Pacing](#pacing)). The Main tick is counted by the game's call to `ico_host_main_tick` at the
end of each pass of `Main` (`port/platform/trace_host.c` (`ico_host_main_tick`)). After each step
`host_main` writes the [trace](ARCHITECTURE.md#terms) and pad recording lines, flushes the log, and
in the [window build](ARCHITECTURE.md#terms) switches to the host FP mode, pumps the window and
paces (`port/platform/main_host.c` (`host_main`)).

## Pacing

In the window build `ico_window_pace(hz)` runs after every simulated vsync. Outside the
[vsync lock](ARCHITECTURE.md#terms) it presents until the vsync's deadline in real time (20 ms PAL,
16.683 ms NTSC), as often as the frame rate option and vsync allow, then sleeps to it; more than
100 ms behind, the lag is dropped instead of run off fast (`port/platform/window_present.h` (`RESYNC_NS`); `port/platform/window_present.c` (`pace`, `resync`)). Under the vsync lock (vsync on, and a frame rate cap equal to the
display's refresh and a whole multiple of the game's rate) the step is due on a grid of n display
refreshes and is followed by n presents; more than `PACE_LOCK_DEBT_VSYNCS` (6) periods behind, the
lag is dropped and the grid starts again (`port/platform/window_present.c` (`pace_locked`);
`port/platform/pace_policy.h` (`pace_lock_vsync`, `PACE_LOCK_DEBT_VSYNCS`)). Every decision free
of SDL (the vsync lock and its display clocks, slow presents, the gap between presents, the FIFO
hold, the first present on a new swapchain, the automatic resolution step) is in
`port/platform/pace_policy.c`, tested by ctest `pace_policy` and `pace_loop`; `window_present.c` only
times and calls them. The [headless build](ARCHITECTURE.md#terms) has no pacing and runs vsyncs as
fast as it can. [DISPLAY.md](DISPLAY.md#pacing) describes the paths and the vsync lock.

## The render thread

The render thread, the submit thread (one picture on the GPU at a time, the ahead order, the
hand-over clause) and their lines are described in [RENDER_THREAD.md](RENDER_THREAD.md).

## Arena, partitions and host extras

`ico_arena_init` allocates one block of `ICO_ARENA_EE_SIZE` (32 MB) plus `ICO_ARENA_HEADROOM`
(8 MB), zero filled (`VirtualAlloc` on Windows, `mmap` elsewhere), with its base 1 MB aligned so
every address keeps the EE's residue modulo any alignment up to 1 MB
(`port/platform/arena.h`; `port/platform/arena.c` (`ico_arena_init`)). It is pinned at
`ICO_ARENA_PIN_BASE` (0x3C00000000, inside the 39-bit address space of the smallest arm64 Android
kernels) when that address is free, by the same calls as the fiber pool ([The pool](#the-pool)), so
a save state's pointers into it stay valid in the next run; when the address is taken it goes
anywhere with the line `arena: pinned base unavailable, save states will relocate`
(`ico_arena_pinned`). `ico_arena_ee_addr(ee)`
is the host address of EE physical address `ee`. `ico_host_init` logs the base, which turns the
object pointers in the renderer's draw keys back into EE addresses
(`port/platform/host_loop.c` (`ico_host_init`)).

The game's `iosInitialize` makes its root [partition](ARCHITECTURE.md#terms) over
`ico_arena_ee_addr(0x760000)` to the EE's end plus `ICO_HOST_HEAP_EXTRA`, and carves the named
partitions from the root's end down, so the stage partition keeps the EE's start
(`ico2/fumi/ios/ios.c` (`iosInitialize`)). Four partitions are larger on the host, because a block
header is 0x50 bytes there (0x40 on the EE) and records with pointers grow: stage by
`ICO_HOST_STAGE_EXTRA` (4 MB), common by `ICO_HOST_COMMON_EXTRA` (0x1E0000, which also carries the
packet banks' host pad, `ico2/seki/src/DmaPacket.c`, `DPK_HOST_PAD`), the static motion partition by
`ICO_HOST_SMOTION_EXTRA` and the demo motion partition by `ICO_HOST_S2MOTION_EXTRA`
(`ico2/fumi/ios/ios.c`). Together they are 7 MB of the arena's 8 MB headroom
(`port/platform/arena.h` (`ICO_ARENA_HEADROOM`)).

Built with `ICO_HEAP_STATS`, the game's allocator reports each allocation and free, and the arena
keeps the bytes in use and the high-water mark per partition, logging every new mark that grows
by 64 KB (`port/platform/arena.h` (`ico_heap_stats_alloc`); `ico2/fumi/ios/memory.c`).

## Game data ranges

A save state holds the game's own globals: every writable object the game library `ico_game`
defines (the `ico2/` sources and the data tables of `port/data/gen/table_defs.c`), and nothing of
the port's, which the registry lists one block at a time (`port/platform/state.h`). The tables'
loader `port/data/tables.c` is port code with port state (the loaded counts and set, the CRC
table), set once at start-up before the game's fibers exist: it is linked outside the game
library (`ico_tables_loader`), so a state neither holds nor restores it, and a load sees this
run's values, the ones the same disc's tables gave. `port/data/reserved/tables.c` keeps, inside
`ico_game`, the room the loader's statics took in the game's sections until then (its object
name `tables.c` and its footprint per compiler: GCC 0x614 bytes aligned to 32, 0x620 in a COFF
object; clang 0x600 aligned to 16 on x86-64, 8 on arm64), so every game variable keeps its offset
and a Windows state saved while the loader stood there, whose zero-filled range holds that room in its middle,
still carries over. The packages fail when any other object outside `ico2/` puts bytes in the
game's sections (`tools/android_syms_lines.py gamesec`, run on the link map by
`tools/package_android.sh`, `package_win.sh` and `package_linux.sh`). The build gathers the game's objects into sections of their own and
the program reads their bounds as two ranges, the initialised data and the zero-filled data
(`ico_game_data_ranges`, `port/platform/game_data_range.h`). How depends on the compiler and the
object format (`cmake/IcoStateSections.cmake`):

| build | how the game's sections are named | how the program finds them |
| --- | --- | --- |
| GCC, ELF (`linux-x64`, `asan`, `fptrap`, Linux arm64) | after `libico_game.a` is made, `objcopy` renames each member's `.data`, `.data.rel`, `.data.rel.local` to `ico_gdata` and `.bss` to `ico_gbss`; the game compiles `-fno-data-sections` so each object has just those | GNU ld's `__start_ico_gdata`, `__stop_ico_gdata`, `__start_ico_gbss`, `__stop_ico_gbss`, declared weak and hidden |
| clang, ELF (`linux-x64-clang`, Android) | `#pragma clang section data="ico_gdata" bss="ico_gbss"`, forced into every game source (`port/platform/game_data_sections.h`) | the same symbols, from lld |
| GCC, PE (`win-x64`) | `objcopy` renames `.data` to `.data$ico_m` and `.bss` to `.data$ico_p` with contents | one-byte brackets in `.data$ico_a`, `.data$ico_n` and `.data$ico_z` (`game_data_range.c`): GNU ld sorts `.data$*` by the suffix inside `.data`; data is `[a, n)`, the zero-filled data `[n, z)` |
| clang, PE (`win-x64-clang`) | the pragma puts all of it in `.data$ico_m`, with `-fno-zero-initialized-in-bss` | the same brackets; lld-link sorts `$` groups the same way. The zero-filled range is the `n` bracket alone |
| clang, Mach-O (macOS, iOS) | the pragma: `__DATA,__ico_gdata` and `__DATA,__ico_gbss` (zerofill) | ld64's `section$start$__DATA$__ico_gdata` and `section$end$` symbols |

Read-only data keeps the compiler's sections: a constant table of addresses (`.data.rel.ro`,
writable only while the loader relocates a position-independent program) stays out of both
ranges. On PE the game's zero-filled data is stored in the `.exe` (about 5.5 MB of zeros): GNU ld's
PE script has no `.bss$*` rule, so a renamed `.bss$` section is placed as an orphan away from the
brackets, and lld moves any uninitialised `$` section into an output section of its own; both
were seen in test links of a few objects with the fetched toolchains. Whether the image is fixed
(`--disable-dynamicbase`, [BUILDING.md](../BUILDING.md#fixed-image)) does not matter: the bounds
are symbols the program reads where it runs.

On PE the start of the game's sections is aligned on purpose. The linker places each input
section at the next multiple of its own alignment, and the largest among the game's is 64 bytes
(the `.data$ico_p` of five objects: `kanbanBoot.c`, `layout_action.c`, `cdvd.c`, `pad.c`,
`jimaku.c`; the others are 16 or 32). So the padding between the game's sections depends on where
the first one starts modulo 64, and that start follows the port's own `.data`, which grows and
shrinks with the port. On ELF each range is an output section of its own, which starts at a
multiple of its largest member's alignment, so this cannot happen there (the Linux x86-64 maps of
two builds show the same offsets with the sections 0x1b020 bytes apart). A Windows build whose
port data had grown put the brackets 0x11020 bytes later than the recorded build, 0x20 past a
multiple of 64 instead of 0, and every game section from `kanbanBoot.c`'s `.data$ico_p` on stood
0x20 bytes earlier in the range: the same objects at other offsets, and another layout hash
([Across versions](#across-versions)). `game_data_range.c` therefore puts a 64-byte pad, aligned to
64, in `.data$ico_0`, which sorts just before `.data$ico_a`: the `a` bracket then starts at a
multiple of 64, where the recorded build's started (0x14070a3c0), whatever comes before it. The pad lies
outside both ranges, so a state neither holds it nor names it, and the layout hash's text is
the recorded build's. The zero-filled range starts at the `n` bracket, a fixed distance after the `a` bracket,
so the same pad fixes it. `android_syms_layout_rows` checks the pad's alignment and size against
the start that `port/state_legacy/layout-windows-x64.txt` records.

`ico_game_data_ranges` gives -1 when the program has no such sections (a toolchain that left the
names alone, a program without the game) or they are inconsistent (an empty data range, an end
below a start, the two overlapping). `ico_game_data_ranges_verify` (`game_data_verify.c`, in the
program only) then checks that ten of the game's globals (`systemStatus`, `stage_no`,
`frame_count`, `stagePreLoadBuff`, `gameSysMemoryFuncList`, `gameSysMainSaveBuff`,
`gFlagGameClear`, the tables `gameParam` and `seKind`, `ico_scratchpad`) lie wholly inside and
five of the port's (the scheduler's tables, `ico_iop_ram`, `ico_mv_active`, and a data and a bss
variable of the program's own) wholly outside; the text names the first offender. The save
states' start-up runs it once and, on a failure, logs it and turns save states off. Each range's
size goes into the save state's build id. `tools/check_game_data_ranges.py` checks the same on the
linked program's symbol table at test time, the game's file statics (`texTable`,
`cdvdThreadStack`) included ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md#portplatformtest)).

## Save states

A save state is a snapshot of the whole running game taken at the host loop's quiescent point,
written to a file and put back later (`port/platform/state.h`). This section is the file, the
registry of the port's globals and the relocation, then the save and load sequences
(`port/game/state_host.c`, [Saving and loading](#saving-and-loading)). The pieces it relies on are
described where they live: the fibers' images ([Save state images](#save-state-images)), the
scheduler's tables ([Scheduler](#scheduler)), the pinned arena ([Arena](#arena-partitions-and-host-extras)), the game's
globals ([Game data ranges](#game-data-ranges)) and the fixed image
([BUILDING.md](../BUILDING.md#fixed-image)); the page is [UI.md](UI.md#save-states).

### The file

`<pref>/states/<disc slug>/slot<n>.ics` is a raw container, little-endian
(`port/platform/state_file.h`):

| part | bytes | holds |
| --- | --- | --- |
| header | 512, uncompressed | the magic `ICOSTATE`, the format version (`ICO_STATE_FORMAT_VERSION`), the build id (16 bytes), the commit text, the platform tag, the disc slug, the simulation keys' hash, the save's time, play time, stage, Main tick and vsync, the section count, the keys text's length, the file's length, a CRC-32 over the header, the table and the keys text |
| section table | 64 per section | name (15 characters), offset, packed and raw sizes, the address the bytes lived at in the saving process, the CRC-32 of the raw bytes, the caller's flags |
| keys text | as long as it is | `key=value\n` for every simulation key ([below](#validity)) |
| sections | packed | each section's bytes, raw deflate (miniz `tdefl`, level 1) |

The format version is 2: a state carries the `syms` section ([Across versions](#across-versions)).
Format 1 had none; its header still reads (`ICO_STATE_FORMAT_OLDEST` 1), and the header check
refuses it as another build.

`ico_state_file_write` copies the header and the section list and starts a writer thread
(`ico_thread.h`; the headless build has it too). The thread deflates each section straight from
the caller's bytes, which must stay unchanged until the write is collected, writes
`<path>.tmp`, rewrites the header and table with the final sizes, syncs it (`ico_fsync`) and
renames it over the slot (`ico_rename_replace`); a failure removes the `.tmp`. One write is in
flight at a time: a second gets `ICO_STATE_BUSY` until `ico_state_file_poll` (never waits) or
`ico_state_file_flush` (joins) collects the result, which carries each section's raw and packed
size, the file's length and the time the thread took.

`ico_state_file_read_header` reads the header, the table and the keys text and refuses a file
that is not one (`ICO_STATE_BAD_FILE`: a wrong magic, a version outside 1..2, a CRC that does not match, a
table that does not fit, a file shorter or longer than its header says, which is how truncation
shows); a missing file is `ICO_STATE_EMPTY`. `ico_state_file_read` then asks a callback for a
buffer per section (NULL skips it) and inflates into it; a section that does not inflate to
exactly its raw size and CRC is `ICO_STATE_BAD_FILE`.

### Validity

The **build id** is two XXH3-64 hashes (`port/render/xxh3.c`; the second over the same text behind
a fixed prefix) of a text naming the commit (`ICO_BUILD_COMMIT`, passed in by the program), the
compiler (`__VERSION__`), the platform tag, the format version, the scheduler's table size, the
fiber stack size, the arena size, the two game data ranges' sizes ([above](#game-data-ranges))
and every registered block's name, size and flags in order (`ico_state_build_id`; the same text
can go to a developer's log). Any change of layout between two programs therefore changes it.

The **platform tag** is `windows-x64`, `linux-x64`, `linux-arm64`, `android-arm64`,
`android-x64`, `macos-arm64`, `macos-x64` or `ios-arm64` (`ico_state_platform_tag`).

The **simulation keys** are the config keys that change what the game computes
(`port/platform/sim_keys.h`, `ICO_SIM_KEYS`, compiled into `ico_config`): the same list the pad
recording's header writes ([CONFIG.md](CONFIG.md#adding-a-key)). `ico_sim_keys_hash` is XXH3-64
over `key=value\n` for each, in order, the value as `ico_config_get_string` gives it (`""` when
unset); the text is stored in the file. A state is never refused for a key: it loads under this
run's settings. Each key has its default beside it (`kDefaults` in `sim_keys.c`: the config text
the game takes when the key is unset, such as `false` or `original`; none where unset is the
disc's or the device's own choice, `video.video_mode`, `dev.start_stage`) and its carry
(`kCarry`, `IcoSimKeyCarry`, the same size rule): what a load does when the state's value is not
this run's. HARMLESS: read live, at the start only, or a port latch that clears itself
(`gameplay.mirror`, the running journey's; stick fix, start stage, anti-aliasing, Skip the
opening, the weapon rows, Free movement, Zoom type, Keep zoom between shots, Camera reset, Look at Yorda). FIXUP: the restore put the
saving run's value into the game, and the load sets this run's again, each change logged: the
cutscene and chain rows' debug switches (`ico_variants_state_loaded`: a variant on now writes its
value, one off now writes this run's own value of the switch and lets go of it), the doorway
fix's grace (`ico_door_grace_state_loaded`: ended when the fix is off now), the hold type, the
game's language (as the Language row sets it) and the Debug menu (closed when the state had
developer mode on and this run has it off; the run then also counts as one that used it, so
achievements stay off until the game restarts, and all seven debug switches the variants bind go
back to this run's values: `ico_variants_developer_state_loaded`; the menu's other switches, such
as BrainOnOff, keep the state's), the last three in `ui_settings_reapply_after_state_load`; and a
toggled Look at Yorda ends (`ico_yorda_look_state_loaded`, on the checkpoint's way too).
KEPT: `video.video_mode`, the 50/60 Hz mode word the state restores (`systemStatus[0]`, which
the clock follows) runs until the next start, `config.toml` untouched (`state: slot N runs at
50 Hz as it was saved; the video mode set (60 Hz) applies from the next start (config.toml
unchanged)`). `perform_load` calls them after `ico_difficulty_state_loaded`, never on the
checkpoint's way. The load's one line names every difference (`ico_state_keys_diff`,
`ico_state_settings_line`: `state: slot N was saved with other settings (key=saved (now cur),
...): it loads under this run's`). A key absent from the saved text is one a later version
added: the state was made at its default, so it is no difference while the key is unset or at
that default now (`ico_sim_key_is_default`). A key unset on one side and written at its default
on the other is the same setting too (issue 218, `same_default` in `state_file.c`). A key
without one default text (`video.video_mode`, `dev.start_stage`) is equal only to itself.

`ico_state_header_check` compares a saved header with this run's, in this order: the platform
(`ICO_STATE_OTHER_PLATFORM`, a Windows state on Linux), the format version and the build id
(`ICO_STATE_OTHER_BUILD`, the detail is the other build's commit) and the disc slug
(`ICO_STATE_OTHER_DISC`). The keys text and the settings hash are still written, so an older
version reads a new state as before, but no check reads them: `ICO_STATE_OTHER_SETTINGS` is never
returned (the value kept for the numbering), the slot list greys no slot for a setting, and the
verdicts' cache is keyed by the disc, not the settings. In the load's difference list a key this
run lists that the saved text lacks is no difference when the key-default function says this
run's value is the default (`ico_state_set_key_default`, set by `state_host.c` to
`ico_sim_key_is_default`, since the platform layer does not see the config); without the
function (tests, tools) it is `key=(absent) (now cur)`. Retired keys:
[SAVES.md](SAVES.md#save-states-and-difficulty).

The rule has two levels. The same build (build id equal) loads a state with one delta per range,
nothing else consulted. Another build of the same platform and format goes on to
`ico_state_header_check_other_build` (the same checks without the build id: the disc must still
match) and then to its `syms` section, which loads it only when
everything the state points into is unchanged in this build ([Across versions](#across-versions)).
A format 1 state is refused there with the words of [UI.md](UI.md#save-states): nothing in it can
be translated.

### The registry

The port's own simulation globals are not in the game's data ranges, so each owner registers its
blocks by name (`ico_state_register(name, p, n, flags)`, `port/platform/state_registry.h`, at most
`ICO_STATE_MAX_ENTRIES` 96). `ico_state_register_port` (`port/platform/state_port.c`, in the
program only) calls the owners' functions once from `ico_host_init`, before the game's first
thread, in a fixed order, so the table is the same in every run of a build (`state_port.h` says
what each owner registers and why):

| owner | blocks | flags |
| --- | --- | --- |
| `kernel_host.c` | `kernel.intc_handlers`, `kernel.dmac_handlers` (the game's function pointers), `kernel.intc_mask`, `kernel.dmac_mask`, `kernel.next_handler_id`, `kernel.vsync_flag`, `kernel.vsync_csr` (`SetVSyncFlag`'s pointers), `kernel.gs_imr` | SCAN on the handlers and the two pointers |
| `clock.c` | `clock.vsync_num`, `clock.vsync_den`, `clock.hblank_hz`, `clock.carry` | |
| `hwregs.c` | `hw.eeio` (64 KB), `hw.gs` (8 KB) | |
| `port/math` | `rand.next`, `vu0.r`, `vu0.current_matrix`, `vu0.matrix_stack`, `vu0.matrix_stack_top`, `vu0.rot_trans_prev`, `vu0.save`, `vu0.save_top` | |
| `cdvd_host.c` | `cdvd.drive` (busy, the sync semaphore's id and waiters, the counters, the last sector, the error) and `cdvd.stream`: two spans of the drive's record, leaving out its host objects (the mounted disc, the identification of the disc, the clock callback) | |
| `iop_ram.c` | `iop.ram` (2 MB), `iop.heap_blocks`, `iop.heap_count` | |
| `sif_host.c` | `sif.last_sid`, `sif.last_rpc`, `sif.rpc_count`, `sif.module_id`, `sif.dma_id` | |
| `trace_host.c` | `trace.main_ticks` | CLOCK |
| `pad_script.c` | `pad_script.tick` | CLOCK |
| `door_grace.c` | `door_grace.armed`, `.arm_from`, `.arm_to`, `.arm_holding`, `.left`, `.from` | |
| `yorda_trip.c` | `yorda_trip.run_ticks`, `yorda_trip.last_tick` (the run count and its tick stamp) | FRESH |
| `no_shadows.c` | `no_shadows.fight_begun`, `no_shadows.fight_hold` (No Shadows' final-fight hold) | FRESH |
| `gfx_null.c` | `dma.channels` | |
| `host_loop.c` | `host_loop.vsyncs`, `host_loop.field` | |
| `port/audio/audio_host.c` (`ico_audio_state_register`) | `spu2.state` (the SPU2: RAM, cores, register shadow, time, event queue, DMA channels and their callbacks, the IRQ callback, the reverb presets; not the render's scratch or the statistics), `spu2_sd.time`, `spu2_sd.effect_attr`, `mix_gain.tag`, `mix_gain.cache`, `mix_gain.ready` (the gains themselves are the player's settings), `sndn2.host` (the driver's pages, counters, reply and pitch table), `sndn2.carry`, `sndn2.staging`, `sndn2.adpcm`, `sndn2.queue`, `sndn2.q_write`, `sndn2.q_read`, `sndn2.pending`, `sndn2.pcm`, `audio.vsync_index` (which vsyncs render 801 frames at 59.94 Hz) | AUDIO; SCAN on `spu2.state` and `sndn2.host` |
| `port/game/difficulty.c` | `difficulty.record` (the journey's difficulty) | FRESH |
| `port/game/camera_reset.c` | `camera_reset.state` (Camera reset's last R3 level and its stick mute; [GAME_FEATURES.md](GAME_FEATURES.md#camera-reset)) | FRESH |
| `port/game/yorda_look.c` | `yorda_look.state` (Look at Yorda's last L3 level, its toggle, the stage and the last answer; [GAME_FEATURES.md](GAME_FEATURES.md#look-at-yorda)) | FRESH |
| `port/game/zoom_toggle.c` | `zoom_toggle.state` (Zoom type's latch: zoomed in, the last R2 level, its source and the camera mode; [GAME_FEATURES.md](GAME_FEATURES.md#zoom-type)) | FRESH |
| `port/ra/ra_host_live.c` (`ico_ra_host_state_register`) | `ra.progress` (the RetroAchievements set's progress, 64 KiB, packed before each copy; [RA.md](RA.md) "In the running game") | FRESH |
| `sce/libsndn2/sound.c` (`ico_sound_state_register`) | the EE sequencer's .bss: `sound.vab`, `sound.slot`, `sound.seq`, `sound.com`, `sound.packet`, `sound.iop2ee`, `sound.iop2ee_p`, `sound.se`, `sound.head`, `sound.client`, `sound.vab_hd`, `sound.seq_body`, `sound.hd_rel` (compiled into the sound library, so outside the game's data ranges) | AUDIO; SCAN on the pointer blocks |

Over 4 MB in all (the count is `ico_state_registry_count()`, which `state_port.c` logs when the port's blocks are not all registered: `state: the port's blocks are not all registered (N of them are)`), most of it IOP RAM and the SPU2's RAM (2 MB each). SCAN marks a block that may hold host addresses (the
relocation scans it); AUDIO one copied under the audio lock; CLOCK a counter a load rewinds with
the game (the Main tick count, and with it the pad script's position); FRESH
(`ICO_STATE_FRESH`) one that starts from its initial value: a state saved before the block existed
still loads ([Across versions](#across-versions)) and the block keeps this run's bytes.
FRESH is for a block without host pointers (FRESH with SCAN is still refused when absent)
whose value the game can start over from. A version that
adds a block gives it FRESH when that holds, else every older state is refused naming it. Not registered: the
scheduler's tables (`ico_sched_state_save` and `_restore` move their pointers themselves; a
second scan would move them twice), the vsync callback list and `clock.c`'s flag that mirrors
it, the SIF server table (host callbacks registered at start-up), files and the trace file's
position. A block that cannot be registered (a repeated name, the table full) is logged
(`state: ...`) and `ico_state_register_port` returns -1, so save states stay off.

### Relocation

A state's bytes hold host addresses; when the memory they point into sits elsewhere in the
loading process, they are moved (`port/platform/state_reloc.h`). There are four ranges, each the
saving process's `[lo, hi)` and a delta: the program's image (MODULE; 0 on a fixed image build,
[BUILDING.md](../BUILDING.md#fixed-image)), the arena (0 while pinned), the fiber pool (0 while
pinned) and `pobjImageTables`' host block (POBJ). A word matches a range when `lo <= word <= hi`
(one-past-the-end pointers included).

- `ico_state_reloc_scan(r, region, n, &count)` is the conservative scan: every 8-byte-aligned word
  inside the region that matches a moved range is moved by its delta, and the count is added.
  It runs over the arena, the game's data ranges, the SCAN blocks, the fibers' stacks and
  callee-saved registers. An EE int of 60 above a small int reads as an arena address
  (0x3C_xxxxxxxx), which is why the arena is pinned: with a zero delta nothing moves. With
  developer mode on (`ico_state_reloc_set_log`) each moved word is logged
  (`state: moved the word at <addr>: <old> -> <new>`). Where the image moves (Android, macOS: a
  non-zero MODULE delta) any aligned 64-bit value that falls in the old image's range is
  rewritten, so a pair of adjacent ints whose high word is the image's upper half (Android's 0x5x
  to 0x7f) and whose low word lands in that window would be changed too, and the typed self-checks
  cannot see a corrupted integer: that developer mode line, which lists every rewritten word, is
  the one diagnosis (review finding 8; the plan's accepted risk).
- **What the scan may move** (issue 218, `ico_state_reloc_ambiguous`). Two 32-bit words read as
  one are an address whose upper half is the second word, and the game's memory is full of a value
  next to a small integer: a ClusterPoly's `{run, matrix = 1}`, a bga record's `{word, 1}`, a
  keyframe's `{X, 1}`. In five real states' arenas (issue 218's iOS state, a headless PAL state,
  three Android states) a second word of 1 to 15 follows 8,556 to 11,870 words, 570 to 790 per
  value, against 47 to 70 per value from 16 to 255. The Apple programs sat just above the 4 GB
  `__PAGEZERO` (upper half 1) and slide in every run: in issue 218's state 3575 arena words lay in
  the old image, about 520 of them numbers by the reporter's count, and moving `{0x2640e60, 1}` at
  arena+0x263fe20 by the module delta +0x2964000 made the shadow's `run` 0x4fa4e60, a read past the
  40 MB arena into the fiber pool (the SIGBUS in `shadow_EntryClusterShadow`). So a range that
  moved in this run (delta not 0) whose saved addresses' upper half is below
  `ICO_STATE_SCAN_HIGH_MIN` (0x10: under 64 GB) is never moved by the scan: before anything is
  restored, `perform_load` sends the state to its checkpoint
  ([SAVES.md](SAVES.md#loading-a-state-from-its-checkpoint)). The image, the arena and the fiber
  pool are judged (the image not for another build, whose words go by their translation); the
  model tables' small host block is not (its delta is non-zero on every load). Where every delta
  is 0 (the same process; a fixed image with the arena and pool pinned: Windows, Linux x64) nothing
  is judged. Neither Apple program can be linked above the bound
  ([BUILDING.md](../BUILDING.md#apple-image-base): the macOS link with `__TEXT` alone placed high
  fails; the iOS kernel maps a program only below 0x458000000), so their states resume exactly within a run and
  continue from their checkpoint in a later one, as do states whose arena or pool sat below 64 GB
  unpinned (iOS's always: the pinned base 0x3C00000000 lies beyond its address space). Android's
  library and an unpinned arena saved at 0x3C00000000 stay above the bound: the accepted risk
  above. The start line says what a later run can move: `state: a later run moves a state's
  addresses only where their upper half is at least 0x10: the image 0x..-0x.. (upper half 0x..:
  <fixed or pinned: the same address in a later run | moved by the scan when elsewhere | below the
  bound: when elsewhere, a load continues from the checkpoint>), the arena at 0x.. (...), the fiber
  pool at 0x.. (...)`.
- The saving process's own values. Two words a suspended fiber holds are no address in any
  range: the game thread's thread pointer and the stack guard. The Android build compiles with
  the stack protector (the NDK's flags; [GAME_CODE.md](GAME_CODE.md)), and clang keeps the thread
  pointer (`TPIDR_EL0`) in a callee-saved register across the switch to read the guard through
  it when the frame returns (`ico_fiber_yield`: `mrs x20, TPIDR_EL0`, `ldr x8, [x20, #0x28]`
  before `_mco_switch` and again after it); every protected frame also holds the guard's value
  (bionic's thread slot at `TPIDR_EL0 + 0x28`; on Apple the global `__stack_chk_guard`, random
  per process). Within one process both are the same at the save and the load; in a later
  process they differ, and the first resumed fiber reads through the old thread pointer (a
  fault) or finds a guard that is not this process's (`stack corruption detected`). The ranges
  section records both from the game thread at the save (`ico_state_proc_read`: arm64 Linux
  and Android the thread pointer, Android the guard word beside it, Apple the guard, 0
  otherwise), and the load sets them as two exact-match rewrites, old word to new word
  (`ico_state_reloc_set_values`): `ico_state_reloc_word` checks them before the ranges, so they
  apply to the fibers' callee-saved registers and stack words, the scheduler's table and every
  scanned region, each rewrite counted per value. A value is off when its old or new word is 0
  or the two are equal. Exact 64-bit matches only: a thread pointer or a random guard is not a
  game word by accident. `ico_state_proc_check` refuses a state whose record lacks a value its
  platform needs (`android-arm64` both, `linux-arm64` the thread pointer, `macos-*` and `ios-*`
  the guard) before anything changes (`ICO_STATE_OTHER_BUILD`, detail `no thread-pointer
  record`). x86-64 reads the guard from `%fs:0x28` at each use and the desktop builds have no
  protector, so both values are 0 there.
- `ico_state_image_range` finds the image in this process: on Windows the module's headers and
  sections, up to the end of the last section that is not discardable (the DWARF sections and
  `.reloc`, which `SizeOfImage` maps and nothing points into, are left out; the read-only ranges
  likewise), on Linux and Android `dl_iterate_phdr`'s loadable
  segments of the object holding this code, on Apple its segments through `_dyld`
  (`port/platform/state_check.c`).
- `ico_state_reloc_check` are the typed self-checks after a load's restore and relocation, all
  against the ranges as they are now: the game heap's walk (`ico_state_heap_walk` from
  `ios_partition_root`: every partition record and block header inside the arena, every link 0
  or inside it, the block chain only forward, partition marks `<PARTITION>____`, block marks
  `<ALLOC>________`, `<FREE AREA>____` or ` free memory   `, every block on a free list marked
  free, each child's parent its parent), every scheduler thread's entry and last kernel call's
  caller in the image's code and that call's name in the image, every INTC and DMAC handler in
  the image's code (`ico_kernel_state_handlers`). A failure names the first offender; the load
  then puts its backup back (`ICO_STATE_SELF_CHECK`).

### Across versions

A later build has its functions and variables elsewhere, so the one MODULE delta does not apply. A
save therefore records, in its `syms` section (`port/platform/state_xbuild.h`), what every word
that points into the program points into, and a later build loads the state when each of those
things is unchanged here, translating word by word (`IcoStateXlate` in `state_reloc.h`:
`ico_state_reloc_word` and `ico_state_reloc_typed` take a MODULE word to its translation instead of
moving it by the delta, so the fibers' registers and stacks, the scheduler's table and every
scanned region need no other change).

**The symbol table** (`port/platform/state_syms.h`): the symbol file the program ships for its
crash reports (`ico_pc.map` beside the Linux program, `ico_pc_x64.map` beside the Windows one,
Android's `assets/libmain.syms.gz`, which `tools/package_android.sh` writes with the data
symbols and their sizes in four columns, a fifth column with the source file on a local whose
name is not unique (from the symbol table's FILE entries; the table names it `<file>:<name>`),
the compiler's private objects in `.data.rel.ro` and `.rodata` that nm cannot name (switch
lookup tables, relative lookup tables, aggregate initialisers, compound literals:
`tools/android_syms_lines.py relro` reads them from the link map as `<file>:<section without
.data.rel.ro. and its trailing counter>`, such as `vk_device.c:.Lswitch.table.vkr_create_device`,
or `<file>:<section without its trailing counter>` for a `.rodata..L` one, such as
`Packet.c:.rodata..Lswitch.table.pac_MakePacket`),
and the library's allocated sections from its section headers as `section <address> <size>
<ELF flags> <name>` lines, all of which the crash reader passes over; macOS and iOS ship none),
read whole once, at the first save, load or listing that needs it, through `diag_host.c`
(`ico_diag_symbols_info`, `ico_diag_symbols_read`, a positional read that leaves the crash
report's position alone), placed by `ico_diag_init` and checked by `ico_diag_log` (a file of
another build is not used). It sorts the code into units (a function symbol up to the next
symbol, its input section's end or its own size; an input section's start without a symbol starts
a unit named `<object>:<section>`, so a static function a GNU ld map does not name is part of the
unit before it), the named data outside the game's ranges, and the game's data layout: the
symbols and input sections inside the two game data ranges as (range, offset, size, kind, name),
whose XXH3-64 is the layout hash (a symbol's own name: the nm file column's `<file>:`, which
depends on whether any other symbol of the library shares the name, is left out). It keeps the
output sections the file names (a map's own
output section lines, the nm table's `section` lines) and takes the code range from the code
sections among them (`.text`, `.text.*`, `.init`, `.fini`, `.plt*` in a map, the ELF X flag in a
`section` line), so the code and the read-only data are where the sections say, not where the
loader's segment flags put them: Android's library is linked with `-Wl,--no-rosegment` below API
30 (the NDK's flags), so its one read and execute segment holds the headers, `.rodata` with every
string literal, `.eh_frame` and the code, and the loader's code range would hold all of them. The
rest of the executable range becomes read-only data (`ico_xb_image`). A file without a code
section keeps the loader's ranges: deriving the code's start from the first function symbol
would judge code before it as data. Logged once: `state: symbols: N functions, M data symbols, K
game data items (layout <hash>) from <file> in T ms, S KB; the code 0x..-0x.. from <its code
sections|the loader's segments (it names no code section)> (C sections)`, or `state: symbols:
none (<file>: <why>); ...`.

**The code hash** (`port/platform/code_hash.h`): XXH3-64 of a unit's code with every field that
depends on where the code and its data were linked set to zero: on x86-64 a branch displacement
leaving the unit, every RIP-relative displacement, and a 32-bit displacement or immediate whose
value lies in the image (the instruction lengths from a decoder of the legacy, REX, VEX and EVEX
forms); on arm64 the offsets of B/BL, B.cond, CBZ, TBZ, LDR literal and ADR that leave the unit,
every ADRP's page, and the low 12 bits of an ADD or a load/store whose base register an ADRP set
(never x29 or sp, so frame offsets stay in). Trailing padding is left out. The rules have a
version (`ICO_CODE_HASH_RULES`, in the record's header). Rules 1 found the ADRP's register only
by reading forward from it until something wrote the register. Rules 2 follow the
function's own branches to a fixed point (`ico_code_a64_flow`): a page reaches every instruction
some path carries it to, a MOV copies it, a BR (a jump table) leads to every word. clang keeps a
page in a callee-saved register and uses it after a branch back, before the ADRP in the
function's order. Under rules 1, 521 of the 13,857 functions that two consecutive Android builds
share hashed apart with no change to their source, six of them holding threads in the owner's
state. Under rules 2, 88 hash apart, and each lies in a file changed between the two builds or
is a fortify `snprintf` wrapper paired by ordinal. Rules 3 close two gaps that still made
identical game code hash apart, about two functions with a thread inside per Android release
(the bird's brain thread in one, so every state saved in a room with birds took its
checkpoint):

- **The linker's erratum 843419 patch.** The NDK links with `--fix-cortex-a53-843419`: where an
  ADRP lands at page offset 0xff8 or 0xffc and a load or store through its register follows 8 or
  12 bytes later, lld moves that load into a stub (the load, then a B back to the word after it)
  and puts a B to the stub in its place. Whether it happens depends on the address alone, so any
  size change earlier in the code adds or removes patches. Under rules 3 such a B hashes as the
  stub's load in its place, masked as that load would be. The shape must be exact: a B (not BL)
  that leaves the function, 8 or 12 bytes after an ADRP at page offset 0xff8 or 0xffc, to a stub
  in the code range whose first word is a load or store (unsigned offset) based on that ADRP's
  register and whose second is a B to the word after the patch. Any other branch, a real tail
  call included, hashes as itself, and a different stub instruction changes the hash. The
  running program reads the stub from its own code range (`IcoA64Text`, the symbol table's
  text range); `tools/code_hash_a64.py` reads it from the library's bytes. A frame never sits
  in a stub (it holds no call), so a return address lies at the same offset in either build.
- **The registers an instruction writes** (`ico_code_a64_writes`). A false write ended a page
  early and left its later use's link-time offset in the hash: an FMOV (immediate) and an LDP
  of SIMD registers counted as writing the general registers their fields name, and a CCMP's
  flags field as a register. A missed write left an offset masked after its register stopped
  being a page, which a change of that offset would then not show: the conversions to a
  general register (FCVTZS and the like, fixed point too), UMOV and SMOV, BLR (a call, like
  BL), an exclusive store's status register, the PAC hints, and the write-back of a PAC load
  or a SIMD structure load or store. Rules 3 decode the A64 encoding classes one by one (the
  branches, exceptions and system instructions, data processing by immediate and by register,
  every load and store class, SIMD and floating point); a load or store of a class it does not
  know, SVE and SME words count as writing every register.

Rules 1 and 2 are still computed exactly as before (their decoder is kept apart), so a record
of those rules compares this build's code under them. A record states its rules, and the load
compares this build's functions under them, so a format 3 state from a rules-1 build still
loads. Android states of rules 2 compare through their version's legacy table where one is
packaged (below). A suspended frame
needs the same instructions at the same offsets with the same frame; a changed address constant
changes none of that, every other byte does. A prototype of these rules run over the shipped
binaries of two consecutive releases (with real changes between them) found, of the 10,709
functions both Android libraries name, 1,640 with the same raw bytes and 9,896 with the same masked
hash; of the Linux program's 10,239, 1,904 and 9,884 (the game's own functions: 4,967 of 4,971).

**The record.** At a save `build_syms` (`state_host.c`) walks the copy it is about to write: every
8-byte-aligned word of the arena, the game's data and bss, the SCAN blocks, the pobj block, the
scheduler's tables and each fiber's control block and stack whose value lies in the image. A word
below a fiber's saved stack pointer less 128 bytes (a dead frame) is soft: translated when it can
be, left otherwise. The split point is one function, `ico_state_stack_dead_bytes`
(`port/platform/state_reloc.h`, `ICO_STATE_RED_ZONE` 128): `xb_scan_stack` splits the copied stack
with it at a save, and `ico_fiber_slot_restore` splits the restored stack with it at a load, so the
part the save calls dead is exactly the part the load counts as dead. A fiber's control page and
saved registers and its stack from the stack pointer less 128 bytes up are live. At a load of
another build's state each MODULE word without a translation is counted by its place
(`IcoStateMiss`; the walkers name their region before its words: the scheduler's table in
`sched.c`, the control page, the saved registers and the stack in `fiber.c`, the arena, the game's
data and bss, each SCAN block by its name and the model tables in `scan_all`): one in a dead frame
is left as it was by design; one anywhere else is live, a stale pointer the resumed game could
follow, which only a save and a load that walk different regions or a hole in the rules could
leave. A live one makes the load fail its self-check before anything commits: the restore is
rolled back (`roll_back`, the game goes on as before) and the state continues from its checkpoint
(`ICO_STATE_SELF_CHECK` through `load_refused`, [SAVES.md](SAVES.md#loading-a-state-from-its-checkpoint)),
logged `state: slot N from version <commit>: L program words in live memory had no translation,
the first: <place> holds 0x.. (offset 0x.. in the saving build's image) (and D in dead stack
frames): not resumed exactly, the game went on as before (backup restored)`, where the place is
`the arena at offset 0x..` (or the game's data, the game's bss, a block's name, the model tables,
the scheduler's table), `fiber slot N's saved registers at offset 0x..`, `fiber slot N's control
page at offset 0x..` or `fiber slot N's stack, B bytes below (above) its saved stack pointer,`. A
state of this build carries no translation (`rel.xlate` NULL): nothing is counted and its load is
unchanged. Each distinct word is classed:

| the word points | recorded as | a later build needs |
| --- | --- | --- |
| inside a code unit, past its start (a return address) | the unit: name, ordinal, old start and size, code hash; POSITION | the unit by name and ordinal, with the same code hash |
| on a fiber, at a unit's start right after a call (BL, BLR) that ends the unit before it, in its stack or saved registers (the return address of a call that does not return) | the unit before it; POSITION | as above |
| at a unit's start (a function pointer) | the unit; START | the unit; repeated: the same hash or [its namesakes'](../../port/state_legacy/README.md#function-pointers) |
| into the game's data or bss range (the end included) | nothing: the range moves whole | the same layout hash |
| into a registered block | the block (every block is recorded: name, size, flags, old address, offset in its packed section) | the block by name, with the same size and flags; every block of either build in the other |
| into a named variable of a unique name | the variable: name, ordinal, old start, size (exact when the file gave one); without a size (a GNU ld map names globals only, so its span runs to the next item and may hold the object's statics) also its input section's size and its offset in it | the variable (or the one a `was` line names for it), still unique, of the same exact size, or of a larger one that `state_grown.h` lists for that name and pair of sizes (grown at its end, its old bytes where they were); without one, in an input section of the same size at the same offset (`the data around the variable <name> changed`) |
| into a sized variable of a repeated name in data read-only once loaded (the read-only data, a section named `.data.rel.ro*`, `.rodata*` or `.rdata*`) | the variable by name and ordinal, its size and the XXH3-64 of its bytes with every 8-byte-aligned word that lies in the image masked (a relocated pointer: another value in every build and run; where the pointers lie stays in the hash) | the variable of that name and ordinal, of the same size and masked hash (`the read-only data <name> (number N of its name) changed`) |
| into a compiler-private object (a name `.L...` or `.rodata..L...`: a switch table, a relative lookup table, a constant initialiser), even when its name is held once | the object by name and ordinal, its size and the masked XXH3-64 of its bytes, as above (`ICO_XB_LOCAL_RULE`) | the object of that name and ordinal with that size and hash, else the one of its name with them (`the read-only data <name> (number N of its name) is in more than one place here`, or `changed`) |
| at a value the game's data held at start-up (an initialised table's pointer, or one the game copied from it) | a point: the value's offset in the data range | its own start-up value at that offset, in its image |
| into a merged constant pool (Android: the symbol file's `pool <start> <size> <piece>` lines, lld's `.rodata.cst4`, `cst8`, `cst16` and `cst32`) | a window of the whole piece the word lies in, flagged as a piece | the piece's bytes at a piece's place in a pool of that piece size, once (`the merged constant at <symbol>+0x.. (N bytes) is missing here` or `... in more than one place`); a build whose symbol file has no pool lines searches its read-only data as for any window |
| into read-only data (a text of any length or encoding, a constant without a symbol, a sized constant's end address) | a window: bytes around it, grown until they occur once in the saving image's read-only data, and the word's offset in them (the bytes whole, or their length, hash and first 24 bytes past the record's pool) | the bytes in exactly one place of its read-only data (`the text "<text>" is missing here`, `... is in more than one place here`; `the read-only data at <symbol>+0x.. (N bytes) ...` for no text, then where the save found the word, `, a word of <region> at 0x..`, and for a missing window, how often its bytes from the word on lie here (`; its N bytes from the word on lie here more than once`); found once, they place the word, not proven (below)) |

A window word of a state whose saving build's legacy table records that build's compiler-private
objects (its `locals.z`), lying inside one of them, is found by the object alone, never by its window: the object of
its name and ordinal here, else the one of its name, with its size and its bytes' XXH3-64, the
word at the same offset in it (`ICO_XB_LOCAL_RULE`, [the legacy tables](../../port/state_legacy/README.md#compiler-private-objects-and-the-object-rule);
the load's `O words found by the compiler-private object that held them` count).

The start-up values are a copy of the game data range taken by a constructor in `state_host.c`,
after the loader relocated the initialised pointers and before any game code.

**A function pointer read as a return address** (`state_held.c`). A fiber's control page
outside its saved registers holds minicoro's `func` and `dealloc_cb` (`fiber_main`,
`slot_dealloc`), and each of those follows a function that ends in a call of
`__stack_chk_fail` (`ico_fiber_create_host`, `ico_fiber_slot_restore`). The save reads that part
of the page as such (`ico_xb_frames_outside`): its words are named as any, but never taken as
a return address after a call. Earlier saves took them so, and named both functions as ones a
paused thread sits in, so a change of either refused every such state. When a function that
differs here is named as a position, the load reads the state's saved bytes (every region the
save scans, and the fibers) and clears it when no word at any byte offset lies inside the
function and its end word lies on the fibers only in a control page outside the saved
registers (never in a live stack word or a saved register), logged as `state: N functions that
differ here were named by its record as ones a paused thread may sit in, and its saved bytes
show none can; the first, <function>: its end ... is held only in fiber slot N's control page
at +0x..`. Any other finding keeps the refusal and says where the state holds the word: `state:
the changed function <function>: the state holds its end (just past the call that ends it in the
saving build: a return address after a call) in fiber slot N's stack at sp+0x.. (a live word)`,
`... a word inside it (+0x..) in the arena at +0x..`, `... in fiber slot N's saved x30`, `the
state holds its start ... in ...`.

A word inside such a function that only plain data holds does not refuse the state: the arena,
the game's data and bss, the registered blocks, the audio blocks and the model tables, never a
fiber's stack, saved registers or control page, nor the scheduler's table, and the function's end
on no fiber. That word is a value some code stored (a texture finder's last address, for one),
not a frame a thread returns to. The load keeps it as it is and names it in the not-a-position
line: `... a word inside it (+0x..) lies only in <region>, plain data (a value some code stored,
no thread's frame): kept as it is`.

**The windows.** A text is the bytes from the word to the first NUL inside its read-only range, none
of them a control character but tab, newline, carriage return and escape: what C's string
functions read, so EUC-JP, UTF-8 and Korean literals are texts too; it starts as its whole
content. Any other word starts with the 8 bytes either side of it. The save doubles the window
both ways inside its read-only range until its bytes occur once in the saving image's read-only
data (the search anchors on the window's rarest byte), so a literal that the linker merged into
another's tail is named with that tail's neighbours, and a literal that occurs once is named by
itself alone. The bytes are stored whole while the pool has room (`ICO_XB_POOL_BYTES`, 4 MB, less
24 bytes for every point the record may hold); past it the window is stored as its length, XXH3-64
and first 24 bytes, and the load counts the places that start with those bytes and hash alike. A
load that finds one place translates the word to it plus the offset; none or more than one refuses
the state with that reason, as the game's data: it never picks one of two.

**The section.** A 64-byte header (magic `SYMS`, its version, flags, the hash rules' version, the
architecture, the counts, the layout hash, the first word nothing names and their count; 80 bytes
in version 3, the pool's size and the list's count after them), then the units (48 bytes each),
variables (48; 40 without the input section in a version 1 record), points (48; 64 in version 3:
a window's length, offset, flags, hash, place in the pool and nearest symbol) and blocks (40), in
version 3 the list of words nothing names (40 each: the word, where it was found, its offset from
the nearest symbol, the texts of where, the section and the symbol, the reason), the names, and
in version 3 the pool of the windows' bytes. Version 3 is written; versions 1 and 2 are read as
they were written (a version 2 point holds a text of at most 24 bytes, found at the first place
that holds them). The save's line gives the size.

**Merged constants.** lld merges the 4, 8, 16 and 32-byte constants of every object into one pool
per size and drops repeats, so each value lies once in its pool, at a multiple of its size from
the pool's start. Its neighbours there come from other objects in an order every link reshuffles.
A window grown across two pieces until it is unique then names bytes that the next build may not
hold side by side: a 16-byte window across two such pieces refuses a state that way. The save
therefore names a word in a pool by its whole piece and no more. The code that reads a merged
constant reads that piece (the compiler put it in the pool by its size), so no byte outside it
can matter. The load looks for the piece only at piece places in its own pools of that size, where
it lies at most once, and translates the word there. Records saved before the pool lines keep
their windows and their refusal.

**A name the earlier build held once** (Android: the symbol file's `was <old key> <old address>
<old size> <new key>` lines). A static whose name a new file repeats gets its file in the
symbol file (`<file>:<name>`), so an earlier state's record, which names it alone, finds nothing
by that name. A `was` line for that name, the earlier build's address (from its image start)
and size gives the name it has here, and the load looks the variable up by it.

**Data grown at its end** (`port/platform/state_grown.h`). A row names a variable and its size in
an earlier release and now, for a struct whose fields were only added after its last one (the
region tables, `IcoRegionInfo`, from 560 to 672 bytes). The load keeps the old extent where it
was and counts it.

**Page words (arm64).** clang keeps an ADRP's page address in a callee-saved register across
calls and adds a variable's offset in its page (the next load's or add's low 12 bits) to it, so a
suspended fiber's saved registers and live stack hold page words. The owner's Android state held
13 different ones on 119 fibers, ten of them pages of the game's bss. Moving such a word with its
range or symbol is wrong whenever the range starts at another place in a page in the later build,
because the later build's code adds its own offsets. A page word is translated by the instructions
that made it:

- **Why those instructions are known.** C forms a page address no other way. A callee-saved
  register's value was set by a function still on that fiber's stack, since a function that
  returned restored it, and a spill sits in a live frame. Each function with a frame on the stack
  holds a return address in it. The code hash requires those functions alike: it masks ADRP
  immediates and the low 12 bits after them, nothing else, so every instruction keeps its offset.
- **Save.** For each fiber (`ico_xb_frames`, the slot + 1), the units its live return addresses
  lie in are decoded. Every ADRP whose page is one of the fiber's page-aligned words outside the
  code is a producer (its unit, its offset, the page). The record holds the page words (word,
  fiber, flags; at most 4,096) and the producers (at most 16,384); more pins the state.
- **Load.** The same offsets of this build's units are decoded. The producers of one word on one
  fiber must make one page, and that page becomes the word's translation for that fiber alone:
  `IcoStateXlate.fiber_point`, which `ico_fiber_slot_restore` (`fiber.c`) selects by setting the
  slot on its own copy of the translation. Two fibers may hold one old page for two variables that
  now lie on two pages. In the owner's state, page 0x2589000 becomes 0x258d000 on fibers 87 and 90
  and 0x258e000 on fiber 94.
- **Refusals.**
  - The save's verdict counts every register a branch out of the function holds as handed on
    when the function branches to a part of itself placed elsewhere (a unit named `*.cold*`,
    GCC's; `ico_code_a64_page_carried_out`), since such a part may come back.
  - Producers on one fiber that make two pages: `fiber slot N holds the page 0x.., which ADRPs in
    f+0x.. and g+0x.. make: here they make two pages, and which one it came from cannot be told`.
    Only unwinding the frames with the call frame information could say which frame set the
    register. Only some ADRPs can have made the word at all. A thread pauses in a call (the
    fiber switch is one: minicoro's saves x19-x30, sp and d8-d15), and AAPCS64 lets a call destroy
    x9-x18 and lets the callee keep what its arguments hold. So a page reaches a paused thread
    only through a call or a branch out of the function (BL, BLR, BR, RET, a tail call) with the
    page in x0-x8 or x19-x28, a store of it, or a use the rule does not understand (an unknown
    word, any read other than a base use, a MOV or an ADD of 0, which it follows as copies), on
    some path through the function's own branches (`ico_code_a64_page_carried`, code_hash.h;
    `page_carried` in tools/code_hash_a64.py, the twins kept equal by the shared corpus). A
    register stops holding the page only where an instruction surely writes it. The rule reads an
    ADD's immediate, which the code hash masks, so it is judged on the saving build's own words:
    the save records only such producers (`ICO_XB_CARRIED` in the record's flags), and for a
    state saved before this rule the legacy table made from its build's package holds the
    verdict of every ADRP of its functions (`carry.z`). When the producers a record names make
    two pages here, a record saved this way is refused (each of them can be held); an older
    version's record keeps the producers its table says can be held (one it does not judge counts
    as held), and the word takes their page when they agree, logged: `state: fiber slot N's page
    0x.. is taken here as 0x.., from the ADRP in f+0x..: of the N ADRPs that made it there, its
    version's table says L can be held by a paused thread (... K of them not judged ...) and D
    cannot`. Otherwise, or with no such table, it is refused, every producer counted and the first
    ones named. The memory card manager's thread (`iosMcManager`) has two ADRPs of one page: one
    of a message buffer that an ADD turns into the call's argument (x1, not the page), and one
    kept in x25 across its wait, the only one a paused thread can hold.
  - **By where it is held** (`state_frames.c`, `state_xbuild.h`; Android states alone, the
    platform its code was measured on: Linux arm64's GCC splits functions into cold parts, Apple
    passes variadic arguments on the stack). When neither settles it and the
    load has the fibers' saved bytes (the Save states list reads them only for such a state),
    every place on the fiber that holds the word is resolved by itself. The fiber is unwound
    from minicoro's saved registers (each frame's function one the record names alike, its
    return address after a BL or BLR, its frame set up at its entry and every x19-x28 it may
    write saved there, sp followed over its branches, x29 the frame's, the frames contiguous to
    `_mco_main`'s at the stack's top). The switch's saved xN is frame 0's xN at its call; a save
    slot frame i's setup gave xN holds frame i+1's. That register's definitions at the call
    decide: an ADRP the record names for this page on this fiber is a candidate (its page here),
    one named only for other pages is passed over, one not named refuses; MOV and ADD #0 are
    followed; the entry hands x19-x28 to the caller (AAPCS64: a function that does not write a
    callee-saved register leaves the caller's value in it, a tail-calling one too), and at
    `_mco_main` refuses (minicoro's starting registers hold no page); a 32-bit write is passed
    over (the word is above 4 GB); anything else refuses (a 64-bit load, a call's result, an
    argument, an ADD of an offset). The candidates must make one page. A stack word below frame
    0's sp is left as it is (no frame's); any other word of a frame that holds the page (a local, a
    spill, padding, an outgoing argument) refuses, logged as `a stale page word in a stack slot
    that no rule resolves: fiber slot N, stack offset 0x.., CFA-0x.. of F's frame (waiting in its
    call at +0x..)`. No argument about which code reads such a word is made: six reviews in a
    row broke one, and on every release measured no word was ever left by it (frame 0 of every
    fiber, `ico_fiber_yield`, never qualified). A branch out of a function with its frame set (a
    cold part) and a write of x29 after the setup other than its reload from the record refuse
    the frame; a frame record, d8-d15 and any other
    word of the control page refuse. The restore checks each place holds its old word and sets
    it (`IcoStatePlace`); the same value elsewhere on that fiber has no translation, so a live
    one is a miss. Logged per place: `state: fiber slot N's page 0x.. at its saved x25
    (subBirdBrainMain's x25, waiting in its call at +0x..) is taken here as 0x.., from the ADRP
    at subBirdBrainMain+0x..: of M ADRPs that make it, 1 reaches it there`, then `state: K page
    words taken by where they are held: P places, L of them left as they were ...`; a refusal
    adds `; nor by where it is held: <the first place's reason>` and `state: fiber slot N's page
    0x.. cannot be taken by where it is held: <reason>`. A bird's thread waits in `_ACTWait`:
    at its four per-frame waits no register holds a page; at the four first waits after it
    starts, five or six of x19-x28 do, each from one ADRP.
  - A word that is both a page word and an ordinary address (seen outside the fibers' frames, or a
    symbol, a block or a start-up value starts at it) whose producers make one page here but whose
    address lies elsewhere cannot be read fiber-wide, so each place on its fiber is resolved by
    where it is held, as for two pages. A place traced to its ADRP holds that ADRP's page, whatever
    else the value names: the resumed function reads the register with this build's own offsets
    into the page, and the value at any other place on that fiber has no translation (a miss when
    live). Off the fibers the value keeps its ordinary reading. Without its fibers' bytes, or with
    a place no rule resolves, it is refused: `0x.. is both the page an ADRP in f+0x.. makes and an
    address of its own, and here the two lie apart (..); nor by where it is held: <reason>`. A
    phone state of an earlier release held such a word: the scheduler thread's x26, `adrp x26` of
    the page of `vsyncCount` (read at `[x26, #0x41c]`), whose page starts with `exit_no`; the value
    lay nowhere else in the state. In the next build `vsyncCount` and `exit_no` lie 0x9dc and 0x5c0
    into their page, so the old fiber-wide check refused it.
  - A page-aligned word with no producer on its fiber is an ordinary address, named by the ordinary
    rules and not recorded. In the owner's state: an element of `texTable`, one of
    `stageAnimTable`, and `sgHeadContext`'s start; two of them would land inside a page in the
    later build, and they are correct there.
- **Records without page words.** An arm64 record without `ICO_XB_PAGES` (format 2, or this
  format from a release candidate made before page words were recorded) is refused: `it was made
  before the pages its threads keep in registers were recorded`. Its fibers' pages cannot be told
  from addresses. A format 2 Android state of a version with a legacy table is read again first
  (below).
- **Scope.** Other architectures record nothing. GOT pages (`adrp :got:`) and read-only data
  pages follow the same rule; a page and its offset already added together are an ordinary address.

**Older Android states (legacy tables, issue 217).** Android builds before this format saved
format 2 records. Those records left words into read-only data and page words unnamed, so
every such state was refused. A released build whose game data layout equals this one's has a legacy table under `port/state_legacy/` (`state_legacy.h`, `port/state_legacy/README.md`).
`tools/state_legacy_table.py` builds the table from the released APK. Android packages it as
assets. A release candidate's table goes only into release candidate APKs. The table holds:

- the version's symbol file (`syms.gzip`: an Android asset ending in `.gz` is un-gzipped and
  renamed by the packaging, so the file must not have that name) and section lines;
- the text runs of its `.rodata`, each marked when it starts a literal (the byte before it is
  zero, or it is the section's first byte: the table holds only the runs' bytes). The manifest's
  `text_index 2` names this format, and a table without it is refused (`the table must be
  rebuilt`);
- every function's code hash, under rules 1 and under the current rules
  (`tools/code_hash_a64.py`, the C rules in Python). A table whose release APK was not at hand
  when the rules changed keeps its earlier rules (its manifest's `hash_rules_kept` line says
  why); its states are then read under those rules, as before the change.

At load, `state_host.c` (`legacy_record`) finds the table by the state's commit text and runs the
save's naming again over the state's own bytes (its blocks, arena, game data, model tables,
scheduler table, and each fiber's control page and stack) against the old program as the table
describes it (`IcoXbProc.legacy`):

- **Proof that the table is the saver's.** Every unit the record names must lie where the table
  puts a function, and its rules-1 hash must equal the table's rules-1 hash of that function
  (`ico_xb_legacy_verify`). The record's layout hash must equal the table's. For the owner's
  state, all 1,181 code units match. Otherwise: `the legacy table is another build's` or
  `another version's`.
- **Functions.** The table's current-rules hashes stand for the old code, which this process does
  not hold. The load compares them with this build's functions as for any record.
- **Texts and anonymous read-only data.** The ordinary window rule applies (the bytes from the word
  to the end of its text, widened until unique in its run). It reads the old bytes from the
  table's runs. A window that starts a literal (a zero byte before it) is matched only where a
  literal starts here (`XW_LSTART`). A window at the start of a run takes the run's mark from
  the table, since the byte before the run is not in it.
- **Page words.** The old code is not here, but each function with a frame hashes alike, so this
  build's same function holds the same ADRPs at the same offsets. Each ADRP's target here is placed
  back in the old program by name and ordinal (`old_of`: the game ranges, a unit, or a data
  symbol). The target comes from the first user found reading forward or, failing that, from
  every user the ADRP's own page reaches through the branches (`adrp_users_page`, the rules-2
  flow seeded with that ADRP alone). All of them must lie on one old page. Each word then goes
  through the ordinary page-word rules. A page word that an ADRP with no placeable target could
  have made is refused.
- **Start-up values.** The state does not hold the old version's start-up words, so this build's
  are placed back by name (`legacy_snap`). The pairing is the name rule's own: a start-up value
  names a word only where no unique name does, such as a repeated name's data, which a legacy read
  cannot tell apart by contents.

The result is a format 3 record of the table's rules, checked against this build as usual. A format 2 Android state of
this layout with no table gets the pinned refusal: `its build has no legacy table here`. A state
of another layout is refused for the layout first: `the game's data layout changed`. The check
names another layout before any other reason. Two more changes came with this work:

- The read-only range this build searches starts at its first section that is not a
  dynamic-linking table (`.dynsym`, `.dynstr`, `.gnu.hash`, `.rela.dyn`, the notes). It ends at
  the end of its last section before the code that is not an unwind or exception table
  (`.eh_frame`, `.eh_frame_hdr`, `.gcc_except_table`). No C pointer aims into these tables, and
  their bytes can spell exported names or short texts that a text window would otherwise find
  twice.
- A text window that is one or more whole literals can be found at several literal starts with
  the same bytes. Such a window starts where a literal starts (`XW_LSTART`) and ends in a zero
  byte. The first copy in address order is taken, and the load's line counts these
  (`texts had identical twins`). C code reads both copies alike, and every word of one value
  takes the same copy, because the translation maps by value. A copy can only be told apart by
  comparing its address with a pointer the code computes afresh, and no game source compares a
  literal's address (`== "` found nowhere). A window into the middle of a literal, or one that
  does not end in a zero byte, is still refused when found twice.
- A text window found nowhere, or more than once, whose word lay in the saving build's merged
  strings (its legacy table's `strings` lines, `port/state_legacy/README.md`), is found again by
  its whole literal: the bytes from the word to the first zero byte, at a literal start, else as
  the tail of a longer literal. The linker orders the merged literals anew whenever one is added,
  so a short text's window (its neighbours) can be gone while the text is not. Every literal there
  is a whole C string, so any copy reads the same.
- `port/data/reserved/tables.c` reproduces the released builds' loader statics (names, sizes,
  kinds and order) in the game's bss, so the layout hash is again `0x7e3463baa76b43a8`. Its
  function `ico_tables_room`, which `state_host.c` calls so the archive member joins the link,
  returns the room's address. The Android link drops with `--gc-sections` any input section no
  kept section refers to, and a version of the function that returned its own address left the
  room out: the bss ended 0x607 bytes short and the layout hash changed.
- `tools/package_android.sh` and the CI android job open every file the game asks for in the
  built APK, by its exact name, and compare it with the repository's
  (`tools/state_legacy_table.py apkcheck`). A file the loader cannot read is named in the log
  with the reader's reason (`cannot read <table>/sections.txt: ...`).
- The symbols lock in `state_host.c` (`xb_lock`) covers the program's table, which is read
  once, and its units' code hashes, which are computed on first use. It also covers the work
  arrays of the save's record (`build_syms`) and of the check (`xb_probe`, with the legacy
  read). The game thread and one worker, such as the Save states listing's verdict, may
  therefore both check states. `state_xbuild.c` and `state_legacy.c` keep no statics, and a
  legacy table is loaded for each check and freed after it.
- `tools/package_android.sh` fails when the carry-over guard's layout hash is not the one
  `port/state_legacy/layout.txt` records (`tools/android_syms_lines.py layout`).
  `tools/package_win.sh` and CI's `linux` job do the same for the Windows program
  (`layout-windows-x64`), and `tools/package_linux.sh` for the arm64 Linux program
  (`layout-linux-arm64`; `none` while no released arm64 Linux state can resume exactly, which
  prints the hash to record). `gamesec` fails a map with no object in the game's data sections or
  without the reserved room. Given the program's link map, the Windows gate also compares the
  game's sections with the ones the recorded hash's build had
  (`port/state_legacy/layout-windows-x64.txt`, written by `tools/android_syms_lines.py
  layout-rows` from that build's map) and says which: `the same objects at other offsets: the
  range's start alignment` with the first object that moved and the start's residue
  ([Game data ranges](#game-data-ranges)), the first object of another name or size, or the same
  objects where they were (an item inside one changed). If the game's
  data did not change, the link lost or moved an item. If it changed on purpose, the maintainer
  records the new hash there, knowing that the legacy tables' states then cannot resume
  exactly and take the checkpoint path.
- `tools/package_android.sh` then runs the gate on the game's code (above): a game function
  that can hold a paused frame and hashes apart from the newest release table's with no change
  to its source fails the package.

**Format 3 states of earlier code hash rules.** A format 3 record names its own words, but its
code hashes are of the rules of its build's day (rules 2 before rules 3). This build's code
under rules 2 still carries the two gaps above, so a function with a linker patch site in only
one of the two builds would refuse the state. A released Android build of this game data
layout therefore also has a table of format 3 records (`record 3` in its manifest): every
function's code hash under the records' rules (`hash_verify_rules 2`) and the current ones, no
texts, about 160 KB (`tools/state_legacy_table.py build --record 3 --hashes-only`); the newest
release's keeps its symbol file too, which the package gate reads. At the check
(`state_host.c` `xb_probe_locked`, `IcoXbNow.xlate`), when the state's commit text names such a
table: every function of the record must have its row there with the record's own hash, which
proves the table is the saving build's; the table's current-rules hash of each function is then
compared with this build's. The log says which way it went: `state: its code compared through
the legacy table <name>: rules 2 hashes checked, rules 3 compared`, or `state: the legacy table
<name> was not used: it is another build's (the function <f> of the record differs from it);
its code compared under rules 2`. The state file is unchanged: such a table only changes how a
record is compared.

**The package gate on the game's code** (`tools/state_legacy_table.py gate`, run by
`tools/package_android.sh` after the layout gate). Every game function (one whose input
section the link map gives an `ico2/` or `ico/` file) that can hold a paused frame (it reaches
`ico_fiber_yield`, or makes an indirect call, by BL or B through the functions it calls: PLT
entries by the symbol they bind, linker thunks by their target) and whose name is unique in
both, hashed under the current rules from the new library, is compared with the newest release
table's hash. One that differs while its source file did not change since that release
(`git diff <its commit> HEAD -- ico2 ico`) fails the package, named with both hashes: its
release's states saved inside it would take their checkpoint for a change of the build, not of
the game. A gap in the hash rules is fixed in both twins (the tables rebuilt). A game code change
made on purpose with no source change (a compiler or flag change) is recorded in
`port/state_legacy/code_changes.txt` (`changed <table> <function> <hash>`), as
`layout.txt` records a layout change made on purpose. The port's functions a paused game thread
can sit in are gated too: those on the yield chain (they reach `ico_fiber_yield` by BL or B) that
are reached by BL or B from a game function, from `_mco_main` or `fiber_main`, or from a function
whose address the library takes (ADR, an ADRP and a later ADD, a dynamic relocation: a thread's
entry, a callback) unless the next call after the taking is SDL's or `pthread_create` (a host
thread's entry). The graph is of units, never of names: two statics of one name (the render
code's `begin` and the game's) are two units. Linker thunks and erratum patch stubs are left
out. One that differs fails the package (`FAIL the port's <function>`) unless
`code_changes.txt` records it with its new hash: a port change is never explained by its source
file, since the release's states paused inside it take their checkpoint whatever the reason.
`port/state_legacy/not_positions.txt` lists the ones the graph reaches but no state can be saved
inside, each with its proof (the only way it reaches the yield, and why no save is taken then:
a state is saved at the host loop's quiescent point with the game paused past the title); the
gate names them with the proof and does not compare them. A
function ending in a call right before one whose address the code takes is only noted when it
differs ([function pointers](../../port/state_legacy/README.md#function-pointers)). After each Android release, its
`--record 3` table is added (the next release's gate compares with it, and its states compare
through it if the rules change again).

**Windows and Linux.** The erratum patch and the decoder are arm64 matters: x86-64 has no ADRP,
and its masking (`mask_x64`) is the same under every rule (a record of rules 2 compares exactly
as one of rules 3). The x86-64 linkers make no address-dependent patch of this kind; the
x86-64 equivalent risk is an instruction the length decoder does not know (then the rest of
the function hashes raw: it can only hash apart, never alike wrongly) or misreads (a field
masked that is no address, or the reverse), which only a pair of builds shows, as it did here
for arm64. The arm64 Linux program and macOS use rules 3 as Android does. A program linked by
GNU ld with its erratum 843419 fix gets a stub of the same shape, or its ADRP turned into an
ADR, which still hashes apart (whether that link uses the fix is not checked here).

**A word at the start of an anonymous constant.** The linker merges the program's anonymous
constants (`.rodata.cst8`, `.rodata.cst16`) and can order them anew in each link. A word equal to
the address where one such constant starts, after another, gets a window over both (the word
may name the one starting there, or be the end pointer of the one before), and in a later build
the two lie apart: the window is found nowhere. A page-aligned word that no ADRP of a function
on its thread's stack makes (most likely a stale value in a live frame's unwritten slot) is read
this way. Only then, by the owner's choice (made for his Android states: only an Android state
gets it), a second attempt places the word **by content, not proven**: the window's bytes from the word on (at least 8) found exactly once in this build's
read-only data place it there, when they are not one repeated byte (zeros, 0xff or other fill,
whose place says nothing of an object; "exactly once" turns away most other common patterns
itself) and the record holds no page word of that value (an ADRP of a function with a live
frame makes such a page: the page rule decides it, never the bytes). When those bytes lie at
two to eight places here, the one place with the saving build's neighbour is taken, when exactly
one has it: the named item nearest below it is the one the record names for the word (one item
of that name here, ending at or before the word's offset from it there), and the place lies
inside no named item (the end of a sized item counts as outside it). The record's window itself
says the word lay inside no named item in the saving build, since a word inside a variable or a
named constant is recorded by its name; a place inside a named item here (a new shader's code
words that happen to hold the same 8 bytes) is another object. An 8-byte coincidence
could misplace a live pointer, which would show as wrong behaviour after the resume. Each
placement is logged: `state: the read-only word 0x.. (<symbol>+0x.. in the saving build), a word
of <region> at 0x.., placed at 0x.. (<symbol>+0x.. here) by its N bytes from the word on (<bytes>...)
alone (not proven): its two-sided window is found nowhere here`, with `(not proven; they lie at N
places here, this one alone after <symbol> as in the saving build and inside no named item)`
when the neighbour chose among places, and the resume's line counts
them (`N words placed by forward bytes alone, not proven`). The Save states page's verdict
goes through the same check, so such a slot is listed as resuming. Otherwise the refusal says
where the save found the word and whether its bytes from the word on lie here once or more
than once. The check goes on through every function, variable, point and page word, so a refusal names
every obstacle of those kinds: the first in the slot's line, the others in `state: N things block
it, the first named in the slot's refusal line; the others: ...` (a damaged record, another
layout, a block or a pinned record still stops it at once). This applies to every format 3 record (Android, the
Linux and Windows programs) and to an earlier Android version's format 2 record named again with
its legacy table, whose words reach the same check.

**Words nothing names.** Only a word the record confirms is translated: a word in a unit (the
hash rule above), in a game range, a block or a unique variable, or at a start-up value or a
window. A word that lies in the image's range and that nothing in the table names (a code
address outside every unit, a word into writable data that is no block and no unique variable,
such as a static of a repeated name in `.data` or `.bss` (`tools/android_syms_lines.py check`
fails the Android package when one exists), a word into the GOT, a word into the image's headers outside
every section) is counted by the save (`ICO_XB_UNNAMED`, the count and the first such word in the
header; in version 3 the first 16, `ICO_XB_LIST`, with the reason, the section holding it, the
nearest symbol and offset, and what held it: `ico_xb_where` labels each scan with the block's
name, the arena, the game's data or bss, the model tables, the scheduler's table, a fiber slot's
control page or stack), and what it means depends on the saving image's upper half (the `ranges`
record's image start; `ico_xb_check`):

- 0 or 1 (Windows' fixed base 0x140000000, `--disable-dynamicbase` in `CMakeLists.txt`): such
  words are data more often than addresses, since any float from 2.0 to about 572 followed by the
  integer 1 lies in the image (2.0 then 1 is 0x140000000 itself); a headless PAL state laid
  against the Windows program's sections held 203 such words, 140 of them in the DWARF sections
  the range leaves out, none a pointer. They are kept as the numbers they are: the load has no
  span or point for them, so each is left and counted with the words without a translation.
  Such a number lands in read-only data as well (a float from about 2.0 to 5.0 next to a 1 falls in
  the program's sections), so there only a text of at least one character is taken for an address;
  a word into read-only data that is no text, or the empty one (any zero byte), is kept as a number
  (`ICO_XB_WHY_NUMBER`). A number that lands on a text is named as that text, as an address would
  be: translated when the later build holds the text once, refused when it does not.
- Above 1 (Android's library at a randomised 64-bit base): no float next to a small integer
  reaches the image, so such a word is an address the table does not name, and the state is
  refused, pinned to its build (`it holds a program address no symbol names (0x.., N such words):
  the version that saved it left them unnamed`; the save's line already says it loads only into
  its build, and both the save and the refused load list the words, the load from the record).
  Every read-only word is named there by its window, so what pins a state is a code address
  outside every unit or a writable word no symbol of a unique name holds. A version 2 state saved
  by Android's library holds the text words its loader-flag ranges left unnamed (every one did:
  the game's initialised tables hold over two hundred pointers to literals), so it stays refused
  with this reason and no list.
- In the unwind and exception tables (`.eh_frame`, `.eh_frame_hdr`, `.gcc_except_table`, exact
  section names, `ico_xb_plain_section`), at any base: a number. Only the unwinder reads these
  tables, from its own frames during an unwind, and no thread is paused inside one at a save, so no
  word the save scans points there. The save keeps such a word as a plain point (kind 4, its
  section's name in the point) and a load keeps it as the number it is. A phone's state held one:
  a stage's key `proto` in `stageData` (in the game's bss, `stageData+0xB60`, a record's `key`
  field) read as the word `0x6f746f7270`, inside `.eh_frame` of the library mapped at
  `0x6f73342000`. A record made before the plain points left such a word unnamed and its save
  said it loads only into its build; a load reads such a record as kept numbers when its list
  holds every unnamed word, each with the section the saving build's symbol file gave it among
  these three and the reason `in writable data` or `in read-only data`. Any other unnamed word, or
  more than the list's 16, still refuses as above. A build made before the plain points refuses a
  record that holds one (`a point of another kind`) and continues the state from its checkpoint.

What the first case leaves: a number that happens to land on named code or data is read as an
address (translated when that function or variable moved, or a refusal when the function a word
lands in changed). Issue 218 measured it against a released Windows program's map: in five real
states' data (arena, game data, registered blocks; their own host addresses left out), 19 to 152
words a state lie in the Windows image, `{float, 1}` pairs (a keyframe's `{3.149, 1}` reads
0x140498c94), none on a symbol's first byte: 1 to 15 a state inside `.text`, 0 to 17 in the
game's data ranges, the rest in `.rdata` (kept unless a text) and the port's `.bss` (kept unless a
variable). The ones inside the code are kept now: a data structure holds a function's start, never
a byte inside it, so for a state of an image whose upper half is below 0x10 every word of the
arena, the game's data and the registered blocks that lies inside the old code at no span's start
and no point becomes an identity point of the translation (`keep_code_numbers` in `state_host.c`,
`ico_state_code_numbers`), logged `state: slot N from version V: K values in its data lie inside
that version's code at no function's start, numbers next to a small integer rather than addresses
(first 0x.., last 0x..): kept as they are`. Such a value that a thread's stack or the scheduler's
table also holds (it may be a return address there), or more than 4096 of them, sends the state to
its checkpoint instead (`state: slot N: <why>: it continues from its checkpoint`). A number inside
the game's data ranges is still translated by the ranges' displacement (a real pointer into a game
array is the same kind of word): the residue of this case, nothing when the ranges did not move.

**Pinned states.** A state loads only into its own build when its record says so, and the save's
line names why: no symbol table where it was made (`ICO_XB_TABLE` unset: macOS, iOS, a build
without a map); its image below 4 GB (`ICO_XB_LOW_IMAGE`: the Linux program is linked at
0x400000 with `ICO_STATE_FIXED_IMAGE`, and there a PS2 address or a size the game keeps, such as
0x2000000, falls inside the program's named code and data as well, so translating every word that
looks like an address would change numbers; the Windows program sits at 0x140000000 and Android's
library at a 64-bit address, where the game's own 32-bit numbers never reach); or more than the
bounds (`ICO_XB_OVERFLOW`: 16,384 units, 4,096 variables, 4,096 points, 128 blocks, 196,608
distinct words); or, from an image above an upper half of 1, a word nothing names (above).

**A load of another build** (`other_build`, `xb_probe` in `state_host.c`): the header passes
`ico_state_header_check_other_build`; the `syms` and `ranges` sections are read alone and
`ico_xb_check` compares them with this build in this order, the first failure naming the blocker:
the blocks both ways (`the block <name> is missing here`, `exists only here`, `changed size`; a
FRESH block the state lacks is not refused: its offset is `ICO_XB_BLOCK_ABSENT`, the unpack leaves
it as it is and the sections check counts the saved reg and audio sections without it), the
record's flags (pinned, above), this build's table (`this build has no symbol file`), the hash
rules, the layout hash (`the game's data layout changed`), each unit (`the function <name> is
missing here`, `the function <name> changed`), each variable, each point (`the game's start-up
data changed`, `the text "<text>" is missing here`, `the text "<text>" is in more than one place
here`, `the read-only data at <symbol>+0x.. (N bytes) is missing here`, `the symbols record's
window is damaged`). Passed, it builds
the spans (old `[lo, hi]` to new start: a unit `[start, start + size - 1]`, a variable, a block and
the two game ranges with their end included, an overlap cut so the later start wins) and the
points (exact words), and the load runs as for the same build with `rel.xlate` set: the reg and
audio sections unpacked by the blocks' saved offsets, the conservative scan always on. A MODULE
word without a translation is left as it was and counted by its place (a dead frame's word into a
unit this build lacks, a word nothing names); one outside the dead frames refuses the exact resume
(above, **The record**). A size the sections check then refuses (the scheduler's table, a fiber slot) is
another build's change, not damage: refused as `ICO_STATE_OTHER_BUILD`. The self-checks still run
and the backup still comes back on a failure. The listing makes the same check for every slot of
another build, so a slot that would translate shows as loadable.

**What this cannot see.** The check is of the code a frame sits in and the layout of the game's
globals; it is not a proof that the later build means the same by the state:

- A version that changes a function a suspended thread sits in (an actor's loop, a loader, the
  scheduler's own wait, `ico_fiber_yield`) refuses that state. A callee is checked only when a
  frame sits in it: a return address into it is what makes it referenced. A function only
  pointed at is checked for presence, so the later build calls its own version of it.
- A data layout is compared by the symbols and sections the file names: a GNU ld map names global
  variables only, so two static variables of one object that swap places with equal sizes are
  not seen, nor is a variable whose type changes at the same size. The registered blocks are
  compared by name, size and flags: a block whose fields are reordered at the same size is not
  seen. The scheduler's table and the fiber slots are compared by size. Structures in the arena
  are the game's, whose layout the PS2's fixes (`tools/offset_audit.py`).
- A pointer into unnamed writable data is no block, no variable and no point: such a state is
  pinned. A C string found again by its bytes may be another literal with the same text (the same
  bytes, so the game sees the same text).
- A simulation key the later build adds is read as its default in an older state, which loads
  under this run's value either way (the load's line names it, `key=(absent) (now cur)`, once
  the player changed it). A block the later build adds loads only when
  registered FRESH ([The registry](#the-registry)), keeping this run's value.
- Host addresses that are rebuilt rather than saved are untouched by any of this: the vsync hook
  list, the SIF server table and the other host callbacks set up at start-up, files, the
  renderer's handles (the [registry](#the-registry) lists them).

### The carry-over guard

Issue 217: every Android state with a format 2 record was pinned to the build that saved it, and
no test saw it: the unit tests use synthetic images, and nothing looked at the library that ships.
`tools/state_carry_check.py` looks at it. It takes a shipped program and its shipped symbol file
(Android: the unstripped `libmain.so` and `libmain.syms.gz`; Windows: `ico_pc_x64.exe` and its map;
Linux: `ico_pc` and `ico_pc.map`), lays the program out as its loader would (its loadable segments
or sections, its relocations applied) and asks the product's own save code which of the addresses
a state could hold the save can name:

| class | the words | a state holds them |
|---|---|---|
| `init` | every initialised pointer in the game's data range (the start-up snapshot) | always: one unnamed pins every state (exit 1) |
| `table` | every other relocated pointer in the image (constant tables, `.data.rel.ro`, the port's) | when the game copies one into its memory |
| `code` | every address the code computes (arm64 ADRP+ADD and ADR, x86-64 RIP-relative operands) | string literals and tables the code hands out |

The rules are run, not copied: `port/platform/state_carry_probe.c`, built from the same
`state_xbuild.c`, `state_syms.c` and `code_hash.c` the game links (by CMake as
`state_carry_probe`, or by the script with the host compiler where there is no host build), maps the
image at a 64 KB aligned address, reads the symbol file with `ico_symtab_parse` and hands each
class's words to `ico_xb_begin`, `ico_xb_word` and `ico_xb_finish` in batches of
`ICO_XB_MAX_POINTS / 2`; a batch with unnamed words is halved until each stands alone. Whatever
`ico_xb_finish` counts as unnamed is unnamed, so a change to the rules changes the guard's answer
with it. What the script supplies is the loader's view the game reads at run time: the image, code
and read-only ranges of `ico_state_image_range` (`state_check.c`; the save narrows the code range
itself with `ico_xb_image` from the symbol file's code sections, and the probe prints the range it
got and where from), the base the save's number rule judges by (`IcoXbProc.judge_lo`: a PE's own
0x140000000, where a read-only word that is no text is kept as a number; a high address for an ELF,
as the loader places Android's library), the game data ranges of
`game_data_range.c` (ELF sections or `__start_`/`__stop_` symbols; on Windows the map's
`.data$ico_a`, `.data$ico_n` and `.data$ico_z` brackets) and the start-up words
`snap_game_data` copies. The test `state_carry_image` holds that mirror to the real function on the
probe's own executable.

The relocations are read from the dynamic section: RELA, Android's packed `DT_ANDROID_RELA`
("APS2", which the NDK's clang asks lld for on Android targets) and `DT_RELR` / `DT_ANDROID_RELR`
(and a PE's base relocations). A game data range in which no initialised pointer is found cannot be
judged (status 2): its relocations were not read, and a pass on nothing would be vacuous.

Exit status: 0 every `init` word is named; 1 an `init` word is not (each listed); 2 the program or
symbol file could not be judged; 3 the program's states never carry over by design (an image fixed
below 4 GB: the Linux x86-64 program, `ICO_XB_LOW_IMAGE`). A report reads:

```
  init     529 targets:    315 named,    214 unnamed
      (275 words of the game data hold them)
      unnamed 0x20619d in .rodata+0x65f6d, no symbol (0x62a1d past the end of rd__enumerate_reachable_date.kBlends) "On" (3 bytes); held by debugOffOnName+0x8, debugShadowName+0x0
```

that is: the target's link address, its section and offset, the symbol holding it (or how far past
the nearest one it lies), its text when it is one, the save's reason (`ico_xb_why_text`, from the
probe; the example is the frozen copy's, which gives none) and the game variables holding it. On
Windows the `table` and `code` classes count the read-only words that are no text among the
unnamed, with the reason "kept as one": the product's rule, not a fault of the program. The `table`
and `code` classes list their first `--list` (64) unnamed targets and count the rest.

Where it runs: `tools/package_android.sh` (on the unstripped library and the table it is about to
put in the APK; the report is staged as `dist/stage/android/carry.txt`) and `tools/package_win.sh`
(on the staged program and map) fail the package on any status but 0; `tools/package_linux.sh`
accepts 0 and 3 for the x86-64 program (fixed below 4 GB) and 0 only for the arm64 one, which is
position-independent and judged like the others. CI's `linux` job judges the win-x64 program it cross-builds and the `android` job
the debug APK's library (with the table `write-syms` writes: the same lines
`package_android.sh` writes, its `section` lines and file column included, checked byte for byte
on a shipped library and on the Linux program). macOS and iOS ship no symbol file inside the bundle, so their states
carry no table (`ICO_XB_TABLE`) and load only into their own build; the guard does not run there.

`--rules format2` judges with a frozen Python copy of the rules the releases that write format 2
records applied, to say what an old release's states could do. On the shipped Android libraries
it reports issue 217's diagnosis exactly: 214 unnamed targets held by 275 words of the game data,
all C strings of `.rodata` inside the one R+E segment. On the shipped Windows program it reports
none (its `.rdata` is a read-only section of its own).

The `table` and `code` classes of an Android library list, besides texts, the PLT stubs' slots in
`.got.plt` (an address only the stub computes into a scratch register, never handed to the game)
and anonymous `.data.rel.ro` objects the port's data descriptors (`rows_*`, `record_*` of
`table_desc.c`) point at: writable data no unique symbol names, which a state would pin if the
game's memory ever held such a pointer.

What the guard cannot see: addresses made only at run time (heap blocks, a pointer computed by
arithmetic, a text a thread holds in a register: issue 217's run-time texts are `code` words when
the code computes them, not when they come from a table it walks) and whether a given state
holds a `table` or `code` word.

### Saving and loading

`port/game/state_host.c` (the program, both builds; `port/game/state_rules.c` holds the
decisions without the game, unit-tested by `state_host`) implements `state.h`. Requests
(`ico_state_request_save/load/delete`, from the Save states page's host in `main_host.c`, the Save state
and Load state shortcuts in `window_host.c` (`shortcut_dispatch`)) are latched and performed by `ico_state_host_poll`, which `main_host.c`
calls right after `ico_host_step`: every game fiber waits in a kernel call, the scheduler is not
dispatching, no interrupt or host call is open. The first call checks the build once: not a
sanitizer build, the fibers on minicoro's assembly backend, `ico_state_register_port` complete,
`ico_game_data_ranges_verify` passed, the image found, the arena and the pool there, a folder
under the pref dir (`<pref>/states/<slug>`, the files folder on Android); else save states are off
for the run (`ico_state_available` 0, the reason in `ico_state_off_reason` and the log).

**The conditions** (`ico_state_conditions`, in this order): save states on; for a save, the
pause menu or a port page over it (`systemStatus[5]` set, past the title stage, the current
layout the disc's pause layout or a port layout); no stage switch (`systemStatus[6]` 0); no memory
card command (`ico_mc_host_pending`); the drive idle (`ico_cdvd_host_idle`: no command waiting
for a vsync, no thread in `sceCdSync(0)`, no stream); no movie (`ico_movie_open`); not photo mode,
the Extras credits or the music gallery. A load needs no pause: it runs from the title's Extras
page too. The replay capsule's anchor ([REPLAY_CAPSULE.md](REPLAY_CAPSULE.md)) is the same copy, kept in
memory, taken at a stage change or a card save under the load's conditions (no pause rule) and
written to `capsule-a.ics` or `capsule-b.ics` only for a report; it is never a slot.

**A save** copies, at the poll: the audio blocks under `ico_audio_lock`, then the arena, the two
game data ranges, the other registered blocks, the scheduler's tables and each live fiber
(`ico_sched_state_save`: its control block page and its stack from the deepest word the stack
ever held, and at least from the saved stack pointer minus 128 bytes, to the top: [Save state
images](#save-state-images)), `pobjImageTables`' block when a model is being loaded, and the
ranges (the image, the arena, the pool and its slot size, the game data, the pobj block, whether
each was pinned or fixed, the renderer's highest mesh generation, the game thread's thread
pointer and stack guard). The header gets the identity, the disc,
the simulation keys, the time, the play time, the stage, the Main tick and the vsync count.
`ico_state_file_write` packs and writes on its thread; the next polls collect the result (the
popup and the `saved` line come then). The copy is about 55 MB at most and is freed when the
write is collected. In the window build the slot's picture is the pause picture, copied to
`slot<n>.png` on a thread (`ico_state_copy_file`, through `slot<n>.png.tmp` and a rename), or, when
there is none, the next frame presented after the save.

**The pause picture** (`port/game/state_host.c` `shot_poll`, the decisions in `state_rules.h`
`ico_state_shot_step`): the game as it was the moment before the pause menu came up, without the
menu. The pause layout (PAL 57) draws its backdrop, a full-frame black sprite at its `colA` 0.6
(alpha 76 of 128), from its first frame on and unfaded (`ico2/common/src/layout_texture.c`
`display_primary_texture_layout` draws it before `texture_fading`); its procs, the port's
`entryProc` among them, first run in its second tick (`fadeState` 1), when the rows are at 1/L of
their alpha. So no frame of the menu itself is clean, and the picture is taken one tick earlier:
the poll after the tick in which `la_game_loop` switched play to the pause menu (the layout was
`layout_play` at the poll before and is `layout_pause` now) asks the renderer for the next present
of a frame begun by then (`rd_capture_shot`, [DISPLAY.md](DISPLAY.md#presentation)), which is that tick's frame
(Frame rate Original: its own present at the next flip) or the one before it blended (the presents
between ticks run one tick behind). A present of the next frame, the first with the backdrop,
drops the request instead (a minimized window, a late skip). The renderer hands the presentation
box's pixels (the picture without the bars, at its own shape and the output's size, the CRT
filter's picture under the filter, never the port's popups); a thread box-filters them to at most
960 x 960 (`ico_state_thumb_size`, `ICO_STATE_THUMB_W`/`_H`; 960 x 540 at 16:9, at most 2.8 MB as
a stored PNG, inside the page's 8 MB read) and writes `<states>/<disc>/pause.png`. The picture is
the game's until the game is back on the play layout (`shot_forget`) or a state is loaded, so a
save from the pause menu, Options or Extras over it, or the Save states page, by the Save state shortcut or the page,
gets it; every save in that pause gets the same one. A load (`shot_from_slot`) drops the picture
of the game before it (one still being written is waited for and dropped) and copies the loaded
slot's own picture to `pause.png` on the same writer thread (`ico_state_picture_to_pause`, its
size read from the PNG header for the log), so a save made after the load in the same pause gets
the game as loaded.

Without a pause picture (none taken yet, the request dropped, the loaded slot without one, the
write or the copy failed or still running) the slot's picture is the frame presented after the
save, as before:
`window_pictures.c` reads the DISPLAY target (`rd_read_display`) once `ico_state_wants_thumbnail` says
so and hands it to `ico_state_thumbnail`, which box-filters it to the presentation box's shape
(`rd_present_box_size`: DISPLAY has half the lines it is shown with) at most 960 wide and writes
`slot<n>.png` on a thread of its own (the pause menu is in it). No picture within about two
seconds (a minimized window): none, logged. Until the picture is written (or copied) a second save
is refused as busy (`the last save's picture is still being taken`), so the first slot keeps its
picture, and a delete of that slot drops the picture still to come first (`state: slot N's picture
still to come dropped (the slot is deleted)`; review finding 11).

**A load** first collects a write in flight, checks the conditions, reads the header and checks
it against this run's (`ico_state_header_check`), inflates every section into new buffers and
checks their sizes against this build's and the ranges' thread pointer and stack guard against
what the platform needs (`ico_state_proc_check`), then, under `ico_audio_lock`:

1. the textures' live serial counter read (`tex_HostNextSerial`, the window build), the packet
   scratch block freed (`pac_HostStateFixup(1)`), the live `pobjImageTables` block kept aside;
2. the backup: copies of the arena, the game data, the registered blocks and the scheduler with
   its fibers;
3. the game data, the arena and the registered blocks copied in; the scheduler and its fibers
   put back with the relocation (`ico_sched_state_restore`, which discards the live fibers);
4. when any range moved or the thread pointer or the stack guard differs, the conservative scan
   over the arena, the game data, every SCAN block
   and the copy of the pobj block; then the scratch pointer the game data brought back forgotten
   (`pac_HostStateFixup(0)`) and the pobj copy installed (`PObj_SetImageTables`);
5. the self-checks (`ico_state_reloc_check`, heap root `ios_partition_root`); a failure, or a
   scheduler that would not restore, puts the backup back (the scheduler restored from its copy
   with nothing moved), frees the pobj copy and refuses with `ICO_STATE_SELF_CHECK`: the game goes
   on as before;
6. committed: the old pobj block freed, every loaded texture given a new serial above both runs'
   (`tex_HostReserialAll`), every VU mesh retired and the mesh generations put above the saving
   run's (`rd_drop_vu_meshes`, so no packet's old mesh id names a mesh made after the load), the
   scene latch cleared so the next frame remakes the scene targets (`gsb_HostSceneRelatch`).

Then, unlocked: the audio output's queue dropped (`ico_audio_host_flush`,
[AUDIO.md](AUDIO.md)), the cached voice volumes issued again under the gains now; a camera cut at
the load and again at the next poll, so the presenter does not blend the old picture into the
restored one ([WORK_BUFFERS.md](WORK_BUFFERS.md)); the game-state view's baseline taken again
(`ico_gs_rebaseline`, the run's and the session's counters kept: [DIVERGENCES.md](DIVERGENCES.md));
the achievements' per-tick poll told the Main tick went back (`ico_ach_host_state_loaded`); the pad
recording's line `# state loaded slot N (Main tick T)`; the menu told
(`ui_settings_sync_after_state_load`); the simulation's FP mode set again. The Main tick and the
pad script's position are CLOCK blocks: a load rewinds them with the game. The memory peak of a
load is the staging and the backup, about 110 MB.

**A load the exact path refuses** (another version's or another platform's state, a format 1
state, the restore's self-check after the backup is back, a damaged section the checkpoint does not
need) continues the game from the checkpoint the state holds, through the game's own load for a
card save at the end of the next Main tick (`port/save/state_checkpoint.h`,
`port/game/state_checkpoint_live.c`, `ico_host_set_main_tick_hook`): nothing of the exact path
is applied, the stage changes to the checkpoint's. Each save writes a `ckpt` section, the
places of the checkpoint's globals in the two game ranges; the exact load reads no `ckpt` (a
state without one loads as before). Another disc, a Permadeath journey and the moment's conditions
stay refused. The way, the table of the released builds and the log lines:
[SAVES.md](SAVES.md#loading-a-state-from-its-checkpoint).

**Delete** removes `slot<n>.ics` and `slot<n>.png`. **The listing** (`ico_state_list`) reads the
four headers and checks each against this run (`loadable`, `why_not`; a slot of another build of
this format is checked through its `syms` section, [Across versions](#across-versions); a slot it
refuses, and a slot of another platform, then through its checkpoint: loadable with `checkpoint`
set when one can be continued), cached until a save, a load, a delete or a change of the
simulation keys.

**The [dev] keys** (`main_host.c` reads them, `ico_state_dev_set`): `state_save_at = "<tick>:<slot>"`
and `state_load_at = "<tick>:<slot>"` save and load once when the Main tick reaches the value
(the save under the same conditions as any other, so the game must be paused);
`state_hash_at = "<tick>"` logs `state: hash <xxh3-64> of arena+gdata+gbss at tick N` each time the
tick reaches it (again after a load brought the tick back), and `state_dump_at = "<tick>"` writes
the three regions raw at the same moments to `<states folder>/dump-<tick>-<k>/` (`arena.bin`,
`gdata.bin`, `gbss.bin`; `regions.txt` with each region's address, size and hash and the
addresses of `systemStatus` and `stage_no` for the link map; `masked.txt` with every range the
hash left out). `tools/state_region_diff.py <a> <b> <ico_pc.map> [--elf <program>]` compares two
dumps outside the masked ranges and names the differing bytes of the game's data and bss by
symbol (the link map's globals; with `--elf`, `nm`'s statics and sizes too) and the arena's by
offset (the EE address). The headless round trip uses them.

**The hash rule.** The round trip compares the game's state, not the host's: the hash
(`port/platform/state_hash.c`) is XXH3-64 over a copy of each region in which the words that hold
the host's values are zero, so two runs of the same play hash alike although the host gave them
other addresses and handles. Typed first: the model tables block's pointer (`PObj.c`
`PObj_HostStateWord`) and, in the window build, the packet scratch stream's words (`Packet.c`
`pac_HostStateWords`: its pointer, capacity, last batches and declined pack hash), the textures'
host record (`Texture.c` `tex_HostStateBlock`: serials, cache bindings, the CLUT snapshot, the
pack state) and every packet's mesh id field (`rd_mesh.h` `rd_vu_mesh_note_field`, the latest id
written per field, reported while the field still holds it). Then the catch-all: every aligned
8-byte word whose value lies in a host block noted this run (each model tables block seen at a
poll or a load: the part records in the arena point into it). The image, arena and pool pointers
stay in the hash: they are the game's own, the same in both runs of one process (and across
processes on a fixed image with a pinned arena and pool). `state: hash masked N pointer words, M host ids at tick T (...)` follows each
hash with the counts and the three regions' hashes. With nothing to leave out the hash is the
plain XXH3-64 of the regions' XXH3-64s. What it cannot mask is the game storing garbage, a
local it never set copied into its memory: the restored fiber stacks hold the saved run's dead
frames byte for byte ([Save state images](#save-state-images)), but host code that runs on a
game thread's stack (a log line's formatting) leaves other bytes there in another run. A dump's
diff names such a symbol; the cure is in the game's code. `gcc -O2 -Wmaybe-uninitialized` over
the game lists the reads of unset locals the compiler sees (`camera-ico2.c`'s monitor camera,
`matrixDrive.c`, `way_sys.c`, `BgAnimation.c`, `cdvd.c`, `fieldCollision.c`).

**Log lines** (prefix `state:`):

| line | when |
| --- | --- |
| `state: save states on: <n> blocks (<bytes> bytes, <bytes> of them audio), build id <16 hex>, <fixed image\|relocatable image>, arena <pinned\|not pinned>, fiber pool <pinned\|not pinned>, <thread pointer recorded[, stack guard recorded]\|stack guard recorded\|no thread pointer needed>, folder <dir>` | once, the first poll |
| `state: a later run moves a state's addresses only where their upper half is at least 0x10: the image 0x..-0x.. (upper half 0x..: <fixed or pinned: the same address in a later run\|moved by the scan when elsewhere\|below the bound: when elsewhere, a load continues from the checkpoint>), the arena at 0x.. (0x..: ...), the fiber pool at 0x.. (0x..: ...)` | once, after the `save states on` line ([Relocation](#relocation)) |
| `state: save states are off: <reason>` | once, instead of the line above |
| `state: the game's data ranges are not bracketed on this build (<why>): save states are off` | once, the verify failed |
| `state: saved slot N (<path>): arena <raw> -> <packed>, gdata ..., gbss ..., reg ..., audio ..., sched ..., fibers ..., pobj ..., ranges ..., syms ...; <k> fibers; copy <ms> ms, write <ms> ms, file <bytes> bytes` | a save written |
| `state: slot N can carry over to a later version that keeps U functions (P with a thread inside), D data symbols (M of a repeated name, by their contents), K start-up values and texts (R of them read-only data found by its bytes, T texts), B blocks and the game's data layout (W program words, X of them naming nothing and kept as numbers, first 0x..; G page words of the threads, A ADRPs making them; code from <the symbol file's sections\|the loader's segments>; record <bytes> bytes in <ms> ms)`, or `state: slot N loads only into this build: <why> (W program words, B blocks; X naming nothing, first 0x..)` | after each `saved` line: the `syms` record ([Across versions](#across-versions)) |
| `state: slot N saved: word I of X named by nothing: 0x.., <reason>; section <name\|none named>, <symbol\|no symbol>+0x..; found in <the block B\|the arena\|the game's data\|the game's bss\|the model tables\|the scheduler's table\|fiber slot S's control page\|fiber slot S's stack\|a place not recorded> at 0x..` | after a `loads only into this build` line for words nothing names: the first 16 |
| `state: slot N refused: word I of X named by nothing: ...` (the same words) | a load refused for words nothing names, from a version 3 state's list, before the `refused` line |
| `state: slot N: W words lie in the program's unwind tables, where no pointer aims (first 0x.., in <section>): numbers, kept as they are` | after a save's carry-over line when the record holds plain points |
| `state: W words of the state lay in the saving build's unwind tables, where no pointer aims (first 0x.., in <section>): numbers, kept as they are` | each time another build's state is checked (the listing's verdict or a load's) and the check kept such words (its plain points, or an older record's listed words), whatever the verdict |
| `state: symbols: N functions, M data symbols, K game data items (layout <hash>) from <file> in T ms, S KB; the code 0x..-0x.. from <its code sections\|the loader's segments (it names no code section)> (C sections)`, or `state: symbols: none (<file>: <why>); a state saved here loads only into this build, and no other build's state loads here` | once, at the first save, load or listing that needs the table |
| `state: slot N was saved by version <v>, this is <v>: everything it points into is unchanged here, so it is translated (U functions, D data symbols, K start-up values and texts, S spans, P points; L dead-frame words without one; X words naming nothing kept as numbers, first 0x..)` and, after the `loaded` line, `state: slot N from version <commit>: M program words in dead stack frames had no translation and were left as they were (first 0x..); 0 in live memory` | a load of another build's state |
| `state: slot N: P pointers into merged constants found again by their whole constant; G variables grown at their end since it was saved, their old bytes where they were (<first>: <name> (<old> -> <new> bytes), or none); W variables found by the name the symbol file's was lines give them here; L texts found again by their whole literal (the saving build's merged strings); O words found by the compiler-private object that held them (a switch or lookup table)` | a load of another build's state that used any of these rules |
| `state: the legacy table <name> gives no compiler-private objects (<why>\|a table built before they were recorded): its version's switch and lookup tables are found by their windows alone` | the first probe of a state whose version's table has no `locals.z` (once per table in a row) |
| `state: the legacy table <name> gives no merged strings (<why>\|a table built before they were recorded): its version's texts are found by their windows alone` | the first probe of a state whose version's table has no `strings` lines (once per table in a row) |
| `state: slot N (saved by <commit>) loads here`, or `... cannot be loaded here: <v> -> <v>: <blocker>` | each listing, per slot of another build |
| `state: slot N cannot be moved into this run exactly: the <program's image\|arena\|fiber pool> it was saved with (0x..-0x..) lies elsewhere now (+0x..) and its addresses' upper half 0x.. is below 0x10, where the game's own pairs of numbers read as addresses in it (W words of the saved arena lie in it; which of them are addresses cannot be told), so nothing is moved and it continues from its checkpoint` | a load refused before its restore ([Relocation](#relocation)); the checkpoint's line follows |
| `state: slot N from version V: K values in its data lie inside that version's code at no function's start, numbers next to a small integer rather than addresses (first 0x.., last 0x..): kept as they are`, or `state: slot N: <why>: it continues from its checkpoint` | a load of another build's state from an image below 0x10 (Windows; [Across versions](#across-versions)) |
| `state: slot N was saved with other settings (key=saved (now cur), ...): it loads under this run's` | a load whose simulation keys differ from this run's, every difference named; none for a key a later version added at its default, a retired row, or unset against the default's text ([Validity](#validity)) |
| `variants: after the load <switch> A -> B (<its variant's value\|the game's own value> in this run; the state was saved with another value)`, `door: after the load the doorway fix is off in this run: the state's grace (N frames left, back to stage S) ended`, `settings: after the load the hold type is this run's A again (the state had B)`, `settings: after the load the game's language is this run's L again (the state had M)`, `settings: after the load developer mode is off in this run: the Debug menu is closed`, `variants: the state was saved in developer mode: achievements are off for this run (debug_menu), as after a use of the Debug menu`, `yorda look: the look ended (a state loaded)`, `state: slot N runs at 50 Hz as it was saved; the video mode set (60 Hz) applies from the next start (config.toml unchanged)` | a load, each only for what it changed ([Validity](#validity): the keys' carry) |
| `state: loaded slot N (saved at Main tick T, stage S): deltas module +0x0 (fixed image), arena +0x0 (pinned), pool +0x0 (pinned), pobj ... ; words rewritten [(nothing moved)] arena .., gdata .., gbss .., registry .., pobj ..; thread pointer 0x<old>->0x<new>[ unchanged\| not recorded\| not needed] (K words), stack guard[ unchanged\| not recorded\| not needed] (M words); checks P partitions, B blocks, T threads, H handlers; K fibers; apply <ms> ms` | a load done |
| `state: refused <save\|load\|delete> slot N: <reason>[: <detail>]` | every refusal: save states off, not on the pause menu, a stage switch, the card, the disc, a movie, another mode (photo mode, the credits, the music gallery), the slot empty, a damaged file, another build (its commit; `no thread-pointer record` for a state without the saving process's thread pointer or stack guard where the platform needs them; for a state this build cannot translate `<saved commit> -> <commit here>: <blocker>`, the blocker as [Across versions](#across-versions) words it, or `made before save states could carry over to later versions (format 1)`), another disc, another platform, the self-checks (the failing check; the backup restored), the file not written (why), busy |
| `state: slot N (version V, P) cannot resume where it was saved (<refusal>): it continues from its last checkpoint, stage S (saved in stage T), found by <the state's own record\|the table's <release> <platform> (<asset>)\|the layout of <release> <platform>, which its bytes confirm (K layouts agree)\|its bytes: ...>; the game's own load runs at the end of the next Main tick`, then `state: slot N continues from its checkpoint at Main tick M: the game's own load from <the title\|play (as End Game)>, to stage S; option words ..., preview ..., difficulty ...`; or `... and its checkpoint cannot be loaded either: <why>` | a load the exact path refused ([SAVES.md](SAVES.md#loading-a-state-from-its-checkpoint)) |
| `state: each state names its checkpoint (a later version continues it from there): gameSysMainSaveBuff gbss+0x.., systemStatus gdata+0x.., ...` | once, the first save |
| `state: deleted slot N` | a delete |
| `state: slot N's picture written (<path>, WxH, the pause picture\|the frame after the save)`, `... could not be written`, `state: slot N has no picture (no frame was presented)` | the picture |
| `state: slot N's picture: the frame after the save (no pause picture: <why>)` | a save without a pause picture: none taken since the program started, the frame before the pause menu still to come or not presented, still being written, could not be written, the game went back to play, a state was loaded, no renderer |
| `state: the pause picture: the game before the pause menu, WxH from the WxH picture, written in <ms> ms (<path>; picture N)` (the first 8, then every 100th), `state: the pause picture could not be written (<path>)` | the pause menu opened from play |
| `state: the pause picture: slot N's own, the game as loaded, WxH, copied in <ms> ms (<path>)`, `state: the pause picture: slot N's picture could not be copied (none, or unreadable): a save before going back to play takes the frame after it` | a load (the loaded slot's picture becomes the pause picture) |
| `state: slot N was saved before K of the blocks registered here existed (<names>): they start from this run's values` | a load of another build's state without FRESH blocks this build registers ([The registry](#the-registry)) |
| `rd: state picture: WxH from the WxH output (the box at X,Y), read back in <ms> ms`, `rd: state picture: not taken: the first present after the request showed frame F, later than frame G it asked for` or `...: no copy of the WxH output` (the first 8, then every 100th) | the renderer's side of the pause picture |
| `state: [dev] save at Main tick ..., load at ..., hash at ...` and `state: hash ...` | the [dev] keys |
| `state: hash masked N pointer words, M host ids at tick T (H host blocks, region hashes arena .. gdata .. gbss ..)` | after each `state: hash` line: what the hash left out (the hash rule) |
| `state: [dev] dump of arena+gdata+gbss at Main tick T`, `state: dumped arena+gdata+gbss at tick T to <dir> (hash .., masked N pointer words, M host ids)[: a file could not be written]` | `[dev] state_dump_at` |
| `audio: the output's queue dropped after a save state's load` | a load in the window build |
| `stats: the baseline taken again after a save state's load (stage S); the run's counters kept` | a load |

With developer mode on, the scan logs each moved word (`state: moved the word at ...`).

## Register pages

`port/compat/eeregs.h` gives the EE's register names (`T0_COUNT`, `D2_CHCR`, `GIF_STAT`, `GS_CSR`,
...) as pointers into two blocks, `ico_hw_eeio` (the 64 KB EE I/O page at 0x10000000) and
`ico_hw_gs` (the GS privileged page at 0x12000000), each name at its EE address minus the block base
(`port/platform/hwregs.c`). A store lands in the block and a load reads it back; nothing reacts. The
code that waited on hardware is replaced by the library that owns the hardware: the vsync waits are
busy waits on the scheduler (above), `sceGsSyncPath` reports every path drained, `sceDmaSend` sends
nothing (`port/null/gfx_null.c` (`sceGsSyncPath`, `sceDmaSend`)), and the movie player's
[IPU](ARCHITECTURE.md#terms) and DMA register code is not compiled (`cmake/IcoSources.cmake`
(`ICO_EE_ONLY_SOURCES`)). Two registers do change on the host: the host loop's `GS_CSR.FIELD`
(`ico2/common/src/main.c` (`ico_vsync`)) and the timer counters (below).

## Floating-point environment

`ico_fpenv_sim_enter` sets the host FPU to round toward zero with flush-to-zero and
denormals-are-zero (MXCSR `0x1F80 | RC=toward zero | FTZ | DAZ` on x86-64; FPCR RMode toward zero
and FZ on arm64), the closest IEEE mode to the EE's FPU; `ico_fpenv_host_enter` puts back round to
nearest with every exception masked for host code (`port/platform/fpenv.c`). Any other architecture
is a compile error. With `ICO_FPTRAP` (the `fptrap` CMake preset) the divide-by-zero and invalid
exceptions are unmasked in simulation mode, so the first such operation stops the program at the
instruction (`port/platform/fpenv.h`).

The fiber switch does not save MXCSR or FPCR on minicoro's assembly backend, and its Windows fiber
backend gives each fiber an FP state of its own; so the scheduler runs a start hook,
`ico_fpenv_sim_enter`, at the top of every fiber (`port/platform/fiber.h`;
`port/platform/sched.h` (`ico_sched_set_fiber_start_hook`)), and `ico_host_step` enters the
simulation mode again before the vsync and after the audio push (`port/platform/host_loop.c`).
`ico_sched_call_on_host` brackets its host function with the host mode
(`port/platform/sched.h`).

## Clocks and EE timers

`sceCdReadClock` reports the host's local wall clock, or 2002-01-01 00:00:00 when the clock is
fixed, so trace runs and the save serial (which packs this clock) are reproducible
(`port/platform/clock.h` (`ico_clock_now`); `port/data/cdvd_host.c` (`sceCdReadClock`)). The clock
is fixed unless `ICO_FIXED_CLOCK` is `0`; `host_config.c` sets that variable from
`[dev] fixed_clock`, else fixed for the headless build or a trace written to an explicit path
(`port/platform/host_config.h` (`ico_host_fixed_clock`)).

The EE timers T0 to T3 are counters in `ico_hw_eeio`. A vsync callback advances each one whose
mode's CUE bit is set, at the rate its CLKS field selects (bus clock 147.456 MHz, /16, /256, or
the horizontal blank), 16 bits wide, setting the overflow flag on a wrap; a write by the game is
kept (`port/platform/clock.h` (`ico_clock_timers_step`)). The rate follows the game's video mode
word (`ico_clock_set_mode_word`, called by `ico_host_init`). The callback is registered by the
first libscf call of the boot (`port/config/sysconf.c`; `ico_clock_timers_attach`).

## Folders, ico-pc.ini and the user folder

Three places matter (`port/platform/host_config.h`):

- the executable's folder (`ico_host_exe_dir`): `ico-pc.ini` and `logs/` beside the program on
  Windows and Linux;
- the [user folder](ARCHITECTURE.md#terms) (`ico_host_pref_dir`): `config.toml`, `achievements.toml`, the memory cards
  (`memcard/`, `memcard-preview/`), the save states (`states/<disc slug>/`, [above](#the-file)), the extracted `ico.o2r`, `ico-jpn.o2r` and `ico-kor.o2r`, `dumps/`, the developer `dev/` folder; a restore waiting for the next start (`backup-restore/`, [Backups](#backups)). In the window build
  it is SDL's `SDL_GetPrefPath("ico-pc", "ico-pc")`; in the headless build and the tests, which have
  no SDL, the executable's folder (`port/platform/host_config.c` (`ico_host_pref_dir`);
  `port/config/CMakeLists.txt` (`ICO_HOST_SDL_PREFPATH`));
- the disc image, found beside the executable (`Ico_PAL`, `Ico_JPN` or `Ico_KOR`, `.iso`, `.chd`, `.bin` or
  `.cue`), through `iso=`, `$ICO_ISO`, the same names under `baserom/` in the working folder, or a
  file dialog whose answer is saved as `iso=` (`port/platform/main_host.c` (`find_iso`,
  `image_names`)).

Per platform:

| platform | ini and logs | user folder |
| --- | --- | --- |
| Windows, Linux (window build) | beside the executable | SDL's pref path, or `userdata/` in portable mode |
| Linux AppImage | beside the AppImage file | SDL's pref path, or `userdata/` beside the AppImage file in portable mode |
| macOS app | the user folder (`port/platform/host_config.h` (`ico_host_ini_path`, `ico_host_logs_dir`)) | SDL's pref path, or `userdata/` beside the executable inside the bundle in portable mode |
| headless build | beside the executable | the executable's folder |
| Android | the app's files folder | the same folder, always |
| iOS | the app's Documents folder | the same folder, always |

Portable mode makes the user folder `userdata/` beside the executable, created if missing: on with
`portable=1` in `ico-pc.ini` or when that folder already exists, off with `portable=0`
(`port/platform/host_config.c` (`portable_dir`, `ico_host_portable_value`)). A folder that cannot
be made falls back to the normal user folder with one log line. The Android and iOS builds are
compiled with `ICO_HOST_FORCE_PORTABLE`: the user folder is the executable's folder itself (the
app's files folder on Android, Documents on iOS), and a `portable=` line is logged as ignored
(`port/platform/host_config.c` (`ico_host_set_portable`); `CMakeLists.txt` (the Android and iOS
targets)). The Android layout is listed in `port/platform/android/android_paths.h`: everything in
the files folder (shared storage when writable), the Vulkan pipeline cache in the cache folder.

An AppImage (the Linux package's single file, `tools/package_linux.sh`) runs the program from a
read-only mount of the file (or a temporary copy with `--appimage-extract-and-run`): the runtime
sets `APPIMAGE` to the file's full path and `APPDIR` to the mount. `ico_host_exe_dir` returns the
folder of `APPIMAGE` instead of the mount's `usr/bin` when `APPIMAGE` is a full path to a file,
`APPDIR` is set, not the root folder, and, resolved with `realpath`, a folder that
`/proc/self/exe` lies under; anything else leaves `/proc/self/exe`'s folder, so a stray `APPIMAGE`
in the environment moves nothing (`port/platform/host_fs.h` (`ico_appimage_file`);
`port/platform/host_config.c` (`ico_host_exe_dir`)). Everything "beside the program" follows the
file: `ico-pc.ini` (the first start's `iso=` is saved there), `logs/`, `userdata/` (portable mode,
by the folder or by `portable=1`), the disc image found by name, relative `iso=` and card paths,
and the texture, model and ReShade folders. The link map is read beside `/proc/self/exe`, inside
the mount (`port/platform/diag_host.c` (`sym_open_default`)). A restart (after a driver crash, or
the desktop's restart after a device loss) executes the AppImage file, not the mounted program: the
runtime keeps the mount only while its keep-alive pipe has a reader, the restart's `execve` closes
it (`relaunch_now` marks every descriptor close-on-exec), and the program in a mount that ended
cannot load its libraries; the file mounts itself again and sets `APPIMAGE` and `APPDIR` anew,
with the same arguments and process id (`port/platform/diag_host.c` (`ico_diag_prepare_relaunch`,
`ico_diag_relaunch_program`)). The start logs `ico_pc: AppImage <file>; program folder <dir>; a
restart starts the AppImage again`, or, for an `APPIMAGE` that is not trusted,
`ico_pc: APPIMAGE=<value> is not used (<reason>)` (`port/platform/main_host.c` (`host_main`)).

When `logs/` beside the program cannot be made (an AppImage or a program folder the player cannot
write to), the logs go to `<user folder>/logs` with the line `ico_pc: the logs folder <dir> cannot
be made (<error>); the logs are in <dir>`, and every later `ico_host_logs_dir` names that folder
(`port/platform/host_config.h` (`ico_host_set_logs_dir`); `port/platform/main_host.c` (`host_main`)).
Only when that fails too does the log go to the console.

### Backups

Options > Extras > Back up your data and Restore from a backup move the player's own data in one
zip (`port/platform/backup.h`, header comment). A backup holds, from the user folder: every
folder named `memcard` or `memcard` followed by letters, digits, `-` or `_` (`memcard`,
`memcard-preview`), `states/` without a slot's developer dumps (`states/<slug>/dump-*`),
`config.toml`, `achievements.toml`, `difficulty.toml`; never a file still being written (`*.tmp`, `*.part`), the
logs, `ico-pc.ini` (this device's disc image and folders), the pipeline caches, `dumps/`, the
texture and model packs or the extracted game data (`backup.c` (`top_visit`, `collect_add`)). A
card folder that `saves=` or `[paths] saves` puts outside the user folder is not in it; the start
of the window build logs `backup: the memory card folder <dir> is outside the user folder <dir>:
a backup does not hold it` (`backup_host.c` (`ico_backup_host_install`)).

**The zip.** miniz through `host_fs.h`'s streams: save states and pictures stored (already
packed), the rest deflated at the fastest level, each entry with its file's time; then
`backup.txt`, the manifest, last, with the figures of what went in:

```
ICO PC backup 1
version <label>         (the version label; "development" for a development build)
commit <commit>
platform windows-x64    (state_file.h ico_state_platform_tag)
disc pal                (the disc played when it was made)
discs pal jpn           (that disc and each states/<slug> folder)
time <seconds since 1970>
files <entries but the manifest>
bytes <their size, uncompressed>
```

The zip is written as `<name>.part`, synced and renamed over `<name>` (`ico_backup_write`). The size
of each file is the open file's, so a file replaced while the backup runs (the achievements'
writer renames a new one in) goes in whole. A busy memory card (`ico_mc_host_pending`) or a save
state write in flight (`ico_state_file_busy`) refuses it before anything is read.

**The checks** (`ico_backup_inspect`, and again when a restore unpacks): the file is a zip with a
`backup.txt` whose first line is `ICO PC backup <n>` (else `NOT_BACKUP`), `n` at most
`ICO_BACKUP_FORMAT` (else `NEWER`); every entry's name is one a backup may hold
(`ico_backup_name_ok`: relative, `/` between parts, no empty part, no `.` or `..`, no `\`, `:`,
control character or Windows-reserved character, at most 8 parts and 240 bytes, under one of the
places above; else `UNSAFE`); at most `ICO_BACKUP_MAX_FILES` (8192) entries, none over
`ICO_BACKUP_MAX_FILE_BYTES` (512 MB) and `ICO_BACKUP_MAX_BYTES` (3 GB) in all (else `TOO_BIG`); the
count and the total size agree with the manifest, and no entry is encrypted or packed with a method
miniz cannot read (else `DAMAGED`). A backup made while another disc was played is accepted and
said (`other_disc`): every disc shares the card folder, and `states/` keeps a folder per disc.

**A restore is two steps.** `ico_backup_restore`, on the backup's worker after the player's third
press: the gates (the card, a save state write, the disc: `ico_cdvd_host_idle`), the checks, then
every entry unpacked under `<user folder>/backup-restore.part/` (each entry's data held to its size
and checked against its CRC, each file synced), the manifest kept there with a `from <file name>`
line, and the folder renamed to `backup-restore/`; nothing the game uses changes, and a failure
deletes what was unpacked. The next start puts it in place (`main_host.c` (`apply_restore`), right
after the user folder's line, before `config.toml`, the memory card or `achievements.toml` is read;
`ico_backup_apply_pending`): for each thing in `backup-restore/`, the one in the user folder is
renamed to `<name>.old-<seconds>` and the backup's is moved in (`ico_rename_replace`, a rename on
one volume); once every move worked the old copies are deleted (`ico_remove_tree`, hidden files
too, a link deleted, never followed) and then the staging folder. A move that fails undoes every
earlier one, newest first, and deletes the staging folder (so the next start does not try again):
the data is as it was, logged, and a box says so. Each move back is checked: a thing whose move
back fails too (the backup's copy still in place, or the player's copy moved aside and not back)
keeps its old copy and is named with it (`IcoBackupReport.left`: `memcard (yours is in
memcard.old-<seconds>)`), in the log line and in the box. What the backup does not hold stays as it
is. A `backup-restore.part/` found at the start (a run that ended while unpacking) is deleted, and
every start names the old copies already beside the user data (`IcoBackupReport.stale`: a run that
ended between the two moves of one thing, or an undo that failed). The moves
wait for the start because the run that unpacks still writes on its way out: the settings on quit
(`ui_settings_save_on_quit`), the achievements' writer, the iOS background save; done at once,
those would land over the restored files.

**The run's end** (`backup_host.c` (`host_pump`)): 5 s after the restore's popup the host posts
`SDL_EVENT_QUIT`, as the title's Quit does. On Windows, Linux and macOS it first asks for a restart
at exit (`diag_host.h` (`ico_diag_restart_at_exit`)): the device loss's relaunch at exit with an
empty `ICO_STARTUP_RETRY`, so the new run takes no restart step and writes its log on after this
run's lines; on Android (and wherever the relaunch was not prepared) the app closes and the
player's next start puts the backup in place. The popup says which (`UiBackupStatus.restarts`,
`ico_diag_can_restart`).

**The dialogs.** On the desktop, SDL's `SDL_ShowSaveFileDialog` (the suggested file
`ico-pc-backup-<date>.zip` in the documents folder, `ico_backup_default_name`) and
`SDL_ShowOpenFileDialog`, both with a `*.zip` filter and the game's window as parent, opened from the
pump (the main thread, outside the game's fibers); the answer may come on another thread and
carries the dialog's number, so a late one is dropped. On Android the app's own document screens
([The file picker](ANDROID_DRIVERS.md#the-file-picker)): a backup asks `IcoActivity.createFile`
(`ACTION_CREATE_DOCUMENT`, type `application/zip`, the name suggested, request code `0x1C0E`;
`host_android.h` (`ico_android_create_file`), answered through the same pending pick and
`nativePickDone`); the zip is written in the cache folder (`backup-out.zip`) and copied, start to
end, through the descriptor `IcoActivity.openFd` gives for the URI (`ico_android_open_fd`, mode
`wt`, else `w`; a provider may hand a pipe, which takes no seek and no `fsync`). A restore picks with
`ico_android_pick_file` and copies the file into the cache folder (`backup-in.zip`, through
`SDL_IOFromFile` and `iso_import.h` `ico_iso_copy`, after a free-space check), since the zip reader
seeks; the unpacking needs the backup's size free in the files folder. The file's name shown and
logged is the provider's (`IcoActivity.displayName`, `ico_android_display_name`). A screen that
closed without an answer ends as closed once the app is back in front for 2 s, or after 300 s
(`pick_watch`, as the graphics driver page's).

**Across versions.** A backup restores into any version that reads its format: the card folders
and the settings are the game's and the program's own files. Save states keep their own rule
([Across versions](#across-versions)): a state the newer version made may be refused by the older
one.

Log lines (`backup:`): `backup: <row>: opening the save dialog|file dialog (dialog N)`, `backup:
the dialog answered (dialog N): a file|closed without a file, T ms after it opened`, `backup: the
file dialog failed (dialog N): <error>`, `backup: the file screen (dialog N) gave no answer: <why>
(T ms)`, `backup: a late answer for dialog N (now M) ignored`, `backup: wrote <name> (N files, M
KB) in T ms`, `backup: read <name>: version V (commit C), <platform>, disc D, discs ..., made at T,
N files, M KB, holding <items>[; made while another disc was played]`, `backup: restored from
<name> (version V, discs ...): N files ready; the game restarts to put them in place|the game
closes, and its next start puts them in place`, `backup: ending the run so that the next start puts
the backup in place[; the game starts again by itself]`, `backup: the restore of <name> was not
confirmed; nothing changed`, `backup: refused: <row>: <what> (<detail>)`, `backup: <row>: could
not read|write <name>: <detail>`; at the start `backup: restored from <name> (version V, discs
...): N files replaced (<items>)`, `backup: the backup from <name> could not be put in place:
<what> (<detail>); the data is as it was` or `...: <what> (<detail>); not moved back: <name> (yours
is in <name>.old-<seconds>)[, ...]`, `backup: a restore the last run did not finish unpacking was
deleted; nothing changed`, `backup: old copies an earlier restore left beside your data: <names>
(each holds your data from before that restore; nothing reads them)`; the menu's `extras: back up your data|restore from a
backup: started|ended: state S, D of T files, reason R`. The relaunch logs `ico_pc: starting the
game again, as asked`.

### The disc a start plays

The program plays the European disc (SCES-50760), the Japanese disc (SCPS-11003) and the Korean disc (SCPS-56001); the disc is
decided once a start, before anything reads the game's data, by the first of these rules that
names one (`port/platform/host_config.c` (`ico_host_choose_disc`), called from `main_host.c`
(`mount_game_data`)):

1. `[game] disc` in `config.toml`: `"pal"`, `"jpn"` or `"kor"` pins the disc (`ico_config_disc_pin`);
   `"auto"`, the default, pins none, and any other value is auto with one log line
   (`config: [game] disc = "x" is not one of auto, pal, jpn, kor; auto`);
2. the disc image the player gave (`--iso`, an image beside the program, `iso=` when that file is
   there, `$ICO_ISO`), identified by its boot file (`ico_extract_identify`) without hashing it;
3. the only archive there is (`ico.o2r`, `ico-jpn.o2r` or `ico-kor.o2r`, in the user folder or beside the
   program);
4. `[game] last_disc`, the disc a start last played, which the program writes
   (`ico_config_set_last_disc`; it is not in the template, and a start of the European disc with
   none written leaves `config.toml` as it is);
5. the European disc.

The log says which rule decided (`ico_pc: disc SCPS-11003 (the Japanese disc), by the disc image
given; game data there: SCES-50760`). The archives can be there side by side; a first run with
another disc's image writes its archive beside the others. A pinned disc whose archive is missing
takes the first run, and an image of a different disc then ends the start with a box naming both.
With several discs' images beside the program and no pin, `find_beside` takes the one whose disc
has no archive yet (the disc just added, so its image is set up at this start), else the one
played last, else `Ico_PAL` (`ico_host_choose_image` in `host_config.c`), and logs it
(`ico_pc: several discs' images are beside the program; Ico_JPN.iso is used (by the disc not set
up yet); [game] disc in config.toml picks another`). On Android the system's file picker opens
only when the chosen disc has no archive, so with one disc set up it does not open by itself: an
image copied into the files folder (rule 2 with the rule above), or `[game] disc` naming another
disc (rule 1, then the first run asks for its image), sets that disc up. In `use_iso` mode the mounted image's boot file decides and a pin is logged as
ignored.

`select_disc` (`main_host.c`) then, before the data tables load, the packs open, the options and
achievements load and the menus' first sync: selects the region (`ico_region_select`,
[GAME_CODE.md](GAME_CODE.md#regions)); on a disc with no 50 Hz mode (the Japanese and Korean ones,
`fixed_60hz`) sets the video mode word `systemStatus[0]` to 0 (`ico_boot_video_mode` returns 0
there too and logs once that `[video] video_mode = "pal50"` is ignored); on Android points the
texture pack folder at the disc's serial (`ico_android_select_serial`); logs `ico_pc: playing
SCPS-11003 (the Japanese disc), boot file SCPS_110.03`; and names the disc for the
[summary line](PLATFORM_DIAGNOSTICS.md#the-summary-line) and the [report file](PLATFORM_DIAGNOSTICS.md#the-report-file) (`ico_diag_set_disc`).
The texture and model packs read `textures/<serial>/` and `models/<serial>/` of the selected disc
([PACKS.md](PACKS.md)).

On Android the picker's copy is written as `Ico_PAL.<ext>`; once read as the Japanese or Korean disc it is
renamed `Ico_JPN.<ext>` or `Ico_KOR.<ext>` (`android_name_image`), so each disc's image keeps its own name in the
files folder. A `.cue` is refused by the picker's copy (only one file comes through); the `.bin`
beside it is the right pick, read the same on its own.

`ico-pc.ini` is `key=value` lines with `#` or `;` comments; a quoted value loses its quotes; a
relative path is taken from the executable's folder. Its keys win over the matching
`config.toml` entries, which win over the defaults; `ico_ini_load` also exports the keys other
libraries read from the environment (`ICO_AUDIO`, `ICO_AUDIO_DUMP`, `ICO_AUDIO_VOLUME`,
`ICO_AUDIO_MUSIC`, `ICO_AUDIO_EFFECTS`, `ICO_AUDIO_DEVICE`, `ICO_FIXED_CLOCK`, `ICO_START_STAGE`,
`ICO_RD_DUMP_*`) (`port/platform/host_config.h` (`ico_ini_load`, `ico_config_ini_key`)). Paths are
UTF-8 throughout and reach the file system through `host_fs.h`, which converts to UTF-16 and calls
the wide functions on Windows (`port/platform/host_fs.h`). [CONFIG.md](CONFIG.md) lists every key.

## Diagnostics

[PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md): the log, the heartbeat and watchdog, crash and bug reports, the loss ladder and the diagnostics the window prints.

## Hotkeys and dump zips

The window build's diagnostic keys are free of SDL so a unit test checks them
(`port/platform/hotkeys.h` (`ico_hotkey_for_mod`)):

- **F12**: an [.rddump](ARCHITECTURE.md#terms) of the last closed frame and a PNG of it
  (`frame-<time>-v<vsync>.rddump`, `.png`), and a PNG of the picture as presented
  (`frame-<time>-present.png`), in `<user folder>/dumps/`. The
  dump, a dump of the tick before (`-prev.rddump`, when it is closed and the tick right before:
  `port/render/rd.h` (`rd_dump_prev_frame`)) and a copy of the log go into one zip, and the loose
  dumps are deleted (`port/platform/dump_zip.h` (`ico_frame_dump_zip`)). The
  [replay tool](ARCHITECTURE.md#terms) takes the zip directly (`ico_dump_zip_extract`), and as
  `--interp`'s PREV it takes the zip's second `.rddump` (`ico_dump_zip_extract_nth`), so
  `rd_replay_tool frame.zip out.png --interp 0.5 frame.zip` rebuilds a picture between the two
  ticks, where the presenter blends. With the tick before in, the next present's own frame, when it
  is drawn between the ticks, goes in as the third `.rddump` (`-blended.rddump`,
  `port/render/rd.h` (`rd_dump_blended_arm`), `ico_zip_move_file`), which the tool replays as drawn
  ([DISPLAY.md](DISPLAY.md#hotkeys-for-pictures)). The presented PNG stays a loose file beside the
  zip; the log line says whether the tick before is in (`window: F12 at vsync ...: wrote ... (with
  the tick before: ...)`).
- **Shift+F12** in photo mode: the aspect sweep, the paused frame rendered at 4:3, 16:9, 32:9,
  48:9 and 60:9 into `sweep-<time>.zip` (`ico_sweep_zip`).
- **The shortcuts** (F5, F9 and F6 by default; [INPUT.md](INPUT.md#the-shortcuts)): Save state,
  Load state, the Save states page and the Achievements page are binding rows, not window keys
  (`hotkeys.c` does not take F5, F6 or F9). Their presses come from the bindings' step
  (`port/input/shortcuts.h`), and `shortcut_dispatch` (`port/platform/window_host.c`, the main pump
  only, right after `ico_input_sdl_update`) acts on them: nothing while
  `ui_settings_shortcut_blocked` gives a reason; outside play a press from a face or d-pad source
  only is dropped (the menus keep those by position); Save state and Load state ask for slot 1
  (`ico_state_request_save(1)`, `ico_state_request_load(1)`: latched and done at the next quiescent
  point, [Saving and loading](#saving-and-loading)). The pages: `window_host.c` asks
  `ico_start_opens_pause` (`port/input/mouse_look.h`: play on the play layout itself, not a scene's,
  where Start skips the scene) and hands the answer to `ui_settings_states_key` (`port/ui/settings.c`)
  or `ui_settings_achievements_key` (`port/ui/settings_pause_rows.c`), which latch the press as the
  flip it came at (`frame_count`) and, in play, have the window tap Start through the Escape latch
  (`ico_input_escape` down and up: Start for `ICO_ESCAPE_TAP_STEPS` steps), so the pause menu opens
  as from the pad. The pause menu's `entryProc` takes the latch once its fade-in is done and opens
  the page as its row does (the confirm sound, `lt_switch_layout`; Back there returns to the row);
  on the page its proc takes it and closes the page into the game as the pause menu's Back does
  (`la_host_resume_play`, the region's play layout). A latch not taken within 60 frames is
  dropped. The Save states page's shortcut is ignored without the page's host, in photo mode, on the
  title (Square on the Continue screen is the way there), where the game cannot pause
  (`enable_game_pause` 0) and on any other screen; on Android it works as elsewhere. The lines (the
  ignored ones and the others each the first 8, then every 100th): `shortcut: <Name> ignored: <why>`
  from the dispatch (`Remap controls is waiting for a press`, `the touch layout editor is open`, `a
  face button or the d-pad keeps its menu meaning outside play`, for Save state with `, and Save
  state saves only from the pause menu: give Save state a key or another button`: the save's own
  rule, `state_rules.c`, refuses it in play, so such a source never saves;
  `ico_shortcut_menu_reason`, `shortcuts.c`, ctest `shortcuts`, ...), and the Save states page's
  own: `shortcut: Save states page in play: Start pressed, the pause menu first`, `shortcut: Save
  states page opened`, `shortcut: Save states page closed (back to the game)`, `shortcut: Save
  states page ignored: <save states are off|photo mode is open|on the title (...)|the game cannot
  be paused here|only in play, on the pause menu or on the Save states page>` and `shortcut: Save
  states page ignored: the pause menu did not come up within 60 frames`; the Achievements page's
  are in [UI.md](UI.md).
- **F11**: stats lines every second for 30 s instead of every 10 s; again turns it off
  (`ico_stats_fast_toggle`).
- **Settings > Save a picture for a bug report** (Main, directly above Developer mode, always shown): F12's
  dump 3 s after the press, time to leave the menu, for a phone or a handheld with no F12. The
  settings handler (`ui_settings_set_frame_dump_handler`, installed on every platform with the
  window) arms it, the pump runs `frame_dump` once the time has come, with the line `window: the
  picture for a bug report (Settings, 3 s after the press):` before F12's own
  (`port/platform/window_pictures.c` (`report_picture_arm`, `report_picture_pump`)).
- **Settings > Share a bug report** (Main, below it; an rc build on Android alone,
  `ICO_RC_TOOLS`, [BUILDING.md](../BUILDING.md#release-candidate-tools)): `share_report_arm` sets
  a flag and the pump's `share_report_pump`, on SDL's main thread, collects the files
  (`port/platform/share_report.c` `ico_share_report_collect_run`: `logs/ico-pc.log`,
  `logs/ico-pc-previous.log`, up to four `dumps/*.zip` written since the run started
  (`ICO_SHARE_REPORT_RUN_ZIPS`, oldest first; the newest `dumps/*.zip` of any age when this run
  has written none), the newest `dumps/*-present.png`, the newest `logs/report-*.zip`, the newest
  `logs/vu-skin-fail-*.bin`, the newest `logs/slow-*.zip` and the newest `logs/bench-*.csv` (the
  rc bench's tables, `window_bench.h`), newest by modification time then name, each skipped when
  missing), logs `window: share:
  N files offered (name, name, ...)`, flushes the log and calls `ico_android_share_files`
  (`host_android.c`), which calls the static `IcoActivity.shareReport(String title, String[]
  paths)`: content URIs of the app's `FileProvider` (authority `<package>.reports`,
  `res/xml/report_paths.xml`: the external and internal files folders; enabled in the manifest by
  Gradle's `icoRcTools` placeholder alone) in an `ACTION_SEND_MULTIPLE` intent, MIME
  `application/octet-stream`, the URIs also as its clip data with `FLAG_GRANT_READ_URI_PERMISSION`,
  through `Intent.createChooser` titled with the row's label. A failure logs `window: share: the
  share menu did not open: <reason>` (the Java exception's text, or the missing method); no file
  logs `window: share: nothing to share (no log, dump or report in <logs>, <dumps>)`. F12's zip
  is closed before the presented picture is written (one present later), so the picture goes as
  its own file.

Neither key can be bound, and a held key's repeats do nothing. `dump_every=N` in `ico-pc.ini`
writes every Nth frame as an `.rddump` (`port/platform/host_config.h`). It works on Android too:
the ini there is the app's files folder's (`ico_host_ini_path` is the program's folder, which on
Android is `ico_android_files_dir`), `export_dump_keys` makes `dumps` beside it and hands
`ICO_RD_DUMP_EVERY` and `ICO_RD_DUMP_DIR` to `rd_init` in the environment, so the files land in
`Android/data/com.defnf.icopc/files/dumps/rd-NNNNN.rddump`, loose (the issues page takes them
zipped) (`port/platform/host_config.c` (`export_dump_keys`); `port/render/rd_core.c`
(`readDumpConfig`): `rd: dumping every N frames from frame F into DIR`).

A device loss writes its own zip with no key: `logs/loss-<date>-<time>.zip`, the lost frame's dump
first, the frame before it, then the log, the newest three kept
([RENDER.md](RENDER.md#the-loss-dump); `port/platform/dump_zip.h` (`ico_loss_dump_zip`,
`ico_loss_dump_path`, `ico_loss_dump_prune`)). ctest `dump_zip` checks its entries and their order,
that the bisect's extraction takes the lost frame, and the pruning
(`port/platform/test/dump_zip_test.c` (`test_loss`)).

## The start-up screen

One screen for the whole start, and the same component for a change during play
(`port/platform/start_screen.h`, `start_screen.c`: state and layout only, no renderer, GL or SDL
call). Its two drawers take the same layout and the same rectangles: the renderer's
(`start_screen_draw.c`, on the presentation overlay through `rd_present_blank`) and OpenGL's
shaderless one (`port/rhi/gl/gl_start_screen.c`, scissored clears while the device's own shaders
compile, before the renderer can draw). The window's side (`window_start.c`) opens the start, feeds
its segments and draws it from `progress_present_notes` (`window_host.c`).

- **Look.** Black; in the centre box the title letters' picture when one was offered
  (`start_screen_offer_picture`, from any thread, also while the screen shows; drawn centred and
  scaled with its aspect kept), else the plain word "ICO"; a thin bar with no border across most of
  the width near the bottom. No title, count, percentage, time estimate or note while the graphics
  are prepared. Lines the player must act on or wait for knowingly (the first start's picker
  prompt, the copy and the check of the disc image, Android's "Press Back to stop" where stopping
  is allowed and other lines show, OpenGL's line for a compile over 2 s) go in the text block under
  the centre, through a line drawer a caller can replace (`start_screen_set_line_drawer`: each
  line's box middle, the layout's size and the box's width, the drawer fits its own lettering).
  While the start's screen is open `window_start.c` sets `ui_start_line_draw`
  (`port/ui/start_lettering.c`): the lines in the menus' lettering in white with a white band
  (docs/port/UI.md, "The menus' look"), at the layout's capital height, shrunk only to fit the
  box (ctest `start_lettering` holds every language's first-start lines to at least 85 % at 16:9,
  20:9 and 4:3); the change screens and OpenGL's shaderless screen keep their plain text. The
  first start's lines are short (`UI_STR_START_*`, `UI_STR_ISO_COPYING*`): the picker covers most
  of the screen, and the list of discs stays in the box shown when no image is chosen.
- **Geometry** (named constants in `start_screen.h`): the bar 80 % of the surface's width (never
  past the safe area's sides less 8 px), 0.9 % of the surface's smaller side high and at least 2 px,
  its bottom 6 % of that side above the safe area's bottom inset; the centre box half the safe
  area's 4:3 width and 22 % of its height, centred in the safe area; the text block from just under
  the centre down to the bar, a line 5 % of the 4:3 height; a change's title line where the letters
  would be. A box at the top right of the safe area (6 % of its smaller side, at least 20 px) and its
  hit rectangle (half its side bigger on each side) hold the music's symbol (below).
- **One bar for the start.** Segments in order: OpenGL's shaders (OpenGL builds; they join the plan
  when they begin, at 0), the blend and VU pre-pass self-tests (two steps), the pipeline set, the
  checks (the fog self-test's start-up checks and the rate card, counted as the checks begun of
  the fixed order's, `rd.h rd_start_checks_count`), and on Android the disc and game data and
  "Starting the game" (to the game's first frame). Each segment has a weight; the fraction is the
  done weight over the planned weight. A counted segment's count fills 90 % of it
  (`START_COUNT_SPAN`), done / total of that; a count past its total takes the total as one more
  than the count. It never moves backwards: a change of the plan, of a total or of a weight (a lazy
  start's set skipped, OpenGL's shaders joining, a first start's data phases, a segment growing its
  weight) re-bases the rest of the bar on what is shown, at the count before the step. It reaches 1
  only when every planned segment has ended. OpenGL's screen and the renderer's feed the same state,
  so the bar goes on where OpenGL's stopped. Android's first-start phases (copy, save, open, check,
  game data, finish) are shares of the data segment, and the first one sets its weight to a first
  start's (minutes, not the every-start mount).
- **The bar keeps moving while the start works, whatever the weights say.** At each draw
  (`start_screen_tick`): in a counted segment the step in hand creeps on with the time since the
  count last moved, up to 90 % of a step (`START_STEP_CREEP`), its expected time the weight over
  the total; once the count is in (a pipeline set whose last step is in while its segment goes on)
  the rest of the segment creeps the same way against the whole weight; a segment with no count
  moves by its time, half of it at its weight (`START_TIME_LINEAR`). A segment still running past
  its weight has its weight grown to twice its time so far (`START_WEIGHT_GROW`), so it takes more
  of what is left of the bar and keeps moving, more and more slowly, never to its end before it
  ends. The segment's end takes the bar on from where it is (never back).
- **Weights.** From the times of the last start whose screen was drawn on this device and graphics
  API, in `logs/start_times.txt` (one line, `start-times 1 backend=vulkan shaders=-1 selftests=412
  pipelines=1180 checks=5000 data=230 game=1410 shaders_cold=-1 pipelines_cold=-1`, ms, -1 for not
  taken), written at the start's end; a start that never drew the screen leaves it as it was (a
  quick start says nothing of how a slow one divides), and a first start's data time is not kept.
  The shaders and the pipelines keep two times: from the cache (`shaders=`, `pipelines=`) and
  compiled with an empty cache (`shaders_cold=`, `pipelines_cold=`: OpenGL's program cache with
  nothing in it at the first shader, the pipeline cache not loaded at the set,
  `start_screen_set_cold`), so a quick cached start never weights a compile, nor a compile a cached
  start. A key a file does not have (an older file) takes the default. No record, or another
  API's: fixed defaults (a compile's 30 s for the shaders and 8 s for the pipelines). A recorded
  time under 100 ms counts as 100 ms.
- **Changes during play.** "Changing the display" (the display change's pipelines) and "Changing
  the graphics" (Options > Graphics > Apply's switch, OpenGL's shaders included): the same
  component in its change form, its title line kept, a bar of its own, no letters. The loss
  bisect's screens before the start opens are drawn in the change form with their own title and
  step line.
- **The draws' pace** (`StartPace`, `window_start_due`). Nothing is drawn until the screen has
  been open 250 ms (`START_DRAW_AFTER_MS`: a quick start draws nothing), then a draw every 66 ms
  (`START_DRAW_EVERY_MS`) wherever the main thread can draw, and at once when a redraw was asked
  (`start_screen_request_redraw`, any thread: the music's toggle). Each draw takes the window's
  events. The places it can draw: the pipeline set's wait (the RHI calls back about every 50 ms
  while the driver's workers compile), between the blend and VU pre-pass self-tests, between two
  steps inside the VU pre-pass self-test and between two of the fog self-test's checks (the
  renderer calls `rd_set_start_pulse_fn`'s function with no check open, never inside a check or a
  replay), between the nested checks the crack fill's and the lamps' checks run at their end
  (`rd__checks_run_pulsed`: the outer check's own work done, none of the range open; never in a
  SCENE-size rerun), between the rate card's frames (the draws' time kept out of its budget), and
  between the start's own steps (`window_host.c start_pulse`). It cannot draw inside one driver
  call or one check, inside `rd_init` (the device and its shaders, before the first draw), nor in
  the game's first step on Android (the renderer is drawing the game's first frame and re-runs the
  checks there when play's SCENE is not the start's size). OpenGL's shaderless screen keeps the
  same two times and honours the same redraw request; its draws count in the pace and in the
  first draw's time. Where the driver holds a draw for the compile in hand (the Pixel 4 XL's Adreno
  640 on OpenGL ES), it draws between compiles only, so the bar stands still through each compile,
  up to the longest one's time (5.6 s there); see
  [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md) for the tries during a long compile.
- **Never backwards, as drawn.** Both drawers draw `start_screen_drawn_fraction`: the fraction
  through one floor per mode (`start_bar_floor`, keyed on the screen and its opening), so what is
  drawn never falls during one opening of a screen whatever the state gives it.
- **What its lines say.** At the renderer's first draw and whenever either changes: `window:
  start-up screen: first draw at T s: the display <orientation>, the window WxH pixels` (T the
  first draw by either drawer; when OpenGL's own screen drew first, "(OpenGL's own screen, N draws;
  the renderer's at T s)" after it), with "(they disagree: the
  system has not turned the display the window's way)" when the display's orientation and the
  window's shape do not match. At the end, the start's line adds `the longest wait between two N ms
  (in "<step>")`, the step that ran during the longest gap between two draws (the draw is made
  before the next step is named).
- **Kept as they were:** the cancel handling (`allowCancel`), the touch layer switched off while
  the screen draws, and the lazy start (no counted set: its segment is skipped).
- **Events.** `start_screen_set_listener` gets `START_EVENT_SHOWN` at a screen's first draw,
  `START_EVENT_HIDDEN` when it closes after one (the start at the game's first frame, a change at
  its end), and `START_EVENT_GAME_NEXT` once a screen when every planned segment before the game's
  is over (ended, skipped, or counted to its total: desktop at the checks' end after the rate
  card, Android when "Starting the game" begins), drawn yet or not (the start-up music's fade out,
  [AUDIO.md](AUDIO.md#the-start-up-screens-music)), and `START_EVENT_PROGRESS` at each segment's
  progress and end while the screen is open (the main thread between two pieces of the start's
  work: the music writes its setting there).
- **A picture asked for from any thread.** `start_screen_request_redraw` raises an atomic
  generation, `start_screen_redraw_generation` reads it: a drawer's rule draws as soon as it can
  when the generation differs from the one it drew last. The music's toggle asks for one from the
  event filter's thread (on Android the UI thread, while the main thread may be busy for seconds).
- **The music's symbol.** A speaker in the top-right box, only in the start's form (a change of
  graphics plays the start-up music with no symbol) and only while
  the start-up music can play there (a disc known, sound on: [AUDIO.md](AUDIO.md#the-start-up-screens-music)):
  On, the body and the cone with two arcs; Off, with a slash from the top left to the bottom right.
  The volume's bars stand left of it (see there). Grey at 55 % of white (`START_SYMBOL_DIM`), white at a
  toggle fading back over 600 ms (`START_SYMBOL_BRIGHT_MS`; `start_screen_symbol_level`). Both
  drawers ask `start_screen_symbol` at each draw (its source, `start_screen_set_symbol_source`, is
  `port/platform/start_music_host.c`; none: not drawn) and note the layout they drew
  (`start_screen_note_layout`) for the taps and clicks. The renderer draws it with the flat shapes
  the touch overlay uses (`start_symbol_draw.c` over `port/ui/ui_prims.c`; the arcs as arc bands,
  Off's slash over a black band that cuts it out of the speaker); OpenGL's shaderless screen as
  rectangles on a 16 x 16 grid (`start_symbol_rects`: the arcs as bars set back above and below,
  the slash as a staircase of overlapping squares), each scaled to the level.
- **The title letters** (`port/platform/start_letters.h`; `start_letters.c` the worker,
  `start_letters_pack.c`, `start_letters_disc.c`, `start_letters_parse.c`, `start_letters_draw.c`).
  Drawn from the disc at start, never shipped: a worker thread on the mount the start-up screen's
  readers share (below, "The disc before the game's mount") names the title's pack from the
  boot ELF's stage table (`stageData[stage_title].dataFile` through the table loader's descriptor
  set, `ico_tables_peek` in `port/data/tables.c`; no offset or file name of a disc in the code),
  reads `I.p2o`, `C.p2o` and `O.p2o` from it (else from the first folder of `DATA.DF` holding all
  three, logged as "index"), places each by the last key of its screen node (type 10, a model
  drawn unrotated at its place in the camera's view space) in the pack's `.bga` files (the
  title's `title_start`, `title_loop` and `title_end`; translation and scale through the parents;
  the settled turn is logged, not applied; a letter without one fails the step rather than draw
  the letters on each other), decodes the textures the models name with the texture export's
  readers (`texpack_walk_tim2`, `rdtex_decode`), and draws the triangles on the CPU: the title's
  view (x right, y down, each place divided by its depth), coverage from the UI font's rasteriser (`ui__raster_polys`, antialiased, overlaps united), each
  pixel's colour the texel times the vertex colour over 128 (the game's modulate), the strips in
  the game's own order for the five logo strips it reorders (`pac_HostStripOrder`). The logo is
  drawn additively over black in the game, so the picture is straight alpha with alpha the
  coverage times the brightest channel and the colour divided by it: the same look over black.
  The letters are flat white (their one texture, `white`, is one colour, and every vertex colour
  is 255; the TM mark is part of `O`, whose middle is a hole). The title's other two models a
  letter are left out (no glow): `<L>_f`, a square with the letter's flare texture (the greenish
  glow), and `<L>_sd`, a soft rim of light along the letter's edges and a wide faint halo. The grey
  inside the O on the title is the backdrop through the hole with that light on it. Size: the
  centre box of a 3840 x 2160 surface's layout fitted to the letters with 2 % padding, at most
  1024 x 512 (`START_LETTERS_MAX_W`, `_MAX_H`); the drawers scale it to the box. On the European
  disc the letters keep the title's spacing (x -2.6, -0.1 and 2.4 at depth 6.25, each about 1
  high): 1024 x 178, 5.75 : 1. The picture was compared by eye with a capture of the title: the
  same shapes, places, sizes and turn.
  - **Cache:** `<user folder>/icon/letters-<disc id>.bin` beside the app icon files (header
    `ICOLTRS1`, the picture version `START_LETTERS_VERSION`, a hash of the size rule's constants,
    the disc id, the size, an XXH3-64 of the pixels). Read first on the worker; one of another disc,
    version or size rule, or damaged, is ignored, the disc read again and the file rewritten.
  - **When:** on Android before the window and the graphics preparation when that disc's game data
    is already set up (the disc this start will play, as the mount chooses it), so an update's
    first start shows the letters; on every build after the mount otherwise (a first start with no
    game data yet shows the word until the copy is done and the letters are drawn). Nothing waits
    for it. The picture is offered through `start_screen_offer_picture`; one finished after the
    screen is over is dropped. A finished worker is joined, and its mount given back, at the
    renderer's next draw of the screen (`start_letters_reap`) or when the screen ends; the run's
    end asks a running worker to stop and joins it.
  - **Fade:** from the word to the picture over `START_PICTURE_FADE_NS` (300 ms, smoothstep) from
    the first draw that has a new picture after the word was drawn (`start_screen_fade`, keyed on
    the picture's generation); a picture there from the first draw, or replacing one shown whole,
    shows at once. The renderer blends the word at the other share over the picture; OpenGL's
    screen dims the word's rectangles and adds the picture over them.
  - **OpenGL's screen** draws the picture with one textured quad of its own two separable programs
    (not of the renderer's set, so the shader count and the bar do not include them), placed by
    the viewport, added at the fade's weight through the blend constant, the backend's state
    returned to its defaults after (`gl_cmd_backend_draw`). A program that does not build, or no
    indexed blend, keeps the block word for good, logged once.
  - **Lines:** one on success, `window: start-up screen: the title letters from the disc (<w>x<h>,
    <n> pixels lit; models in <pack>, the title pack; <k> of 3 placed by the title's animation,
    settled turn up to <d> degrees not applied; <t> ms; kept for the next start)` or `... from the
    cache (<w>x<h>, <path>; <t> ms)`; any failure one line naming the step (`disc`, `pack`,
    `models`, `placement`, `textures`, `drawing`, `stopped`, `worker`) and why, ending "the word ICO stays".
    OpenGL's screen adds `start screen: the title letters drawn (...)` at its first draw of them.
  - **Discs:** every row of `config/regions.txt` goes the same way. A disc whose title stage names
    no pack in `DATA.DF`, or whose packs hold no `I.p2o`, `C.p2o` and `O.p2o`, gets the word and the
    failure line. Every disc's title stage names `STGLOG.DF`; the European and USA discs give the
    picture; the June 2001 demo's `DATA.DF` has no `STGLOG.DF` (it holds 49 of the retail discs'
    entries, `port/game/model_viewer.c`), so its read stops at the pack step and the word stays;
    the others were not drawn (no disc is read by the tests in CI).
- **The disc before the game's mount** (`port/data/early_disc.h`): the title letters and the music
  read through one mount. `main_host.c` names the disc (`ico_early_disc_set`): on Android before
  the window, the archive of the disc this start will play when its game data is there; on every
  system, the archive or image the game data was just mounted from (the first name is kept; a
  different second one is logged). A reader takes the mount with `ico_early_disc_acquire` and gives
  it back with `ico_early_disc_release`, both on the main thread (mounting is not thread-safe,
  `vfs.h`); the workers only read, each read under the mount's lock, so they and the game's disc
  thread take turns. The game's own mount, when it is of the disc named, is the one handed out;
  else the first reader mounts the disc once (the "early mount"), the next shares it, and it is
  let go once no reader holds it and the game has its own mount (or at the run's end). It is made
  at most once a start: a failed or let-go early mount is not tried again (the reader logs its
  line, the word or silence stays). The game's own mount is unchanged.
  - **Desktop:** the game data mounted, `ico_early_disc_set`, the letters' worker on the game's
    mount, then the window, the self-tests and the pipelines with the screen; at its first draw the
    music takes the game's mount too. One mount at a start.
  - **Android, game data there:** `ico_early_disc_set` with the guessed archive, the letters' worker
    on the early mount (made here, before the window), the window, the self-tests and the
    pipelines; at the screen's first draw the music shares the early mount; the data segment
    mounts the game's own (an early mount nobody holds is let go there); the music's release
    before the game's sound and the letters' join give theirs back, and the last one lets the early
    mount go. Two mounts at a start (the early one and
    the game's).
  - **Android's first start, or `use_iso`:** no disc is named before the game's mount; both readers
    use the game's mount. One mount.
  - **Cost:** an early mount of the archive opens the file, reads the ZIP's central directory and
    inflates and parses its `meta.json` (`archive.c` `arch_open`), then reads `SYSTEM.CNF`
    (`vfs.c` `find_game_dir`); of an image, the image backend's open and `SYSTEM.CNF`. Its time on
    the main thread is in the line `ico_pc: start-up screen: <path> mounted early for its readers
    (the game data archive, <ms> ms on the main thread; ...)` and in the letters' line ("the
    early mount <ms> ms before on the main thread"); a shared mount adds no mount.
- **Desktop's first-run window** (`main_host.c` `progress_ui_*`): a small SDL 2D renderer window
  (640 x 360) before the game's window and renderer exist; it draws the same layout's bar and block
  letters "ICO" with `SDL_RenderFillRect`, its bar the data phases' fraction, the phase and its
  percentage in the window's title.

Lines: `window: start-up screen: weights from the last start on this device (shaders 4.00 s,
selftests 0.41 s, pipelines 6.18 s, data 0.23 s, game 1.41 s)` (or `by default (...)`, or `by
default (the record is another graphics API's)`) when the start opens, and at its end
`window: start-up screen: shaders not run, selftests 0.41 s (weight 1.00 s), pipelines 1.18 s
(weight 2.00 s, cache empty), checks 5.00 s (weight 8.00 s), data not run, game not run; drawn 31
times (either drawer's), the longest wait between two 412 ms
(in "the fog self-test"); the times written for the next start`
(or `not written (the screen was not drawn: ...)`). Tests: `start_screen` (the maths, the record,
the layouts at 4:3, 16:9, 20:9, portrait and with insets, the rectangles, the picture hand-over,
the events (game next on desktop, on Android and after a skipped set), the bar never still (a
pixel of a 2432 px bar each fake second at least through a set counted in its first 0.1 s with
its segment open 12 s more, a compile start weighted by a cached one, the checks, and a segment
20 s past its weight), the cold and cached times kept apart and an older file read, either
drawer's draw in the first draw's time and the pace, the draws' pace on a fake clock (none
before 250 ms, no gap over 100 ms while a segment waits asked every 50 ms, a redraw at once), the
drawn floor (a falling fraction drawn as before, a change's bar its own, a new opening afresh), the fade's ramp, the symbol's pictures inside its box with On and Off different, its
hit rectangle at several sizes, its source and brightness), `start_symbol_draw` (the renderer's
symbol on the CPU) and `start_screen_present` (the renderer's drawer through `rd_present_blank` on
lavapipe: the bar where the layout says, the word or the picture in the centre, a picture offered
from another thread, the fade half way and at its end, a line, a change's title, nothing else
lit); `start_letters` (synthetic model and placement files parsed, a screen
node only, the picture's size, centring, edges, alpha and texture, the view's y down, three
letters at the title's places apart and in order at its spacing and shape, not mirrored or turned
over, the depth dividing, the cache's rules) and `start_letters_disc_<disc>`
(the whole read of that disc without the game's strip order: a picture, or a failure naming its
step; the European disc must give one; 77 without the image). `rd_mesh_test <image> --only
letters_disc` draws the picture with the game's strip order; `ICO_START_LETTERS_PNG=<file>` writes
it, `ICO_START_LETTERS_PACK=<pack>` names the title's pack (`start_letters_test --title-pack
<image> <disc>` prints it), else the first folder holding the three models.

## Window lifecycle

When a mobile system moves the app, the window build runs one table of steps per event through
operations it supplies, so `port/platform/test/lifecycle_test.c` checks the order with fakes
(`port/platform/window_lifecycle.h` (`ico_lifecycle_on`)):

- will enter background: a line, the [render thread](#the-render-thread) parked (what it has
  finishes first; on Android the [performance hint](#performance-hints-android) session is closed
  by the hint thread at its next step and made again when the render thread is unparked), the GPU idle, the surface released (the device kept), the watchdog paused, the
  sound paused, the log flushed;
- did enter foreground: the surface and swapchain made again (on the game thread, the render
  thread still parked), the render thread going on, the watchdog running, the sound resumed with
  its queue emptied, the pacer's deadline reset to now, a line;
- terminating: a line, the settings saved when changed, the pad recording closed, the log flushed;
- low memory: the texture pack's read-ahead held, a line, the log flushed.

SDL3 delivers these only to an event watch, which `window_host.c` installs on Android and iOS
after the renderer starts, before the start-up set (`port/platform/window_host.c`
(`lifecycle_watch`)). Before the window loop is open (Android's start-up set) the table does not
run: the watch only pauses the watchdog in the background and runs it again in the foreground.
Coming to the foreground also sets a flag (an `SDL_AtomicInt`: the watch may run on another
thread) that the next pump of either kind takes: it reads the window's pixel size again
(`window_size_recheck("after the app came back")`, which on Android and iOS sends a changed size
through the size event's path with `window: WxH pixels after the app came back (the renderer had
...)`), logs `window: after the app came back: window WxH px, safe area x,y wxh`, and
`rd_log_frame_state("after resume")` (the frame's width, cropped or exact, the border open or
closed: [DISPLAY.md](DISPLAY.md#the-native-frame)) (`port/platform/window_host.c`
(`resume_recheck`)). A picture that changes after leaving the app and coming back (issue 129) then
shows in the log as a size that changed with it.

The swapchain made again on coming back takes the surface's turn at that moment: an Android phone
held sideways gets a swapchain in its own turn and the present turns the picture into it, and a
phone turned over while the game runs (90 to 270 degrees) gets one made again in the new turn at
its next suboptimal present; the window's size, the touch coordinates and the box do not change
with the turn ([DISPLAY.md](DISPLAY.md#the-turned-swapchain)).

## Performance hints (Android)

Android 13 and later can be told how long the work of a frame took against how long it may take,
and then clocks the CPU (and on some phones the GPU) for that work rather than for how busy the
threads look (the NDK's `android/performance_hint.h`). The owner's Pixel 10 Pro Fold motivated it:
between two of its runs the CPU phases took about three times longer (the walk 1.3 against 4.1 ms
in the same scene) with the render thread's cores at a third of the clock, while the picture took
the same 19 ms, GPU-bound. Nothing here changes the picture, the resolution or the frame rate, and no call
waits for the GPU; there is no setting.

- **The calls.** Every symbol is looked up in `libandroid.so` at run time
  (`port/platform/android/perf_hint_android.c`), so the APK keeps its minSdk (26) and
  [BUILDING.md](../BUILDING.md)'s requirements do not change. API 33: the session, its target,
  the plain report (`APerformanceHint_reportActualWorkDuration`: the CPU's time); API 34:
  `APerformanceHint_setThreads`; API 35: the report with the GPU's time
  (`APerformanceHint_reportActualWorkDuration2` with one `AWorkDuration` reused).
  `APerformanceHint_setPreferPowerEfficiency` is not called (its default, off, is wanted).
- **The session's threads**: the game thread, the render thread and the submit thread (their ids
  from `ico_render_thread_tids`, `render_thread.h`, once each has started; not the audio thread).
  The render thread made again (a renderer switch) gives its new ids through `setThreads`, or on API
  33 the session is closed and made again; `ico_render_thread_stop` sets the ended threads' ids to
  0 so no session is given an ended thread.
- **The target** is the pacer's own planned time a picture (`perf_hint_target_ns`, from what
  `window_present.c` plans with, read each records drain): Frame rate Original's game frame (the
  steps a frame takes, `frameSteps`, times the period); under the vsync lock the period / n; on the
  timer path the present gap `pace_present_gap` gives (uncapped in mailbox, as on the phones: a
  sixteenth of a refresh under one refresh, 7.81 ms at 120 Hz; a numeric cap: 1 / cap); with no gap
  planned (the FIFO lock, uncapped back to back) the display's refresh. A change is passed on once
  (`APerformanceHint_updateTargetWorkDuration`).
- **A picture's work** is taken from its performance record as the window drains it
  (`perf_drain`, two pictures late, the records' own delay for their GPU times): the CPU time is the
  record's time (the render thread's replay with the submit thread's submit and present) less the
  fence waits, the image acquire and the present call (which waits for the compositor's queue); the
  GPU time (API 35) is the timed record's span less its display wait (`rd_perf_pace_gpu_ms`), the
  last timed one's for the pictures between (the renderer times one picture in 250 ms unless a
  present that blocked arms every one; no new GPU queries). On API 35 the report's total is the
  larger of the two (a pipelined picture is held by its slower side and the target is a rate), on
  API 33 and 34 the CPU's.
- **The threading.** The NDK says a session's methods are not thread safe, and its reports may be a
  binder call, so the game thread only hands each picture over (a ring of 128 written with atomic
  stores, `perf_hint_push`; the target and the ids the same way: no lock, no system call) and a
  thread of its own, `ico-perf-hint` (on the process's cores, normal priority), makes every call:
  it wakes at the system's preferred update rate (`APerformanceHint_getPreferredUpdateRateNanos`,
  4-50 ms, 16 ms when none is given), reports every picture waiting and times each call into the 10
  s line. Nothing runs on the render thread. In the background it sleeps until woken.
- **Off**: before API 33, a missing symbol, no manager, or a session the system refuses
  (`createSession` answers none on a device without hint support): the port runs exactly as
  before and says so once; a refused session is not asked again in the run.
- **Game Mode** (`android/app/src/main/res/xml/game_mode_config.xml`, the manifest's
  `android.game_mode_config`): the battery and performance modes are declared as the game's own,
  so the system applies no intervention of its own in them, and no downscaling, frame rate
  override or ANGLE is allowed in any mode. The mode the player chose (`GameManager.getGameMode`,
  `IcoActivity.gameMode`) is read once for the line only. The manifest already had
  `android:appCategory="game"` and `android:isGame="true"`.
- **Game state** (Android 13 and later, `IcoActivity.gameStatePlay`): at the window's open the
  system is told once that the game is in play (`GameManager.setGameState`: not loading, a
  gameplay that may be interrupted), the hint Android's game framework reads for a foreground
  game; nothing in the game changes by it, and what a phone's power framework does with it is the
  vendor's. The same call reads whether the system offers the sustained performance mode
  (`PowerManager.isSustainedPerformanceModeSupported`), which the port never asks for: it holds
  the clocks lower and steadier. The line: `window: game state: the system told the game is in
  play (GameManager.setGameState: not loading, gameplay that may be interrupted); the sustained
  performance mode not offered (never asked for: it holds the clocks lower)`, or `not told (...)`
  with why.

The lines (how to read them with the CPU clocks: [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-performance-hints)):
`window: performance hints: on (API 35; session of 3 threads: game 9001, render 9040, submit 9041;
target 7.81 ms a picture (the pacer's present gap); GPU durations reported yes; game mode standard
(1); the system's update rate 16.67 ms, the reports made every 16 ms off the game and render
threads; made in 0.42 ms)`, `... on again (...)` after the background, `window: performance hints:
session closed (the app in the background; made again on its return)` (both the first 8, then every
100th), or `window: performance hints: off (<why>; game mode <mode>); the port runs as before`; each
10 s block `window: performance hints: 612 reports (actual CPU 4.12 ms / GPU 18.40 ms of the 7.81
ms target; over target in 598), the report calls 3.10 ms in all (longest 0.21 ms), target changed 0
times` with `; GPU this picture's own in N of M, the last timed one's otherwise`, `; threads
changed N times`, `; N failed (error E)`, `; N dropped (the queue full)` and `; N not reported (in
the background)` when they happened. `perf_hint_test` holds the pure part against a fake backend
([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)); the NDK's side runs only on a phone.

**Not called:** `APerformanceHint_notifyWorkloadIncrease` (Android 16). A release candidate made it at
each second at one picture a tick behind the step rule (the clock lift); on the owner's Pixel
every call was taken and the seconds after stayed at one a tick with the same clocks. The NDK
documents its effect as lasting one cycle and says it is not for an ongoing heavy load, which
reported durations are for; it was taken out. `APerformanceHint_setPreferPowerEfficiency` is not
called either (its default, off, is what the port wants). **The target under Uncapped** stays the
present gap (7.81 ms at 120 Hz), which the reports exceed at two pictures a tick and at one alike:
the documented contract is the desired duration of a cycle, and a target the pictures could meet
(a tick's share) would tell the system the good state was early and lower its help. Every 10 s
block on every platform `window: worst second of the block: ...`
([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#one-picture-a-tick-and-the-worst-second-the-owners-pixel)
reads it).

## The renderer switched from the menu

Options > Graphics > Apply switches the backend, or the graphics card it runs on, without ending
the run ([UI.md](UI.md) has the page; the player's side is [OPTIONS.md](../OPTIONS.md#graphics)).
The page asks through `UiGraphicsHost` (`port/platform/window_switch.c` (`hostBegin`)), which
queues the name and the card (`""` automatic); the
event pump runs it on the next pump, after `video_apply`, between two steps of the game and never
inside a present (`ico_window_switch_pump`). A frame is always open at pump time: `dl_Swap` closes
the tick's frame and its `dl_Clear` opens the next one at once (`ico2/seki/src/DisplayList.c`), and
`gsbHostFrameHead`, `gsb_SetGsDefault` and `FullScreenEffectBefore` record into it in the same
step. That frame goes with the renderer; `rd_resume_frame` opens one again after the switch so
the rest of the next tick records into a frame (its `rd_temp_target` slots are freed with it and
nothing is logged as outside a frame), and that frame is closed without a picture (`rd_end_frame`
discards it, `RdContext.discardOpen`), since its start went with the old renderer. So the tick
of the switch has no picture: the new window shows nothing until the tick after it presents.
The switch runs under its own watchdog limit instead of the game's
(`ico_diag_watchdog_switch(60, "switching the renderer from <old> to <new>")`, `SWITCH_WATCH_S`):
the device's start and a cold pipeline set can take longer than the game's later limit, but a
step that never ends is a hang. While it is on the game's limits do not count; 60 s without a
step line, a shader or pipeline made (`RhiWaitHooks.made`, every backend), an OpenGL compile that
still uses the CPU (`RhiWaitHooks.moved`, `waitMoved`: one vertex shader took 58.8 s on an Intel HD
Graphics 2500 with Mesa, and past 60 s on the next run, which the watch ended while the compile still
worked) or a pipeline of the set finished ends the run with the watchdog's report (below), the main thread sampled where it
stands, inside the graphics driver when it hung there. Each step writes its line at once before it runs (`ico_diag_step`: stdout and stderr flushed
first, then the diagnostics' unbuffered handle; stderr is fully buffered on Windows and the switch
runs inside one pump, so its lines sat in the buffer), so a kill leaves the step it was in as the
log's last line. The switch
(`ico_window_switch_backend(name, adapter, trial)`; `trial` is Apply's, a switch back is not):

1. Refused, `-2`, nothing touched: a build with one renderer (unless name is the backend running:
   a switch of the card alone), a name it does not link, a movie playing (`mpegPlay`), photo mode,
   the model viewer, the touch layout editor. Nothing either, `0`, when name runs already on the
   card asked for (`adapterRunning`: `""` counts as the card `rhi_adapter_list` marks
   `automatic`), except for `ico_window_switch_restart(why)`'s switch, the renderer made again in
   place on purpose (issue 123's ladder, [VU_SKIN_CHECK.md](VU_SKIN_CHECK.md#the-ladder)). Otherwise the card goes to the backend first, `rhi_set_adapter_wanted(adapter)`,
   the value the start set from `[video] adapter` kept for step 4.
2. The texture ids kept outside the renderer forgotten: the font pages (re-uploaded from their CPU
   atlases, `ui_font_forget_textures`) and the GS shim's placeholders (`gif_HostForgetTextures`).
3. `ico_window_reopen` (window_host.c): the window's mode, size, place and display noted
   (Windowed: its size and position; otherwise the start's 960 x 720; `SDL_GetDisplayForWindow`),
   `rd_suspend` (the renderer shut down keeping
   the scene size, the GS state between frames, the frame numbers, the mirror mode and the VU
   lists with their resident programs; the texture cache's entries forgotten; a texture or mesh
   slot first used after `rd_init` takes a generation above every one given out before,
   `port/render/rd_core.c` (`texAlloc`) and `rd_mesh.c` (`meshAlloc`), so an id kept from the
   renderer before names nothing and is made again on its next draw),
   the display clock stopped, the window destroyed, `rhi_create_backend`, a new window through
   `window_create` and `window_attach` (the start's own: the backend's flags and OpenGL's pixel
   format, the exclusive request, the message hook, the backend's pipeline cache file; the
   window made at the Windowed position, else centred on the display the old one was on,
   `SDL_WINDOWPOS_CENTERED_DISPLAY`, so Fullscreen and Borderless stay on their monitor; the
   start passes `SDL_WINDOWPOS_UNDEFINED`, `SDL_CreateWindow`'s own),
   `rd_resume` with `video_settings`, then what the start does after `rd_init`: the crash
   handler's cache, robust and retry state (`ico_diag_set_startup_retry`, below),
   `rd_blend_selftest`, `rd_vuprepass_selftest`, the pipeline set behind the start-up
   screen's change form titled "Changing the graphics" (opened before `rd_resume`, so a switch to
   OpenGL's shaderless screen shows it too; [The start-up screen](#the-start-up-screen)) unless the run makes pipelines as frames need them
   (`rd_pipelines_lazy_on`), the cache saved, `rd_fog_selftest` (which runs the DATE and fx-local
   self-tests again: their once flag is `RdContext.dateRan`, cleared by every `rd_init`, so the
   new device's verdicts replace the ones `rd__profile_init` dropped; the start runs them once as
   before); then the pointer's relative
   mode, the touch zones, the display clock started again, `video_apply(1)` and
   `window_size_recheck`. The time goes into `pausePendingNs`, a pause of the host as a
   swapchain rebuild's is.
4. The new backend did not start (no window, or `rd_resume` failed; on OpenGL also a shader
   compile past the GPU hang limit, which fails `rd_init`, or a fence past it during the
   self-tests, `reopen_lost`, which takes the renderer down again): `ico_window_reopen` on the
   backend that ran with the card asked for before (`rhi_set_adapter_wanted` back to it), `-1`.
   When the driver stalled in a compile (`RhiWaitHooks.stalled`) a box says so after the switch
   back, the watchdog paused while it is open: "OpenGL could not start: the graphics driver
   stalled compiling <shader> (no answer in N s). The game went back to <previous>. ..."
   ([RHI.md](RHI.md#opengl), "Shader compiles"). That failing too ends the run, `-3`: the pump returns 0 and
   `main_host.c` shows a box naming both renderers (`ico_window_switch_end_text`), writes a
   report, logs the exit reason "no renderer started after Options > Graphics > Apply" and saves
   nothing (`ui_settings_save_on_quit` is not called).
5. On success (or after the `-1` restore) `rd_resume_frame`, and the page's card names installed
   again from the renderer now running (`installAdapters`: `rhi_adapter_list`'s suitable entries,
   `rhi_adapter_name`, the `automatic` entry, into `ui_settings_set_adapter_names`;
   `ico_window_switch_install` does the same at the start).

The crash and loss steps (startup_retry.h) after a switch: `ico_window_open` hands its choice to
`ico_window_switch_started` once the renderer is up (the player's, or Automatic's with its
fallback or restart backend). From Apply until Keep the renderer is on trial
(`ico_diag_set_backend_trial`, set before `ico_window_reopen` so the switch's own pipeline set,
the likeliest crash point, is covered): a driver crash while preparing the shaders or a device
loss writes the report and plans no relaunch, since the file still names the renderer before.
A switch back (Revert, the countdown's end, the `-1` restore) passes the start's explicit flag
for the start's backend, so an Automatic start keeps Automatic's Direct3D 12 steps; Keep passes
the kept backend as the player's (`ico_diag_set_backend_choice`). A switch back that failed has
the Apply renderer running again, on trial.

The game's sound is paused for the whole switch, steps 2 to 4 and a switch back inside it
(`start_music_host_change_begin` before them, `start_music_host_change_end` after them and before
a box the switch shows: a hold of its own beside the Android lifecycle's, `pause_hold.h`), and the
start-up music plays over the "Changing the graphics" screen as at the start, after the same 1 s
delay, so a short switch plays nothing ([AUDIO.md](AUDIO.md#the-start-up-screens-music), "Changing
the graphics"). "Changing the display" leaves the sound alone. The game's state is the CPU's: its textures are decoded again from its
memory on the next cache miss, its meshes built again from the packets, and the glow and the
motion blur trail start again as after a resume. Nothing is written by the window. The page keeps
the choice outside the config from Apply until Keep (`s_gfx.trial` and `s_gfx.trialAdapter`,
`port/ui/settings_graphics.c`; the config holds the values the page found), so every save in between (the close button's `ui_settings_save_on_quit`, any
`ico_config_save`) writes the value the page found; Keep puts the choice into the config, and a
FAILED Apply leaves the value the page found there, as Revert does. Automatic on the row counts as
the host's `automatic()` (the backend Automatic started this run), so a run that fell back from
Vulkan offers no Apply for Automatic on that backend.

Log lines (stderr, one per event):

- `window: Graphics API <new> applied from the menu (was <old>), <s> s`
- `window: Graphics API <new> did not start (the lines above say why); back on <old>`
- `window: Graphics API <old> restored (reverted|not kept in 10 s), <s> s`
- `window: Graphics API <name> kept`
- a switch of the card (the same lines, one per thing that changed: the Graphics API line alone
  when only the backend changed): `window: Graphics card <new> applied from the menu (was <old>),
  <s> s`, `window: Graphics card <name> restored (reverted|not kept in 10 s), <s> s`,
  `window: Graphics card <name> kept`, and `window: Graphics card <name|automatic> did not start
  (the lines above say why); back on <name|automatic>`
- `window: Graphics API <name> not switched to: <reason>`
- `window: Graphics API <old> did not start again either; the game ends`, then the exit reason
  `no renderer started after Options > Graphics > Apply`
- `ico_pc: the graphics driver crashed while preparing the shaders of the <name> renderer
  applied from the menu and not kept yet: the game does not start again; the next start uses the
  renderer the settings name` (the crash report's log)
- `ico_pc: the graphics card stopped responding on the <name> renderer applied from the menu and
  not kept yet: the game does not start again; the next start uses the renderer the settings
  name`
- `ico_pc: diagnostics: watchdog: switching the renderer from <old> to <new>; its limit is 60 s
  without a step, a shader or a pipeline made, or a start-up check begun, ended or drawing (the
  game's own limits wait)` before, `ico_pc: diagnostics: watchdog: switching ... over after <s>
  s; the game's limits count again` after; the heartbeat meanwhile ends `| switching the renderer
  from <old> to <new> for N s, last step: <step>`. Progress for the limit: each step line, each
  shader or pipeline made (and an OpenGL compile still using the CPU), each pipeline of the set
  finished, each start of the window's start-up screen pulse between two self-test steps or rate
  card frames, and (issue 248) each of the renderer's start-up checks begun or ended and each
  picture begun inside one (`rd.h rd_set_check_progress_fn`, `diag_host.h
  ico_diag_switch_check`): on a processor-drawn device (Mesa's llvmpipe) the checks under the fog
  self-test's one step line ran past 60 s in all, each moving, and the watch ended the run. Once
  a switch's checks have run for half the limit: `ico_pc: diagnostics: watchdog: switching ...:
  the start-up checks have run N s so far (C ended, P pictures), past half the switch's limit of
  60 s; each check begun or ended and each picture drawn in one is progress, so only 60 s with
  none ends the run`. A hang: `ico_pc: watchdog: switching ...: since the last step line C
  start-up checks ended and P pictures began in them (C and P in the switch); inside the check
  "<name>" for N s, its last picture begun N s ago` (or `no check open, the last ("<name>")
  ended N s ago`, or `no start-up check began in this switch`), then `ico_pc: WATCHDOG:
  switching the renderer from <old> to <new>: nothing moved for 60 s (the last step: <step>)`,
  the main thread's place and stack, `ico_pc: the last step: <step>`, the threads, the report
  file, exit code 4. At a game's start the same checks run before the watchdog's limits are in
  force (`ico_diag_start` follows the window's start), so no limit counts them there. In play a
  new SCENE size (a resolution change) runs the size checks again inside one Main tick, with no
  switch watch: each check call is also the game's second sign of life (`progress`, as
  `ico_diag_note_progress`), so the later limit (60 s with no new Main tick) does not end a run
  whose checks move. Sizes from issue 243's and 248's logs (Mesa's llvmpipe on a 2-core Celeron):
  the start's rerun set took 23.5 s at 512x448, 30.4 s at 960x720 (its largest check, the tail
  depth one, 6.8 s) and 14.8 s on Vulkan; 4.2 s on OpenGL. Half the limit at 960x720 meant a
  larger SCENE could pass it; a check silent for 60 s still ends the run (`diag_test`'s
  `playchecks`)
- the steps, each written at once before it runs: `window: switch: <old> -> <new>[ on <card>]
  begins`; `window: switch to <new>: stopping the render thread`, `... suspending the renderer (the
  old device's end)`, `... destroying the old window`, `... creating the window (windowed|full
  screen)`, `... attaching the window (its mode and display)`, `... starting the renderer (the
  device and its shaders)` (then `rd: starting the device and making its shaders (the backend's
  lines follow)`, the backend's own start lines, OpenGL's written at once, and the start-up
  shader set's steps from the made hook: `window: shaders: the start-up set begins, 1 of M (the
  progress screen counts them)`, `window: shaders: N of M made in S s` at each quarter,
  `window: shaders: the start-up set is over, N made in S s`; OpenGL's own progress screen
  meanwhile, [RHI.md](RHI.md#opengl)), `... the blend
  self-test`, `... the VU pre-pass self-test`, `... the pipeline set`, `... the fog self-test`,
  `... starting the render thread`, `... up in <s> s`; a revert `window: switch: <new> did not
  start; back to <old>`, then the old renderer's steps; the start's own: `ico_pc: start: the log is
  open; next the settings, the game data and the window` (right after `ico_diag_init`), `ico_pc:
  start: the game data is ready; opening the window and the renderer`, `window: start: creating the
  <backend> window`, `window: start: starting the renderer on <backend> (the device and its
  shaders)`, `window: start: the blend and VU pre-pass self-tests`, `window: start: the pipeline
  set`, `window: start: the fog self-test`, `window: start: up in T s; the game runs`. The crash
  and watchdog reports repeat the last one (`ico_pc: the last step: <line>`; a watchdog's not in a
  switch `the last start-up step:`)
- `window: Graphics API <new>: the driver stalled compiling <shader>; the box says so`
- `window: the opengl device stopped while it started (the lines above say why); the switch goes
  back`
- after each window: `window: video driver ...` (`window_attach`) and
  `window: <w>x<h> pixels, <backend> on <adapter>, present mode <mode>`
- the page's own: `settings: Graphics API back to <value|automatic> (reverted|not kept in 10 s)`
  and, after a FAILED Apply, `settings: Graphics API back to <value|automatic> (<name> did not
  start)`; for the card `settings: Graphics card back to <name|automatic> (...)` in the same two
  forms

**The window build's switch test.** `[dev] backend_switch_test = "opengl,vulkan"` (ini
`backend_switch_test`) runs the listed renderers in turn from the event pump through the page's own
calls (`hostBegin` with Apply's reason, the pump's switch under its watch, then Keep), the first
300 pumps after the start and each next one 120 pumps after the last returned, waiting while the
opening's movie refuses it (`port/platform/window_switch.c` (`selftestPoll`)). Its lines are steps:
`window: backend switch test: opengl,vulkan, from vulkan, the first after 300 pumps`, `window:
backend switch test: vulkan -> opengl: applied and kept in <s> s` (or `FAILED (refused|did not
start|done on another renderer; running <name>) after <s> s`), `window: backend switch test: done,
N switches, F failed`. ctest `backend_switch_window` (label `window`) runs it on the Linux window
build: Vulkan on lavapipe, OpenGL on llvmpipe, SDL's offscreen driver
([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

Not verified: no switch has run anywhere (the game is not run in the container; a switch of the
card alone has not run on a computer with two cards either); the swap was
syntax-checked only, and `rd_suspend`/`rd_resume`/`rd_resume_frame` are tested on lavapipe
(`rd_msaa_test`). Open points for the first runs: the window's place on a desktop that
places new windows itself (Wayland ignores window positions), the exclusive fullscreen
mode on a new window, and a frame the game keeps across ticks (`fbKeep` screens) that has no
picture until the game draws a new one.

## OpenGL ES on Android

The Android build links Vulkan and OpenGL ES (the `android-arm64` preset and
`android/app/build.gradle`, kept the same by ctest `android_build_check`); Vulkan is the game's
renderer and OpenGL ES a manual choice on the Graphics API row (Automatic, Vulkan, OpenGL ES),
never picked by the automatic order ([BACKENDS.md](BACKENDS.md#opengl-es)). The manifest asks for
OpenGL ES 3.1 with `android:required="false"`, so a phone without it still sees the game; the
Vulkan feature stays required. The window's side is `port/platform/window_gles.c`, its rules
`port/platform/gl_switch_rule.c` (pure C, ctest `gl_switch_rule`).

- **The window.** Before `SDL_CreateWindow` of an OpenGL ES window `window_gles_attributes` sets
  the ES profile, 3.2, double-buffered, no depth, stencil or sRGB (the backend asks again for 3.2,
  then 3.1), and on Linux SDL's `SDL_OPENGL_ES_DRIVER` hint to `1`, so the X11 driver makes the
  context through EGL with the system's OpenGL ES library; a desktop OpenGL window resets the
  hint. `window: OpenGL ES window: the ES profile 3.2 asked of SDL's <driver> driver (...)`. Once
  the renderer is up, `window_gles_up` logs `window: OpenGL ES up on SDL's <driver> driver: the
  context through EGL (EGL display <p>, window surface <p>); swap interval <n>`. Then the EGL
  config's swap interval range, read with `eglGetConfigAttrib` from SDL's EGL loader
  (`SDL_EGL_GetProcAddress`, no new linkage; not on Windows): `window: OpenGL ES swap interval
  range of the EGL config: min <a>, max <b> (EGL_MIN_SWAP_INTERVAL, EGL_MAX_SWAP_INTERVAL); the
  interval in force <n>`, or `... range: not read (<why>); the interval in force <n>`.
- **Pacing.** The swap interval alone: `window: OpenGL ES paces by the swap interval alone: no
  present timing, no FIFO from the start and no mailbox switch (Vulkan's), no pre-rotation (the
  system turns an EGL surface)`. An EGL window surface has no turn of its own to match, so the
  present's turn is 0 (`rhi_swapchain_rotation`, `gl_swapchain.c`;
  [DISPLAY.md](DISPLAY.md#the-turned-swapchain) is Vulkan's). The
  graphics driver packages are Vulkan's alone: on OpenGL ES no package is loaded (`window: OpenGL
  ES runs on the phone's own driver ...`), and their loss and present hooks
  (`gpu_driver_android.c`) return at once.
- **A start that does not come up.** On Linux, when the OpenGL ES window or the renderer's start
  fails, `window_gles_start_back` logs `window: OpenGL ES did not start (the lines above say why):
  this start goes on with vulkan; the Graphics API setting is kept (...)`, shows a box and goes on
  with Vulkan (`ico_gles_start_fallback`). On Android SDL's one window is never made again in the
  process (after `SDL_DestroyWindow` the next `SDL_CreateWindow` finds no native window, and a
  second try aborted in the system's Java runtime), so the same start goes back by a restart of
  the app: the marker `BACK` is written and the next start runs Vulkan with the box
  (`window_gfx_start_result`, `window_gfx_restart.c`). The setting is not written either way:
  Options > Graphics still names OpenGL ES and Apply tries it again.
- **Whether OpenGL ES is listed.** The Graphics API row lists OpenGL ES only on a device found to
  run it (`ico_gles_row_names`, `gl_switch_rule.h`), or while it runs. After the renderer starts,
  `window_gles_probe.c` makes one small off-screen OpenGL ES context on a thread of its own (never
  the window's thread or a game fiber), through EGL and OpenGL ES opened at run time
  (`port/platform/gles_probe.c`: `dlopen` of `libEGL` and `libGLESv2`, because SDL's own GL
  context needs a window and the window's flag decides Vulkan or OpenGL for good). It uses a
  surfaceless context where EGL offers one, else a 1 x 1 pbuffer, asks for 3.2 then 3.1, reads
  the version, the limits and the extensions, runs the OpenGL library's own requirement table
  (`gl_es_needs_judge`, `port/rhi/gl/gl_es_needs.h`), and destroys the context: nothing is drawn.
  On Linux without a display it takes Mesa's surfaceless platform. One line: `window: OpenGL ES on
  this device: can run (OpenGL ES 3.2, "<version>", "<renderer>"; every requirement the game has
  is met) (<ms> ms; listed in Options > Graphics)`, `... cannot run: <items> (...; not listed in
  Options > Graphics)` or `... no context: <why>`. The answer is awaited `GLES_PROBE_LIMIT_S` (10
  s): a driver that does not answer keeps OpenGL ES off the row for the run (`no context: the
  driver did not answer in 10 s`), and the start is never held. The verdict is kept in
  `gles-probe.txt` in the logs folder, keyed by the EGL vendor and version and the driver's
  loaded libraries (path, size, time), so later starts on the same driver make no context; a
  start that ended inside a probe leaves its `probing <version>` line, and that build does not
  probe again (`not probed: a start of this build ended while it probed`). A probe that got no
  answer (past the 10 s, or no thread for it) is not that: its run goes on, so it replaces the
  line with `unanswered <version>: <why>`, its run keeps OpenGL ES off the row, and the next start
  probes again (`the probe of a start before got no answer (...): probed again`; the rule
  `ico_gles_probe_mark`, `gl_switch_rule.c`, ctest `gl_switch_rule`). On llvmpipe the
  first probe takes about 30 ms (most of it `eglInitialize`), a kept verdict none. A config that
  names `opengles` on a device whose kept verdict is `cannot run` starts on Vulkan with the
  failed box, the setting untouched (`window: Graphics API opengles is set, but this device's
  OpenGL ES was found not to run the game (...)`).
- **The switch from the menu on Android: a restart.** Between Vulkan and OpenGL ES the window's
  kind changes (SDL's `SDL_WINDOW_OPENGL` is a creation flag, and SDL has no call that moves one
  window between Vulkan and EGL), and the one SDL window cannot be made again in the process, so
  Apply restarts the app onto the new renderer (`window_gfx_restart.c`, the rules in
  `port/platform/gfx_trial.c`, ctest `gfx_trial`):
  1. In play (on the pause menu's pages, where Options is) the moment is saved first to the
     switch's own state slot (`ICO_STATE_SLOT_SWITCH`, `renderer-switch.ics`, never one of the four
     slots). Where it cannot be saved (Permadeath, a movie, the disc busy) the switch is refused
     with a popup that says to change it from the title; from the title nothing needs saving.
  2. The marker `renderer-trial.txt` (logs folder, beside the start's retry ladder; never the
     player's config) is written with `switching`, the settings changed elsewhere are written,
     the run is marked as ended cleanly, and `IcoActivity.restartApp` starts the launch intent in
     a new, cleared task and ends the process (`ico_android_restart`, `host_android.c`).
     `window: renderer switch: vulkan -> opengles on Android restarts the app (...)`, `window:
     renderer switch: the app starts again on opengles`.
  3. The next start reads the marker (`window: renderer trial: marker switching (...): the
     switch's start on the renderer on trial; this start on opengles`), writes `starting`, skips
     the opening in memory and starts the trial's renderer; once it is up the marker says
     `on-trial`. Then the way to the countdown runs (`gfx_trial_resume_next`, `gfx_trial.h`;
     `window: renderer trial: <step> -> <step> (Main tick <n>)` at each step). Options can
     only open once the title's menu is up: its layout is current and faded in, its card check
     has decided, and nothing is loading. Before that, `lt_switch_layout` does nothing (the
     model viewer's way back follows the same rule).
     - **From the title:** the title's menu is masked at the first Main tick (`the title's
       menu masked at Main tick 1`). Once the menu is up, Options opens on the Graphics page
       (`settings: Options > Graphics opened over the title for the keep countdown (layout
       <n>)`).
     - **From play:** the moment loads once the title's menu is up (`window: renderer trial:
       back at the moment before the switch`), which returns to the Graphics page it was saved
       on.
     - **The countdown:** when the page shows, the countdown starts as after the page's own
       Apply (`settings: the keep countdown after the restart onto opengles (...)`). A start
       that took over 10 s waits for the first button or tap. A step that does not come in its
       limit (3600 Main ticks for the title's menu or the load, 300 for the page) starts the
       countdown anyway, with a line.
  4. Keep writes the setting and deletes the marker and the state. Revert or the countdown's end
     saves the moment again and restarts once more onto the renderer before (`reverting`): no
     box. A trial renderer that does not start (`back`), a run that ended in the trial's start
     (`starting` read again) or in its countdown (`on-trial` read again) all start on the
     renderer before with the failed box, at the moment, the setting untouched. A marker read
     `GFX_TRIAL_MAX_STARTS` (3) times is dropped. A restart that does not come in
     `GFX_RESTART_WAIT_MS` (10 s) gives the switch up as failed.
  A switch of the same kind (Vulkan to Vulkan on another adapter, the issue 123 in-place restart)
  keeps the window and makes the renderer again on it. A destroy and create reached on Android
  for a change of kind is refused with a line instead (`window: switch to <name>: refused: on
  Android this needs a restart of the app`).
- **The compile's wait and the switch's watch.** On OpenGL ES a deferred compile is given up
  after at least `ICO_GLES_COMPILE_WALL_S` (60 s) without progress, the GPU hang limit when longer
  (`ico_gl_wait_limit_s`): a phone's driver may compile on threads of its own, which the compile
  thread's CPU clock does not count, so the time may be the wall's. The switch's watch is that
  limit plus `ICO_SWITCH_WATCH_MARGIN_S` (30 s; 90 s by default), else `ICO_SWITCH_WATCH_S` (60
  s) (`ico_switch_watch_s`). `window: <name>: a shader compile is given up after 60 s without
  progress (the GPU hang limit is 30 s; ...); the switch's watch is 90 s`.
- **The app in the background.** The [window lifecycle](#window-lifecycle) releases the surface
  and makes it again as on Vulkan: SDL's Java side destroys the EGL surface with the activity's
  surface and makes it again when the surface comes back (`SDLSurface.surfaceDestroyed`,
  `surfaceChanged`), and `rhi_recreate_surface` makes the context current on it. A context the
  system took meanwhile (an `EGL_CONTEXT_LOST` in SDL's error) is a lost device: `rhi_gl:
  recreate: the OpenGL ES context was lost while the window had no surface (<error>): the device
  is lost`, then the window's usual loss path.
- **The keep countdown.** After a switch of over 10 s the countdown waits for the first button
  or the first tap anywhere on the touch screen ([UI.md](UI.md)).
- **The rc remote.** `graphics-api NAME`, `graphics-api keep` and `graphics-api revert`
  ([ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-commands)) go through the Graphics page's own Apply,
  Keep and Revert (`ui_settings_graphics_remote`, `settings.h`); on Android a switch between
  Vulkan and OpenGL ES restarts the app, which `tools/phone_run.py run es-switch` follows.

Not verified: nothing here has run on a phone (the game is not run in the container). Open for
the first runs: whether SDL's error text for a lost context names `EGL_CONTEXT_LOST`, the app's
restart and the state's load at the title after it, the probe on a phone's EGL, and the compile
thread's shared context on Android's EGL.

## Java calls and the game's fibers

The game's code runs on fibers whose stacks are in the fiber pool, outside the game thread's own
stack. Android's runtime refuses a Java call made from there. The call returns null and leaves a
`StackOverflowError` pending on the thread (see [RA.md](RA.md) for the network queue's first
device run). SDL's own Java calls never check for it, so it stays pending until the next call
that clears one. If the thread ends with it still pending, SDL detaches the thread from Java and
the process ends as a crash in Java code (`java.lang.StackOverflowError: stack size 31MB` on
`Thread-N`, the 32 MB game thread).

The rules:

- **Where the calls are made.** Every Java call is made on the game thread's own stack: before
  the boot, or from the window's pump between two steps of the game (the host loop). A request
  from the game or the menus, which run on fibers, is latched and performed by the pump. Examples
  are the share menu (`share_report_arm`, `share_report_pump`) and the renderer switch's restart
  (`window_gfx_restart_begin`, then `restart_step` in `window_gfx_restart_pump`).
- **The system's locale.** On Android, `SDL_GetPreferredLocales` is a Java call (SDL's
  `Android_JNI_GetLocale`: `CallStaticObjectMethod` with no exception check, read from the
  shipped `libSDL3.so`). The game asks for the language through `sceScfGetLanguage` on a fiber
  in its boot. So `main_host.c` asks once before `ico_host_init` (`ico_sysconf_host_prime`), and
  both host answers come from that value: `scf: the system's locale asked before the boot, on the
  host's own stack (...): language <n>, Japanese <yes|no>`.
- **A pending exception.** `ico_android_jni_clear_pending` names and clears an exception left
  pending on the thread. It runs at every pump (`window_gfx_restart_pump`) and at the game
  thread's end (`main_android.c`), and only where Java can be called. It logs `host: a Java
  exception was left pending on this thread by an earlier call (...): <class>; cleared <where>`,
  the first 8 times.
- **The restart's guard.** `ico_android_restart` checks the stack (`jni_on_thread_stack`, the
  network queue's rule) and a pending exception before its first Java call, and names the
  exception's class when a lookup or the call fails.
- **The check.** ctest `jni_stack_check` (`tools/check_jni_stack.py`) keeps these rules in the
  sources.

## Android graphics driver packages

See [ANDROID_DRIVERS.md](ANDROID_DRIVERS.md): the driver package picker, the drivers folder, the driver page and the fallback to the phone's own driver after a loss.

## Graphics device access on Linux

`port/platform/gpu_access_linux.c` (Linux desktop builds only: `ICO_GPU_ACCESS_BUILD`; elsewhere
`ico_gpu_access_start` and `ico_gpu_access_current` are empty inlines) answers, once a start,
whether the process can open the graphics device and why not (issue 243). It reads, under a root
path and through injected process calls (`IcoGpuAccessOs`) so the test runs over fake roots:
ChromeOS's Linux environment (`/opt/google/cros-containers`, `/dev/.container_token`) and its
newer container-less kind (`/etc/profile.d/10-baguette-envs.sh`); `/dev/dri`'s render and card
nodes; whether `/dev/dri/renderD128` exists, is a character device, can be opened read-write,
and its group; the process's user, group and groups; and the group database
(`/etc/passwd`, `/etc/group`). The case, first match: `not-chromeos` (any system that is not
ChromeOS's Linux), `no-node` (no render node: the VM was not given the GPU), `opened` (the node
opens), `not-live` (the group database lists the user in the node's group but this process does
not hold it: added, Linux not started again), `no-group` (neither), `denied` (the group held,
the open still refused), and `ICO_GPU_ACCESS_GROUPS_UNREAD` when the process's groups could not
be read (the notice then says the cause is not known, never the usermod line). The groups are
read with a buffer of the count `getgroups` reports (a user with more than 64 made the fixed one
fail and read as `no-group`); the facts keep the first 64 for the line. `window_host.c` calls `ico_gpu_access_start` before the start's
`rhi_create_backend`, which logs one line:

```
ico_pc: graphics device access: ChromeOS's Linux environment, the newer kind without a container; /dev/dri: card0 renderD128; /dev/dri/renderD128: a character device, group 993 (render), open refused (Permission denied); this process: user 1000 (pat), group 1000, groups 1000 24 27; holds the node's group: no; the group database lists the user in it: no; case: no-group
```

The case picks the start's notice text when the device draws with the processor
([BACKENDS.md](BACKENDS.md#the-window-and-the-order-the-backends-are-tried-in)), and
`ico_gpu_access_summary` the summary line's clause (`graphics device access: ChromeOS Linux
(newer kind), renderD128 not openable, group render not held`). The notice's Terminal line names
the node's group as read (letters, digits, `_`, `.` and `-` only, else `render`). The test:
`gpu_access_linux` ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

## Steam shortcut

Settings > Extras > Add to Steam writes a non-Steam shortcut for the program into the most recent
Steam user's `userdata/<id>/config/shortcuts.vdf`, inserting one entry before the end of the
`shortcuts` map so every existing entry keeps its bytes, after copying the file to
`shortcuts.vdf.bak`. Nothing is written while Steam runs, because Steam rewrites the file when it
exits (`port/platform/steam_shortcut.h`; `port/platform/steam_shortcut.c` (header comment)). The
entry's Exe is the program's own path, or, run from an AppImage, the AppImage file (the mount is
gone once the game ends), with its folder as the start folder (`port/platform/steam_shortcut.h`
(`ico_steam_self_exe`)); each press logs `ico_pc: Add to Steam: <exe> (start folder <dir>):
<answer>`. It is
compiled into the Windows and Linux window builds only, not macOS, Android or iOS
(`CMakeLists.txt` (the window build section)).

## The application icon

The title lettering's "I", cut out of two captured frames of the title and kept as files under
`<user folder>/icon/` (`ico-pc-<disc id>.png`, `.ico`, `.txt` stamp, and the copies `ico-pc.png`,
`ico-pc.ico`); nothing of it is in the repository or the download. Files, stamp, formats, the
matte and the tests: [APP_ICON.md](APP_ICON.md).

The same folder holds the two small files that let a start show the disc's own pictures before the
game has loaded them: the start-up screen's title letters (`letters-<disc id>.bin`, above) and, on
the systems with touch controls, the touch buttons' pictures (`touch-<disc id>.bin`,
[UI.md](UI.md) "The disc's pictures from a start's first draw"). Both are made from the player's
disc, checked when read and written again when they do not match.

## The null floor and the headless build

The game's render layer is compiled in both builds, so the state the draw phase changes (fades,
view matrices, the lightning's random reseeds, heap allocations) is the same with or without a
renderer; the headless build writes its packets and display lists as on the PS2, and the window
build sends the GS register writes to the decoder instead (`port/null/gfx_null.c` (header
comment); `ico2/seki/src/GifPacket.c` (`setGsReg`)). Under it,
`port/null/gfx_null.c` stubs Sony's libgraph and libdma: a DMA kick is a no-op and the GS is always
idle (`port/null/gfx_null.c` (header comment)). `port/null/libgcc_null.c` supplies `fptodp`, which
only feeds debug prints. `ico_port_null` links the host's devices (the disc,
[libpad](ARCHITECTURE.md#terms), libscf) into `ico_pc` and the device tests
(`port/null/CMakeLists.txt`).

The headless build (`ICO_HEADLESS=ON`) leaves out the window, rd, the
[RHI](ARCHITECTURE.md#terms) and SDL. It differs from the window build in its defaults, all from
`port/platform/main_host.c`'s header comment and `host_main`: vsyncs as fast as the CPU allows; a
trace by default; `pad-script.txt` beside the executable taken as the
[pad script](ARCHITECTURE.md#terms) when present, else no pad; no pad recording; `use_iso` on (the
disc image read in place); the clock fixed; no `config.toml` written unless `write_config=1`;
the user folder is the executable's folder. `--ticks N` (or `ticks=`) ends the run after N Main
ticks. In `CMakePresets.json` the `base` preset sets `ICO_HEADLESS=ON`, so `linux-x64` and the
presets that inherit it (`asan`, `fptrap`, the clang ones) are headless; `linux-arm64`, `win-x64`,
`android-arm64` and the Apple presets set it off. [TESTING.md](TESTING.md) covers the runs built
on it.

## Tests

`ctest -L platform` runs this layer's tests, together with those of `port/input`, `port/config` and
the top level (`cmake/IcoTests.cmake` (`_ico_test_area`));
[TESTING_PROGRAMS.md](TESTING_PROGRAMS.md#portplatformtest) lists each program.
