# The platform's diagnostics

The log, the heartbeat and watchdog, crash and bug reports, the loss ladder and the diagnostics the window prints. The rest of the subject is [PLATFORM.md](PLATFORM.md)'s.

The log is `logs/ico-pc.log`, stdout and stderr redirected there, rewritten each run with the run
before kept as `logs/ico-pc-previous.log`; `--console` keeps them on the console
(`port/platform/main_host.c` (`keep_previous_log`); `port/platform/host_config.h`
(`ico_host_redirect_output`)). After the start time and folder the log's next line is
`ico_pc: version <label> (commit <hash>)`, or `ico_pc: development build (commit <hash>)` when the
build has no package label (`port/platform/main_host.c` (`host_main`); `CMakeLists.txt`
(`ICO_VERSION_LABEL`)). On Windows the streams are fully buffered and the host loop flushes
them once per vsync; elsewhere they are unbuffered. Other files in `logs/`: the
trace (`trace-<time>.txt`, by default in the headless build only), the
pad recording (`input-<time>.txt`, by default in the window build only), `ico-pc-perf.csv` with
`[dev] perf_log`, and `audio.wav` with `audio_dump=1` (`port/platform/main_host.c` (header
comment); `port/platform/window_host.c` (the perf record comment)).

`ico_diag_init`, called as soon as the log is open, installs the crash handlers: a vectored handler
and the unhandled-exception filter on Windows, SIGSEGV, SIGBUS, SIGILL, SIGFPE and SIGTRAP on an
alternate stack on POSIX, and `abort` (asserts, `ico_assert`, the scheduler's fatal errors). A crash
writes the cause, the faulting address as module+offset, the current game thread and its last
kernel call, the Vulkan render pass last begun, the last 8 Vulkan commands recorded and the
renderer's last 16 pass ring entries ([RHI.md](RHI.md#device-loss), **The crash report's pass**,
**The crash report's last commands**), return-address candidates, the
heartbeat line and every thread, then the
[symbol lines](#the-symbol-lines) naming each offset and the [report file](#the-report-file), then
on Windows shows a message box naming the report and exits with code 3 (`port/platform/diag_host.h`;
`port/platform/CMakeLists.txt` (the link map)). An address in a library is named as the library's
file, the offset from its load address and its GNU build ID on Linux and Android too
(`libvulkan_intel.so+0x1a2b3c (build ID 5e2f...)`; Windows names the module through
`GetModuleHandleEx`): a crash at close inside the Vulkan driver's swapchain destroy was reported
as a bare `0x7f89cf64412b`. `port/platform/diag_libs.c` keeps a table of the loaded objects'
executable segments, names and build IDs, filled with `dl_iterate_phdr` at `ico_diag_init` and
after every renderer start and switch (`window_host.c`, where the graphics driver's libraries have
just been loaded, and after a switch destroys the old backend's window, with which SDL unloads its
library), two copies with the new one published whole, so the handler reads it without the
loader's lock, an allocation or stdio. The crash block and the watchdog's report pin the published
copy first (`ico_diag_libs_pin`), so all their lines read one table; a refresh on another thread
then writes only the other copy, or nothing when that one is pinned. A library unloaded since the
last refresh keeps its row until the next refresh drops it (the table is made again whole), so an
address in its old range in between would be named after it; one loaded since is a bare address. After the program's own candidates the stack scan writes
`ico_pc: stack, return-address candidates in libraries (innermost first): name+0x...`, then
`ico_pc: library <name>: build ID <hex>, code at 0x...-0x... (load address 0x...)` once for each
library named (`diag_libs`). Every
diagnostic line is written with one unbuffered OS call to its own handle on the log, so a crash
leaves everything before it (`port/platform/diag_host.c` (header comment)). A restart of the device
keeps only what reached the disc (issue 215: the Retroid's log came back full size and all zero
bytes), so on Android each start-up step, heartbeat, stall line and device loss asks for the log to
be synced, and the watchdog's thread serves the ask at its next poll (250 ms): the stderr pipe
drained into the file, then one `fdatasync` of the log, never on the render or submit thread and
at most four a second however many lines ask; the watchdog's own end syncs before its box
(`port/platform/diag_host.c` (`log_sync_ask`, `log_sync_serve`), `ico_diag_log_sync_ask`). No line
is added. On Android the handler
then puts the system's handlers back so the system still writes its tombstone
(`port/platform/diag_host.c` (`restore_handlers`)).

On Windows, three exception codes are messages to a debugger and never crashes: 0x406D1388 (the thread-naming exception, which SDL raises for every thread it makes and some drivers raise too) and the two OutputDebugString codes 0x40010006 and 0x4001000A. Both handlers return `EXCEPTION_CONTINUE_EXECUTION` for them (the raise returns to its caller, as SDL's own temporary handler does) and log `diag: thread-name exception from <module> ignored (thread <id>)` once per raising module, at most eight modules, the module being the first stack frame outside kernelbase.dll and ntdll.dll; the unhandled filter's line ends `(reached the unhandled filter)` (`port/platform/diag_host.c` (`ico_diag_benign_exception`), `port/platform/diag_os.c` (`diag_benign_note`); issue 142, where the filter reported 0x406D1388 as a crash and the report's wait ended the run a minute later).

On Windows a run can end with the fault's own code (0xC0000005) and no `CRASH:` line: the code
is the process's exit code only when no handler of ours ended it (every report ends with exit
status 3, `EXIT_CRASH`), so such an end means the fault never reached them (issue 247). Four
ways are covered:

- a fault on a game thread's fiber in code that is not the game's (`ntdll.dll`, `SDL3.dll`, a
  driver) or at an address in no library (a call through a stale pointer): the vectored handler
  reports only the game's own code and the C runtime's and left it to the system, and the system
  calls the unhandled filter from a thread's first frame, which a fiber's stack does not hold (it
  ends at minicoro's dummy return address), so nothing reported it. The handler now walks the
  fiber's frames as the system's dispatcher does and reports the fault when no frame on the way
  has an exception handler (`ico_fiber_fault_unhandled`; a fault a library handles itself, such as
  `IsBadReadPtr`'s, is left to it). A frame whose handler is MSVC's stack cookie check
  (`__GSHandlerCheck`, the handler of most frames in Windows' own and the drivers' libraries,
  `RaiseException` among them) does not count: that handler always passes the exception on. A
  Windows 11 run showed the need: `RaiseException` on a fiber was judged handled through it, so
  an exception raised by code with no handler went unreported;

- a stack overflow on a game thread's fiber: the system handles a fault on the faulting stack, and
  an overflow into the stack's no-access guard page left it no room to write the exception's
  record, so it ended the process at once. Each Windows fiber stack now has a one-shot guard page
  `ICO_FIBER_GUARD_BAND` (16 KB) above its bottom; the overflow trips it with room left, and the
  vectored handler reports `EXCEPTION_STACK_OVERFLOW` or `EXCEPTION_GUARD_PAGE (a guard page
  touched: at a game thread's own, its stack overflowed)` (`port/platform/fiber.h`, `ico_fiber_guard_hit`; CI's `windows` job runs
  `fiber_test guard`);
- a fault in another library (a graphics driver, `SDL3.dll`, the system's): the vectored handler
  leaves it to that library's own handlers and writes, once per library and at most eight,
  `diag: <code's name> (0x<code>, <reading|writing|executing> address 0x<address>) at
  <library>+0x<offset> on thread <id>[ (the main thread)], left to that library's own handling
  (...)`. A library that handles its own faults writes it once and the run goes on; when it is
  the log's last line before a silent end, it names the fault;
- the unhandled filter replaced by another library: the watchdog's thread sets ours again at
  every poll (250 ms) and writes `diag: the crash report's handler had been replaced by
  <library>+0x<offset>; put back` (at most four lines). A debugger sees a crash before the filter,
  which then never runs: `ico_pc: diagnostics: a debugger is attached to the game` at the start
  says so (`port/platform/diag_os.c` (`diag_foreign_note`), `port/platform/diag_host.c`
  (`filter_keep`, `ico_diag_arm_vectored`)).

The guard pages made a fifth way, and issue 251's end code (0x80000001,
`STATUS_GUARD_PAGE_VIOLATION`, after 24 s from a launcher, with no `CRASH:` line). A guard page
raises that code on whichever code touches it: the system takes the touch as stack growth only
when the page lies in the running stack (the thread's TEB stack words, which minicoro's switch
swaps), so a read or write of another fiber's stack at its guard page's depth raised it on the
toucher's fiber, where `ico_fiber_guard_hit` (the running fiber's band only) did not claim it,
`EXCEPTION_GUARD_PAGE` was not a fatal code, no frame handled it and no unhandled filter runs:
the run ended with that code and no word.

What touched the page (a dump taken on Windows 11 at the fault, before the fix below): a stack probe. Setting a
page to `PAGE_GUARD` also moves the calling thread's TEB StackLimit to the page above it: Main had
made game thread #42, and its StackLimit was #42's guard page + 0x1000 while its StackBase and
DeallocationStack were its own. minicoro's switch kept that limit with Main's context. An
MSVC-built function with more than a page of locals (msvcrt's at `msvcrt.dll+0x7ae67`, rax 0x3ca0;
on Direct3D 12 one of D3D12.dll's) probes its frame with `__chkstk`, which reads every page from
StackLimit down to the frame: its first read was #42's guard page. Without guard pages that walk
read ordinary pool memory, so nothing showed. `guard_arm` (`port/platform/fiber.c`) now puts the
calling thread's three stack words back after each guard page it sets, and says so once:
`fiber: setting the guard page at 0x<a> moved this thread's stack words (StackLimit 0x<old> to
0x<new>, ...); put back, as on every guard page this run (issue 251: ...); said once`. A state
saved on Windows whose context holds such a limit loads with the slot's own bottom as
its limit (`fix_ctxbuf`). `fiber_test guard`'s `teb` case (Windows CI) checks it. The fixed
build was run on the same Windows 11 PC on Vulkan, Direct3D 12 and Direct3D 11, 90 s each, past
the point where the build without the fix ended there.

Issue 259 is the same moved limit after the made thread has ended. A slot's pages are given back
when its thread ends (`slot_release`), so the page under the stale limit is then no memory at
all and the probe's first read is an access violation in place of the guard page's exception:
the build without the fix ended on Windows 10 with `CRASH: EXCEPTION_ACCESS_VIOLATION (0xc0000005) at
msvcrt.dll+0x72f57` and `the faulting access: reading address 0x3c10d76000` on Main, with the
ordinary crash report since an access violation is a code the handler takes. `msvcrt.dll+0x72f57`
is the probe's read (`test byte ptr [r11], r11b`, after `lea r11, [r11 - 0x1000]`) in every
7.0.19041 build of msvcrt.dll (Windows 10 2004 to 22H2), where `__chkstk` loads the limit at
`+0x72f3c`; the address is the pool's base 0x3c10000000 + 43 slots of 0x50000 + 0x6000, the
guard page of game thread #43, and the report's thread list ends at #42. A log shows this face by
those three things: the fault in msvcrt.dll (or another MSVC-built library) on a game thread, an
address that is a slot's base + 0x6000 inside the pool the `state:` line names, and no thread of
that slot's number in the list. The put-back removes it with issue 251: the limit never names
another slot. `fiber_test guard`'s `gone` case (Windows CI) holds a maker's limit and its probe
after the thread it made has ended; `gone-bare` sets the guard page once more with no put-back and
prints how the probe then ends on that system (0x5d: the access violation at the ended slot's
guard page address). Two rules cover the touch itself as a safety net:

- another fiber's guard band or page (`ico_fiber_guard_slot`: any pool slot's, the running one's
  excepted): not an overflow. The system has taken the guard off before the handler runs, so the
  vectored handler writes, once per slot and at most eight, `diag: game thread #<n> <name>'s
  stack guard page touched (<reading|writing> address 0x<address>) by code at <module>+0x<offset>
  on <who>: not that stack's own overflow; the access goes on
  as on an ordinary stack page and thread #<n>'s stack has no overflow alarm until it ends (issue 251)` and
  returns `EXCEPTION_CONTINUE_EXECUTION`: the access completes as it did when the page was an
  ordinary stack page. The line names the code that reached into the other stack,
  and gives the address as the page's owner's stack bottom + 0x<offset>. `<who>` is the toucher:
  `game thread #<m> <name> (OS thread <id>)` on a fiber, `the host between game threads (OS
  thread <id>, the main thread)` on the main thread off a fiber, and `OS thread <id> (not a game
  thread)` on a thread of its own (the render and submit threads, a library's). A second line,
  `diag:   the touching code's stack pointer 0x<sp>; the thread's stack words (TEB): base, limit,
  deallocation; its frames, newest first: <module>+0x<offset> ...`, gives where the toucher's own
  stack was, what the system's thread block said it was (minicoro's switch sets those three
  words), and the calls that led to the touch: on a fiber `ico_fiber_walk` walks the fiber's
  stack (the same walk as `ico_fiber_fault_unhandled`), off one `ico_stack_walk` walks within the
  thread block's limit and base; `(none: the stack pointer is outside those stack words)` when
  neither holds the stack pointer. A debugger run on the issue (Vulkan and Direct3D 12) saw the
  touch from `msvcrt.dll` and from `D3D12.dll` at another slot's guard page; this line is what
  tells the call apart in a player's log (`port/platform/diag_os.c` (`diag_guard_touch_note`)).
  The guard is not put back after a touch that is let through: the system takes it off as it
  raises the exception, and the slot's page is armed again only when the slot's next thread
  starts or a state is loaded (`port/platform/fiber.c` (`guard_arm`)). Until then an
  overflow of that one thread's stack meets no guard page and runs into the no-access page
  under it, which is the end with no line that every thread had before the guard pages; the log line's
  "no overflow alarm until it ends" says which thread;
- the last vectored handler (`last_vectored_handler`, added with first = 0): the system calls
  such handlers in the order they were added, so it runs after the vectored handlers registered
  before it and before the frames' own. It is first added before the window opens
  (`ico_diag_arm_vectored`), and SDL's video, the graphics driver and overlays load after that,
  so `ico_diag_last_handler_again` registers it again (the new one in, then the old one out)
  once the renderer is open and after each Graphics API switch, with one line each time:
  `ico_pc: diagnostics: the last exception handler is behind the handlers added so far (<when>)`.
  A handler a library adds after the newest such line still runs after ours; a code that handler
  would have taken is then reported as a crash, so a `CRASH:` line for a code other than the
  usual faults, later than that line, is read with this in mind. On a game thread's fiber, an
  exception of any code (the benign three excepted) that no frame there handles
  (`ico_fiber_fault_unhandled`) is reported as a crash (`CRASH: <name> (0x<code>) ...`). A code
  an earlier vectored handler takes, or a frame on the fiber handles, never reaches it; on
  an OS thread of its own the unhandled filter reports it as before.

What no handler in the process can see: a fast fail (`__fastfail`, the stack cookie's 0xC0000409,
the heap's corruption stop) and `TerminateProcess` by another program. Such an end still leaves
no `CRASH:` line; the next start's `ico_pc: the previous run ended: without a word` line and
`exit-info.txt` say where it was.

Every fatal end (a crash, an abort, the watchdog) ends the log with the same short block before
`ico_pc: the run ended: <reason>`, so a reader that keeps only the log's last lines (a launcher's
report cuts the log at a line count; issue 251's held ten lines) still has what ended the run and
the start's facts:

```
ico_pc: ---- the end of this run in short (the lines above hold the detail) ----
ico_pc: CRASH: <name> (0x<code>) at <module>+0x<offset> on game thread #<n> <name>[; <reading|writing|executing> address 0x<address>]
ico_pc: this run: version <v>; <system>; GPU <name> (<driver>); <Graphics API>; <preset> preset, resolution <scale>, aspect <a>, framerate <f>
ico_pc: the whole log: <path of ico-pc.log>; the report: <report-...zip in the logs folder, or none written>
```

The watchdog's end writes `ico_pc: the end: <reason>` in the `CRASH:` line's place. `this run`
is the start's `ico_pc: summary:` line cut after its fifth field (`port/platform/diag_host.c`
(`tail_block`); `diag_test` checks the block's order after a crash and the watchdog's line;
`fiber_test guard` on CI's `windows` job runs the guard-page touch from another fiber, with and
without the rule, and an unhandled exception code on a fiber).

The log's stdout and stderr lines (`rd:`, `cdvd:` and the rest) wait in a 64 KB buffer on Windows,
flushed once a frame by the main thread and by the crash report (`port/platform/host_config.c`
(`ico_host_redirect_output`)); a silent end loses what was waiting, while the diagnostics' own
`ico_pc:` and `diag:` lines are written at once.

A crash while the renderer builds a pipeline is a graphics driver crash: the activity note
(`ico_diag_set_activity`) starts with "creating pipeline" or "creating the start-up pipelines". On
Windows, Linux and macOS the handler then starts the program again at once, with
`ICO_STARTUP_RETRY=<step>:<backend>` in the new run's environment; nothing is written to the user
folder or the settings (an end without a crash report has a step of its own, which writes one
on the second such end in a row: below). The steps come in order, each taken only when the run before crashed:
`cache` (the crashed run had loaded the pipeline cache file: it is deleted and the same backend
tries again), `targets` (a `_store_pre_vs` build:
[PIPELINES.md](PIPELINES.md#the-record-stores-restart-rung)), `noprepass` (the note names a pipeline of the VU vertex pre-pass or of the record
path that draws from it: a ` pre` key, a `_pre_vs` module (the pre-pass's entries, the record
stages' `vu_tri_*_pre_vs` and `vu_particle_pre_vs`), a `_main_vs` module (`vu_main_vs`,
`vu_particle_main_vs`, made only with the pre-pass) or the old triangle stage's `vu_tri_vs` or
`vu_tri_plain_vs`, `startup_retry_note_has_vu_pre`; the same backend without the pre-pass, `ICO_RD_VU_PREPASS=0`
from `ico_ini_export`, which makes none of them, [RENDER.md](PIPELINES.md#the-vertex-and-triangle-pre-passes)),
`fixedblend` (the note names a pipeline whose `dst` field is nonzero, an exact-blend
pass with a fragment shader interlock or rasterizer-ordered view entry: the same backend with the
fixed-function blend, `ICO_RD_BLEND=fixed` from `ico_ini_export` as for the loss steps, which builds
no such pipeline; skipped when the player chose the blending with `blend=` or `ICO_RD_BLEND`, so
with the fixed-function blend the default, which makes no destination-read pipeline, it is reached
only by a run whose exact blend the player did not choose;
`startup_retry_note_has_dst` reads the note), `d3d12` (a build with the Direct3D 12 backend whose
player named no backend; its own blending, not the fixed one), `lazy`
(each pipeline is built when a frame first needs it), then none: the crash ends as any other, with
the driver-crash text in the crash box where the platform shows one (`port/platform/startup_retry.h`
(`startup_retry_next`); `port/platform/diag_host.c` (`driver_crash_plan`, `driver_box_text`)).
The runs of `noprepass` and of every step after it draw without the pre-pass
(`startup_retry_draws_no_prepass`; the window also tells the renderer, `rd_set_vu_prepass_off`,
so its line says `rd: VU pre-pass: off for this restart (the <step> step after a graphics driver
crash)`), so a later step never makes its pipelines again; the pictures are the same.
Everything the relaunch needs is captured at start-up, so the handler does not allocate
(`port/platform/diag_host.h` (`ico_diag_prepare_relaunch`)). On Windows the relaunch is
`CreateProcessW` with the module path, `GetCommandLineW` and a copy of the environment block, and
the crashed process then ends; on Linux and macOS it is `execve` of `/proc/self/exe` or
`_NSGetExecutablePath` with the same `argv`, which keeps the process id (`port/platform/diag_host.c`
(`relaunch_now`); `port/platform/startup_retry.h` (`startup_retry_block_copy`,
`startup_retry_envp`)). Android and iOS do not relaunch. The new run appends to the crashed run's
log instead of keeping it as `ico-pc-previous.log`, logs
`ico_pc: restarted after a graphics driver crash while preparing the shaders: <what this run does>`,
and takes the step's backend
unless the player chose one (`port/platform/main_host.c` (`host_main`);
`port/platform/window_host.c` (`ico_window_open`); `port/platform/startup_retry.c`
(`startup_retry_what`)). ctest `startup_retry` checks the steps and the relaunch's environment
(`port/platform/test/startup_retry_test.c`).

A lost graphics device (the driver reset the card, `DXGI_ERROR_DEVICE_HUNG`, `VK_ERROR_DEVICE_LOST`:
`rhi_device_lost`, not a crash) restarts the program too, on Windows, Linux and macOS. The window
logs the loss and the renderer's pass ring, then asks for the loss step
(`port/platform/window_host.c` (`device_lost_quit`); `port/platform/diag_host.c`
(`ico_diag_device_lost_restart`)); the steps come in order, each taken only when the run before
lost the device: `losstargets` (a run with the stores), `lossnoprepass` (the same backend without the VU vertex pre-pass,
`ICO_RD_VU_PREPASS=0`, when the losing run drew with it after its self-test:
`ico_diag_set_vu_prepass`, `StartupRetryRun.prepassWasOn`), `robust` (the same backend with robust
buffer and image access, `ICO_GPU_ROBUST=1`, when the losing run drew with it off by the device's
default, `StartupRetryRun.robustOffDefault`: the window sets it once the device is made from
`RhiLimits.robustDefaultOff`, which the Vulkan backend sets where it makes `robustText`'s `off (the
default; ...)` (`ico_diag_set_robust_off_default`), so every Vulkan run without `gpu_robust` takes it
and Direct3D 12, whose flag is false, never does; the
step's run sets `ICO_GPU_ROBUST_AFTER_LOSS=1` before the device is made, as the window has already
dropped `ICO_STARTUP_RETRY`, so its device line says `robust access on, ... (the restart after the
graphics card stopped responding)` (`port/rhi/vk/vk_device.c`)), `blend` (the same backend with the fixed-function blend, `ICO_RD_BLEND=fixed`, so
no fragment shader interlock or rasterizer-ordered view passes; skipped when the losing run already
drew with it, the default, or the player chose the blending with `blend=` or `ICO_RD_BLEND`), `backend` (the
other backend, Direct3D 12 from Vulkan or Vulkan from Direct3D 12, with the fixed-function blend; in
a build with both, when the player named no backend and no blending other than `fixed`), then none
(`port/platform/startup_retry.h` (`startup_retry_next`, `StartupRetryRun`); `port/platform/startup_retry.c`
(`loss_next`)). Every loss step's run draws without the pre-pass, `robust` with robust access, and
`blend` and `backend` with the fixed-function blend. With a step, the session ends through the normal quit path without a box (the
settings are saved and the window, audio and files closed as at any quit) and the program starts
again at exit, after the end-of-run steps, with `ICO_STARTUP_RETRY=blend:<backend>` or
`backend:<backend>`; the relaunch is the same `relaunch_now` as the crash's, run from an `atexit`
handler registered before the end-of-run steps (`port/platform/diag_host.c`
(`loss_relaunch_at_exit`, `loss_relaunch_register`)). When it cannot start the program, Windows and
Linux show a box. Without a step the window shows its box, which says the game already restarted
itself when the run was a loss step's. Android and iOS keep the box; Android's next start takes
the `robust` step's measure itself (below). The new
run starts at the title as a fresh launch (what was not saved was lost with the card, as at a quit),
appends to the log, logs
`ico_pc: restarted after the graphics card stopped responding: <what this run does>`, and gets
`ICO_RD_BLEND=fixed` (the `blend` and `backend` steps), `ICO_GPU_ROBUST=1` (the `robust` step) and `ICO_RD_VU_PREPASS=0` from
`ico_ini_export`, which win over `blend=` and `vu_prepass=` and over the environment for that run
(the step is never taken against a player's blending other than `fixed`)
(`port/platform/host_config.c` (`ico_ini_export`, `ico_dev_env_export_value`)). When the
`backend` step's Direct3D 12 cannot start, that run goes on with Vulkan itself
(`port/platform/window_host.c` (`ico_window_open`)). Apart from the steps, a start whose backend
the player did not name (`[video] backend` empty: Automatic) and whose Vulkan does not start (SDL
refuses the `SDL_WINDOW_VULKAN` window, as without a Vulkan loader, or `rd_init` fails: no device,
a device the renderer cannot use) goes on with the next backend the build links, once each
(`window_fallback_backend`, [BACKENDS.md](BACKENDS.md)): Direct3D 12 where it is linked, then
OpenGL (`rhi_backend_name` lists them): `ico_pc: no <failed> device; using <next>`, the window
destroyed and made again with the flags the backend needs (`window_flags`; for OpenGL after
`window_gl_attributes`: double buffer, no depth, stencil or sRGB, 4.3 core),
`ico_diag_set_startup_retry` told the new backend, then `window: Graphics API <next> (automatic,
after <failed>)`; when the last one does not start either, the start ends as before. A backend
the start already tried is skipped, the restart's Direct3D 12 included (`window_fallback_tried`). A crash or loss on it takes the orders above with `opengl` as the
backend (the `d3d12` and `backend` steps go to Direct3D 12 where the build has it; the steps
themselves are unchanged: there is no OpenGL or Direct3D 11 step). See
[BACKENDS.md](BACKENDS.md). The step only grows (the loss steps come after
`lazy`), so a crash in a loss step's run ends with the crash box and every chain ends. Nothing is
written to the user folder. ctest `startup_retry` checks both orders over every input
and the loss values in the relaunch's environment, and the chains with the pre-pass
(`test_prepass_chain`); ctest `host_config` checks the `ICO_RD_BLEND` and `ICO_RD_VU_PREPASS`
precedence (`port/platform/test/host_config_test.c` (`test_retry_blend`, `test_retry_prepass`)). ctest `diag` runs the
loss restart end to end with the relaunch prepared and stubbed (`ico_diag_set_relaunch_stub`, so no
process is started): the step and its value (`blend:vulkan`, then `backend:d3d12`), the quit path's
`atexit` steps before the relaunch, nothing at exit when no step is left, and the box when the
relaunch fails (`port/platform/test/diag_test.c` (`loss_child`)).

A start of another version than the activity file's (its version line) logs that a Vulkan renderer
keeps the other version's pipeline cache file when both have the same shaders and otherwise drops
it and prepares the graphics from nothing (Direct3D 12 keeps none; the file is named by the shader
set, [RHI.md](RHI.md#vulkan)), with or without an ended run in the note; a file with no note is one only a loss line
kept, as a clean end deletes it (`port/platform/diag_host.c` (`ico_diag_startup_activity_begin`); the drop itself is `vkr_cache_drop_others`,
[RHI.md](RHI.md#vulkan)). An end without a crash report (the system or the driver ends the
process) is caught by the start-up activity file, `logs/startup-activity.txt`: the version's line, then the activity note. While the
start-up pipeline set is created (`ICO_DIAG_ACTIVITY_STARTUP`) each batch's note (its range of the
set and its first and last key, [RENDER.md](PIPELINES.md)) replaces the text (a careful
set's file adds `set: careful` after it), and the file is deleted when the set is done; a lazy run (`ICO_DIAG_ACTIVITY_LAZY`) records
every first-use pipeline and a line between them for the whole run. The file is opened once when
the recording starts and closed when it ends; each note is one write at the file's start, padded
with NULs over a longer text before it, then the file is cut to the note, so it reads as one whole
note even when the process is ended between the two (`port/platform/diag_host.c` (`act_write`,
`act_open`, `act_close`)). The next start of the same version logs
`ico_pc: the previous run ended while: <note>` and makes the pipelines as the chain's step below
says (carefully or as the frames need them; a note that is no end while making them, as the frames
need them while the file says the run was lazy);
another version's file is logged (`ico_pc: the previous run ended while: <note> (version <old>);
trying the start-up set again on <new>`, without the last clause when the note is an end while
making the pipelines, which the chain's step below counts whatever the version); a lazy run's clean
exit leaves its own
line, logged as `ico_pc: the previous run created the pipelines as the frames needed them; this one
does too`, so the lazy start sticks until the version changes (`port/platform/diag_host.h`
(`ico_diag_startup_activity_begin`, `ico_diag_startup_activity_exit`)).

The chain's step for an end without a crash report (issues 93 and 107). Such an end is ambiguous:
the driver may have killed the process, or the player swiped the app away, the system ended it in
the background, or Task Manager did. So the first one changes one start only, and the second in a
row makes it last. A note that names a pipeline being made (`creating pipeline ...`, `creating
pipelines ...` or `creating the start-up pipelines`), from a start of any version that was not a
restart after a crash report and was in the foreground, counts one end in a row of its kind: the
VU vertex pre-pass's (`startup_retry_note_has_vu_pre`, the modules of the `noprepass` step above,
`vu_main_vs` among them: a batch of the largest VU modules is this kind), or else the pipelines'.
An end inside an extended VU batch of a release that had them (` ext 1`, `vu_X_vs`) names none of
those modules and counts as the pipelines'. The counts live beside the activity file in
`logs/startup-activity-ends.txt` (`pipelines <n>`, `vu_pre <n>`, `loss <n>`, `loss_robust
<0|1>`; an older file's `vu_ext <n>` line is dropped), and each counted end logs `ico_pc: starts in
a row that ended while preparing the graphics (the pipelines): 1` (`(the vertex pre-pass)` for the
other) (`port/platform/diag_host.h` (`ico_diag_startup_end_count`); `port/platform/diag_host.c`
(`ends_count_prev`, `loss_count_prev`)). A count file that cannot be written is logged once a run:
`ico_pc: the count of starts that ended while preparing the graphics could not be written to
<path> (pipelines <n>, vertex pre-pass <n>, device losses <n>)` (`ends_write`).

An end inside the skinned draws' bone-block check's start-up probe (issue 163,
[VU_SKIN_CHECK.md](VU_SKIN_CHECK.md); its notes hold `rd vu skin probe`,
`startup_retry_note_has_skin_probe`: `creating pipeline rd vu skin probe (...)` while its
pipelines compile, `the VU skin check's start-up probe (rd vu skin probe): ...` while it draws and
reads back, each written to the disc before the work) is neither kind: it breaks the pipelines'
row, and the next start, whatever the version and a restart after a crash report too, writes
`[dev] vu_skin_check = false` to `config.toml` at once (the check is a diagnostic, not part of the
picture: no second try), sets `ICO_RD_VU_SKIN_CHECK=0` before the device is made and makes its set
as usual: `window: VU skin check: the previous run ended inside its start-up probe (<note>);
[dev] vu_skin_check = false is written to <config>, so this start and every start after it run
without the check (delete that line to try it again)` (`, which could not be written`: `could not
be written to <config>, so this start only runs without the check`). A probe in which the device
was lost or whose picture could not be read back (`rd_vu_skin_probe_failed`) turns the check off
for the run (`rd: VU skin check: off (the start-up probe failed: ...)`) and the window writes the
same setting right after the self-test, before a loss restart or the loss box: `window: VU skin
check: the start-up probe failed on this device (<why>); ...` (`skin_check_persist_off`,
`skin_probe_after`).

The next start's step, by kind (`ico_diag_startup_pipeline_set`, `ico_diag_startup_vu_prepass`,
`ico_diag_startup_end_persist`; `port/platform/window_host.c` (`ico_window_open`)):

| the previous start | the first in a row: this start only, nothing written | the second in a row: written to `config.toml` |
| --- | --- | --- |
| ended inside a pipeline or batch of the pre-pass or the record path | draws without the pre-pass (`rd_set_vu_prepass_off`; its self-test not run), builds the set as the device does | `[dev] vu_prepass = false` (`vu_prepass_persist`) |
| ended inside any other pipeline, its file without `set: careful` (the full set, a lazy run, a file of a release without the line) | makes the set under the careful policy (`ICO_DIAG_PIPESET_CAREFUL_ONCE`, `rd_pipeline_policy_careful`) | `[dev] pipeline_set = "lazy"` (`pipeline_set_persist_lazy`), this start lazy (`ICO_DIAG_PIPESET_LAZY_NOW`) |
| ended inside any other pipeline, its file with `set: careful` (the device table's careful set, `pipeline_set = "careful"`, or the careful start the row above gave) | makes no set: lazy (`ICO_DIAG_PIPESET_LAZY_ONCE`), its notes and clean exit saying `for this start only` | the same |
| lost the graphics device, on Android, `gpu_robust` not set (a `config.toml` `true` without the mark is removed first, `window_robust_start`, so it does not count as set) | draws with robust access on (`ICO_GPU_ROBUST=1`, `ICO_GPU_ROBUST_AFTER_LOSS=1`) | `[dev] gpu_robust = true` (`gpu_robust_persist`), this start robust |

A loss counts as a lost start through the activity file's loss line, written by
`ico_diag_note_device_loss` when the main loop's loss path makes its dump. A loss found at the
lifecycle's wait for the GPU as the app goes to the background (`window_host.c`
`lc_gpu_wait_idle`, `VK_ERROR_DEVICE_LOST` at `vkDeviceWaitIdle`) is noted there at once
(`ico_diag_note_device_loss_at_wait`: `ico_pc: the graphics device was lost at the GPU wait as the
app went to the background; counted now as a start that lost it ...`), because the system may end
the app in the background before that loop runs again (issue 179's reporter: the next start said
`no lost start`); the dump, when the app comes back, replaces the line with its own. The system
ending an app in the background without a loss writes no loss line and counts nothing.

The careful set's start writes `set: careful` after the note in the activity file
(`ico_diag_startup_activity_careful`), which is how the next start tells the two apart, so the
first end of a full set makes the next start careful and the first end of a careful set makes it
lazy; the second end in a row writes `lazy` whatever the set was. The lines: the pre-pass's kind
`ico_pc: the previous start ended while the graphics driver compiled the 3D vertex pre-pass's
shaders (<note>); this start only draws without it (nothing is written to <path>); if a start that
compiles them ends there again, [dev] vu_prepass = false is written for good`, the second `...
this start and every start after it draw without it ([dev] vu_prepass = false in <path>); delete
that line to try it again`; the pipelines' careful step `ico_pc: the previous start ended while
preparing the graphics (<note>); this start only makes the start-up set the careful way (small
batches on one thread, the pipeline cache written after each; nothing is written to <path>); if
this start also ends while preparing them, [dev] pipeline_set = "lazy" is written for good`, the
renderer's `window: pipelines: careful start-up set (the previous start ended while preparing them; for
this start only): batches of 8 on 1 thread, the cache written after each, stopped past 128 MB of
growth`; the lazy step `ico_pc: the previous start ended while preparing the graphics (<note>);
this start only makes the pipelines as the game needs them, with no start-up set (nothing is
written to <path>); if this start also ends while preparing them, [dev] pipeline_set = "lazy" is
written for good`, the renderer's `rd: pipelines: no start-up set (the previous start ended while
preparing them in the careful set; for this start only): ...`; the second `ico_pc: the previous
start ended while preparing the graphics (<note>); this start and every start after it make the
pipelines as the game needs them, with no start-up set ([dev] pipeline_set = "lazy" in <path>);
delete that line to try the start-up set again` and the renderer's `[dev] pipeline_set = "lazy"
from now on`. The lazy run's notes between two creations and its clean exit say `for this start
only`, so the start after a clean exit logs `ico_pc: the previous run made the pipelines as the
frames needed them for that start only; this one tries the start-up set again`, and the start
after one ended between two creations `ico_pc: the previous run ended while: running with the
pipelines created as the frames need them for this start only (none was being created); that lazy
run was for that start only, so this one tries the start-up set again`. All of these lines come
once the device is made, but the loss's (before it). The count stays in the file until the second
writes its setting: a start that is due but fails before the device is made leaves it, and the
next end in a row is due again. When the write fails the line ends `, which could not be written:
this start only`, the renderer's line says `[dev] pipeline_set = "lazy" could not be written, so
for this start only`, the lazy run's notes say `for this start only`, and the count stays, so a
further end is due again. With `[dev] pipeline_set = "lazy"` already set the pipelines' count is
cleared and no line about it follows. It is the crash order's `lazy` step made to last, for the
ends a crash handler never sees (the system ending the app, a device that freezes); a crash with a
report keeps its own order above. The setting outlives the version; deleting the line makes the
next start try the set again ([RENDER.md](PIPELINES.md#the-start-up-set)).

A careful set that its memory budget stopped (`rd_precreate_pipelines` called `rd_pipelines_lazy`,
`rd_pipelines_lazy_on`) is a set that ended as it should: the window calls
`ico_diag_startup_activity_budget_stop`, which clears the pipelines' row as a finished set does and
records the rest of the run as a lazy run for this start only (`ICO_DIAG_ACTIVITY_LAZY`, the
`set: careful` line kept), so a freeze in a later first-use pipeline is named and counted (the
next start lazy for that start) and a clean exit makes the next start try the set again.

On Android the system's low-memory signal stops the start-up set too, under any policy
(`port/platform/diag_host.c` (`low_memory_stop_note`, `ico_diag_low_memory_stop`)):
`ico_diag_note_low_memory` sets an atomic level from the activity's thread before it logs its line,
`onTrimMemory` 15 (`running critical`) at once and 10 (`running low`) only once the set is past its
first batch (`ico_diag_set_pipelines`' count above 0: a `running low` while the app is opened can be
the system making room for it); 5 and a signal without a level never stop it. The set's loop asks
`ico_diag_low_memory_stop` through `rd_set_low_memory_fn` after each batch (the window registers it
before `rd_init` on Android only; desktops never get the signal), so the batch in flight finishes
(the careful policy's batches are 8 pipelines on one thread, so nothing cuts a batch short), the
pipeline cache is written, and the rest of the set is made on first use
([RENDER.md](PIPELINES.md#the-start-up-set)). The window's `ico_diag_startup_activity_budget_stop` then
logs that it stopped (the next start resumes the set) and records the rest of the run as a lazy
run not for this start only, with the line `set: stopped at the system's low-memory signal
(running critical)` after the note (and after `set: careful`), the set's `compiled: ` and `system: `
lines kept, and the window appends where it stopped (issue 123, `ico_diag_startup_set_resume_part`).
The next start of the version that finds the line beside the lazy run's clean exit or its note
between two creations is `ICO_DIAG_PIPESET_LAZY_LOW_MEMORY`, which the window turns into the set
resumed at that place ([PIPELINES.md](PIPELINES.md#stop-and-resume)). A start whose file has the line and that ended inside a
first-use pipeline logs `ico_pc: the previous start had stopped preparing the graphics when the
system ran low on memory (<line>)` and counts as an end while preparing the graphics: the line
counts as `set: careful` does, so the first end in a row makes the next start lazy for that start
(`ICO_DIAG_PIPESET_LAZY_ONCE`) and the second writes `[dev] pipeline_set = "lazy"`. A restart after a
crash report and another version's file take their own steps above.

Android cannot start the game again after a device loss, so the `robust` loss step's measure
comes at the next start instead (`port/platform/window_host.c`, `#ifdef __ANDROID__`): the
activity file's loss line (`loss dump: <zip>` or `graphics device lost, no loss dump`,
`ico_diag_note_device_loss`) counts one more in the row of starts that lost the device, whatever
the version or the note (`ico_pc: starts in a row that lost the graphics device: 1`;
`loss_count_prev`); after the loss bisect and before the renderer starts, the first in a row sets
`ICO_GPU_ROBUST=1` and `ICO_GPU_ROBUST_AFTER_LOSS=1` for this start (`ico_pc: the previous start
lost the graphics device; this start only checks the bounds of every buffer and image read
(robust access; nothing is written to <path>); if a start loses it again before one runs without a
loss, [dev] gpu_robust = true is written for good`) and marks the count file (`loss_robust 1`);
that start's end without a loss leaves the row (the mark is read and cleared), any other start
without a loss ends it. So the second in a row is a loss in the robust start itself or in the
start after it, with robust access off again: it writes `[dev] gpu_robust = true` and logs `ico_pc:
the graphics device was lost in two starts in a row; this start and every start after it check the
bounds of every buffer and image read ([dev] gpu_robust = true in <path>); delete that line to turn
it off again`; the game takes it off again itself (`robust_persist.h`: the mark `[dev] gpu_robust_by`, 3 clean starts in a row or a new version; a clean start is one that reached the game, after the set or after the self-tests of a run on first use, and ended without a loss, an end while preparing the graphics or a watchdog end, the last read from the mark `<activity file>-watchdog.txt` the watchdog writes as it ends a run with the main thread not waiting for the GPU and the next start reads, logs (`ico_pc: the previous run (version V) was ended by the watchdog: <reason>`) and deletes (`ico_diag_startup_prev_watchdog`); each start's `ico_pc: robust access on (set by the game after 2 lost starts on <version>): N clean starts of 3 before it turns off` line). A `config.toml` `gpu_robust = true` without the mark (Android's releases from before the mark wrote it with none; issue 179's reporter carried one) is taken as the game's own from another version and removed at the start by the same removal (the `[dev]` table's two keys and the root's dotted `dev.gpu_robust` / `dev.gpu_robust_by` lines; any other hand-written form that config.toml's parser still reads as true after it is left as it is, nothing written, the start saying the line must be deleted by hand, and a config.toml read that fails part way gives no text, so a cut copy is never written back), before the device and before this row's step, with this start's `ICO_GPU_ROBUST` emptied unless ico-pc.ini's `gpu_robust=` asks for it: robust access is off from that start, and a loss takes the steps above as with the key unset (`robust_persist.h` `robust_start_step`, `ROBUST_OFF_UNMARKED`; `ico_pc: robust access turned off ([dev] gpu_robust = true in <path> had no gpu_robust_by mark: ...)`, once, as the line is gone after it; the attempt ledger's `the old robust-access line taken off on (...)`). With `gpu_robust` set by the player (the variable already in the environment)
nothing is written, the row kept (`ico_pc: the previous start lost the graphics device (<n> in a
row); nothing is written to <path>: robust access is as the settings say ([dev] gpu_robust)`). A
restart after a crash or a loss (desktop) counts only the loss ladder's `loss_chain` (RHI.md). The rest of the row's
rules are the ends': the count file, the failed write (`, which could not be written: this start
only`, robust access for that start only, the count kept).

What breaks a row: an end in the background (below) breaks the row of its kind; any other note in
the file (the run ended between two creations, or in the loss bisect) breaks the pipelines' row; a
start-up set that finished (or stopped at its budget), or a lazy run's normal exit, clears the
pipelines' row, and the pre-pass's row when it built one of the pre-pass's or the record path's
pipelines (`ends_clean`). The start without the pre-pass that its first end gives builds none, so
it leaves that row as it was, and the next start that compiles them and ends there again is the
second. A restart after a crash report counts nothing.

The background mark (Android and iOS only: the desktops send no lifecycle events, so an end there
in the background counts): while the activity file records, the app going to the background (the
lifecycle's `SDL_EVENT_WILL_ENTER_BACKGROUND` on Android and iOS, `lifecycle_watch`, or Android's
`onTrimMemory` at level 20 or more, which arrives on the activity's thread even when the main
thread is held) writes `logs/startup-activity-background.txt` (the version, `background: the app
went to the background at pipelines 201 of 527 of the start-up set` or `with <n> pipelines made`,
then every `system: ` line that comes while there) and logs `ico_pc: the app went to the background
at pipelines 201 of 527 of the start-up set; an end there is not counted as one while preparing the
graphics`; coming back deletes it (`ico_pc: back in the foreground; the background mark is
deleted`), and so does the end of the recording. The mark is set under the log's lock, so when
both signals come at once (the lifecycle watch and `onTrimMemory(20)` on the Java thread) only the
thread that set it writes the text and logs. The app's state is kept whether the file records or
not: when the recording starts with the app in the background (Home while the renderer starts,
seen by `onTrimMemory(20)`), the mark is written then (`background: the app was in the background
before preparing the graphics began (with 0 pipelines made)`, logged the same way with `; an end
there is not counted as one while preparing the graphics`). The lifecycle watch itself is added
after the renderer starts, so a Home press before that is seen only through Android's
`onTrimMemory(20)` (not on iOS). The next start reads and deletes the mark: an end
while preparing the graphics with it is logged as `ico_pc: the previous run ended while: <note>, in
the background (the app went to the background at ...); the system ends apps there, so it is not
counted as an end while preparing the graphics: the start-up set as usual`, and the mark's system
lines the activity file did not get as `ico_pc: the previous run was told by the system in the
background: <line>` (`ico_diag_startup_activity_background`). A mark beside any other note (a lazy
run ended between two creations, a restart after a crash report) is logged as `ico_pc: the
previous run was in the background when it ended (<line>)` and decides nothing.

`ico_diag_startup_end_persist` takes a rule that already holds for a kind (`table`): nothing is
then written and the count is cleared, with `ico_pc: the previous start ended while preparing the
graphics (<note>); nothing is counted or written to <path>: <rule> (<table>)` or, for the second,
`ico_pc: the second start in a row ended while preparing the graphics (<note>); <setting> is not
written to <path>: <rule> (<table>)`. The window passes none for the pipelines and the pre-pass
(the device table's careful set is not the lazy one the setting writes) and `[dev] gpu_robust` for
the losses when the player set it (`port/platform/test/diag_test.c` keeps the rule's lines
tested).

A batch's note, and any note naming a pipeline of the pre-pass or the record path, is written
through to the disc (fsync, `act_sync_note`) before the driver starts on it, and in a lazy run
every first-use pipeline's note, so it is still there after a device that froze was rebooted
(issue 107). Each batch costs one sync: its `compiled: ` line (below) is written without one and
goes to the disc with the next note's sync (`act_write_sync`, `act_unsynced`). While the set is created the heartbeat line ends with the note
in flight (`| creating pipelines ...`), so a log that stops mid-set says what the driver was
compiling; a VU batch's note names each vertex shader with its words and SPIR-V instructions and
ends with the device's compiler (`; compiler E031.41.03.47`). Each finished batch adds a
`compiled: ` line after the note (the last 24 lines, written at once, so on the disc with the next
batch's note): its range, kind (2D, or VU with its variant), compiler, pipeline count, the compile
times' minimum, maximum and mean, the batch's wall time and threads, the process's memory and the
pipeline cache's size after it, the policy under a careful set (`; policy batch 8, threads 1,
budget 128 MB, cache each batch`), then a VU batch's times by vertex shader with its words and
instructions or a 2D batch's slowest pipeline with its modules; a run without the set adds its lazy
batches' lines the same way ([RENDER.md](PIPELINES.md#the-start-up-set); `rd.h` `rd_set_batch_fn`,
`diag_host.h` `ico_diag_startup_activity_batch`). The next start logs each as `ico_pc: the previous
run (version V) compiled: VU batch 297-328 of 702 (plain, compiler ...): 32 pipelines 0.20-0.90 s,
mean 0.41 s, ...` before the note it ended in, then the last one again as `ico_pc: the previous
run's last finished batch: <line>`, so a device that froze shows where its compile times stood
against the shaders' sizes (issue 107) and a start the system ended shows its memory batch by
batch (issue 93); the log itself has the line as each batch completes, with every pipeline's time
(`rd: pipelines: compiled ...; each (s): ...`). On Android the system's request to free memory
(`onTrimMemory`, which `IcoActivity` hands to `nativeTrimMemory` with its level before SDL turns it
into `SDL_EVENT_LOW_MEMORY`, which has none) is logged at once from the activity's thread: `ico_pc:
the system asked the app to free memory: low memory (onTrimMemory level 15, running critical;
signal 1 of this run) at pipelines 201 of 527 of the start-up set; memory 102 MB (most 194 MB);
device 320 MB available of 7632 MB` (`with <n> pipelines made` outside the set). The memory is
`ico_diag_memory_text`: the process's resident size and peak (`/proc/self/status`), then the
device's `MemAvailable` and `MemTotal` from `/proc/meminfo` (`ico_diag_device_memory`; `device
memory unknown` when that file cannot be read), the same text the heartbeat ends with, the window's
10 s line (`window: memory: ...; the process holds <n> MB (most <m> MB); device <a> MB available of
<t> MB; pipelines ...`) and report.txt's `memory: ` line carry. Only levels 5, 10 and 15 (`TRIM_MEMORY_RUNNING_*`:
the device is low on memory while the app runs) are called low memory; level 20 is `the app's
screen was hidden` (`TRIM_MEMORY_UI_HIDDEN`) and 40, 60 and 80 `the app is in the background`
(its place in the system's list of cached processes; Android 14 and later send 20 and 40 only),
which say the app left the foreground, not that memory ran short. The main thread's next poll (the start-up screen's
progress, the window's pump: `ico_diag_startup_activity_poll`) adds it to the activity file as a
`system: ` line among the `compiled: ` ones, and the next start logs it as `ico_pc: the previous
run (version V) was told by the system: low memory ...`, so an end the system chose shows whether a
low-memory signal came before it (`port/platform/diag_host.h` (`ico_diag_note_low_memory`);
`port/platform/android/host_android.c`). The activity note holds 640 bytes. The driver compiles the set on worker threads
(`rhi_create_pipelines`, [RHI.md](RHI.md#the-interface)); the main thread waits in the renderer's
progress function, about every 50 ms, and from it shows the start-up screen on every platform
(the letters or "ICO" and the thin bar, the pipelines the bar's set segment; no count, time or note
in words: [PLATFORM.md](PLATFORM.md#the-start-up-screen)), drawn only once the set has taken
250 ms and then at most ten times a second. It takes the window's events
each time it draws, so Windows does not mark the window "Not Responding" and Android does not offer
to close the app on a cold driver cache; a quit or close request, or a lost device, stops the set
after the batch in flight and the run ends (`port/platform/window_host.c` (`pipeline_progress`,
`progress_present_notes`)). While the set runs the heartbeat line ends with
`pipelines N of M, longest 1.3 s`, the count and the longest single compile so far
(`port/platform/diag_host.h` (`ico_diag_set_pipelines`)). A set that was not stopped is then
written to the Vulkan pipeline cache file at once (`rhi_pipeline_cache_save`,
[RHI.md](RHI.md#vulkan)), not only at a clean exit, so a cold set happens once after an update
when the system ends the app or the device is lost later. A crash on a worker thread inside the
driver is reported as any crash, with the batch's note as the `while:` line, so the restart steps
treat it as a driver crash while preparing the shaders; the fixed-blend step reads the batch's
`dst` field, which every key of the batch shares (`port/platform/startup_retry.h`
(`startup_retry_note_has_dst`)).
A device loss adds a third line, `loss dump: <zip>` (or
`graphics device lost, no loss dump`), written at the loss and kept through the run's end whatever
the note and the mode, so the next start finds it even when the process is ended after the loss
(`ico_diag_note_device_loss`). That start logs `ico_pc: the previous run lost the graphics device;
its loss dump is <zip>` and, for a dump of the same version, runs the loss bisect once before the
game ([RENDER.md](RENDER.md#the-loss-bisect); `ico_diag_loss_bisect`, the bisect itself a
callback, `port/platform/window_host.c` (`window_loss_bisect`)): the file's note says the bisect is
running while it runs (`replaying the lost frame pass by pass (the loss bisect)`), the result is
logged as `ico_pc: loss bisect: <line>`, then `ico_pc: loss bisect: done; the game starts`, and the
file is deleted. A start ended inside the bisect leaves that note; the start after logs it, is not
lazy for it and does not bisect again. A loss of another version is logged, not replayed. ctest
`diag` runs these steps with the bisect stubbed (a lost pass, a clean frame, a bisect that could not
run, a start ended inside it), the loss noted on a run at the loss restart with the relaunch stubbed,
a lazy run's loss and a killed run's (`port/platform/test/diag_test.c` (`activity_child`,
`bisect_stub`)).

When the first level ends on a pass that drew, the second level narrows it to the draw in the same
start ([RENDER.md](RENDER.md#the-loss-bisect); `ico_diag_loss_bisect2`, the step a callback,
`port/platform/window_host.c` (`window_bisect_step`)). Its state is a file of its own,
`logs/loss-bisect.txt`, not the activity file:
```
ico-pc loss bisect 1
version <the program's version>
zip <the loss dump>
pass <P> draws <N> passes <T>
starts <k>
step <i> <kind> <first> <last> <filter> <arg> <lost|clean|killed|-> <ms> key <valid> <vu> <skinned> <vs> <clip> <tex> note <text>
```
one `step` line a step, written before the step runs with `-` for its verdict and again with the
verdict after it; the file is replaced whole each time (a temporary file renamed over it). The next
start reads it as untrusted: lines past 1100 bytes, numbers out of range, a step out of order, a
kind or filter it does not know, or another version's file delete it (logged); other lines are
ignored. A step without a verdict becomes `killed` (logged as `ico_pc: loss bisect: continuing at
step 7 (start 2 of 6; step 6 ended the run)`); a step whose renderer did not start is planned again
at the next start. The file is deleted when the plan ends (16 steps at most), after 6 starts (`ICO_DIAG_BISECT2_STARTS`;
a draw early in its pass loses the device on nearly every prefix step, about 12 lost steps with
the masked one, so the alone and class steps need a fifth start), or
when the dump cannot be replayed; a start spends at most 90 s on steps and leaves the rest to the
next, and it runs at most 3 steps that lose the device: after the third, `ico_pc: loss bisect: 3
lost steps in this start; step 5 waits for the next start`. With the first level's loss a start
then loses the device at most 4 times, under the 5 graphics resets in 60 s after which Windows
restarts the whole system (its `TdrLimitCount` and `TdrLimitTime` defaults); the bound holds on
every platform, and the state file carries the rest to the next start, within the 6. While a step runs the activity file's note says so (`replaying the lost frame draw by draw
(the loss bisect)`); a start after one ended inside a step logs it, is not lazy for it, and the
second level continues. An unfinished second level goes before a newer loss dump, which stays in
logs. ctest `diag` runs it with the step stubbed (`actbisect2`, `ICO_TEST_BISECT2`): the draw
found in 4 starts of at most 3 lost steps each, draw 1 (every prefix step lost) found with its
classes in 5 starts, a start killed at step 3 continued at step 4, a renderer that did not start,
the 16-step and 6-start bounds, the time budget, and state files that do not parse or are another version's
(`port/platform/test/diag_test.c` (`bisect2_stub`)).

A heartbeat and a watchdog share one OS thread of their own, so a game thread that spins without a
kernel call cannot stop them. Every 2 s the heartbeat logs one line of progress
(`port/platform/trace_host.c` (`ico_host_status`: vsyncs, ticks, stage, the disc and
[SIF](ARCHITECTURE.md#terms) counters)), ending with `| memory <n> MB (most <m> MB); device <a> MB
available of <t> MB` where `/proc` exists (`port/platform/diag_os.c` (`ico_diag_memory_text`);
`port/platform/diag_host.c` (`memory_note`)). The watchdog stops the run, with every thread dumped and
exit code 4, when no Main tick comes `watchdog=` seconds after boot (default 30) or no new tick or
other progress for twice that; a movie notes each picture as progress, time inside a present is
excused for an effects program, and the first limit is doubled when one is loaded
(`port/platform/diag_host.h` (`ico_diag_start`, `ico_diag_note_progress`);
`port/platform/main_host.c` (`start_watchdog`)).

On Android the kernel GPU driver's nodes are sampled on a thread of their own, never this one, and
the app's Java side reports the thermal state and screen recording (issue 123):
[ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md). The thermal asks (JNI calls into
PowerManager) and the memory line's `/proc` reads run once a second on the log thread, not on the
game thread; the 10 s lines read their last answers from lock-free cells
(`port/platform/sys_cell.h`, `window_stall.c`). The device line at the window's start, `window:
device: Android 16 (API 36), Google Pixel 10 Pro Fold (...)`, comes from the system properties.

**A wait the system holds.** The hang verdict applies to the game's own code only. The window build
marks the main thread's calls into the system that run none of the game's code (`SDL_PollEvent`, and
on Windows `SDL_UpdateJoysticks`) with `ico_diag_os_wait_enter`/`ico_diag_os_wait_leave`, and the time
inside them counts towards neither limit. A wait that outlasts the limit in force is named once:

```
ico_pc: watchdog: the window's event pump has not returned for 60 s (the system is holding it: the game is not hung); waiting
ico_pc: watchdog: in the system's messages and SDL's own work (SDL_PollEvent), handling WM_xxx(0x....) for 59.8 s; last messages before it: ...; SDL events before it: ...
```

then `ico_pc: watchdog: the window's event pump returned after N s; the game goes on` when it comes
back, and the heartbeat carries `| in the window's event pump N s` while it lasts (outside its
"no progress" comparison). The run still ends with the watchdog's report when one wait passes
`[dev] watchdog_pump` seconds (default 600, 0 no limit), so a deadlock in the system is reported; a
system sleep inside a wait counts towards neither. The bound holds only while a watchdog limit does:
with `[dev] watchdog = 0`, and on Android before the game starts (the diagnostics thread runs from
the start, `ico_diag_start_reporter`, while the start-up set's progress screen pumps the window's
events), a wait never ends the run, and time in the background pauses the watchdog there too
(`lifecycle_watch` before the window loop is open), so Home pressed on "Preparing graphics" for an
hour does not end the app (`port/platform/diag_host.h`
(`ico_diag_os_wait_enter`, `ico_diag_set_os_wait_limit`, `ico_diag_set_os_wait_describe`)). The case
behind it: a Windows player's game, paused and left alone, had its pump held for 50 s three times in
a row right after a controller turned itself off, and the 60 s limit ended a run that was waiting on
Windows, not hung. ctest `diag` checks a 3.5 s held pump against a 1 s limit (no end, the line
once), a stall in the game's code right after it (the end), the bound, and the bound with no limit
in force (`pump`, `pumphang`, `pumpbound`, `pumpearly`, `pumpoff` in
`port/platform/test/diag_test.c`). Milestone lines carry the wall time, vsyncs, Main
ticks and the current thread (`ico_diag_milestone`), and game threads are named by the function
`iosThreadCreate` runs (`ico_host_thread_func`). `ico_diag_float_fault` logs a NaN that reaches game
code the PS2 never fed one (`port/platform/diag_host.h` (`ico_diag_float_fault`)).

**Loads, stage switches and story flags (issue 160).** A save's load logs one milestone after it
restores the flags it keeps across `gflagInit` (`ico2/common/src/layout_action.c`
`la_host_load_log`): `load: slot 0, stage 41; kept flags (id=in the save/kept) 355=0/0 351=0/0
350=0/0 352=0/0 349=1/0; new game flag 349`, each disc's own five ids (the fifth is its new-game
flag; the twenty words the walk reads per disc are checked by ctest `keep_flags` and its six disc
runs). Every stage-switch request (`ico2/common/src/StageManager.c` `stgmgrForceSwitch`,
`stgmgrForceSwitchWithFadeColor`, through `ico_host_stage_switch`) logs `stage switch request:
stage S, fade in F out G, cmd C, by thread #N name` with the milestone prefix (the first 200, then
every 10th), and a request made while the stage manager's queue still holds an untaken one adds `a
second stage switch request while one is queued (stage A then B, N queued)`: the retail game can
ask twice in one Main tick (a Continue's load and the title's new-game wait did, and the stage
loaded twice). `gflagChk`, `gflagOn` and `gflagOff` (`ico2/script/src/gflag.c`) log an id at or
past the disc's flag count (`ico_region_gflag_count`, the region table's `gflag_count`) as `gflag:
flag ID read|set|cleared past the disc's COUNT flags (from CALLER)`, rate-limited; the game's
access goes ahead unchanged.

**A GPU hang.** When the watchdog fires (either limit; not the pump's bound) while the main thread
is blocked in a wait for the GPU and the work it waits for has not finished
([RHI.md](RHI.md#device-loss), `rhi_gpu_progress`: the wait's value above the newest seen finished),
the driver neither finished the picture nor reported the device lost, and the end is the device
loss it would have been. The WATCHDOG block's next lines say so in place of the "waited for a
picture" line:

```
ico_pc: WATCHDOG: no new Main tick for 60 s (the last was tick 127, progress 0)
ico_pc: the graphics driver did not finish the picture (submission 262 has not finished after a 60 s wait)
ico_pc: the GPU: the main thread has waited 60 s for submission 262; the newest is 263 (replay 249, frame 127), the newest seen finished 261; this end counts as a device loss (the loss dump; the next start counts the loss and does not replay the frame)
```

Then come the main thread's sample, the heartbeat (which carries `| waiting for the GPU N s
(submission V; the newest S, the newest seen finished D)` whenever such a wait has lasted a second),
the threads and the symbols as for any watchdog end. On the watchdog thread the window then writes
what a device loss writes before its box: `window: the graphics driver stopped responding (a GPU
hang); what was being drawn follows, as for a device loss`, the index span, the renderer's
[pass ring](RENDER.md#the-pass-ring) and the [loss dump](RENDER.md#the-loss-dump), which notes the
loss in the activity file with the hang's own line, `loss dump (the driver hung): <zip>` (without a
dump, `graphics driver hung, no loss dump`). The next start counts it in the row of losses (on
Android, robust access for that start), logs `ico_pc: the previous run ended because the graphics
driver stopped responding (a GPU hang, counted as a device loss); its loss dump <zip> is not
replayed (the replay could hang the same way)`, and a report it writes attaches the zip; it does not
run the [loss bisect](RENDER.md#the-loss-bisect) on the dump: the bisect replays the frame before
the watchdog starts and waits for the GPU with no limit, so on a driver that hangs at that frame the
start would freeze for good (`port/platform/diag_host.c` (`ico_diag_note_device_loss`,
`ico_diag_startup_activity_begin`, `loss_hang`)). All of it is CPU data the main thread wrote and
nothing else writes while it is blocked; no call goes to the hung device
(`port/platform/window_host.c` (`window_gpu_hang`, `window_gpu_progress`)). The
[report file](#the-report-file)'s `what ended the run:` is `the graphics driver stopped responding
(submission V has not finished after a W s wait)` (V the submission the main thread waits for, W how
long it has waited), and the box is the device loss's: on a computer
"The graphics card stopped responding while the game was drawing, so the game has to close. Your
last save is kept; the log says why.", the overclock advice and the report file to attach; on a
phone the same first sentence, "Start the game again." and the report file. The run ends
`ico_pc: the run ended: the graphics driver stopped responding (watchdog)` with the watchdog's exit
code 4 and no restart: the loss restart runs at exit after the normal quit path, which the blocked
main thread never reaches, and a process holding a hung device should not start a second one
before the driver lets go of it. A watchdog end with the main thread inside a present but in no
wait for the GPU (the driver's acquire or present call has not returned) stays a freeze, with one
more line naming the GPU's state: `ico_pc: the GPU: no wait for it in progress; the newest
submission is S (replay R, frame F, made N s ago), the newest seen finished D`. One start line says
whether the backend tells a hang apart: `window: GPU hang: the watchdog's end while the game waits
for the GPU and the work has not finished counts as a device loss (the loss dump, the next start's
loss steps)` on Vulkan, `window: GPU hang: not told from a freeze on this graphics backend ...` on
Direct3D 12 (`port/platform/diag_host.h` (`ico_diag_set_gpu_hang`, `IcoDiagGpu`);
`port/platform/diag_host.c` (`watchdog_fire`, `gpu_state`, `gpu_hung`)). ctest `diag` fakes the
backend's progress (`hang`, `hangnodump`, `hangnot` in `port/platform/test/diag_test.c`): the
lines, the dump before the report, the report's line, the box, the activity file's loss and the next
start's count, the loss without a dump, and the freeze with no wait in progress.

**The GPU hang limit** (issue 123: a minute of black screen before the box on an Adreno
740). The same end comes as soon as one wait for the GPU has lasted the limit, half the watchdog
(`watchdog = 30`: 15 s; at least 2 s; `watchdog = 0` turns both off), not after the later limit's
2 x `watchdog` without a Main tick. The watchdog's thread polls the backend's progress four times a
second and counts one wait for one unfinished submission the way it counts its limits (not while
paused in the background, not across a suspend; only while a limit is in force), and at the limit
runs `watchdog_fire` with the reason `the GPU: submission V not finished after W s (limit L s); the
newest is S, the newest seen finished D`; the lines, the dump, the loss line, the report and the
box are the GPU hang's above. Both ends run on the watchdog's thread and `watchdog_fire` runs once,
so the first wins. The waits themselves are unchanged: the main thread blocked in the driver is not
the one that ends the run, so no backend wait was bounded for it. Only a backend that tracks its
submissions (`rhi_gpu_progress`: Vulkan) has the limit; Direct3D 12, Direct3D 11 and OpenGL track
none (on Windows the system resets a GPU that stops for 2 s and the backend sees the device
removed). The host sets it before the window opens (`port/platform/main_host.c`
(`set_gpu_hang_limit`): `ico_pc: GPU hang limit 15.0 s (half the watchdog's 30 s, at least 2 s; 0 =
off): ...`, and `ICO_GPU_HANG_LIMIT` for the Vulkan backend's loss diagnostics line, `...; hang
limit 15 s`); the diagnostics' start line names it (`GPU hang limit 15.0 s for one wait for the GPU
(0 = off)`). The arithmetic and the watch are `port/platform/gpu_hang.h` (ctest `gpu_hang`); ctest
`diag`'s `hanglimit` ends a faked wait at a 2 s limit before a 60 s later limit. On Android, when the
start runs on the device's own Qualcomm driver (no driver package), the hang's box and the device
loss's end with one more sentence in the menu's language, the Options > Graphics driver > Add a
driver route to a Turnip package (`UI_STR_GPU_HANG_TURNIP`;
`port/platform/android/gpu_driver_android.c` (`ico_gpu_driver_android_hang_note`), registered with
`ico_diag_set_gpu_hang_note`).

**The reset stop** (issue 215, `gpu_hang.h` `ico_gpu_reset_step`): on Qualcomm's driver
512.676.53 a submission that never finished went with the kernel's GPU driver resetting the GPU
again and again, and the whole device restarted about 10 s into the wait, before the 15 s limit.
One wait for one unfinished submission seen for 1 s (`ICO_GPU_RESET_STOP_S`) during which KGSL's
`reset_count` rose by 3 or more (`ICO_GPU_RESET_STOP_N`) ends the run as the GPU hang at once:
`ico_pc: WATCHDOG: the GPU: submission <n> not finished after <t> ms with the kernel's GPU driver
resetting the GPU under it (<a> to <b> resets); ...`. The end's words go to last-run.txt (`the graphics
driver stopped responding (a GPU hang, the kernel's driver resetting the GPU)`) and the log is
synced before anything else; there is no pass ring and no loss dump (`no loss dump at a reset
stop: the run ends at once`), then the hang's box. A stall the driver recovers from (about 350 ms
and one reset) is far from both figures; where the count is not readable the rule never acts.
Tests: `gpu_hang`.

With the [render thread](PLATFORM.md#the-render-thread) presenting, a picture the driver never finishes
leaves the render thread inside the driver's present and the main thread waiting for the render
thread, not for the GPU, so the backend's progress names no wait. The render thread's heartbeat
covers it: the watchdog's thread reads the picture in progress without a lock
(`port/platform/diag_host.h` (`ico_diag_set_render_heartbeat`); `port/platform/render_thread.c`
(`rt_heartbeat`)) and counts it through `IcoRenderHangWatch`, the same limit and the same
counting rules (not with an effects program loaded, whose first presents prepare its effects).
Only pictures are counted (a call between pictures, such as the targets made again, runs under the
watchdog's own limit, as it did on the main thread), and the driver's pipeline creations are
progress: the count starts again whenever one begins or ends and stays at 0 while one is in
progress (`port/platform/gpu_hang.h` (`ico_render_hang_step`), fed the activity note's counter),
so a picture that makes many pipelines on first use (about 250 ms each on a phone) is not a hang,
and one creation that does not return is left to the pipeline limit and the watchdog; at
the limit the WATCHDOG line is `the render thread: picture P has not finished its submit and
present after W s (limit L s); the last finished D`, its second line `the graphics driver did not
finish the picture (the render thread has been inside picture P's submit and present for W s; the
main thread waits for it); this end counts as a device loss (...)`, and the rest (the dump, the loss
line, the report's `the graphics driver stopped responding (the render thread's picture P has not
finished after a W s wait)`, the box) is the GPU hang's (`port/platform/diag_host.c`
(`watchdog_loop`, `watchdog_fire`, `render_hang`)).

**A driver known to be slow and alive** (issue 243, OpenGL and OpenGL ES). The rule
(`port/platform/diag_patience.c`, on the watchdog's thread; the evidence is
`port/rhi/rhi_patience.h`'s, [RHI.md](RHI.md#opengl)):

- Without evidence, which is every phone and PC as it starts, one picture has the hang limit, whether
  the driver's calls come back meanwhile or not: a phone whose every call takes a second or two is
  told as soon as ever.
- With it (the device compiles a program at its first draw, or a wait past the hang limit came back a
  short while ago) one picture has a total: four times the hang limit, or the time the driver has for
  one call where that is longer. Calls that come back do not move the total; a change of the preset
  that sent 190 textures one by one took 15.7 s on a two-core Chromebook, and passes. The evidence of
  a long wait goes at the end of the start and of a change of the graphics, and after 300 quick
  pictures.
- With it, a driver that lets no call come back for the hang limit's time is said to stand
  (`ico_pc: watchdog: the graphics driver has been inside one call of picture N for 15 s; ...`), and
  the loss is noted in the start-up activity file and the end's words there and then, so a player who
  closes the standing game leaves it for the next start. The note alone: the pass ring and the loss
  dump are written at the verdict, when nothing runs on. When the call comes back a line says how long
  it took and the note is taken back out of the file at once, unless it came back because the backend
  gave the device up: then the note stays. That time counts towards neither of the watchdog's limits,
  which are at least the picture's plus the hang limit while such a picture is in progress. A note does
  not outlast the picture: a change of the graphics or the end of the render thread's count takes it
  back.

The activity file has three writers then (the main and the render thread's notes, the watchdog's):
one at a time (`act_lock`), waited for at most a second.

A pipeline's first draw is counted by itself, from its beginning, in every phase: past the driver's
time plus the hang limit (its own fence wait gives up before) the run ends with `WATCHDOG: the graphics
driver: a pipeline's first draw has not returned after N s` and the GPU hang's dump, count and box;
the watchdog's thread therefore runs from the renderer's start on such a device, and the switch's
watch leaves such a call to this one. Each pipeline made there is progress for the limits. An end
inside one takes no step for the pipelines at the next start (its note begins `first draw: `). While
the first draw itself runs the note names its two programs (`first draw: of <vertex>, <fragment>`);
the third start in a row that ended inside the same one leaves that first draw out, for as long as the
version lasts (`<activity file>-first-draw.txt`, `ICO_GL_FIRST_DRAW_SKIP` to the backend); another
pipeline, or an end elsewhere, begins the count again. Tests: `diag_patience` (the rule, on a clock of
its own), `diag` (`slowdriver`, `slowlost`, `blockeddraw`, `actfirstdraw`), `rhi_gl_sync_wait`,
`rhi_gl_first_draw`. The counts of ends in a row are `port/platform/diag_ends.c`.

**The pipeline limit (Android).** A pipeline creation that does not return (issue 161: the
Retroid Pocket 6's Adreno 740 stayed in one for 18 s while the device's memory fell) ends the run
in order, with the GPU hang limit on: while the activity note names a creation in progress and
neither the note, the set's count nor the background set's returned compiles move, the watchdog's
thread counts the time (`port/platform/gpu_hang.h` (`ico_pipe_stall_step`)), and at the limit logs
`ico_pc: the graphics driver has not returned from creating a pipeline for N s (pipelines D of T;
the background set's compiles: R returned, L not; the limit X s before the game starts|in play[,
<serial reason>][; inside the start's self-tests]): the run ends now, in order, <next>`, writes
the report, the stall mark (the plain VU shaders for every later start of the version) and the box,
and exits; the activity file keeps the note, so the next start counts the end (the careful set,
then the set on first use, [PIPELINES.md](PIPELINES.md#the-start-up-set); a family the note alone
names left out, `[dev] pipeline_skip`). The limit (`ico_pipe_stall_limit_s`): 10 s before the game
starts (the self-tests and the start-up set), 60 s there on a driver whose compiles run one at a
time (`RhiLimits.serialPipelines`, a PowerVR B-Series driver, issue 188, set by the window with the
floor's driver class, `ico_diag_set_pipe_compiler_serial`, logged once: `ico_pc: the pipeline limit
before the game starts: 60 s (PowerVR B-Series: its compiles run one at a time), 30 s in play`),
30 s in play on every driver. On every driver the time does not count while the process's
resident memory grew by 2 MB or more since the last heartbeat (`ico_pipe_mem_moving`: the
compiler at work; the issue 188 phone went 147, 251, 275 and 296 MB at its heartbeats before it
stood still), with a line while a creation is held so (`ico_pc: a pipeline creation in progress,
the process grew N MB since the last heartbeat (the driver's compiler at work): the pipeline limit
waits (K times; H s held of at most C s)`, the first 8, then every 100th). The hold has a cap
and a floor (`ico_pipe_mem_hold`): it ends after three times the limit held in one creation (30 s
before the game starts, 180 s on a serial compiler, 90 s in play; the limit then runs, so such a
creation ends the run at four times the limit at the latest), and it never holds while the free
memory is under the floor or the system has sent a low-memory level (`ico_diag_background_memory`,
read by the watchdog at every poll inside the creation: the set's own stops between batches
cannot interrupt a call inside the driver, and a call that never returns but keeps growing would
otherwise be ended only by Android's low-memory killer, with no box and no stall mark); a growth
not held says `... but the pipeline limit does not wait for it (<the floor's figures|the
system's low-memory signal (<level>)|held for its longest already>; K times)`. `<next>` and the box say the next
start prepares the graphics another way only when it does (`ico_pipe_stall_next_differs`): not
when the creation was inside the blend and VU pre-pass self-tests, which run first at every start
whatever the set (the window tells the watchdog, `ico_diag_set_selftest`), nor on a run already
making its pipelines on first use, unless the note names only a family the renderer can leave out
or a VU shader while the plain VU shaders are not yet in force: then `and the next start prepares
them the same way (the self-tests run first at every start)` or `(this run made them on first use
already)`, and the box asks for a report if it happens at every start (issue 188: every start
ended the same way inside the self-test while the box promised another way). At a start the
self-tests keep the set's rule for the start-up screen (its self-test segment): nothing is drawn
while they are quick (every desktop start, a warm phone start), and the screen is drawn between
the blend and the VU pre-pass self-tests once they have run 250 ms (the window's thread is inside
the driver while a self-test's pipeline compiles, so it cannot draw sooner, and never inside a
self-test, whose frames hold the renderer's state under test); Apply's switch draws it at once
(`Changing the graphics`: the old picture is gone there). The line `window: start: the blend and VU pre-pass self-tests
took N ms; the start-up screen drawn|not drawn (no draw due in them)` says
which (`port/platform/window_host.c` (`selftests_screen`, `selftests_between`)).

The window build logs a stats block every 10 s. A host step longer than `[dev] slow_step_ms`
(default 8, 0 off) logs a slow-step line ([DISPLAY.md](DISPLAY.md#pacing);
`port/platform/window_host.c` (`slow_step`); `port/platform/host_loop.h` (`IcoStepProfile`)).

**The event pump's long calls.** Each part of `ico_window_pump` over 1 s logs a line of its own:

```
window: the event pump's PART took N ms at vsync V (Main tick T); last messages before it: WM_TIMER(0x0113) x3 0.4 s ago, WM_DEVICECHANGE DBT_DEVICEREMOVECOMPLETE(0x0219) 50.3 s ago, ...; SDL events before it: gamepad removed 50.3 s ago, ...
```

PART is the system's messages and SDL's own work (`SDL_PollEvent`), on Windows the controllers'
scan and update (`SDL_UpdateJoysticks`), the handling of one event, the settings (`video_apply`),
the captures and the pointer, or the pads' reading and rumble. On Windows SDL's own joystick update
is taken out of `SDL_PollEvent` (`SDL_HINT_AUTO_UPDATE_JOYSTICKS` = 0 before `SDL_Init`) and called
at the pump's start (and on the start-up screens), so the two are timed apart: after a device
change SDL 3.4 enumerates the DirectInput devices on the thread that pumps
(`SDL_windowsjoystick.c` `WINDOWS_JoystickDetect`, `SDL_dinputjoystick.c` `SDL_DINPUT_JoystickDetect`,
whose own comment says `EnumDevices` can take a minute). The messages come from SDL's message hook
(`SDL_SetWindowsMessageHook`: the posted ones, for every window of the main thread, SDL's hidden
device-notification windows included) and a window procedure in front of SDL's on the game window
(the sent ones, which never pass the hook: `WM_SYSCOMMAND`, `WM_POWERBROADCAST`,
`WM_DISPLAYCHANGE`, `WM_ACTIVATE`...); both let every message through unchanged, and a message whose
handling takes over 1 s logs `window: the window message NAME took N ms in SDL's window procedure`.
The last 16 messages and 8 SDL events are kept, a repeat of the newest counted (`x3`), mouse moves,
raw input and hit tests left out; the names cover `WM_SYSCOMMAND` `SC_SCREENSAVE` and
`SC_MONITORPOWER` (on, low, off), `WM_POWERBROADCAST`, `WM_DEVICECHANGE`, `WM_DISPLAYCHANGE`,
`WM_ACTIVATE`, `WM_NCACTIVATE`, `WM_SETFOCUS`/`WM_KILLFOCUS`, `WM_SIZE`,
`WM_DWMCOMPOSITIONCHANGED`, `WM_INPUT_DEVICE_CHANGE` and `WM_TIMER` among others, and an unknown id
as `message 0x....`. The window's focus, visibility and display events log `window: system event:
NAME at vsync V`; a joystick that arrives or leaves logs `window: system event: joystick added at
vsync V: "Xbox Controller" (GUID 03000000..., XInput)`, recorded with its name, GUID and the SDL
driver its GUID names (byte 14: `x` XInput, `h` HIDAPI, `r` Raw Input, `w` Windows.Gaming.Input,
`g` GameInput, 0 DirectInput on Windows; a removal named from its arrival), and every slow-pump line
and the watchdog's description end with `controllers before it: removed "..." (GUID ..., XInput)
50.3 s ago, ...` (the last 4). The 10 s line carries `pump max N ms`
(`port/platform/window_pump.c` (`pump_poll`, `pump_joysticks`, `pump_slow`); `port/platform/pump_watch.h`;
`port/platform/window_pump_win.h`).

**What settles issue 105.** The standing hypothesis is that the 50 s holds are SDL's DirectInput
enumeration after a controller change. The next log decides it four ways:

- A slow controllers' scan adds `window: the controllers' scan: N controllers after it; the HID
  device list changed K times during it (SDL_hid_device_change_count a -> b); the last controller
  arrived or left T s before it ended; the DirectInput scan is on|off`.
- SDL's own log: the window installs `SDL_SetLogOutputFunction` before `SDL_Init` with the INPUT
  and SYSTEM categories at VERBOSE, so the joystick drivers' own lines (a HIDAPI device added or
  removed with its path and driver, DirectInput's warnings) are kept in a ring of the last 64
  (`pump_watch_sdl_log`); every slow-pump line is followed by the ring's lines from 120 s before the
  part began (`window: SDL's own log from 120 s before it to its end (N lines, oldest first):`, then
  `window:   12.3 s ago INPUT debug: ...`), and the report file's `report.txt` ends with the whole
  ring (`ico_diag_set_report_extra`). SDL's info, warning, error and critical lines also go to the log as
  `window: SDL <category> <priority>: ...`, as SDL's own output wrote them before. Info and warning
  lines each go through the rate limiter under a key of their own (`window: SDL's log, info`,
  `window: SDL's log, warnings`: the first 8, then every 100th), so a flood of one cannot silence
  the other; error lines go through one of their own with a high ceiling (`window: SDL's log,
  errors`: the first 64, then every 1000th, `ico_log_limited_n`), so a flood cannot grow the log
  without end and the run's end line still counts them; critical lines are never limited
  (`sdl_log_output` in `port/platform/window_host.c`).
- On Windows the watchdog samples the held main thread at 2, 10 and 30 s into a held wait:
  `ico_pc: watchdog: the window's event pump has held the main thread for 2 s: at win32u.dll+0x...;
  code on its stack (innermost first): DINPUT8.dll+0x..., SDL3.dll+0x..., ico_pc_x64.exe+0x...`.
  Each stack word that points into executable image memory is named from the module's own export
  table (no loader lock, which the held thread may own: a device scan loads drivers), so
  `DINPUT8.dll` on the stack names the DirectInput scan and `hid.dll`, `setupapi.dll` or
  `cfgmgr32.dll` the HID enumeration (`port/platform/diag_host.c` (`os_wait_sample`,
  `code_address`); `port/platform/diag_os.c` (`image_export_name`)).
- The test: `[dev] joystick_directinput = false` (exported as `ICO_JOYSTICK_DIRECTINPUT=0`) sets
  `SDL_HINT_JOYSTICK_DIRECTINPUT` to 0 before `SDL_Init`; SDL then never creates its DirectInput
  object and `SDL_DINPUT_JoystickDetect` returns at once. XInput, HIDAPI and Raw Input still find
  the usual pads; a device only DirectInput knows is not found. The summary line says `controller
  ... (DirectInput scan on|off)` and a line names the switch when it is off. SDL 3.4 offers no
  switch that moves the scan off the main thread: `SDL_HINT_JOYSTICK_THREAD` (on by default) only
  runs the device-notification window and its 300 ms and 2 s timers on a thread of its own
  (`SDL_windowsjoystick.c` `SDL_JoystickThread`); the scan itself stays in `WINDOWS_JoystickDetect`,
  which `SDL_UpdateJoysticks` calls on the pumping thread. So there is no `joystick_update` key.

If the hypothesis holds, the line names the controllers' scan, the stack sample shows `DINPUT8.dll`
and the holds stop with `joystick_directinput = false`; if the stack shows another module, or the
held part is `SDL_PollEvent` with no controller change before it, the cause is elsewhere and the
same lines name it.

**The display and the computer awake.** SDL's `SDL_DisableScreenSaver` sets
`ES_CONTINUOUS | ES_DISPLAY_REQUIRED` on Windows (`SDL_windowsvideo.c` `WIN_SuspendScreenSaver`) and
returns 0 for `SC_SCREENSAVE` and `SC_MONITORPOWER` while it is in force (`SDL_windowsevents.c`,
`WM_SYSCOMMAND`); the display flag alone does not keep the computer out of its idle sleep. The
Windows window build sets `ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED` from the main
thread at the first pump and every 30 s after, logged once (`window: the display and the computer
are kept awake while the game runs`), but only while the window has the input focus and is not
minimized (the caller passes it from `SDL_GetWindowFlags`: `SDL_WINDOW_INPUT_FOCUS` set,
`SDL_WINDOW_MINIMIZED` clear). When it loses focus or is minimized, `SetThreadExecutionState(ES_CONTINUOUS)`
is called once to release and `window: the display may sleep while the game is minimized or in the
background` is logged; when it is focused again the next pump sets the flags at once and logs
`window: the display and the computer are kept awake again`. Both lines go through the rate limiter
(first 8, then every 100th). A game left running in front never lets the display or the computer
sleep, as a console does; one left behind does not hold them (`port/platform/window_pump_win.c`
(`ico_pump_win_keep_awake`)).

**A lost graphics device.** When the backend reports the device gone (`rhi_device_lost`), the window
pump and the start-up screens' pump end the session through the normal quit path: one line
`window: the graphics device was lost; quitting`, then the renderer's
[pass ring](RENDER.md#the-pass-ring) (the last replays and the passes of the last three, with the
sequence numbers the checkpoint markers carry and each effect's name from `rd_perf_post_name`), a
flush of the log, the [loss dump](RENDER.md#the-loss-dump) (`logs/loss-<date>-<time>.zip`, logged as
`window: loss dump: frames N (the lost one) and M (the one before) written to <zip> in T s`, and noted in the activity
file), the [report file](#the-report-file) (which holds the loss dump and the log), and one message
box: the card stopped responding, the game has to close, the save is kept, "If the graphics card is
overclocked, try its stock clocks first.", and a request to attach the newest file in logs that
starts with report-, naming it (without a report, the loss dump's file name and a request to attach
it with the log); on a phone the box asks the same. The loss restart above comes after the loss dump, but a
restarted run does not bisect it: its step changed the blending or the backend, so its replay would
not be the path that lost the device, and a loss it reproduced would add a GPU reset to the
restart chain. It logs `ico_pc: loss bisect: not run (this start changed the blending or backend
after the loss); the loss dump stays in logs: <zip>`, and the zip stays for `rd_replay_tool
--loss-bisect`. Only a start at no restart step bisects. The box is modal:
the watchdog is paused before it (`ico_diag_watchdog_pause`, so the time the player takes to read
it is not reported as a hang), the heartbeat stops, and after it one line
`window: the message was closed after N s` and the watchdog running again, so a hang in the shutdown
that follows is reported, before the session ends
(`port/platform/window_host.c` (`device_lost_quit`)). The backend's own loss report comes before
it, at the first failing call ([RHI.md](RHI.md#device-loss)).

`port/platform/assert_host.c` is newlib's `__assert` as the game calls it: the same message on
stderr, then `abort`, which the crash handler reports.

### The last-run file

`logs/last-run.txt` says where a run was when it ended without a word: the system ending the app,
a driver ending the process, anything that leaves no crash line, device loss or watchdog end
(issue 215). It is written on every platform from the start of the window's start-up
(`ico_diag_startup_activity_begin`) to the end of the run (`port/platform/last_run.h`,
`last_run.c`). The file has a fixed size and layout: one line a field, each in a slot of its own
width at its own offset, `<field>: <value>` padded with blanks and ended by a check of the slot's
bytes (`[3fa1c2d0]`, 32-bit FNV-1a with the slot's index mixed in). It is rewritten in place with
one positional write of the whole file at every heartbeat (2 s, not synced: a process the system
kills leaves the system's page cache, which still reaches the disc) and at every phase change
(synced, about ten a run). Play's stage changes come on the game's Main thread (trace_host.c's
`stage_no` milestones, a fiber on the host loop's thread); once the watchdog's thread polls
(`last_run_serve`, every 250 ms) their write and sync are its own, so the game never waits on the
disc: a Windows run with its logs folder on a network drive held Main 1.3 s and 3.7 s at two stage
changes, off the CPU all the while. A served write of `LAST_RUN_SLOW_SERVE_MS` (100) or more is
logged: `ico_pc: last-run: a stage change's record took 3676 ms to write and sync to the disc (on
the watchdog's thread; the game did not wait for it)`. The background switch and the system's low-memory signal write it
without a sync and only when no other write is in flight (Android calls them on its UI thread,
which must not wait on the disc; a skipped write is the next heartbeat's). A write the process did not finish leaves every slot whole, from one
write or the other, or failing its check, which the reader marks as such: never a mix.

| field | value |
| --- | --- |
| `version` | the version and commit |
| `pid`, `started` | the process id; the start in UTC, and on Linux and Android the first 8 hex digits of the kernel's boot id (`/proc/sys/kernel/random/boot_id`: `2026-11-18 09:43:44 UTC, boot 1a2b3c4d`; a new id after every restart of the device, which the next start's verdict reads) |
| `seconds since start` | at the write |
| `phase` | `starting: <the start's last step>`, `the start-up set: pipeline <n> of <m>`, `a self-test: <its step>` (inside the fog self-test's step, the self-test running by name, written and synced at each: `DATE`, `the effects' local read`, `the shadow count`, `the volumes' stencil entry`, `the shadow composites' entry`, `the crack fill's swap and the present's turn`, `the fog's depth path`, `the local read's timing (the depth path again when it is off)`, `the shadow count under MSAA`, `the stencil outside the shadow window`, `the shadow tiles`, `the crack fill in the fog's pass`, then `the start after the self-tests`; `rd_set_selftest_fn`, `last_run_selftest_name`, issue 215: the Retroid's death said `the fog self-test` for all of them), `the game starting`, `the first picture`, `play: stage <n>, Main tick <t>` (the tick of the last heartbeat), each with `(since <s> s)`; a step that does not change the phase (the set's own, a renderer switch in play) is added as `; the last step: <step>`, and so is a start-up check while a display change runs it (`the start-up check a1x, run at a display change`; `last_run_late_check`) |
| `app` | `in front` or `in the background`, since when |
| `last trim signal` | the last `onTrimMemory` level, its name, when, how many in all; `none` |
| `GPU resets` | `<a> at start, <b> now (+<d>)` from the kernel GPU driver's `reset_count` (Android's sampler, every 250 ms), else why not (`not readable (EACCES)`, `not available on this system ...`) |
| `free memory` | `MemAvailable` now, the run's lowest and when, the start-up set's free-memory floor (Android), then the system's split from the same read (issue 215, [where the memory is](#where-the-memory-is)): `; file cache <n>, anon <n>, kernel <n>, GPU <n or ?>, rest <n>, swap used <n> MB` (the GPU figure the last full read's: the heartbeat reads `/proc` only) |
| `process memory` | `VmRSS` now and `VmHWM` |
| `GPU memory` | this process's files in the kernel driver's `/sys/class/kgsl/kgsl/proc/<pid>/` (each read as its first integer and taken for bytes), read on the sampler's thread every 2 s; or why not |
| `pipelines` | the start-up set's count (`start-up set <n> of <m>`; a set stopped early by its budget or the memory size rule `start-up set <k> made of <m>, the rest on first use`, the count `rd_precreate_pipelines` made, where it said `684 of 684` for 51 made before: `ico_diag_set_pipelines_over`), the pipelines made as the frames needed them, where the skin check runs its counts this run (issue 217, `port/platform/last_run_skin.h`, read at each write through the window's source: `the skin check: <n> checks, <b> box checks drawn, <t> twins drawn, <p> of its own pipelines begun`, with ` (a tile-based phone GPU: none compiled)` on a phone), the last pipeline note |
| `end` | `running (...)` until an end is written: `clean` (the window's clean close; `clean, after: <words>` after a loss), `crash (signal <n>)` (POSIX; `crash (exception 0x<code>)` on Windows) written by the crash handler with async-signal-safe calls only (a slot built by hand, one `pwrite`, a bounded wait for a heartbeat's write in flight), `graphics device lost`, `the graphics driver stopped responding (a GPU hang)`, `the watchdog: <reason>`, `closed, but the AppImage's files could not be read at the very end (after the saves were written)` (`LAST_RUN_END_UNREADABLE`, written by the crash handler in place of `clean` for a SIGBUS of [that kind](#the-appimages-files-at-the-exit); the install's marks take it as a clean end) |

At the next start the file is read before it is rewritten, renamed to `logs/last-run-previous.txt`
(the folder synced, `ico_rename_replace`; a synced copy where the rename fails), and this run's file
is written and synced as `last-run.txt.new`, then renamed to `last-run.txt` (issue 215: the copy,
never synced, came back as zero bytes after the device restarted; now a restart at any step leaves
a whole record under one of the two names). Each field goes to the log beside the activity file's
lines:
`ico_pc: the previous run: <field>: <value>`, a field the file does not hold whole
`... not readable (the file ends before it)` or `(a write the run did not finish)`, and a run that
wrote no end `ico_pc: the previous run: end: none written: the run ended without a word (no clean
end, crash, device loss or watchdog end was written; the fields above are its last write, <s> s
after its start)`. Without the file the line is `ico_pc: the previous run: no last-run.txt (the
first start with it, or the file was deleted)`, or with a `last-run-previous.txt` left `...: no
last-run.txt (a start ended before it wrote one, or the file was deleted); last-run-previous.txt,
an earlier run's, is kept` (the newest record there is). `last_run_parse` gives the facts
(`LastRunFacts`: pid, seconds, phase with stage and tick, background, trim level, resets, free
memory, the end, a crash's signal and the boot id) for the verdict of the next start.

The attempts' marks are a record of the run before, never a gate. Five attempts write one each
beside the activity file, a stage word and the version that wrote it: the zero-area cull
(`port/platform/vu_zero_mark.c`, `logs/vu-zero-mark.txt`; [ZERO_AREA_CULL.md](ZERO_AREA_CULL.md#the-zero-area-cull)),
the discard-free twins (`nodiscard_mark.c`, `logs/nodiscard-mark.txt`, with a second line
`clipper clean|not clean <v> (...)`), the fast pixel build (`fastps_mark.c`,
`logs/fastps-mark.txt`), the index compaction's Mali-G52 form (`compact_mark.c`,
`logs/compact-mark.txt`) and the one-pass blend (`onepass_mark.c`, `logs/onepass-mark.txt`). The
renderer writes `trying <v>` (synced) before an attempt's start-up self-test makes or draws
anything of it, `counting <v>` when the test passed, `on <v>` after its first 250 pictures in play
(the compaction's: whose recorded stamps all came back), `failed <v>` when its test refused it
(the compaction's also when a picture in play came back with stamps unwritten while it was on);
`<v>` is the whole version the log's `ico_pc: version` line gives, its commit included. The crash
report's zip takes the five files.

At the next start (`diag_host.c`, right after `last_run_begin`, the compaction's step first) each
step reads its mark, classes the previous run's end for the words (`vu_zero_mark_end_kind`:
last-run.txt's end, `clean, after: <end>` as that end, else Android's exit record with that run's
pid), logs one line and removes the file; the renderer gets the file's path and the version to
write (`ICO_VU_ZERO_MARK`/`ICO_VU_ZERO_VERSION`, `ICO_NODISCARD_*`, `ICO_FASTPS_*`,
`ICO_COMPACT_*`, `ICO_ONEPASS_*`). Whatever the stage, the version or the end, the attempt is
tried again by its own start-up self-test at this start: nothing reads a mark to keep an attempt
off. The line, for example:

    ico_pc: the previous run: discard-free twins: were refused by their start-up self-test (a module or one of its pipelines not made, or its pictures differed) (<version> (commit <describe>)): a record of that run, not a gate: tried again; their clipper check: not clean ...

Why a record and not a gate: until a mark's version was read whole, its compare never matched,
so no mark ever kept an attempt off in any release; read whole, the rules would have kept every
attempt that was on or being tried off for the rest of a version after any lost device, crash,
ANR, or close from the recent apps list, attempts that had passed their own tests among them (a
loss inside one attempt's test also blocked those that passed before it in that start). What keeps
an attempt from harming a start is its own start-up self-test, run on a device that is not lost
(a test that would run on a lost device is skipped, nothing written), and the loss ladder below.
The stage table (`vu_zero_mark_blocks`) remains for the rate card's start rule
(`ratecard_env.c`).

The next picture submitted ahead has a mark of its own (`port/platform/ahead_mark.c`, read once a
process as the render thread starts, before the submit thread; on Arm's GPUs on Android the order
is held off before the mark is read, by one picture on the GPU at a time, [PLATFORM.md](PLATFORM.md),
so the mark gates the other Android GPUs only): `logs/ahead-mark.txt` holds `on
<version>` (written once a process on the submit thread as the order first takes effect, before
that picture's first submit; flushed, not synced) or `blocked <version>`. With the previous run's
end in `last-run-previous.txt` and Android's exit reason for that run (`exit_info_last_reason`:
the record whose pid is `last-run.txt`'s), `on` of the running version after a device loss, a GPU
hang, the watchdog or a crash, or with no end written and Android's reason a crash, a native crash
or no response, writes `blocked <version>`: the order stays off on that install until the version
changes. Any other end clears the mark: a clean close (`last-run.txt`'s `clean`) and every
ordinary close (no end written: a swipe from the recent apps, Force stop, the system ending the
app in the background or for memory, an update, whose Android reasons are none of those three),
as does `on` of another version or a block of another version. A bad end with the order not in
effect holds it off for the next start only, as before (the loss ladder, the watchdog's mark).
The submit thread asks for the mark's verdict last (`aheadHeldOff` in `rd_submit_thread.c`): where
the device's own rule already holds the order off (the device table's `ONE_AT_A_TIME`, row
`arm-android`: the start line's `one picture on the GPU at a time on this device, ...`), the
verdict is not consulted and the mark is never written, since the order never takes effect there.
So the mark gates something only on a device where the order can take effect: an Android GPU that
is not Arm's.
One line where there was a mark: `ico_pc: the previous run: the next picture submitted ahead: in
effect when it ended (a lost graphics device): off on this install until the version changes
(blocked <version>)`, `... in effect when it ended (no end written; Android's exit reason 10: an
ordinary end (closed, stopped or ended by the system)): not held off (the mark cleared)`, `...
off on this install since a run of <version> ended badly with it in effect (blocked
<version>)`, `... in effect in a run of <v> when it ended (<end>); this is <v>: tried again (the
mark cleared)`, `... blocked on <v>, this is <v>: tried again (the mark cleared)`; and at the
write `ico_pc: the next picture submitted ahead: in effect on this install from here
(<logs>/ahead-mark.txt: on <version>; a device loss, GPU hang, watchdog end or crash of this run
keeps it off until the version changes)`. The three mark files go into the [report
file](#the-report-file) when they are there (`report.c`), and an rc build's Share a bug report
sends them too (`share_report.c`); an F12 zip (`dump_zip.c`) does not hold them, but the log
in it has their lines.

On Android 11 and later each phase change also keeps at most 128 bytes (`ico-pc <phase> | resets
47->66 | free 1911 MB, lowest 1897`; where the skin check runs, `| skin box <b> twin <t> made <p>`
before the free figure, and a heartbeat that sees those three change keeps a new one, since a run
in play has no phase change to carry them: issue 217's lost runs died before the check's first
10 s line; the phase is cut first), which the next heartbeat (within 2 s) hands from its own
thread, never from the game's fiber stack where a phase change can come and a Java call is not
made, to `ActivityManager.setProcessStateSummary`
(`IcoActivity.processStateSummary`, `port/platform/android/last_run_android.c`), which the system
keeps in the process's exit record (`ApplicationExitInfo.getProcessStateSummary`) even when the
app's files are lost; the first outcome is logged once (`ico_pc: last-run: the system keeps a
summary ...` or `ico_pc: last-run: no summary in the system's exit record: <why>`). At the
window's open Android logs `window: kernel GPU driver: this process's GPU memory: <folder>:
readable <name> (<value>), ...` once, and one line for the stall lines: `window: stalls: the GPU's
reset count (reset_count, <n> at the start) is sampled every 250 ms: the kernel GPU driver's line
around each stall gives its change across it`, or `window: stalls: the GPU's reset count is not
readable here (<why>): the stall lines carry no change of it`. Where both samples around a stall
read it, the kernel GPU driver's line around it ends with `; the GPU's reset count +<d> across it
(<a> before, <b> after)` (`port/platform/gpu_sysfs.c` (`gpu_sysfs_around_text`,
`gpu_sysfs_resets_note`)). Nothing here changes behaviour. Tests: `last_run`, `gpu_sysfs`, `report`.

### Where the memory is

Issue 215: on the Retroid Pocket 6 the device's free memory (`MemAvailable`) fell from 7249 to
1911 MB while the start-up set made 290 pipelines, and the process grew only 168 -> 260 MB; on the
issue 123 tablet the same fall came in the VU batches alone. `MemAvailable` cannot say what holds
the memory, so `port/platform/mem_breakdown.c` reads the system's own split and
`port/platform/mem_watch.c` prints it around the start-up set (Linux and Android; "not available"
elsewhere). Each call reads each file once (open, read to its end or the buffer's, close; no
allocation): `/proc/meminfo` (`MemTotal`, `MemFree`, `MemAvailable`, `Buffers`, `Cached`,
`SwapCached`, `AnonPages`, `Shmem`, `Slab`, `KernelStack`, `PageTables`, `SwapTotal`,
`SwapFree`), `/proc/self/status` (`VmRSS`, `VmHWM`, `RssAnon`, `RssFile`, `RssShmem`, `VmSwap`),
and the `/sys` nodes where readable: the kernel GPU driver's totals
`/sys/class/kgsl/kgsl/{page_alloc,vmalloc,coherent,secure}` summed (taken for bytes), the dma-buf
heaps' pools `/sys/kernel/dma_heap/total_pools_kb` and ION's `/sys/kernel/ion/total_heaps_kb`, and
zram's memory (`/sys/block/zram0/mm_stat`'s third field). A read cut inside a line keeps the
lines before it; a file that cannot be read keeps its errno for the sources' line. The heartbeat
(the watchdog's thread) reads `/proc` only and takes the last `/sys` figures another read made.

The memory in use (`MemTotal - MemFree`) is split into the file cache (`Buffers + Cached -
Shmem`), shared (`Shmem`), anonymous (`AnonPages`, every process's), the swap cache, the kernel
(`Slab + KernelStack + PageTables`), the GPU (the KGSL totals), dma-buf, zram, and the rest: what
is in use but in none of these. The rest is the remainder, so the parts sum to the memory in use;
a part not readable is in the rest (on a phone whose KGSL nodes are denied, the GPU driver's own
memory shows there), and two sources that overlap show as a rest below zero.

| line | when |
| --- | --- |
| `ico_pc: memory: the system's memory split read from: <paths>; not readable: <path> (errno <n>, ...)` | once a run, at the first full read |
| `ico_pc: memory before the start-up set (<m> pipelines): free <a> MB of <t> MB (MemAvailable; MemFree <f> MB); in use <u> MB: file cache <n> MB, shared ..., the rest <n> MB (in none of these); swap used <s> of <t> MB; this process <r> MB resident (...)` (Android adds `; this process's GPU memory: <the last-run file's GPU memory text>`) | the set's start (`ico_diag_set_pipelines` with a total after none) |
| `ico_pc: memory: the start-up set's batch lines carry the system's memory every <N> pipelines (<m> pipelines in 16 lines) and whenever free memory falls more than <step> MB below the lowest shown (free <a> MB less the floor <f> MB in 16 steps): at most 16 + 17 lines` | the set's start |
| `rd: pipelines: compiled ... batch ...; system: free 5059 MB (-2190 since the set began), file cache ..., GPU ..., the rest ... MB, swap used ... MB; each (s): ...` | the batches the rule picks (`rd_set_memory_clause_fn`; not in the activity file's copy) |
| `ico_pc: memory at the start-up set's end (<k> of <m> pipelines made; <c> clauses on its batch lines, <a> by count and <b> by a fall): ...` | the set's end (a total of 0 after one; a set stopped early by its budget or the size rule gets no last progress call and is ended by the window's `ico_diag_set_pipelines_over` with the count made, so `<k>` and the summary's division are the pipelines made, not the 684 of the set's size: issue 215's `684 pipelines made in 0.7 s; ... 1.8 MB lost a pipeline` was 51 made) |
| `ico_pc: memory over the start-up set: <k> pipelines made in <s> s; free memory <a> -> <b> MB: <x> MB lost a pipeline; the memory in use <+d> MB, what grew a pipeline (they sum to it): file cache <+x>, shared ..., the rest <+x> MB; swapped out <+x> MB a pipeline; this process <+x> MB a pipeline (resident); the most: <part>` | after it |
| `ico_pc: memory at the system's signal (onTrimMemory level <n>): ...` | each `onTrimMemory` |
| `window: memory in the block: ...; the system now: free ... MB (... since the set began), file cache ..., the rest ... MB, swap used ... MB` | the 10 s block line (Android) |

The batch lines' rule: `N = ceil(m / 16)` pipelines and `step = ceil((free at the set's start -
the floor) / 16)` MB, at least 1 (no floor: the free memory itself); any clause starts both counts
again, and a fall is measured from the lowest free memory a clause or the start line showed. So a
set carries at most 16 clauses by count and 17 by a fall (each lowers the lowest shown by more than
the step, and the set stops at the floor): with the start, rule, end and summary lines at most 37
lines for any set (38 with the sources' line, once a run) (the 684 pipelines of issue 215: every 43 pipelines and 334 MB). Nothing here
changes behaviour. Test: `mem_breakdown`.

### The start-up set's size

Issue 215: on Qualcomm's own driver the device's free memory falls with every pipeline made and
does not come back during the run, so a start-up set that runs to the free-memory floor leaves
play below it (both logged deaths of the issue 215 handheld came under the floor). The set is
sized by each start's own measurement ([PIPELINES.md](PIPELINES.md#sized-by-the-memory-fall),
`port/platform/set_size.h`); it never acts on how an earlier run ended, and where the free memory
does not fall with pipelines, or no floor applies (every system but Android), nothing changes.

| line | when |
| --- | --- |
| `ico_pc: pipelines: the start-up set's size by the device's memory fall: on (<m> pipelines; free <a> MB, the floor <f> MB; play's known need not made yet <n> MB: the VU pre-pass's record <r> MB and the mesh arena's first chunk <c> MB; made already, before the free figure was read: the record <R> MB, the chunk <C> MB): ...` or `...: off (<why>): the set as before` | the set's first ask |
| `ico_pc: pipelines: the start-up set's size at pipeline <p> of <m>: free <a> MB less the floor <f> MB less play's known need <n> MB leaves <h> MB; 2D <x> MB a pipeline (the median of <b> batches): its <k> left x <x> = <c> MB, stops now, the rest made on first use; VU not measured yet (0 of 3 batches), measured when reached; the rests kept <s> MB` | a family's first trusted figure, and each stop |
| `rd: pipelines: the start-up set sized by the device's memory fall: <k> made (2D <a>, VU <b>), <l> left to first use (...)` and `rd: pipelines: no start-up set (memory: the start-up set sized by the device's memory fall: <why>; <l> pipelines left to first use): ...` | the set's end, when a family was stopped |
| `window: pipelines: the start-up set stopped at pipeline <p> of <m> (...) (memory: ...); the next start makes the whole set again` | after it: no resume record |
| `ico_pc: memory at the first picture: free <a> MB of <t> MB (the floor <f> MB), the lowest since the start <l> MB; the start-up set sized by the memory fall: VU left to first use (14.0 MB a pipeline)` | the first picture, where the rule was on |
| `window: memory: ...; pipelines ... alive ...; <n> made on first use in the block (the longest <s> s), <r> in the run` | every 10 s block |

`last-run.txt`'s phase carries the decision's words after the phase's own (`...; start-up set
sized by the memory fall: 2D, VU left to first use (15.0, 24.0 MB a pipeline)`), from the decision
on. The attempt ledger's row `the start-up set sized by the memory fall` is `on` where the floor
applies (`measured at each start ...`), `not applicable here` elsewhere; its counts are the
pipelines left to first use and those made on first use after the stop.

The issue ledger, for this rule:

| Problem the logs showed | The question the next log answers | The line and field that answers it |
| --- | --- | --- |
| Retroid Pocket 6 (issue 215): every start's set drove free memory down to the floor (7249 -> 1911 MB at the release before), and both deaths came under it | Does play now start with memory to spare, and how low does it go? | `memory at the first picture: free <a> MB ..., the lowest since the start <l> MB` against the release before's 1911 MB at the floor; the block lines' `the device's least <n> MB available against the floor` |
| The same: what the set left out costs | How many pipelines play made on first use, and how long the longest took | the 10 s line's `<n> made on first use in the block (the longest <s> s)`, the ledger row's two counts, the lazy batches' lines |
| The issue 123 tablet: the set stopped at the floor in its VU half | Did the rule stop VU early and keep 2D (no fall there)? | the size lines' `2D no fall ... goes on` and `VU ... stops now` |

### How the previous run ended

At the window's start, before the start-up activity file and `last-run.txt` are read and
rewritten, one line says how the previous run ended (`port/platform/exit_info.h`, `exit_info.c`,
issue 215):

```
ico_pc: the previous run ended: <how> (<Android's part>); it was at <phase>, <s> s after its start at its last write; GPU resets <a> -> <b>; free memory <n> MB at its last write (lowest <l> MB, floor <f> MB)
```

`<how>` comes from the first of these that holds: our own end mark (`last-run.txt`'s end: `it
crashed (signal 11)`, `the graphics device was lost`, `the graphics driver stopped responding (a
GPU hang)`, `the watchdog ended it: <reason>`, `it was closed normally`, `it was closed normally; the AppImage's files could not be read at the very end, after the saves were written`; or the start-up activity
file's loss line); then a restart of the device (`last-run.txt`'s boot id is not this boot's:
`the device has restarted (or was powered off) since, most likely while it ran: no crash, device loss, watchdog or clean
end was written (boot 1a2b3c4d then, 5e6f7a8b now)`, issue 215; either id unreadable, as before,
`exit_info_verdict_boot`); then Android's exit record whose pid is `last-run.txt`'s, in plain words
(`Android ended it because the device was low on memory`, `it crashed in native code`, `it stopped
responding (Android's "not responding")`, `it was closed from the recent apps list or with Force
stop (or updated, before Android 14)`, `it was killed (signal 9, SIGKILL); this device does not
report low-memory kills as such, so it may have been one`, ... one for each of
`ApplicationExitInfo`'s 17 reasons in the public SDK, 0-16; another number is printed as its number, `a reason not known to this program`); then the files alone (`without a word: no crash, device loss,
watchdog or clean end was written`, `without a word inside the start-up (its activity file was
left; no last-run.txt)`, or `unknown: no last-run.txt and no start-up activity file ...`).
`<Android's part>` is the matched record (`Android's record: REASON_LOW_MEMORY (3), status 9, in
front (importance 100), pss 210 MB, rss 260 MB, at 2026-11-16 20:50:15 UTC, "<description>"`), or
`no record from Android for pid <n>; <k> other new records`, or why there is none (`the system
keeps no exit record (Android 11 and later only)` off Android, `Android API <n> keeps no exit
record (...)` below Android 11, `Android's exit records not read: <why>`). The phase, seconds, GPU
resets and free memory are `last-run.txt`'s last write; without the file, the record's own summary
(`last_run.h`'s `setProcessStateSummary` text) or the activity file's note stands for the phase.
The line is at most `EXIT_INFO_VERDICT_MAX` (1000) bytes, each part in its own room, so it is never
cut in the log. Nothing changes behaviour by it.

On Android 11 (API 30) and later the records come from
`ActivityManager.getHistoricalProcessExitReasons` (`IcoActivity.exitRecords`, `ExitRecords.java`,
called through `port/platform/android/exit_info_android.c` with the limits as arguments): only the
records newer than the newest one an earlier start reported (`logs/exit-info-seen.txt`: its time
in ms and the newest trace's name), the newest 8 of them. A record with a trace (an ANR's text;
from Android 12 a native crash's tombstone, a protobuf) has at most 512 KB of it copied to
`logs/exit-trace-<time ms>.txt` (`.pb` for a tombstone), for the newest two records that have one;
only the newest two such files stay. Then:

- `ico_pc: Android's exit records: <n> new since the last read (<t> held in all, <o> older, <b>
  past the 8 kept, <m> lines not read); low-memory kills reported as such: yes | no (they show as
  signal 9) | not said` (`ActivityManager.isLowMemoryKillReportSupported`);
- `ico_pc: Android's exit record <i> of <n>: pid <p>, REASON_<NAME> (<code>): <words>; status <s>;
  importance <i> (<words>); pss <n> MB, rss <n> MB; at <UTC> (<ms> ms); trace <file or none>;
  description "<the system's text>"; summary "<the process's summary>"`, one a record;
- `logs/exit-info.txt`: the verdict, the system's line, the record lines and the newest trace
  kept, rewritten at every start (as `exit-info.txt.new`, synced, then renamed over it with the
  folder synced, and `exit-info-seen.txt` the same way: issue 215's was all zero bytes after the
  device restarted). A report zip carries it and the newest trace, and `report.txt`
  carries the verdict after its memory line (`ico_report_set_exit_info`).

Off Android the system keeps no record: the line says so and uses the files alone
(`ICO_TEST_EXIT_INFO` feeds records to the tests, [TESTING.md](TESTING.md)). Test: `exit_info`,
`report`.

### Ends no handler names

Issue 243's Chromebook ended three starts 0.1 s in, inside SDL's start of its video system, with no
line at all: no crash block, no `ico_pc: exit:` summary (which an `exit()` from a library would have
printed, since `summary()` is an `atexit` handler set before the window opens), and no word of
Xlib's on stderr (which is the log: `host_config.c` (`redirect_output`) reopens stdout and stderr on
`ico-pc.log` with `freopen`, which keeps descriptor 2, so a library's own `fprintf(stderr, ...)` and
`write(2, ...)` land in the log as they are; Windows buffers stderr in 64 KB blocks). Each end that
left nothing now leaves a line (`port/platform/end_watch.h`, `end_watch.c`, Linux and macOS desktop
builds; the other systems get empty stubs):

- **Signals no other handler took.** The crash handler has SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP
  and SIGABRT (and SIGUSR2 for sampling). `end_watch_install` takes SIGTERM, SIGINT, SIGHUP,
  SIGQUIT, SIGPIPE, SIGSYS, SIGXCPU, SIGXFSZ, SIGUSR1, SIGVTALRM, SIGPROF, SIGSTKFLT and
  SIGPWR where each is still at its default (one ignored or taken by someone else is left alone).
  Not SIGALRM: the watchdog's and the GPU hang's box sets `alarm(30)` before it shows
  (`diag_host.c` `fatal_exit`) and relies on that signal's default action to end a process whose
  box does not return; the end is written before the box.
  The handler writes one line with async-signal-safe calls only, marks `last-run.txt`'s end
  (`last_run_end_async_first`, over the crash end's own writer), then puts the default back and
  raises the signal again, so the process ends as it would have (the exit status and a core where
  one is made are the same):

  ```
  ico_pc: the run ended: SIGPIPE (a write to a pipe or socket whose other end is closed, such as the display server's connection), from inside the game's own process
  ico_pc: the run ended: SIGTERM (asked to end, by the system or another program), sent by process 4711 (user 1000)
  ```

  The first end stands: when `last-run.txt`'s end is already written (the watchdog's, a GPU
  hang's, a crash's, a clean end), a later signal's words are not written over it, and the log
  gets a second line, `ico_pc: last-run.txt keeps the end written before this one (the first end
  stands)`. A signal that arrives while the watchdog's box is open therefore leaves the next
  start's verdict the watchdog's, and the start rule below does not count it. The exit marker
  (below) follows the same rule, except that it still writes over a `clean` an end-of-run step
  wrote on the way out of an `exit()` the game did not call.

  SIGPIPE is the one a display server that closes its connection gives an X11 program: libxcb
  writes the request queue with `writev` (or `sendmsg` with descriptors) and no `MSG_NOSIGNAL`
  ([libxcb `src/xcb_conn.c` `write_vec`](https://gitlab.freedesktop.org/xorg/lib/libxcb/-/blob/master/src/xcb_conn.c)),
  and SDL ignores no signal. SIGKILL (the system's out-of-memory killer among its senders) cannot
  be caught: the next start's verdict says the run ended without a word, the heartbeat's last
  write says when.
- **SDL's SIGINT and SIGTERM.** SDL takes both at its event start only where they are at their
  default (`SDL_quit.c` `SDL_QuitInit`), and the game's quit request wraps SDL's
  (`exit_bus.c` (`ico_exit_quit_watch_signals`)). `end_watch_sdl_before` puts them back to the
  default just before SDL's video start and `end_watch_sdl_after` takes back each SDL left at the
  default, so a SIGTERM during the start ends with the line above and one after it still asks the
  game to quit.
- **`exit()` from a library.** Xlib's default handlers print `XIO: fatal IO error` or `X Error of
  failed request` and call `exit(1)`; libdbus calls `_exit(1)` on a lost bus with its exit-on-
  disconnect set. An `on_exit` handler (glibc; `atexit` elsewhere) and an `at_quick_exit` one,
  set at `ico_diag_init`, stay quiet once the game has said the end is its own
  (`ico_diag_exit_known`: the game's `Exit`, the host loop's two ends, the first start cancelled,
  a fatal box, `main` returning); else they log the status and the calls that led there, and mark
  `last-run.txt`'s end with the first frame outside the C library:

  ```
  X connection to :97 broken (explicit kill or server shutdown).
  ico_pc: exit: exit() from the game or the C library
  ico_pc: the process is ending through exit(1) outside the game's own ends (a library's or the system's call; its words, if it wrote any, are the lines above); called from: libc.so.6+0x42138 (build ID ...) <- libc.so.6+0x422fa (build ID ...) <- libX11.so.6+0x48554 (_XDefaultIOError) <- libX11.so.6+0x48863 (_XIOError) <- libX11.so.6+0x46738 (_XReply) <- libX11.so.6+0x3b945 (XQueryExtension) <- ...
  ```

  A library SDL loads after the start (libX11, libwayland-client, a Vulkan driver) is named by the
  dynamic loader (`dladdr`) where the crash handler's table, made at the start, does not have it.

  After the line, on glibc, the handler ends the process with `_exit` and the same status: the
  game's own exit steps ran before it (they are set after it, and the last set runs first), and
  the rest of `exit()` is the libraries' destructors, where one can wait for a lock its own caller still holds. The
  harness's driver that calls `exit(1)` inside `vkEnumerateInstanceExtensionProperties` (from
  SDL's `X11_Vulkan_LoadLibrary`) left the process blocked in the Vulkan loader's destructor
  (`pthread_mutex_lock` under `exit` in the debugger's stack) with no window until SIGKILL.
  `_exit` itself runs no handler; the next start's lines below still name where it was.
- **A start that hangs.** On Linux the heartbeat thread now starts with the log
  (`main_host.c`, after `ico_diag_set_fatal_ui`), not after the window opened, so a start stuck in
  the display's connection keeps writing `last-run.txt`. The watchdog's own limits start with the
  game, after the window, so the display's start has a limit of its own, the watchdog's start
  limit (`watchdog=` in `ico-pc.ini`, 30 s by default; 0 is off): a thread
  (`start_guard_host.c`, `display_limit_main`) waits on SDL's video start and, when it has not
  returned by then, logs `window: start: the display's start has not returned for 30 s (SDL's x11
  video driver first: the window system does not answer); the run ends here, ...`, marks
  `last-run.txt`'s end and ends the process (a box would need the display that does not answer).
  With no window, the log and the Terminal are the only places to say what is known: a second log
  line and two lines on the Terminal the game was started from (`ico_host_console_text`) give
  it (`start_guard_window_step`, `start_guard_limit_words`). On ChromeOS's Linux environment
  they say that ChromeOS's window service for Linux apps is not answering, that this is known
  to happen after Chrome was restarted while Linux was running (for example by the Restart
  button on chrome://flags), and that it comes back when the Chromebook is turned off and on
  again; the sources are with the diagnostic program's same cause
  ([DIAGNOSE.md](DIAGNOSE.md#the-summarys-rules)). Elsewhere: `The window
  system of this session does not answer, so no window can open. Try logging out and in again,
  or restart the computer, then start the game again.` Nothing to do inside Linux is named on
  ChromeOS (no menu of the Terminal's icon, no line to type), and the game restarts nothing. On
  ChromeOS this limit is the second line of defence: the window service is asked first, with a
  limit of seconds ([below](#chromeoss-window-service-asked-before-the-display-opens)). The
  case is issue 243's diagnostic report (a Chromebook's Linux up for 40 hours whose X11 socket
  refused and whose Wayland compositor took a connection and never answered).
  In the harness a SIGTERM did not end such a start either (it was still running 60 s later), so
  without the limit only SIGKILL ended it.

The next start then says what it found (`start_guard_begin`, before the video start):

```
ico_pc: the previous run (pid 5219) is still running, 41 s after its start, at starting: window: start: opening the display with SDL's x11 video driver first (the order: x11,wayland): it did not end, it is stuck there; its threads (name, state, kernel wait): ico_pc S do_poll, ico-heartbeat S hrtimer_nanosleep
ico_pc: the previous run's last lines in its log (ico-pc-previous.log): X Error of failed request: BadWindow | ico_pc: the process is ending through exit(1) ...
ico_pc: the previous start ended while opening the display with X11 (1 in a row; start-ends.txt)
```

The still-running check reads `/proc/<pid>/stat` (not a zombie, started within 3 s of
`last-run.txt`'s start time by the boot time in `/proc/stat`) and `/proc/<pid>/exe` (this same
program), so a reused pid is not taken for it. Before the video start one line names the
session the display depends on (`start_guard_session_line`):

```
window: session: DISPLAY :0, its socket answers (its abstract name); WAYLAND_DISPLAY wayland-0, its socket answers; XDG_RUNTIME_DIR set, a folder; XDG_SESSION_TYPE wayland; DBUS_SESSION_BUS_ADDRESS set, its socket answers; SDL_VIDEODRIVER not set; SDL_VIDEO_DRIVER not set; Linux up for 812 s (boot id 7aee07c2)
```

Each socket is opened and closed at once (`answers`, `refuses (Connection refused)`, `is missing`; X11's abstract name first, as Xlib tries it);
the values printed are the display names, not paths. "Linux up for" is `/proc/uptime`: on issue
243's Chromebook `last-run.txt`'s boot id (the first 8 hex digits of
`/proc/sys/kernel/random/boot_id`) was the same in every run across the player's ChromeOS
restarts, so the time since Linux started says whether the virtual machine started again.
SDL's D-Bus start is not an exit path: SDL connects with `dbus_bus_get_private` and turns
exit-on-disconnect off at once (`SDL_dbus.c` `SDL_DBus_Init`), and libdbus registers on the bus
before it turns it on (`dbus-bus.c` `internal_bus_get`), so a bus lost during that call fails the
call. Tests: `end_watch`, `start_guard` ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

### Starts that end before their first picture

`port/platform/start_guard.h` (the rule, pure, in `ico_platform`) and `start_guard_host.c` (the
window build). Linux only: issue 243 and every proof are Linux's. On Windows, macOS and Android
`start_guard_window_begin` returns the Graphics API it was given and nothing reads or writes
`start-ends.txt` (the Windows object of `start_guard_host.c` has no reference to the rule's
functions); Windows keeps its crash relaunch and retry ladder (`startup_retry.h`) as it was, and
macOS has the end lines above only.

A start counts as ended in the display when `last-run.txt`'s phase is the step
`window: start: opening the display with SDL's <driver> video driver first` and its end is none, a
crash or a signal or exit (above), or the run is still stuck there; in the renderer when the step
is `creating the <api> window` or `starting the renderer on <api>` and the run has ended. A start
that reached a later phase, or that the player closed, counts as passed. Never counted, and the
counts left as they were:

- an end by SIGTERM, SIGINT, SIGHUP or SIGQUIT (the terminal closed, Ctrl+C, a logout while the
  game starts): `ico_pc: the previous start was ended from outside while it started (ended by
  SIGTERM ...): not counted as a start that ended by itself`;
- a previous run that is still running while its window or renderer is made: a first start on a
  computer that draws with its processor takes a minute or more there, and a second launch
  during it is no failed start. The line says `it may still be starting (a first start's shaders
  can take a minute or more), so it is not counted as a start that ended`. Still running inside
  the display's start-up does count (nothing legitimate takes seconds there);
- the watchdog's end, a GPU hang's, a device loss (they have their own rules), whatever signal
  follows them (the first end stands, above).

A window the player closes while the start-up screen runs is a clean end: the close is latched
and taken by the first pump after the start (`window_host.c` `s_quitLatched`), the run ends
through its own steps and `ico_window_close` writes `clean`. The counts are kept in
`logs/start-ends.txt` (not a setting; deleting it forgets them):

```
# ico-pc: starts that ended before their first picture (port/platform/start_guard.h); delete this file to forget them
display x11 2
renderer vulkan 2
display_worked wayland
renderer_avoid vulkan
version <the running build's version text, its commit included>
```

- **The display.** After one end in the display, the next start tests both video drivers, each in
  a process of its own (`/proc/self/exe` run again with `ICO_DISPLAY_PROBE=<driver>` in its
  environment, the way `ICO_STARTUP_RETRY` restarts the game; the child opens SDL's video with
  that driver alone and a hidden 64x64 window, prints `ico display probe: ok <driver>` and ends;
  8 s at most, then it is ended): `window: display test in a separate process with SDL's x11
  video driver: failed, ended by SIGPIPE; its last words: ... (0.21 s)`. When the driver that
  ended failed and the other opened, the other goes first. After two ends in a row with one
  driver, the other goes first whatever the tests said. The one that then reaches the first
  picture is kept first (`display_worked`) until it ends two starts itself:
  `window: video: this start: Wayland first (X11 ended the last 2 starts in a row while opening
  the display)`.
- **The Graphics API.** After two ends in a row in one API's window or renderer, the start takes
  the next API this build has, in the order Vulkan, OpenGL, OpenGL ES, and keeps doing so
  (`renderer_avoid`) until the player applies an API in **Options > Graphics**
  (`start_guard_forget_renderer`) or the game's version changes: the file's `version` line holds
  the version that wrote it (`ico_diag_version`'s text, the commit included), and a start of
  another version, or one that finds no such line, forgets the passed-over API and the API's
  count (`start_guard_version`), since a new build may have what ended the starts fixed:
  `window: Graphics API: Vulkan was passed over after two starts in a row ended on it with
  <the file's version>; this is another version of the game (<the running one>), so it is tried again
  (start-ends.txt)`. The start that makes the switch shows a note for 12 s
  (`UI_STR_START_GUARD_TITLE`, `_BODY`: `Vulkan did not start the last two times, so this start
  uses OpenGL. You can change it in the Options.`) and logs `window: the note shown: ...`; the
  starts after it show no note (its sentence would be false by then) and every one logs
  `window: Graphics API: Vulkan ended two starts in a row before while the window or the renderer
  was being made; this start uses OpenGL (until a Graphics API is applied in Options >
  Graphics)` (`the last two starts` on the first). The configured API stays the key: when the
  API switched to ends starts in its turn, the rule does not move on by itself, and the player
  applies an API in the Options or deletes `start-ends.txt`. A driver crash the game sees goes
  through the start-up retry (`startup_retry.h`), as before; this rule is for the ends it cannot
  see.
- The first picture (`ico_diag_present_enter`) clears both counts.

### ChromeOS's window service asked before the display opens

On ChromeOS's Linux environment (`ico_gpu_access_cros`) and with no video driver asked for by
name, the game asks the window service itself before SDL's video start
(`start_guard_host.c`, `window_service_check`; the parts in `port/platform/win_bridge.h`, libc
only). SDL's Wayland and X11 drivers wait without a limit on a socket that takes a connection
and never answers, which is how issue 243's start ran into the 30 s limit above.

What ChromeOS's source says of the path (read, not tried on a Chromebook):

- A Linux window reaches the screen through sommelier inside Linux, the virtual machine's
  Wayland device and one Wayland socket per virtual machine. That socket is made once, when the
  virtual machine starts: concierge binds it and hands it to Chrome
  (https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/concierge/vm_wl_interface.cc),
  and Chrome keeps the server for it in memory
  (https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ash/guest_os/public/guest_os_wayland_server.cc).
- The Restart button on chrome://flags restarts Chrome inside the user's session
  (https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ui/webui/flags/flags_ui_handler.cc),
  and concierge stops only with the ui job
  (https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/init/vm_concierge.conf),
  so Linux keeps running with a socket whose server is gone. Concierge keeps its copy of the
  socket, so connections are still taken and never answered.
- Nothing inside Linux can make a new socket on ChromeOS's side. Only a new start of the
  virtual machine does.

The check, in order, each step with a limit:

1. The session's Wayland socket (`WAYLAND_DISPLAY`, `wayland-0` when unset) is asked for its
   globals over a plain socket (`win_bridge_probe_wayland`: `wl_display.get_registry` and
   `sync`, any answer of 8 bytes counts), 4 s at most (`WIN_BRIDGE_PROBE_MS`). When it answers,
   one line is logged, `window: bridge: ChromeOS's window service answers (WAYLAND_DISPLAY
   wayland-0, asked for its globals: N s)`, and the start goes on as before.
2. Otherwise the X display's socket is asked for its connection setup
   (`win_bridge_probe_x`, the 12-byte request with no authorisation, 2 s at most,
   `WIN_BRIDGE_NEXT_MS`; any answer of 8 bytes counts, a refusal included: it shows a server that answers). A socket that only takes the
   connection is not enough: Xwayland makes its socket before it has the bridge's answer. When
   X answers, SDL is started with X11 alone.
3. Otherwise, when `/usr/bin/sommelier` is there, the game starts a bridge of its own
   (`win_bridge_start`): `sommelier --parent --socket=ico-pc-wl-<pid> --stable-scaling
   --enable-linux-dmabuf`, the arguments of ChromeOS's own unit
   (https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-sommelier/sommelier@.service),
   as a child with the player's rights, on a socket of its own in `XDG_RUNTIME_DIR`. It waits
   up to 3 s for the socket (`WIN_BRIDGE_START_MS`) and asks it as in step 1, 2 s at most. When it answers,
   `WAYLAND_DISPLAY` names it for this run and SDL is started with Wayland alone. The child
   gets the kernel's parent-death signal, is ended and collected at every exit
   (`win_bridge_stop`, also by `atexit`), and its socket and lock files are removed; files left
   by a run that was killed are removed at the next start (`win_bridge_sweep`, names whose
   process is gone). ChromeOS's own bridge services and other apps' windows are not touched,
   and nothing is restarted.
4. When nothing above answered, and ChromeOS gave the game's own bridge no answer either
   (silence, or its connection closed) or the Wayland socket took the connection and stayed
   silent, no window can open and the run ends there: the Terminal gets what was found, the
   log's place and `WIN_BRIDGE_KNOWN`'s words (`win_bridge_fail_words`), `last-run.txt`'s end
   is `ended by the window service's check: it does not answer` (`WIN_BRIDGE_END_WORDS`),
   which the start rule never counts (`start_guard_classify`), and the process exits with
   status 1. With all three probes at their limits that is 8 s after the check began. In the
   remaining cases (no sommelier, or it could not be started, with a socket that is missing or
   refuses) the start goes on to SDL, whose drivers fail at once there, with the lines above.

Every step is in the log's `window: bridge:` lines with its time. Nothing is asked of the
player inside Linux, no privileges are asked for, and there is no setting for it.

Shown in a replica, not on ChromeOS (a Debian guest with systemd, sommelier 0.20 built from
ChromeOS's source and started by ChromeOS's own unit files, a headless Weston in Chrome's
place reached over a plain socket in place of the virtual machine's Wayland device):

- Chrome's place ended while a copy of its listening socket was kept, as concierge keeps one:
  the Wayland socket takes a connection and gives no answer, the X socket likewise, an
  SDL window on either waits without end, a new bridge instance gets no answer either, and
  `systemctl --user restart` of the two services did not return in 30 s and changed nothing.
  This is the reporter's Wayland fact, and it is why the game restarts nothing.
- Chrome's place alive and Linux's bridge services stopped, or the bridge's process held: the
  game's own bridge answers in 0.02 s and an SDL window shows its pictures through it; after
  the end no process and no file is left, and after a kill of the game the bridge's process is
  gone and its two files are removed by the next start.

Not shown anywhere: the game's own bridge over a real virtual machine's Wayland device, and
the probe's limits on a slow Chromebook.

### The AppImage's files at the exit

A Steam Deck player's runs ended `CRASH: SIGBUS` at every exit, after the saves were written: an
instruction fetch from a page of the AppImage's own `libSDL3.so.0` that had never run (its offset
matches `SDL_CancelClipboardData`, which `SDL_VideoQuit` calls), inside `SDL_Quit` at the end of
`ico_window_close`, in the atexit chain. Most likely (inference) the AppImage's mount was ended
from outside while the game was closing (Steam's Exit game signalling the game's processes, the
mount's helper among them): then any page of the program or libSDL3 not read yet cannot be read
any more (`port/platform/exit_bus.h`, `exit_bus.c`). The runtime the port ships ends its mount
lazily (libfuse's `fusermount -u -q -z`, `umount -l`), and after a lazy detach the kernel prints a
mapped file's path relative to the detached mount, without APPDIR in front: so the AppImage's
mappings are known by their address ranges, noted at the start while the mount is alive. Linux
outside Android only; on every other system the calls are no-ops and the crash handler is as
before.

At the start (`ico_exit_bus_start`, right after the diagnostics are up), only inside an AppImage
the port trusts for this: `ico_appimage_file`'s checks (APPIMAGE and APPDIR set, the program under
APPDIR), and APPIMAGE carries the AppImage's mark (`AI` 2 at byte 8 of its ELF header), and APPDIR
is on a FUSE file system and is its mount's root (`ico_exit_bus_trusted`). APPIMAGE and APPDIR set
by hand outside an AppImage are refused, and so is an extracted AppImage (no mount to end). Every
readable file mapping under APPDIR (the program's and libSDL3's code, read-only data and data) goes
into a table of at most 64 address ranges, filled before the game runs and only read after:

```
ico_pc: start: the AppImage's files noted for the exit: 8 mappings, 34.2 MB (the program and its libraries under /tmp/.mount_ico-pcAbCd); they are read in on a helper thread once the window is up
```

(`; <n> more past the table's 64 not noted` inside the brackets when the table is full), or
`ico_pc: start: the AppImage's files not noted for the exit: <why>` (`APPIMAGE is not an AppImage
file (no "AI" 2 mark at byte 8)`, `APPDIR is not on a FUSE mount (an extracted AppImage: no mount
to end)`, `APPDIR is not the root of its mount`, or `ico_appimage_file`'s words); no line outside
an AppImage. A mapping made later (a library loaded after the start) is not in the table, so a
fault there stays a crash.

When the window is up (`ico_exit_bus_populate_begin`), a detached helper thread makes the table's
ranges resident with `madvise(MADV_POPULATE_READ)` (Linux 5.14), on an older kernel
`MADV_WILLNEED` (read ahead into the page cache); neither can fault. Its line when it ends:

```
ico_pc: the AppImage's program files made resident on a helper thread after the window opened: 8 mappings, 34.2 MB in 41.3 ms (MADV_POPULATE_READ), so closing the game does not need to read them from the AppImage again
```

with `; <n> of them not (error <errno>)` before the `, so` when a call failed. Nothing waits for
it and the exit does not depend on it. It is not a guarantee: clean file pages can be reclaimed
under memory pressure (`mlock` would hold them but meets `RLIMIT_MEMLOCK`); the pages count in the
process's resident memory the later lines report.

Which quit ended the run is logged once, where the window's pump latches it
(`ico_exit_quit_latch`), before any end-of-run step, in the words of what was seen:

```
ico_pc: exit: the quit came from <words>
```

`<words>`: `the window's close (its close button, or the desktop or Steam closing the window)`,
`the title's Quit to desktop` (noted by the window's wrapper of the row's quit handler), `a signal:
SIGTERM from process <pid> (<its name from /proc/<pid>/comm>)` (or `SIGINT`; `(its name not
readable)`, `(no sender named)`), `a close or quit while a progress screen was up`, `the graphics
device lost`, and for SDL's quit event with none of those before it `SDL's quit event, with no
window close, no Quit to desktop and no SIGINT or SIGTERM noted before it` or, when the signals
were not both watched then, `SDL's quit event, with no window close and no Quit to desktop noted
before it (SIGINT and SIGTERM were not watched then, so either may have sent it)`. SDL turns SIGINT
and SIGTERM into its quit event (`SDL_quit.c`, only where the handlers were the defaults); from the
end of the window's start to `ico_window_close` (`ico_exit_quit_watch_signals`,
`ico_exit_quit_unwatch_signals`) a handler in front of SDL's notes the signal and its sender, puts
SDL's own handler back and calls it, so SDL's handling and `SDL_Quit`'s restoring of the defaults
are as they were.

The end: in the crash handler, a SIGBUS with `si_code` `BUS_ADRERR`, after the quit was latched,
while last-run's end is exactly `clean` (which `ico_window_close` writes after the end-of-run
steps registered after the window: the save states, the achievements, the audio and the packs; the
graphics pipeline cache is written after it, in `rd_shutdown`), at an address in the table, is one
line in the log (written with `write`, then `fsync`), last-run's end `closed, but ...` (above), no
crash report, exit status 0:

```
ico_pc: the end: the AppImage's files could not be read while the game was closing (most likely its mount was ended from outside; at libSDL3.so.0+0x1b02c0, address 0x7fbaa7bb02c0; the quit: a signal: SIGTERM from process 4242 (steam)); the saves, save states, achievements and settings were written before it, the graphics pipeline cache's update may be missing: not a crash, no crash report
```

Everything there is async-signal-safe: the table lookup and the line built by hand, then `write`,
`pwrite`, `fsync`; no system call reads anything. The first thread to take this end owns it: a
fault on another thread meanwhile (of the same kind or any other) waits, at most 10 s, for it to
end the run, so the end is the same however many threads fault; a crash whose report began first
ends as a second fault always did. Any other SIGBUS, one before the quit or before the clean end
(or after `clean, after: <words>`), one outside the table, and every other signal stay a crash
exactly as before. Not written then (registered before the window's close, so after it): the
summary (the trace file's close and the `ico_pc: exit: <reason>` and tick count lines, as in a
crash), the pad recording's close (its unwritten tail; a diagnostic file), the disc reader's stop
(read only), the relaunch after a device loss or a restart asked for (the crash did not run it
either) and the C library's stdio flush (stdout and stderr are unbuffered on Linux); the pipeline
cache's update when the fault came before it (the next start then prepares those pipelines
again). None of them holds the player's data. Test: `exit_bus`.

### The symbol lines

A crash or watchdog report names, after its raw lines, every offset in the program it printed (the
faulting address, the stack's return-address candidates, the thread table's `fn <module>+0x...`
and each last kernel call's caller), in the order printed, from the symbol file shipped with the
program:

```
ico_pc: symbols from ico_pc_x64.map (each offset above in ico_pc_x64.exe, in order):
ico_pc:   +0x1b35e4 _CopyVector+0x4 (vu0.c.obj)
ico_pc:   +0x9add a static function in diag_test.c.o, +0x11d into its code
```

The file is the link map beside the program (GNU ld's form, which llvm-mingw's lld also writes for
the Windows program; lld's own ELF form, with its VMA, LMA, Size and Align columns and local
functions named too, for the `linux-x64-clang` preset), its name the program's with `.exe` replaced
by `.map` (`x64/ico_pc_x64.map` on Windows, `ico_pc.map` on Linux; both packages ship it), opened
at `ico_diag_init` and read only when a report is written; on Android it is the APK's
`assets/libmain.syms.gz`, `llvm-nm -n` of the unstripped `libmain.so` gzip-compressed and stored
by `tools/package_android.sh`, whose range of the APK file the window opens at start with
`AAsset_openFileDescriptor64` (`port/platform/android/host_android.c`
(`ico_android_open_symbols`); `ico_diag_set_symbols_fd`). macOS and iOS ship no map in the bundle:
their reports say so and keep the raw offsets (`port/platform/diag_host.c` (`sym_open_default`,
`report_symbols`)).

The parser (`port/platform/symmap.c`) streams the file twice through static buffers, a line at a
time (lines cut at 4096 bytes): the first pass finds the anchor `ico_diag_init`, whose map address
minus its offset in the running module places the map against the program (a PE map's image base,
a PIE's zero and a shared library's table read alike); the second compares every offset (64 at
most) with every symbol line and input section line of the code's output sections (`.text`,
`.init`, `.fini`, `.plt`). A map names global functions only: a symbol counts only inside its own
object's input section, and an offset in an object with no global function before it is printed as
the object and the offset into its code (`a static function in rd_blur.c.o, +0x1c0 into its
code`); a `.text.<name>` section (`-ffunction-sections`) names its function; an nm table's `t`
lines name static functions too. The map is checked against this build: `ico_diag_log` must come
out at `+0x0`, else one line says the map is not this build's and the offsets stay as they are.
Nothing is allocated, so it runs inside the signal handler of a crash; the symbol lines come after
the raw ones, so a parser that fails loses nothing; a 3 MB map is a few milliseconds
(`port/platform/symmap.h`).

### The report file

On a crash, a watchdog stop, a lost graphics device and graphics that could not start, the port
writes one zip, `logs/report-<date>-<time>.zip` (a second in the same second
`report-<date>-<time>-2.zip`), the one file a player attaches; the boxes of those ends say "attach
the newest file in logs that starts with report-" and name it (`port/platform/diag_host.c`
(`report_file`, `report_box`, `fatal_text`); `port/platform/window_host.c` (`device_lost_quit`);
`port/platform/main_host.c` (`open_window`)). It holds:

| entry | what |
| --- | --- |
| `report.txt` | what ended the run and when, the `VERSION.txt` lines (beside the program or one folder up, then on Linux `../share/doc/ico-pc/` from the running program's own folder, where the AppImage keeps it; Android's from the app's assets; `port/platform/report.c` (`ico_report_set_paths`)), `achievements.toml`'s `stages` line (not the file), the disc played (`disc: SCPS-11003 (the Japanese disc)`, `ico_diag_set_disc`), the [summary line](#the-summary-line), where the skin check runs its counts this run (`the skin check: <n> checks, <b> box checks drawn, ...`, issue 217, as `last-run.txt`'s pipelines field), the process's and the device's memory when the report is written (`memory: memory 191 MB (most 197 MB); device 320 MB available of 7632 MB`, `IcoReportInputs.memory`, `ico_diag_memory_text`; `(unknown on this system)` without `/proc`), the log's latest device, robust access, blend, VU index, fog, shader and window lines, the last 20 `ico_pc:`, `window:` and `rd:` lines before the report, the report block itself (the crash or watchdog report with its symbol lines), and the window's own part (`IcoReportInputs.extra`, `ico_diag_set_report_extra`: SDL's own log, the last 64 lines) |
| `ico-pc.log` | the log so far |
| `ico-pc-previous.log` | the run before's |
| `startup-activity.txt` | when there is one |
| `last-run.txt`, `last-run-previous.txt` | where this run is and where the run before was, when there are ([the last-run file](#the-last-run-file)) |
| `vu-zero-mark.txt`, `ahead-mark.txt`, `nodiscard-mark.txt` | issue 179's attempts' marks on the install, each when there is one (an rc build's Share a bug report sends them too, `share_report.c`) |
| `scene-ledger.txt` | what the last stages held and left out of their pictures, when there is one ([SCENE_LEDGER.md](SCENE_LEDGER.md)) |
| `game-journal.txt` | the gameplay values in effect and the game journal's last 160 lines ([GAME_JOURNAL.md](GAME_JOURNAL.md#the-report)) |
| `pictures.txt` | every picture of the last minutes (its hand-over, the pictures on the GPU then, its queued, CPU and GPU times, triangles, draws, present interval) and each picture a pacing rule held or left out, by rule; also beside the log in every capture zip ([the per-picture table](REPORT_READING.md#the-per-picture-table)) |
| `capsule/manifest.txt`, `capsule/inputs.txt`, `capsule/status.txt`, `capsule/anchor.ics` | the replay capsule: the newest anchor's manifest, the pad inputs since it, its status, and its state when a report in that session wrote it and the zip stays within 24 MB ([REPLAY_CAPSULE.md](REPLAY_CAPSULE.md#the-report)) |
| `exit-info.txt`, `exit-trace-<ms>.txt` or `.pb` | how the run before ended and Android's exit records read at this start; the newest trace Android kept with a record ([how the previous run ended](#how-the-previous-run-ended)) |
| `system-log-previous.txt` | Android: the run before's own system log lines, read at this start when it did not end cleanly ([CRASH_LOGS.md](CRASH_LOGS.md#the-apps-own-system-log-lines-android)) |
| `config.toml`, `ico-pc.ini` | the settings |
| `loss-<stamp>.zip` | this run's [loss dump](RENDER.md#the-loss-dump), else the one the previous run left, deflated |
| `slow-<stamp>.zip` | this run's [slow-scene dumps](ANDROID_DIAGNOSTICS.md#issue-179s-lines-what-each-decides), up to three (the newest three are kept), each stored as it is |

`port/platform/report.c` writes it without allocation: raw file calls (`open`/`read`/`write`/`lseek`,
the wide Win32 calls through a static buffer), a zip writer of its own (UTF-8 names, the sizes
patched into each local header) and miniz's `tdefl` deflating into a static compressor; the local
time from an offset noted at start, so no time zone lookup runs in a signal handler. The loss
dump's writer (`dump_zip.c`) is not used: miniz's zip writer allocates, which a crash inside
`malloc` would deadlock. `ico_report_prune` keeps the newest five: it sorts the `report-YYYYMMDD-HHMMSS[-k].zip` names
explicitly by stamp, then by `k` (the plain name is `k = 0`, so a same-second `-1` is newer; the
folder's order and byte order are not age), and removes the oldest. It lists the folder and so runs
only on the normal paths (at start, after a lost device's or a failed start's report)
(`port/platform/report.h`). The line `ico_pc: report: report-<stamp>.zip (N.N MB) in the logs folder (...)`
names it and its size.

The first read of a report is `tools/report_read.py` over the zip as attached: the run's identity
against the issue form, how each run ended and the tables of time against load
([REPORT_READING.md](REPORT_READING.md)).

### The dumps folder's path on the screen

Where the game speaks of the dumps folder it shows the folder's full path (issue 258: a Chromebook
player did not find it), on every platform the same way (`port/ui/settings_dumps.c`). The window
host resolves it once (`port/platform/window_pictures.c` (`dumps_folder_tell`), after
`ico_gpu_access_start`), logs `window: the dumps folder, as the menu and F12's notice name it: ...`
and gives it to `ui_settings_set_dumps_folder`; the folder itself is neither made nor moved there.
Three texts carry it through their one `%s`, on lines of its own, broken after a separator (or
inside a name wider than the line): the row's note, the popup after its press, and the notice after
F12's save (`ui_settings_dumps_saved`: `UI_STR_REPORT_PICTURE_SAVED` and its body, held
`UI_DUMPS_SAVED_SECONDS`, 8 s, not queued twice). The notice waits until F12's files are written, its
`-present.png` too (`photo_pump`), so it is not in that picture; an F12 pressed while it is still up has it in
the `-present.png`, not in the frame's own `.png` or the zip. Main's rows fill the window, so the
note has the room from the window's end to the screen's: it is set at the notes' 19 when it fits
there and smaller, down to 14, when not (three lines come out at 15 to 18, by the disc's page font). A text too long for its
buffer (256 bytes for a row, `UI_POPUP_TEXT` for a popup) leaves out the ChromeOS sentence first,
then shows the path's end after three dots.

On ChromeOS's Linux environment, when a folder of the path starts with a dot
(`port/platform/gpu_access_linux.c` (`ico_gpu_access_files_hidden`)), `UI_STR_REPORT_PICTURE_HIDDEN`
follows the path: the Files app shows the folder after Ctrl + . (the sources are in
`settings_dumps.h`: Google's shortcut list, and ChromeOS's own code, whose filter is every name that
starts with a dot, on any volume). Not tried on a Chromebook.

### The summary line

Once a start, after the device line, the self-tests and the window line, the window logs one line
with what a report usually asks:

```
ico_pc: summary: version vX.Y.Z (commit 1a2b3c4d); Windows x64; GPU NVIDIA GeForce GTX 1060 (device 10de:1c03; driver NVIDIA 566.36, version 566.36.0.0); Vulkan; Enhanced preset, resolution ..., aspect ..., framerate ...; window mode ...; blend fixed-function (self-test: fixed-function ok 1); profile immediate-mode GPU (NVIDIA, Vulkan): fog local on, DATE stencil, depth stores planned, blur fold on, glow fold on, local read yes, uint views work and scene, alpha plan on, fx plan on, fx local on, VU planes whole scales only, shadow count one draw, shadow edges: bilinear, desktop local read kept (probe 0.412 vs 0.530 ms); index values dense (marks in the stream); fog local (self-test: ...); VU shaders one set; VU pre-pass on (self-test: ok; record stores); pipelines the start-up set; index values up to 4294967295; robust access off (the default; gpu_robust = true turns it on); controller Xbox Series X Controller (type xboxone, wired, light none, triggers axis/axis, trigger rumble no) (DirectInput scan on); disc SCES-50760 (the European disc); user profile
```

(`port/platform/window_host.c` (`log_summary`); `port/render/rd_core.c` (`rd_summary_text`, from
the self-tests' results); `port/render/rd_profile.c` (`rd__profile_text`); `port/rhi/rhi.h`
(`RhiLimits.driverText`, `robustText`)). The blend is the self-test's
([RENDER.md](RENDER.md#destination-reads-and-blend-paths)): `fixed-function` by default, an exact
mode with `; kept by [dev] blend` where the player opted in; the profile is the device class and
its flags as in force, `([dev])` after one a `[dev]` key set, `(self-test)` after one a self-test
turned off and `(probe)` after one the desktop's local-read probe turned off, and on desktop Vulkan
with local read the probe's verdict last ([RENDER.md](RENDER.md#the-device-profile),
[WORK_BUFFERS.md](WORK_BUFFERS.md#the-desktops-local-read-and-its-probe)). The controller
is what SDL has connected then, each with what it can do as its `input: gamepad slot` line says
(the pads are opened just before the line; [INPUT.md](INPUT.md#what-each-controller-can-do))
("none yet" when the pad arrives later; its own `input: gamepad slot` line follows), on Windows with whether SDL's DirectInput scan is on (`[dev] joystick_directinput`).
The controllers take at most 448 bytes and never more than the room the other fields leave in the
line (with the disc's name still to come where it is not known yet), so the fields after them
(disc, portable or user profile, the audio clock, the drives) are never cut for them; each pad's
text is there whole or not at all, and the ones that do not fit are counted, for example
`controller DualSense Wireless Controller (...), Xbox Series X Controller (...) (and 2 more: their
input: gamepad slot lines)`, or `4 controllers (their input: gamepad slot lines)` when none fits
(`port/input/pad_caps.c` (`ico_pad_caps_join`, `ico_pad_caps_summary_room`)); every pad's whole
text is in its own `input: gamepad slot` line;
the VU shaders are `one set, fallback plain (<reason>)` on a device whose fallback takes the
plain program entries (`(Adreno 740, issue 107)` for the device table's row,
`RhiLimits.vuFallbackPlain`; `(Turnip driver, issue 163)` under Turnip; [RENDER.md](PIPELINES.md#the-fallback-entries)), and the pipelines `the careful start-up set`
under the careful policy, `the careful start-up set, stopped at its budget (the rest on first use)`
when its budget stopped it, and `on first use (no start-up set)` where the set is skipped
(`port/render/rd_core.c` (`rd_summary_text`); [RENDER.md](PIPELINES.md#the-start-up-set)); the disc is the one `select_disc` named (`ico_diag_set_disc`); on
Android the disc is identified after the window opens, so the line first says `disc not mounted
yet` and is logged again with the disc in its place once it is known, which the report file's copy
keeps.


`ico_diag_set_summary` flushes the C library's held lines first, so on Windows the line follows the
device and window lines in the file, and keeps the text for the report file. The line is longer
than a log line: up to 2048 bytes with its end (`ICO_DIAG_SUMMARY_MAX_BYTES`, `diag_host.h`), written whole to the file and the report
file (whose log reader takes lines of 2080 bytes, `port/platform/report.c` (`LINE_BYTES`)) and on
Android to logcat in pieces of 1023 bytes (`port/platform/diag_host.c` (`summary_log`,
`raw_write`)). The 10 s block's
`window: memory:` line has the graphics memory in use and its peak where the backend counts it
(Vulkan), the process's, and at its end the RHI's pipeline pool on both backends: `; pipelines
<live> alive (most <peak> of the pool's <size>), <f> creations failed (<p> for a full pool)`
(`RhiStats` `pipelinesLive`, `pipelinesPeak`, `pipelinePoolSize`, `pipelineFailures` and
`pipelinePoolFull`; [RHI.md](RHI.md#the-pipeline-pool)), so a log shows a pool that ran out
(`port/platform/window_host.c` (`perf_log`)).

A Vulkan picture with every other column black and bright dots on a Radeon RX 7000 card with Mesa
25 RADV (issues 146 and 154: the driver read a leftover dual-source blend equation on draws without
blending, [RHI.md](RHI.md#dynamic-state)) does not show in the summary or in an F12 dump, which is
saved before the card draws it; the backend now sends the equation on every change, and a driver
that still drops those columns fails the blend self-test at its after cell (`rd: blend: self-test:
fixed-function fail <n> at after cell, odd column (texel <x>,<y>): ...`) and takes the two-pass
blend, which the summary then shows as `fixed-function fail <n> -> two-pass ok <m>`
([RENDER.md](RENDER.md#destination-reads-and-blend-paths)).

### Rate-limited lines

Every line that may repeat (a per-frame or per-event condition) goes through one helper,
`ico_log_limited(key, fmt, ...)` (`port/platform/diag_host.h`): the first 8 of a key are written,
then every 100th, the 8th saying `(8 of these so far; from here every 100th is written)` and a later
one `(number N of these)`; `ico_log_limited_n(key, first, every, fmt, ...)` gives a key its own
bounds (SDL's error lines: 64 and 1000), its line saying them the same way; the hot path is one atomic increment and a compare, the arguments
evaluated and the line formatted only when it is written. At the end of a run, normal or fatal, one
line counts every key: `ico_pc: limited lines (key, count, written): rd: interp snap 412 (11
written); ...` (`port/platform/main_host.c` (`summary`, `fatal_summary`)).

## The evenness line

When the motion does not look as smooth as the presented rate says, read the 10 s line the window
prints after the CPU phases' line (`port/render/rd_even.c`, `rd_even.h`; `port/platform/window_host.c`
(`perf_log`)):

```
window: evenness in 10 s: P pictures; the GPU's ends apart (E with both ends exact, B with a bound at one, U without a GPU end) by refreshes of R ms: under half a refresh N0, 1 refresh N1, 2 refreshes N2, 3 refreshes N3, 4 or more N4; the content's step over them in ticks (mean, deviation): under half a refresh M0 (D0), 1 refresh M1 (D1), 2 refreshes M2 (D2), 3 refreshes M3 (D3), 4 or more M4 (D4); every step (S): mean M (deviation D), the largest L, back K times (the most X), C chain restarts; the alpha clamped at 0 Z times (the most A below), at 0.999 T times (the most H above); the present clock: N samples, resets F forward and K back, H held instead of going back within a frame pair (the most X ms); the alpha's sample to the GPU's end over N pictures: 10th A, median B, 90th C ms, the hand-over to it 10th A, median B, 90th C ms (the drain before the hand-over D ms on average over N); re-based to the hand-over: N pictures (the shift 10th A, median B, 90th C ms; H held at the frame's last value), the content's moment to the hand-over 10th A, median B, 90th C ms (at the sample 10th A, median B, 90th C); the content drawn against the hand-overs over P pairs: R repeats (the same moment as the picture before) in U runs, the longest L; the step over the real gap from A to B, outside 0.5-2.0 in N; the GPU's predicted end: P pictures placed by it (O with one a tick, N before its measurements, R restarts), the shift 10th A, median B, 90th C ms (the queue's wait Q ms on average), K at the bound (the last W ms, from the hand-over to the measured end 10th A, 90th B ms), H held to 0.5-2.0 times the hand-overs' gap; predicted against the measured end over M pictures: mean E ms (deviation D)
```

`every step` also says, when some steps are over gaps the line cannot put on the grid (a bound or
no GPU end at one side), `, U of them over gaps not on the grid: mean M (deviation D)`.

- **The pictures** are the presents whose GPU record was collected in the block (each frame slot's
  record, two pictures after it was made). A picture's content is its frame number plus its alpha,
  in ticks (one tick a game frame, 33.4 ms at NTSC's 30 frames a second).
- **The GPU's ends apart.** A picture's GPU end on the CPU's clock is the end of the frame slot's
  fence wait when that wait blocked 0.05 ms or more (exact), its start when it blocked less (a
  bound), and none when the work had finished before the wait (the GPU ahead of the CPU: usual on a
  desktop GPU with time to spare). Only gaps with both ends exact are put on the refresh grid, by
  their quarter-of-a-ms bin's middle over the display's refresh R rounded to a whole number. On a
  120 Hz panel at 60 to 73 pictures a second most gaps are 1 or 2 refreshes; without a refresh
  (the display reports none) the line says `the refresh not known, not put on its grid`. A GPU end
  is not the moment the picture reached the glass: the compositor shows it at a later refresh, so
  the grid here is the GPU's cadence, not the display's.
- **The content's step over them.** The mean step for the gaps of each class. Equal steps over
  1-refresh and 2-refresh gaps mean the 1-refresh pictures move twice as fast as the 2-refresh ones
  on a panel that holds each picture until its next refresh; steps in proportion (the 2-refresh
  mean twice the 1-refresh one) mean the content follows the pictures' own spacing.
- **Every step.** All steps between consecutive presents (any GPU end): the mean, its deviation,
  the largest, and the steps that went back (a later picture showing an earlier moment) with the
  largest. A frame number that went back or moved on by more than 8 restarts the chain (a load, a
  new run) and is not a step.
- **The alpha clamped** at 0 (the present clock still before the newer frame's close: the picture
  shows the frame before exactly, and the content jumps on by the amount at the next one) and at
  0.999 (the clock past the newer frame), with the largest amount in ticks.
- **The present clock** (the timer path only; under the vsync lock the clock is not used and its
  samples are 0): the presents it timed, its resets that moved it forward (or kept it) and those
  that would have moved it back, and the presents where it was held at its last value within a
  frame pair instead of going back, with the largest amount it would have gone back. See
  [DISPLAY.md](DISPLAY.md) "The alpha".
- **The alpha's sample to the GPU's end**: for presents handed over to the render thread with an
  exact GPU end, the time from the drain's start (the alpha is taken just before it) to the GPU's
  end, by the 1 ms bin's middle; the drain is the wait for the picture before, after the alpha and
  before the hand-over (the game thread's `slot waits` split, fresh and further). A wide 10th to
  90th spread is latency that varies picture to picture: content sampled at even times reaches the
  GPU's end at uneven ones. The hand-over to the GPU's end is the same without the drain: a spread
  much narrower than the sample's says the drain is what varies, and that an alpha taken at the
  hand-over would reach the GPU's end at steadier latencies.
- **The steps over gaps not on the grid.** A picture has no GPU end when its frame slot's work had
  finished before the CPU waited for it: the GPU was idle before the next picture, which happens
  after a picture between frames was held (the step rule) or the presents paused. The steps over
  those gaps are the large ones (about twice the classed steps on the owner's phone), and they make
  `every step`'s deviation far larger than the classes'. They are not classed because their gap
  is not measured; read their mean apart from the classed ones.
- **Re-based to the hand-over** (pictures as made only: vsync off, uncapped, the render thread on;
  [DISPLAY.md](DISPLAY.md) "The alpha"): the presents whose alpha was taken at the hand-over less
  the drain's running mean, the shift's spread, the presents held at the frame's last value, and
  the distance from the content's moment to the hand-over: with the re-base, the drain less the
  shift (about the mean drain, a ms or so of spread); `at the sample`, the drain less the present
  clock's lead over the ask, which is the clock's own error against real time (up to 7/16 of a tick
  each way).
- **The content drawn against the hand-overs** (every handed-over present on the timer path): the
  pairs of consecutive presents more than a ms apart, the repeats (a present whose content moved
  under a microsecond: the same moment as the picture before, which the eye sees as a stutter),
  their runs and the longest, and the least and largest ratio of the content's step to the
  hand-overs' interval, with the count outside 0.5 to 2. A ratio of 1 is content following real
  time picture to picture.
  The `alpha clamped` counts are the clock's value's; the `interp:` alpha line counts the alpha
  drawn.
- **The GPU's predicted end** (pictures as made only; the clause is left out when no picture was
  handed over as made in the block; `port/render/rd_pace_gpu.c`, [DISPLAY.md](DISPLAY.md) "The
  alpha"): P the pictures whose moment the GPU queue's model placed (moved by its predicted queue
  wait less the wait's running mean), O those it left at the hand-over because no picture of the
  last 16 was a further one of its frame (one picture a tick), N those before its windows were full
  (the first pictures of a run, after a restart, and every picture on a backend without the slot
  clock: OpenGL, Direct3D 11, timestamps off), R its restarts (a frame number back or on by more
  than 8, hand-overs over a second apart). The shift's spread over P (by the half-ms bin's middle)
  and the queue's mean wait; K the pictures whose shift was held at the bound, W the bound at the
  block's last placed picture and the 10th and 90th of the measured hand-over to end times it came
  from (the larger of 90th less mean and mean less 10th); H the pictures whose step was held to 0.5
  to 2 times the hand-overs' gap. `predicted against the measured end`: for each picture whose end
  was stamped, its end as predicted at its hand-over less the stamped end (negative: the GPU ended
  later than predicted), the mean and the deviation over M, `no exact end` with none; a wide
  deviation or a mean far from 0 says the prediction is off and the shifts with it. `(N
  measurements dropped)` follows when the poster's thread fell 32 records behind. On the owner's
  120 Hz phone in the cage P should be nearly every picture, the shift a few ms each way, and
  `every step`'s deviation well under the .164-.187 the hand-over's moment gave there; at one
  picture a tick O is every picture and nothing else changes. The model is off by default (its
  moment computed and reported, not drawn: [DISPLAY.md](DISPLAY.md) "The alpha"), so P counts the
  pictures it would have placed.

No clock is read for the line: the stamps are the ones the drain, the slot wait and the present
clock already take. The render thread adds about a dozen relaxed atomic additions a picture, the
present clock one to three a present (a compare-and-swap only when a maximum grows), and the window
formats one line every 10 s.

## The on-glass line

Where the display's own times of past presents come back (Vulkan with `VK_GOOGLE_display_timing`,
read only: `rhi_present_glass`, `port/rhi/vk/vk_glass.c`; on Android alone, and only while pictures are presented as made: vsync off, Frame rate Uncapped, the render thread on), the window prints after the evenness line
(`port/render/rd_glass.c`, `rd_glass.h`). Elsewhere it says once `window: on the glass: not on this platform (the display's own times are read on Android alone, for the screen's rule)`; in capped and vsync modes on Android no picture carries an id, so the line is absent there, except under a release candidate's `ICO_RD_GLASS_PACED=1`, which chains and reads the times in every mode (nothing aimed; the drawn rule the present clock):

```
window: on the glass in 10 s: P pictures with a display id, S shown with the display's time, U presented with no time back (replaced before shown, or not reported), N pairs; of those with no time back K replaced for certain (more between two shown pictures than the refreshes between them less one); the display's gaps by refreshes of R ms: under half N0, 1 N1, 2 N2, 3 N3, 4 or more N4[ (the game paces by a refresh of G ms: not the display's)]; the content's speed on the glass (its step over the display's gap, 1.00 real time), drawn (RULE): mean M (deviation D), above 1.25 A %, above 1.5 B %, below 0.75 C %; by the display's gap: 1 refresh M (D), 2 refreshes M (D), ...; against the hand-overs M (D) over K, against the GPU's ends M (D) over K; by the hand-over (drawn|not drawn): ...; by the GPU's predicted end (...): ...; by the own timer (...): ...; by the screen's predicted refresh (...): ...; the display's own figures over N shown: present margin M ms on average [over K], [present margin over a second either way W (S ms on average: not a margin, no desired time was asked),] earliest present half a refresh or more before the time shown K (by E ms on average); the screen's predicted refresh: N pictures placed by it, M drawn as otherwise (no display time back K, no predicted GPU end K, too few shown pictures yet K, the display's times stale K, the display's times off one refresh grid K, the latch not predictable K, a kept frame (a fade or a load, its GPU work not modelled) K), R restarts; held at the frame's close A, at the newest frame B, at the moment before C; D on the refresh of the picture before (replaced before shown); G by the exact ends' measured errors[; the display's refresh changed K times (the grid and the latch fitted again)]; the refresh predicted against the one shown over S pictures: H on it (P %), L one late, E one early, F further; the display's grid: a refresh of R ms measured (Q reported), O of N times off it; the latch: shown at the first refresh at or after the predicted GPU end + X ms (H of N agree, the prediction's spread W ms), after the exact GPU end + Y ms (H of N); the lag L ms; the even cadence: N refreshes a picture (the last; F a second), C changes; A pictures aimed (H held before the hand-over, M ms on average; B before the game's step), L late for their refresh at the hand-over; not aimed: REASON K, ...; shown off their refresh O of S (L later, E earlier)[, K never shown][; one refresh fewer tried T times (ICO_RD_PACE_EVEN_PROBE=1), kept K, gone back B]
```

- **The pairs** are consecutive shown pictures in the presents' order (a picture's record joined
  with its display time by its id). U counts the ids between two shown pictures that never got a
  time: in mailbox mode a picture replaced before a refresh, or a time the driver did not keep. A
  frame number back or on by more than 8, or two pictures over a second apart, is not a step.
  Between two shown pictures k refreshes apart at most k - 1 others can each have held a
  refresh, so any more were replaced for certain (K); a picture never shown cost its GPU work all
  the same. The Pixel 4 XL in play with Frame rate 60 and mailbox on a 60 Hz panel showed 348 to
  353 of 522 to 526 presents a block, their gaps (one or two refreshes) covering every refresh of
  the 10 s: a third of the pictures drawn never reached the glass. The same room with vsync off
  (FIFO) showed every one. Where the game paces by a refresh more than 2 % off the display's
  (the panel moved after the start while the game kept the rate it read then: the frame rate
  pin's ask taken, see [DISPLAY.md](DISPLAY.md)), the gaps' clause names the game's.
- **The speed**: the content's step from the shown picture before (frame plus alpha, in ms of game
  time) over the time between their display times. 1.00 is real time; a step over 1.25 or 1.5 is
  the content moving faster than real time for that picture (what reads as "sped up"), under 0.75
  slower. The deviation is the unevenness the eye sees. By the display's gap in refreshes (the
  driver's refresh) the classes show whether the long steps are the content's or the display's.
  The step is the frames between plus the alphas' difference, in the newer picture's tick (the
  measured gap between frame closes, which moves picture to picture). An earlier form took each picture's
  content as its frame number plus alpha times its own tick, so a tick 0.1 ms longer at frame
  6000 read as a 600 ms step: issue 123's log of 2026-11-14 showed deviations of 84 to 1040 and negative
  means in exactly its stall blocks, where the tick moved most.
- **The rules**: `drawn` names the rule the pictures were drawn by (the hand-over, the GPU's
  predicted end, the own timer, the screen's predicted refresh, or the present clock in paced
  modes). By default with pictures as made on Android it is the screen's predicted refresh where
  the rule placed the picture, otherwise the own timer; on every other build the hand-over (the
  screen's rule and the own timer reported as `not drawn`) ([DISPLAY.md](DISPLAY.md#interpolation-between-ticks)). With pictures as made the
  three rules are computed at every picture (`port/render/rd_pace_rules.c`) and each gets the same
  measures (its own alpha, clamped as drawn, without the frame's hold), so one run compares them on
  the glass; the drawn one's figures equal its `drawn` figures.
- **Against the hand-overs and the GPU's ends**: the same step over the hand-overs' interval and over
  the GPU's ends' (both exact), so the three clocks are side by side: a rule even against the GPU's
  ends and uneven on the glass says the display does not follow the GPU's ends.
- **The screen's predicted refresh** (`port/render/rd_pace_screen.c`; [DISPLAY.md](DISPLAY.md#interpolation-between-ticks)) is the fourth rule computed: its measure is the same as the others', and its clause says how many pictures it placed and why the rest were drawn as otherwise (the reasons only where they occurred), its holds at the tick's edges and at the moment before, the pictures predicted on the refresh of the picture before (mailbox replaces the earlier), its score (each shown picture's refresh against the one predicted at its hand-over, in refreshes, by the reported refresh), the display's grid as fitted (the period measured from the shown times against the one reported, the times off it), the latch (the offset from the predicted GPU end that the most of the last 64 shown pictures agree with, how many, and the prediction's spread from the misses; the same fit from the exact GPU ends, the compositor's own lead where both clocks are one) and the lag from the display's time to the content (it holds the clocks' offset, so only its changes mean anything). The fit's figures are the last placement's. Where no picture carries an id the line is `window: on the glass in 10 s: no picture with a display id` followed by the clause, printed only where pictures were made as fast as the GPU allows.
- **The display's own figures**: `presentMargin` and `earliestPresentTime` of the same shown pictures as the driver reports them (`VkPastPresentationTimingGOOGLE`), the margin's mean and the pictures whose earliest time was half a refresh or more before the time shown; printed for comparison, used by nothing. The margin is an unsigned field read signed, averaged only within a second either way (`RD_GLASS_MARGIN_MAX_NS`); the rest are counted apart with their own mean: with no desired time asked the owner's phone gives values about 20 s below 0, which summed unsigned printed -7373559260669.68 ms.
- **Kept frames** (a fade, a load, a menu drawn over the picture before) draw no alpha: no rule's measure takes them, and the screen's rule neither samples nor scores them (`a kept frame ...` among its reasons).
- **The even cadence** (`port/render/rd_pace_even.c`; [DISPLAY.md](DISPLAY.md#interpolation-between-ticks)), off by default, so only where it ran (`ICO_RD_PACE_EVEN=1`; off, the line has no clause for it): N and the pictures a second it gives on the measured refresh (the last), how often N changed, the pictures aimed at a refresh, how many the pacer held before their hand-over and for how long on average, how many hand-overs it made before the game's step rather than after it, how many could not make their refresh at the hand-over (aimed at a later one), the reasons the rest were not aimed (`the screen's grid or latch not fitted`, `the GPU's time not measured yet`, `a kept frame`, `handed over without a plan`, `a picture longer than a game frame`), and of the aimed pictures shown with the display's time, those shown on another refresh (with the desired present time `earlier` should be 0), and those never shown (passed by a later aimed picture: 4 of the last 32 turn the cadence off for the run, the line `rd: an even number of refreshes a picture: off for this run (its self-check: ...)`, as does a 3 ms rise in the acquire and present call against presents without a desired time; the reason `turned off by its self-check` then counts the pictures). With it the drawn measure is the screen's for the aimed pictures: its deviation is what the even cadence leaves.

No clock is read for it; the display's times are the driver's (its own clock: only differences are
used). Nothing is printed where no picture carried an id (another backend, the extension not
offered) unless the screen's rule ran (above).

## Issue 179's judging lines

The Mali-G52 reporter's log (a PAL disc at Frame rate Original, 25 pictures a second at best)
showed several 10 s lines judging against the wrong thing. What each now judges against, and the
lines added beside them for issues 179 and 123:

- **Slow pictures and slow steps** (`port/platform/slow_judge.c`, `.h`; `window_present.c`
  `window_slow_replay_ms`, `window_slow_step_ms`): a replay is a slow one (its `window: slow
  replay` line, the 10 s line's `N over their interval`) when it took longer than the larger of
  the display's refresh and the picture interval in force: Frame rate Original's one picture a
  game frame (the frame's steps times the step period, the last known through a load), a numeric
  cap's gap between presents, or one refresh (Uncapped, the vsync lock, a cap above the refresh).
  The slow-step bound (`[dev] slow_step_ms`, 8 by default: half a 60 Hz refresh) is scaled by the
  same interval over the refresh (19.2 ms at 25 pictures a second on 60 Hz). The line
  `window: slow pictures judged against 40.0 ms (the larger of the display's refresh 16.7 ms and
  the picture interval in force 40.0 ms), slow steps against 19.2 ms ([dev] slow_step_ms 8.0 scaled
  by 40.0 / 16.7) (change 1 of the run)` comes at each change (the first 8, then every 100th). A
  slow step's CPU part says where the rest went: `(CPU 3.2 ms of it; 7.8 ms off the CPU: the thread
  waited or was not scheduled)` or `(...: the thread's own work)`. Windows counts a thread's CPU
  time in clock ticks (15.6 ms), so a short step with none counted says nothing; a step of
  `SLOW_JUDGE_CPU_ALWAYS_MS` (100) or more always carries the part where the thread clock is known,
  `(CPU 0.0 ms of it; 3697.1 ms off the CPU: the thread waited or was not scheduled)` included (the
  part was left out of such steps as if not known).
- **A game thread's long slice** (`port/platform/slice_watch.c`, `.h`; `diag_host.c`
  `slice_watch_poll`; `sched.c` `ico_sched_slice_now`): the game's threads are fibers on the host
  loop's thread, so one slice (a resume until the next yield) holds the whole game. When one has run
  `SLICE_WATCH_MS` (500), the watchdog's thread looks once where the host loop's thread is and logs
  `ico_pc: watchdog: a game thread's slice has run 512 ms (#12 Main, at Main tick 2900, vsync 5807;
  the game waits for it): at KERNELBASE.dll+0x3a1b2; code on its stack (innermost first): ...`. On
  Windows a SuspendThread and GetThreadContext (the pump wait's sampler; the program's offsets are
  looked up in the release's link map). On Linux and Android no signal is sent (it would cut short
  a wait that is not restarted): the kernel's `/proc/self/task/<tid>/syscall` says `in system call
  <n> at <library+offset>`, `running, not in a system call: computing` or `blocked outside a system
  call's entry`. Where that file is refused (a Pixel 4 XL said only `could not be read`), the line
  gives the errno and the thread's state and wait channel from its `stat` and `wchan` files: `not
  sampled from /proc/self/task/<tid>/syscall (errno 13); the kernel's state: S, asleep in a wait;
  wait channel: futex_wait_queue_me`. Elsewhere `not sampled on this system`. ` (the slice ended as it was sampled)` is
  added when the slice was over by the time it was read. Once a slice; limited as the pump's
  samples (the first 8, then every 100th).
- **The worst second** (`port/platform/clock_trap.c`): each whole second with a picture is judged
  by its presented pictures against the rate in force (the same interval: 25 a second there), so a
  25 fps disc's dips (12-13 pictures a second, which the 20-frame rule left as `none judged`) are
  judged: `worst second of the block: 12 pictures for 12 game frames (1.00 a tick; 48 % of the
  25.0 a second in force; 9 whole seconds judged), from 4.0 s into the block; ...`. Where the rate
  is not known, the 20-frame rule as before. The pins' one-a-tick rule is unchanged.
- **The game's rate** in the performance lines (`the game 25.0 of 25.0`): the frames over the span
  from the frame close before the block to its last (`slow_judge_game_fps`), not over the block's
  wall time, whose ends fall between frames (`25.1 of 25.0`).
- **The vertex fit** (`port/render/rd_perf_rank.c` `rd_perf_rank_fit_spread`): the line's base
  is the fit carried from the mean invocations to none; its standard error,
  `sigma sqrt(1/n + mean(x)^2 / Sxx)`, must be under the pictures' mean work, else `the GPU's work
  against the vertex invocations: not enough spread (62.7k to 62.7k invocations a picture over 190
  pictures without keep frames: the line's base would be off by E ms, against W ms of work a
  picture)` and no line (the log had `-9224.2 ms + 147.916 ms a thousand`).
- **The record path's wording**: the Vulkan backend's `no vertexPipelineStoresAndAtomics: the VU
  record is not stored by the vertex shaders (the renderer's VU record line says how it is
  stored)`; the renderer's `rd: VU pre-pass: the record holds ... (stored by compute dispatches)`
  says which (the backend's line said the render targets where compute was then used).
- **What a stall coincided with** (`port/platform/stall_coincide.c`; `window_stall.c`): every
  timed record's pieces (each list, each effect, the VU pre-pass, the stretch before list 0, the
  present) go into the block's medians, and a stall's line adds `; its N timed pieces against
  their block medians: list 0 x6.0, the others x1.1 (their median; 1 of 4 at x2 or more)` or
  `every piece grew, x3.0 to x3.5`, `; the GPU idle 0.2 ms before its work` (or `its work begun
  1.5 ms before the picture before ended`) and `; 13000 VU triangles against the block's median
  12000 (x1.08)`. The medians start again at a stage change; a piece whose median is under 0.1 ms
  is left out (issue 179's log had `the VU pre-pass x11019.2`), and the triangles' ratio needs a
  median of 1 or more. Two classes join the tally: `one piece grew` (two or more pieces, the largest at
  twice its median or more, the others' median under twice) and `the GPU slow as a whole` (two or
  more pieces, every one at twice its median or more).
- **Pass timing's cost** (`rd_perf_rank_stamp_cost_text`): each picture timed pass by pass against
  the mean of its neighbours in the block without pass timing: `...; against the pictures beside
  each without pass timing: +10.0 ms (the median of 5 pairs)` (the two sets' medians compared
  different pictures).
- **Bound by waits elsewhere** (`rd_perf_rank_verdict`): the verdict's bracket splits the GPU's
  work into the pictures drawn anew and the keep frames (`the GPU's work 34.1 ms: the pictures
  drawn anew 49.0 ms, the keep frames 24.0 ms`; the mean hid the drawn pictures behind the held
  ones) and adds `the GPU idle 10.0 ms a picture before its work` (the record's gap after the
  picture before); the GPU's idle time is a candidate of its own (`the GPU idle before a picture's
  work 10.0 ms measured a picture (idle before 104 of 208)`).
- **The automatic slow-scene captures** (`port/platform/window_scene.c`
  `window_slow_scene_due`): the last of the three is kept for the first slow block of play (the
  play layout dominant: the player in control), at any work over the bound; cutscene blocks take
  at most two until a play block's capture is made. Its line reads `in play (the dump kept for
  play): frame N ...`. The total and each capture's size are unchanged. The capture's copy waits
  for the reads of the pictures handed over, not for the render and submit threads' work in
  flight: the render thread reads and updates the texture and target records only inside a
  picture's reads, and after them its job and the submit thread touch none of the records the copy
  reads (`rd_dump.c` `dumpFrame` lists each record and who writes it when).
- **A list's draws** (`port/render/rd_list_draws.c`, `rd_list_draws_live.c`): every pipeline
  look-up in a game list (a draw or a merged run of draws) counted by its list, fragment entry and
  the DATE mode its key carries; when the block's most expensive list (list 0 with the stretch
  before it on a tile-based GPU) is not list 0, `window: list 3's draws by fragment entry and DATE
  mode (the block's most expensive list, 23.1 ms a picture; pipeline look-ups a picture over 161
  replays, a look-up a draw or a merged run of draws): vu_ps no DATE in the key 62.0, sprite_ps
  DATE 0 by the stencil 21.0, ...; 3 more kinds 4.0`. `no DATE in the key` is a draw without DATE
  or one whose DATE reads the snapshot in its fragment entry (the key does not tell those apart).
- **An unmatched draw's texture scroll** (`port/render/rd_inames.c`): an unmatched name in the
  `rd: interp names:` line whose draws' VU block scrolls their texture (qw 2's x or y not 0; such a
  draw keeps its tick's scroll) carries `[scroll S]` (S of its count).
- **The held glow's camera** (`port/render/rd_glow_offset.c`; `rd_glow_hold.c`): the glow's
  250-frame line ends with `; the held glow's camera against the present's (the frame centre's
  direction): median 1.2, largest 4.5 GS pixels over 44 held presents`: the direction the tick's
  first present put at the frame centre, projected through each later present that pasted that
  glow (the pan's share of the slide; a near wall slides more by the eye's move).
- **The GPU's end first** (`port/render/rd_submit_thread.c`, `.h` "the GPU's end first";
  `rd_thread.c` `rd__thread_picture_busy`; `port/platform/window_lines.c` `window_orig_words`):
  on Android (the device table's `PRESENT_FREE`, row `android`) at Frame rate Original, with the
  frame slots apart, a picture's job may wait for its GPU work to end before its present, outside
  the swapchain's lock. Whether it does is the device's verdict: the first Original presents are
  made as before and the driver's call of each is timed (where the backend times it apart; else
  the whole present). The one thing done just before the call is the witness: one counter read
  (`rhi_submitted_finished`, no wait) of whether the previous present job's work has already
  finished. A call under 2 ms is not counted and costs nothing. A call of 2 ms or more whose
  picture before had already finished as it began is not counted either and makes no wait (`long
  calls with the picture before already finished`): it was long for something else (the display,
  the thread descheduled, the driver's CPU work, a rebuild's first present), and the wait after
  it would return at once and read waited. A read that failed (-1, counted as `reads of the
  picture before failed`) leaves the call eligible, so a failing read never blocks the verdict.
  A present that made no driver call (the lock taken, no swapchain, no acquired slot, a failed
  signal submit) is neither timed nor sampled. The present's time in the job's record leaves the
  sample's wait out. After an eligible call the submit thread makes one unbounded wait for the
  previous present job's submission (`rhi_last_submitted` after its submits, `rhi_wait_value_ns`:
  the device's plain semaphore wait, no counter read, no timeout), never for the picture's own: a
  wait for its own would leave the next present nothing of the picture before to wait for, and
  a driver that returns at the picture before's end would then return at once and read early. The
  class (`rd_submit_queue.c` `rd__sq_gf_class`): back within 1 ms, the picture before had ended by
  the call's return, so the call lasted to the end of GPU work (waited); blocked 1 ms or more,
  early; a failed wait unknown (not counted, its result kept); the round's first long call has
  no picture before (not counted). At 16 counted, on where 14 or more waited; after the verdict no
  wait is made again. The witness's price: a driver whose present returns at its own picture's
  end always leaves the picture before finished at the next call, so it is never counted and
  never decides (the rule stays off there). Read from the timeline counter at the call's start and return instead, the
  samples of the Mali-G52's log (issue 179's report, not in the repository) were never counted (no
  verdict line); its stall line 562 shows the shape the class is for: a 140.3 ms call that ended
  at the picture before's signal, its own work 91 ms later. The owner's Pixel (0.6 ms calls) never
  counts a sample but the rare long call; the counts are a window of 256 timed presents, and one
  that ends without a verdict (whether its calls were mostly short or its long ones too few)
  starts again from zero with the verdict undecided (the rule off for now), so those rare calls
  never add up to 16 and its presents stay as they are, at no cost; a run that begins light still
  decides in its later GPU-bound scenes (the reporter's stage 42 begins 155 s in). A verdict of
  off comes only from 16 counted with fewer than 14 waited. The lines:
  at each start `rd: submit thread: with Frame rate Original each picture's GPU work may be waited for before its present, outside the swapchain's lock (the next picture walked, acquired and recorded meanwhile, handed over instead of skipped as busy, submitted after that present: the GPU holds one picture at a time): decided from the first 16 Original presents whose driver's call lasts 2.0 ms or more and begins with the picture before's GPU work still running, on where 14 or more of them returned at the end of GPU work (after each such call one wait for the picture before's GPU work, found ended within 1.0 ms: a driver whose present waits for the GPU); shorter calls are only timed, and every 256 timed presents without a verdict the counts start again (a driver whose present returns early keeps the presents as they are); android, issue 179`; the run's first 8 counted or unknown samples one by one, `rd: submit
  thread: Frame rate Original sample 3 (of the first 8 logged): the picture before read running
  as the present began; the present 140.3 ms, then the wait for the picture before's GPU work 0.0
  ms (result 0); returned at the end of GPU work (3 counted, 3 at the end of GPU work; 5 long
  calls with the picture before already finished, 0 reads failed); the counter read after the
  wait: the picture before's 1, its own 0 (read only: 1 finished, 0 running, -1 not known)` (a
  failed witness reads `the picture before read not known (the read failed: the call still
  counted)`) (the counter's reads were the samples'
  input before, made now after the wait so they cannot delay it; a failed wait reads `(result -4);
  unknown (the wait failed)`); the verdict `rd: submit thread: 15 of 16 Frame rate Original
  presents returned at the end of GPU work (a call of 2.0 ms or more after which the picture
  before's work was found ended within 1.0 ms; 14 needed; present mode mailbox; 21 presents timed:
  4 under 2.0 ms (not counted), 0 long calls with the picture before already finished (not
  counted), 16 counted (15 returned at the end of GPU work, 1 early), 0 unknown
  (last result 0), 0 reads of the picture before failed; 2 jobs not Original, 0 Original jobs
  without a present or a driver call): the driver's present
  waits for the GPU: each picture's GPU work is waited for before its present from here on,
  outside the swapchain's lock (verdict 1 of the run)` or `... : the driver's present does not
  wait for the GPU: the presents stay as they are, no wait before them (...)`; once a run and
  present mode, where the first window of 256 timed presents ended without one, `rd: submit
  thread: no verdict on the GPU's end first after 256 Frame rate Original presents (present mode
  mailbox; 256 presents timed: 251 under 2.0 ms (not counted), 4 counted (...), 0 unknown (last
  result 0); ...): the present calls are short (251 of 256 under 2.0 ms): nothing decided, counted
  again from here (every 256 timed presents; the presents stay as they are meanwhile)` (where the
  short calls are fewer than half, `...: too few counted for one: nothing decided, counted again
  from here (...)`; later windows start again without a line; the 10 s counts are the block's own,
  each job in the block it finished in); a present mode change while undecided `rd: submit thread: the present mode is fifo now
  (the GPU's end first's samples were taken under mailbox): its samples start again`; in the 10 s
  line's submit thread part, in the blocks whose jobs ran while the verdict was not taken (the
  block it arrives in the last), ` (the GPU's end first's samples: 21 Original presents timed, 4
  under 2 ms, 0 long with the picture before already finished, 16 counted (15 waited for the GPU,
  1 early), 0 unknown (last result 0), 0 reads of the picture before failed, 2 jobs not Original,
  0 Original jobs without a present or a driver call)`; a present mode change after it `rd: submit
  thread: the present mode is fifo now (the verdict was taken under mailbox): the GPU's end first
  is decided again from the next
  presents` (the verdict lines first 8, then every 100th); where the slots are one at a time `rd:
  submit thread: Frame rate Original's pictures present as before, their GPU work not waited for
  first (<why>: ...)`. The 10 s line's Original clause: `; steps late 78 (frames not presented 2:
  the step late 0, the render thread busy 2; frames handed over while the picture before waited
  for its GPU work 180; longest run of frames not presented 6 (231 ms between two pictures at
  most))` (0 where the verdict is off; the run is named when a frame was left out,
  `port/platform/play_note.h`). A failed wait: `rhi_vk: the wait before the
  present waited S s for submission N (sync timeline); the GPU reached M`, then the loss as any
  wait's; a wait that never ends is the GPU hang limit's (`rhi_gpu_progress` names its
  submission). With the wait the job's `present` time holds the GPU's end and the driver's call
  itself is expected to be short (the wait after a long sampled present counts in its `present`
  time too). How to judge it from the next log: the 8 sample lines (their class against the
  call's time and the wait's; the counter's reads after a wait that returned 0 should say 1 for
  the picture before: a 0 or -1 there is the counter's own wrong answer, the cause the earlier
  samples could not tell from a failed timed wait), the verdict line's counts against the driver (on the Mali-G52 on, 14 or more of 16),
  then `the render thread busy` near 0 and the presented
  fps near the game's in the logo, op2 and stage 3 blocks, the hand-over count near the pictures
  presented; where the verdict is off, the blocks as without the rule.
- **The next picture submitted ahead** (`port/render/rd_submit_thread.c`, `.h` "ahead";
  `rd_submit_queue.c` the guard, the gaps and the clause; `rd_thread.c`
  `rd__thread_picture_busy`): with the GPU's end first's verdict on, a picture handed over is
  ended and submitted as soon as its job is posted, beside the picture before's wait for its GPU
  work, which a thread of its own makes (the waiter: `rhi_wait_value_ns` for that picture's
  submission, nothing else); when the wait returns the submit thread presents that picture,
  finishes it and has the waiter wait for the next. The GPU holds up to two pictures, the
  swapchain's lock is still never held through a wait, and the game's gate does not count the
  submit thread's work as busy. Issue 179's reporter's log is why: with one picture at a time the
  GPU sat idle before every picture (6.1 to 12.4 ms in stage 3 play, its lines 1380, 1446, 1524)
  from its end to the next one's submit, and at GPU times near the 40 ms tick play presented 22 of
  25 a second (1356, 1421, 1499). The ways back, each with its line, each taking the run back to
  one picture at a time with the pictures already submitted presented first: 4 of the last 16
  present calls made with a later picture submitted found waiting for that picture's GPU work (a
  driver whose present waits for all the work submitted, not only its own picture's: a call of
  2.0 ms or more begun with the later picture's work running, that work found ended by the call's
  return or within 1.0 ms of it (the waiter's wait for it, made anyway as that picture is held
  next), and the call lasting at least half of that work's GPU time; a call that is only slow
  while that work runs on is not counted, nor one that began after that work ended or is too
  brief for it; a failed read or wait counts), a wait that failed, a job whose submits moved the
  submission number by fewer than its submits, a lost device; off so, it stays off for the
  process, a restart of the submit thread by a Graphics API switch included (`; turned off earlier
  in this run, before the graphics started again: <reason>; it stays off until the game is started
  again` in the start line). A start after one that lost the device or hung its driver (the loss
  ladder, `ICO_LOSS_ROW`) or that the watchdog ended keeps one at a time; so does every start of
  the version after a run of it that ended so, or crashed, with the order in effect (the install's
  mark, [the last-run file](#the-last-run-file): `(the install's mark, ahead-mark.txt: blocked
  <version>: a run of <version> ended badly with it in effect, so it stays off until the version
  changes)` in the start line). With the verdict undecided or off nothing of it runs (no
  waiter, no call made in another order); a job the order does not take (the verdict undecided
  again at a present mode change) puts it out of effect for the gate at once. A job submitted
  behind the picture before has its present time, the record's "present", counted from that
  picture's GPU end as the waiter saw it (`rd__sq_present_from`), not from its own submit: one GPU
  stall shows as one long present in its own picture's record, as with one picture at a time, and
  not again in the next one's (the presents blocked over 50 ms, the stalled-replay lines, the FIFO
  fallback's count of long presents). The
  lines: at each start where the GPU's end first is wanted `rd: submit thread: with the verdict
  on, the next picture is submitted ahead (its lists submitted as soon as it is handed over,
  beside the picture before's wait for its GPU work, which a thread of its own makes; the GPU
  holds up to two pictures); back to one at a time for the run after 4 of the last 16 present
  calls made with a later picture submitted waited for that picture's GPU work (a call of 2.0 ms
  or more begun with that work running, found ended by its return or within 1.0 ms of it, and
  lasting at least 50 % of that work's GPU time; a slow call while that work runs on is not
  counted, a failed read or wait of it is), a failed wait or submit, or a lost device; a start after one that lost the device, hung its driver or was ended by the
  watchdog keeps one at a time` or `rd: submit thread: with the verdict on, the next picture is
  not submitted ahead this start (the loss ladder: 1 start in a row before this one lost the
  graphics device or hung its driver, ICO_LOSS_ROW 1, nothing written to the settings): one
  picture on the GPU at a time, each one's GPU work waited for before its present` (or `(the
  previous run was ended by the watchdog)`); at its first picture `rd: submit thread: the next
  picture is submitted ahead from here on (the verdict on): ...`; a way back `rd: submit thread:
  the next picture is not submitted ahead for the rest of this run: 4 of the last 16 present calls made
  with a later picture submitted waited for that picture's GPU work (a present that waits for all
  the work submitted) (this call 44.1 ms, the later picture's work found ended at its return; 4 of
  7 such calls so far counted); back to one picture
  on the GPU at a time (each picture's GPU work waited for before its present, the next submitted
  after that present), the pictures already submitted presented first` (the others: `a wait for
  a picture's GPU work failed (result 1)`, `a picture's submit failed (the submission counter
  at 812 after it, short of its submits)`, `the graphics device was lost`, `its waiting thread could not be
  made`). In the 10 s line's submit thread part, where it ran in the block or is off for the run:
  `; the next picture submitted ahead: 236 of 248 submitted before the picture before's GPU end;
  the GPU idle 12 times (3.4 ms a time: wake-up 0.2, present call 1.1, finish 0.1, waiting for
  the next picture 1.0 (5 pictures whose next was not yet posted), list end 0.3, submit 0.7);
  present calls with a later picture submitted 236 (3 of 2.0 ms or more: 0 waited for the later
  picture's GPU work, 3 slow, not waiting, 0 with that work already ended, 0 too brief for it, 0
  reads or waits failed; longest 2.6 ms)` and,
  off, `; off for the run: <reason>`. The idle gap runs from the picture's GPU end, as its wait
  returned, to the end of the next one's submit; its parts sum to it (a next picture taken while
  the submit thread was still on its way to the picture before's present shows only its list end
  and submit). The Original clause names the busy skips by cause: `12 skipped: render thread busy
  (2 on the picture before, 10 at its wait for the picture two before's GPU work, 0 for the submit
  thread's present)`. How to judge it from the next log: "p of q" near q, the gaps few and short,
  no skip for the submit thread's present, the present calls with a later picture submitted
  short or "slow, not waiting" (none "waited for the later picture's GPU work"), and play in the first room at the game's 25 a
  second; a way back's line says what took it, and the blocks after it read as one picture at a
  time.

### Pictures a second

`port/platform/perf_secs.c`, `.h` (fed by `window_perf_rank.c`'s steps and `window_clock_trap.c`'s
presented pictures, written by `window_perf_rank_block`): one line a 10 s block, each whole second
of it with its presented pictures, under the stage the game was in at the second's first step:

`window: pictures a second: 42: 17 18 9 19 | 40: 12 11 12 (and 4 in the block's last 0.6 s)`

A block that holds a stage change shows it here, each second under its own stage. The block's presented fps and its worst second alone could
not say whether 17.4 fps was 17 a second throughout or 25 with a hitch. A second with no step keeps the stage before it (`?` before any
step); seconds past the 64 a block holds are counted at the end (`; 6 seconds past the 64 held, 6
pictures in them`). Its cost: a step compares the stage, a picture adds one to its second (game
thread, no lock).

Two more lines follow it, from every drained record (`window_stall.c` `window_stall_after`):

`window: per second (the timed pictures' medians: GPU span ms, VU triangles, reduction ms, present
pass ms; then the longest present interval ms): 42: 45.1/61.2k/2.40/2.68/81 46.0/62.0k/2.41/2.66/120
| 40: ...`

`window: present intervals (the CPU's present returns): 208 in the block, p50 40.1 ms, p90 80.3 ms,
longest 148.2 ms; over 2 ticks 31, over 3 ticks 12, over 4 ticks 5 (a tick 20.0 ms; an interval in
whole ticks, rounded)`

Each second's medians are of its timed pictures (`-` where none was), the triangles of every
picture; a pass that did not run in a picture (0 ms: a replay not presented, a scene without the
reduction) is left out of its median. A pause shows as one long interval. On Android two more
follow: the phone's heat and clocks a second and the block's thermal line ([The phone's heat and
clocks](ANDROID_DIAGNOSTICS_LEDGERS.md#the-phones-heat-and-clocks)). The reduction and the
present pass are fixed work, so their times a second say whether the GPU slowed as a whole without
a clock node (on a Mali the present pass also holds the wait for the display's image, `rd.h`
`gpuDisplayWaitMs`: there the reduction is the cleaner of the two) ([Every stall in a
table](ANDROID_DIAGNOSTICS_LEDGERS.md#every-stall-in-a-table-the-gpus-speed-the-battery-and-the-memory-events)).
A present interval runs from one presented picture's present return to the next's, on the CPU's
clock, across the block's start too; p50 and p90 by nearest rank; an interval counts over N ticks
when, rounded to whole ticks of the game's pace, it is more than N (no tick clause before the pace
is known). A block holds 2048 records and 2048 intervals; more are counted (`; N records past the
2048 held`, `; N past the 2048 held (in the count and the longest only)`).

### Words the 10 s lines use

- `GPU span G ms (the median of the last 8 timed replays)` (the presents line, `pace_policy.c`
  `pace_budget_block_text`): the value the pacing reads at the block's end, not the block's mean
  (the replays line's `GPU`).
- `longest replay on the render thread alone T ms of N` (the presents line): the render thread's
  part (`rd_replay_time_max`), without the submit thread's submit and present that the replays
  line's `CPU ... (max M)` adds.
- `after the first 8 of the 72 presents blocked over 50 ms: the GPU was idle ...` (the GPU gap
  line) against `stalls 3 in the block (a present over 100 ms or a pass over 8 times its block
  median and 40 ms; ...)` (the attempt ledger's clause, the stall lines' count): two counts of
  different things.
- The display line (`rd: display: scene ...`) once more when the frame's width first changes by
  itself (`rd_diag_notes.c`): `..., frame 688 GS wide (...), border closed (written again: the
  frame's width changed from 512)`.
- The upload ring's grow line, one a growth (the first 40 of a run, then every 20th): `rd: the
  upload ring of frame slot 1 grows to 8 MB in 0.4 ms (this frame needs 4210 KB; the 4 MB ring it
  replaces was made 41.2 s before, last used 0.08 s before for 3 MB); the slot's last picture wrote
  1250 KB; the estimate in KB: 2D 9, blocks 620, lists 180, streams 21, meshes 2400, textures 0, the
  rest 250`. The time is the render thread's, around the calls that make the ring; `in the middle of
  a picture` after the size is a growth the estimate did not foresee ([WORK_BUFFERS.md](WORK_BUFFERS.md),
  "What the ring is sized by"). The shrink line has its time too; where a ring takes long to make, `the
  upload ring of frame slot 1 stays at 64 MB (300 replays needed at most 2100 KB): the last ring took
  110.0 ms to make here` stands in its place.
- The 10 s block's ring line: `window: upload ring: 12 MB held over 2 frame slots; the most a picture
  wrote 1250 KB, the most estimated 2140 KB (0 pictures past it); 0 growths (0 in the middle of a
  picture), 0.0 ms in all, the longest 0.0 ms`. A film's pictures are in it: what they write is the
  overlay's and the filter's bytes (the film's own go through buffers of `rd_video.c`).
- The performance hints' refusal says the rate the system gave (`perf_hint.c`
  `perf_hint_refused_text`): `window: performance hints: off (the system refused the session:
  APerformanceHint_createSession answered none for 3 threads in 0.67 ms; the system's update rate
  16.67 ms; API 34; game mode standard); the port runs as before` (`the system gives no update
  rate` without one). No other session is asked for after a refusal; the rate in the next log says
  whether the system has hint sessions at all.

### Which place a stage is

`window: place: stage 8 "st05a": Windmill, 412 s after the last change` at each stage change
(`port/ui/place_line.c`): the name the save screen gives the stage, in English, with the player's own
language's word in quotes behind it where it differs. The save screen names only the stages with a
couch; the others read `no name on the save screen (the last named: Windmill, stage 8)`. A player's
"it was slow at the windmill" is found by the name, and the blocks after it are that place's.

### The window system's events

`window: system event: system theme changed (now dark) at vsync 5120` (`port/platform/window_events.c`):
the events that had no line: the light or dark theme, the language and keyboard layout, the window's
scale, HDR state and colour profile, maximised, fullscreen entered or left by the desktop, sound
devices added, removed or changed (output or microphone and a number, never the name: it may hold its
owner's), low memory. The first 64, then every 100th. The long call line
([DISPLAY_STATS.md](DISPLAY_STATS.md#a-long-call-and-a-window-not-selected)) names the last one
before it.

### Presses the game never saw

`input: 14 presses arrived (keyboard 4, controllers 10); of 13 on player 1's buttons the game took
12, 2 of them let go before its next read; lost between two reads: 1 on a controller, 0 keys; read past
(a menu or a shortcut had them): 0; longest from the press to the program 34 ms; the controllers' hold: 0
left out behind others, 0 dropped`
(`port/input/press_count.c`), once a 10 s block with a press in it.

- Each press on a button of player 1's pad is followed to its end: `took`, a read of the pad after it had
  the button; `lost`, let go before any read and in none of the reads after; `read past`, held over a read
  that did not have it (a menu of the port's was open, or a shortcut took it). The three add up to the
  presses on player 1's buttons.
- `lost ... on a controller`: a press let go between two reads is kept for the next one, and several of
  one button are given one after the other (`port/input/pad_hold.c`, [INPUT.md](INPUT.md#devices)), so
  this is 0 but for the presses the hold gave up. With none lost and none read past, the game took every
  press.
- `the controllers' hold`: the presses it gave up in the block, of every controller, triggers and stick
  directions too: `left out behind others`, a button mashed faster than the game reads the pad;
  `dropped`, no read came in time, or a progress screen, a loaded state or a lost focus came between.
- `let go before its next read`: a short press that was kept down until the game read the pad.
- A long time from the press to the program says the events waited behind a long step or pump (by the
  event's own time, where the system gives one).
- Not on player 1's buttons: another controller's, a key or button with no binding or bound to a stick or
  an action. A press still held is told in the block it ends in.

### A voice cut short or said twice

`port/audio/voice_note.c`, from the sequencer's own key-ons and key-offs, once a 10 s block with one:

- `audio: voice: "NAME" (bank 5, program 3, tone 0) stopped by the game 0.41 s into its 1.32 s, 0.44 s
  after its start (13 of the game's vsyncs: 49 % speed)`: a sound of the characters' voice bank that
  did not play to its end. `stopped by the game`: its own code ended it (a new action, the stage's end);
  `let go by its own notes`: the sound's sequence ended it, which runs in game time while the sample
  plays in real time, so under full speed this cuts nothing and over it can; `lost its voice to ...`: another
  sound took its voice; `ended with its bank closed` or `with every sound`: a load. The speed is the
  game's between the two.
- `audio: voice: "NAME" (...) called again 0.92 s after the time before (...)`: the game called for the
  same voice within 5 s. At full speed that is the game's own call; at a low one two calls that are far
  apart in game time.
- `audio: voice: the loop "NAME" (...) lost its voice to "OTHER" (...) 3.10 s after its start (...)`: a
  looping effect of any bank whose voice was taken: it falls silent until the game starts it again.
- `audio: voices: 3 cut short, 1 loops lost, 2 called again within 5 s; 2 not written`: the block's
  count; four lines a block are written.

The names are taken as the voice ends. Loading a save state forgets the sounds begun before it.

A sound that was heard cut with no line here ended whole in the sequencer: look at the output's
lines for the same block ([AUDIO.md](AUDIO.md)).

### scene.txt in a capture

F12's zip and the bug report picture's hold `scene.txt` (`port/platform/window_shot_note.c`,
`port/render/rd_shot_draws.c`): the stage, the camera's zoom (100 % none) and Zoom type, the pictures
and the game's frames a second over the stats block so far, whether the picture on the screen was the
game's own or between the ticks and how far, the graphics API, the vertex pre-pass, and a row for each
character draw:

`character: list 3 draw 41 "NAME" program 5, clip 1, batches 9 from 2, bones 72 rows (largest 812.5, not
finite 0), the tick before: moved 3.1 at most`

A character drawn as spikes: bones that are not finite, or that moved far more than the other draws'
in one tick, came wrong from the game's side; with sound bones the vertices were spoiled after it, and
the zip's `.rddump` drawn on another machine then shows the character whole.

### The issue ledger, continued

| Problem the logs showed | The question the next log answers | The line and field that answers it |
| --- | --- | --- |
| Mali-G52, 25 a second: every picture of play a `slow replay` against 16.7 ms | Which pictures are slow for the rate in force? | `window: slow pictures judged against ...` and the `slow replay` lines under it; the 10 s line's `N over their interval` |
| Mali-G52: the worst second `none judged` in the dips | Which second was worst against the rate in force? | `worst second of the block: ... (...; P % of the R a second in force; N whole seconds judged)` |
| Mali-G52: `-9224.2 ms + 147.916 ms a thousand` | Does the block's vertex work explain its GPU time? | The rates line's vertex fit, or `not enough spread (...: the line's base would be off by E ms, against W ms of work a picture)` |
| Mali-G52: every stall `none of these` | Did one piece grow, or the whole GPU, and was the GPU idle or the picture larger? | Each stall's `its N timed pieces against their block medians: ...`, `the GPU idle ...`, `... VU triangles against the block's median ...`; the tally's `one piece grew N, the GPU slow as a whole N` |
| Mali-G52: `+36.1` and `-21.1 ms` for pass timing's cost | What do the per-pass stamps cost? | `pass timing's cost: ...; against the pictures beside each without pass timing: +C ms (the median of N pairs)` |
| Mali-G52: keep frame blocks `bound by waits elsewhere` | Is it the drawn pictures' GPU work or the GPU waiting? | The ranked bracket's `the pictures drawn anew D ms, the keep frames K ms; the GPU idle I ms a picture before its work` and the candidate `the GPU idle before a picture's work` |
| Mali-G52: three automatic captures spent before play | What does a slow block of play hold? | `window: slow scene: ... in play (the dump kept for play): frame N ...` and its zip |
| Mali-G52: list 3 23-32 ms in the deja scene | Which draws make up the most expensive list? | `window: list L's draws by fragment entry and DATE mode (...)` |
| Adreno 740 tablet: the right wall's texture shifts | Does an unmatched part scroll, and how far is the held glow's camera from the picture's? | `rd: interp names:`'s unmatched names with `[scroll S]`; the glow line's `the held glow's camera against the present's (...): median M, largest X GS pixels over N held presents` |

## Issue 123's right wall: the camera rule on the plain set

The issue ledger's rows for it (after [The issue ledger, continued](#the-issue-ledger-continued))
and the attempt ledger's row ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-camera-rule),
`port/render/rd_plain_camera.c`; its row in
[ANDROID_DIAGNOSTICS_LEDGERS.md](ANDROID_DIAGNOSTICS_LEDGERS.md#the-attempt-ledger)).

| Problem the logs showed | The question the next log answers | The line and field that answers it |
| --- | --- | --- |
| Adreno 740 on Qualcomm's driver at 3:2 (issue 123): a wall on the right of the main gate shifting or opening in a recording; the device's plain set kept the PS2's drops on every 3D draw (`rd: region rule: the camera decides (...); off on this device's plain set (issue 163): the PS2's drops`) | Did the camera rule hold the walls and floors there this run, and did the skinned draws keep their drops? | The start's `rd: region rule: the camera decides for static meshes on this device's plain set; skinned draws keep the PS2's drops (issue 163); [dev] region_rule = ps2 keeps the PS2's drops on every draw`; the 10 s line's `plain set (issue 163): S static and grid draws a replay by the camera rule, K skinned draws a replay keep the PS2's drops` (S above 0 in play: the path ran) beside `region rule: the camera's: N VU draws a replay` (N counts the particles too) |
| The same wall, should it stay | Is the wall still drawn by the camera rule while it shows, and is it the region rule at all? | The same two lines in the block of the recording, with the attempt ledger's row below; a wall that still shifts with S above 0 is not a region drop (the other candidates of the diagnosis: the held glow's camera against the present's and an unmatched part's texture scroll, the row above) |
| Issue 163's sliver (Turnip, a skinned draw's vertex thrown off) | Did the change bring it back? | The sliver came from a skinned draw's bones, which a static draw does not read; the skinned draws keep the drop: `K skinned draws a replay keep the PS2's drops` above 0, and the skin check's lines as before ([VU_SKIN_CHECK.md](VU_SKIN_CHECK.md)) |

The attempt ledger's row: `the camera rule for static meshes on the plain set on (static meshes and
grids by the camera, skinned draws keep the PS2's drops (issue 163))` on a device that keeps the
plain set under the camera rule, `not applicable here ([dev] region_rule = ps2: the PS2's drops on
every draw)` under the PS2's rule there, `not applicable here (this device draws with the extended
set or by choice with the plain one: the camera decides on every draw)` elsewhere (set at each
device start by `rd_pipeline.c` `rd__vu_policy_init`, `ico_attempt_decide_plain_camera`); its
counts in each block, `N mesh and grid draws by the camera (K skinned draws kept)`, are the draws
of the replays (`rd_plain_camera.c` `rd__plain_camera_note`, from `rd_replay_vu.c` `doVuDraw`).
The GPU decides each triangle, so the lines count draws; the triangles a dump's frame has dropped
or drawn per draw are `rd_replay_tool --region-stats`' on that frame (its oracle holds the plain
set's rule: no card test, no tick re-test, the skinned draws' drops kept).

## The storage and the memory events on Linux

Issue 253 (a handheld whose game data failed its checksum and whose log held pieces of other files).
At each start on Linux (`port/platform/storage_note.h`): `ico_pc: storage: <the user folder> is on
exfat (/dev/mmcblk1p3 at /roms2; rw,relatime)`, from `/proc/self/mountinfo`; then a thread of its own
reads the log of the run before once, and only when that log holds bytes no log line has:
`ico_pc: storage: the log of the run before (ico-pc-previous.log, 7207 KB) reads back damaged: 12473
bytes that no log line has in 21 of its 1802 blocks of 4 KB, the first at byte 229376; the
game writes no such bytes` (fewer than 8 such bytes is no damage; the line says what was found, not
why: a power cut, a copy cut short and failing storage leave the same bytes).

Each 10 s block on Linux from the second on: `window: memory events in the block (/proc/vmstat):
direct reclaim stalls 0, compaction stalls 0, major page faults 123, swap-ins 40, swap-outs 0,
refaults 45; the game: major page faults 12, 37 MB swapped out` (`port/platform/play_note.h`; three
small files of `/proc` read once a block; the system's counts, then the process's own, the swap left out where the kernel
does not say it). Android has
its own reading of them ([ANDROID_DIAGNOSTICS_LEDGERS.md](ANDROID_DIAGNOSTICS_LEDGERS.md)).
