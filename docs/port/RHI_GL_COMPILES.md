# OpenGL's shader compiles and its start screen

How the OpenGL backend ([RHI.md](RHI.md#opengl)) makes its shaders without holding the window:
the compile thread, the limit that follows the compile's progress, the modules compiled after the
start, an abandoned compile's end, the tests' hold and the lines, then the backend's own progress
screen. The wait hooks are [RHI.md](RHI.md#wait-hooks)'s; the start-up shader set and its count
are [RHI.md](RHI.md)'s **The start-up shader set**.

**Shader compiles** (`port/rhi/gl/gl_compile.c`). OpenGL compiles a program on the thread that asks
for it, inside `glCreateShaderProgramv` (or at the link status read after it), so a driver that
takes long holds that thread: Options > Graphics > Apply to OpenGL on an RTX 3090 (driver 610.88)
left the window's thread inside NVIDIA's GLSL compiler on `sprite_aa1_ps`, the window black and
"Not Responding" (a Task Manager dump; the whole switch is in [PLATFORM.md](PLATFORM.md#the-renderer-switched-from-the-menu)). With
the window's [wait hooks](RHI.md#wait-hooks) the compiles move to a thread of their own:

- At `rhi_init`'s end (`gl_compile_init`) a second context is made with
  `SDL_GL_SHARE_WITH_CURRENT_CONTEXT` (the device's share group, so a program it makes is the
  device's) on a hidden 1x1 window of the thread's own (`SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN`,
  made on the window's thread), and the device's context made current again at once; a thread
  `ico_gl_compile` makes the new one current without a surface where SDL allows it (EGL with
  `KHR_surfaceless_context`), else on its own window. Only when that window cannot be made does
  the context go current on the game's window, with a line saying so. A report on Mesa's Intel
  driver (HD Graphics 2500) ended in a crash at close inside the Vulkan driver's swapchain destroy
  after an abandoned compile whose context had been current on the game's window, which the switch
  had destroyed under it; whether that caused the crash is not proven, so the thread does not
  share the game's window. The thread keeps its own copies of the five entry points it calls
  (`rhi_shutdown` clears `glf`). Its context current within 5 s, or the thread is left.
- `rhi_create_shader` hands it the text (`gl_compile_program`); the thread makes the program, reads
  its link status and its log, and calls `glFinish` so the program is complete before the device's
  context uses it. The calling thread waits in 50 ms slices with the hooks' pump between them.
- **The limit follows progress, not time** (`port/rhi/gl/gl_cpu_clock.c`). The same report's
  driver took 49 to 54 s for one 314 KB vertex shader, on the CPU the whole time, and was given up
  on at the 15 s limit. A compile is now given up on only after `limitNs` (the GPU hang limit)
  without progress, judged in 1 s windows: the compile thread's own CPU clock at 10 % of a core or
  more in a window counts as progress (a compiler at work); else the process's other threads
  (the process's CPU time less the waiting thread's and the compile thread's) at 50 % or more (a
  driver that compiles on threads of its own); else the window is idle, and idle time adds up.
  Without the clocks (a system that has none) the idle time is the wall time, the old rule. The
  thread's clock is `pthread_getcpuclockid` (Linux, Android), `GetThreadTimes` on a handle opened
  from the thread's ID (Windows), `thread_info` on its Mach port (macOS); the process's is
  `CLOCK_PROCESS_CPUTIME_ID` or `GetProcessTimes`. The rule is a pure function of the clocks
  (`gl_progress_step`), tested on made-up clocks and on a spinning and a sleeping thread
  (`rhi_gl_cpu_clock`).
- Past the limit the compile is abandoned: the thread stays inside the driver (a thread blocked in
  a driver call cannot be stopped safely), and the OpenGL library is loaded once more
  (`SDL_GL_LoadLibrary`: SDL unloads it with the last OpenGL window, which would unmap the code the
  thread runs in). The device's start fails: every later compile of the set returns no program at
  once (counted, not logged one by one), `rd_init` fails, and the switch goes back with a box
  naming the shader. Should the compile return, the thread logs its time, its CPU time and the
  program's link status, deletes the program, makes no context current (`SDL_GL_MakeCurrent(NULL,
  NULL)`), marks itself ended and returns. **The leftovers** (`rhi_gl_release_leftovers`, called
  through `rhi_release_leftovers` from the window's pump, `rhi_init` and `rhi_shutdown`, on the
  window's thread only, as SDL's window and context calls want): an ended thread is joined, its
  context destroyed, its own window destroyed and the extra library load released, with a line;
  one still inside the driver at exit stays (the process's end takes it).
- **Modules after the start** (`port/render/rd_later.c`, `RhiShaderDesc.later`). The program
  entries of the VU vertex shaders are 262 to 319 KB of GLSL each, and with the vertex pre-pass on
  the renderer draws through the record's shaders, taking a program entry only for a draw the
  pre-pass did not record, a frame past the record's rows, a run whose record could not be made and
  the pre-pass's start-up self-test. So on OpenGL with the pre-pass asked for at this start (no
  setting, host or device-table row turning it off before `rd_init`: `rd__vu_prepass_maybe`), the
  entries the self-test does not draw (all but `vu_skin_vs`, `vu_particle_vs` and the prelit and lit
  programs' merge builds, or `vu_prelit_vs` and `vu_lit_vs` with the merge off) and the other five
  merge builds, 14 modules, are made with `later`: `rhi_create_shader` returns a handle at once and
  queues the text on a second compile thread (`ico_gl_later`, made the same way, the same limit and
  rule), which compiles them in the order asked while the start goes on. The first pipeline that
  names one (`gl_pipe_create`) moves its job to the front of the queue and waits for it with the
  same pump and limit; a module the thread could not make fails that pipeline (a merge build's
  failure turns the merge off, `rd_pipeline.c keepPipeline`, as on Direct3D 11). Waiting, not
  skipping the draw, was chosen: a skipped draw could leave the picture without that mesh for as
  long as the compile takes, a minute on that driver; the wait is the same as Direct3D 11's modules
  compiled at their first pipeline. Tested: the rule over every vertex shader (`rd_later`); the
  waits themselves only on llvmpipe's start and in a player's log.
- Without a thread (`ICO_GL_COMPILE_THREAD=0`, or no shared context) and with
  `KHR_parallel_shader_compile` or `ARB_parallel_shader_compile`, `glMaxShaderCompilerThreadsKHR`
  is set to the driver's choice and the calling thread polls `GL_COMPLETION_STATUS_KHR` with the
  same pump and limit (the program deleted past it; progress there is the process's other threads
  only); a driver that compiles inside `glCreateShaderProgramv` anyway still holds the thread.
  Without either the compile blocks.
- **The tests' hold**: `ICO_GL_COMPILE_TEST_HOLD=<shader>:busy|blocked:<ms>` makes the compile
  thread hold that shader's compile for the time before the driver's, spinning on the CPU (busy:
  a slow compiler) or asleep (blocked: a driver that does not answer), with a line saying so. The
  window build's `gl_compile_hold_busy` and `gl_compile_hold_blocked` tests use it under Xvfb
  ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

Lines (written at once): `rhi_gl: shaders: compiled on a thread of their own (a context of the
same share group, without a surface|on a hidden 1x1 window of its own|on the game's window); the
window takes its events meanwhile; a compile is given up on after N s without progress (the GPU
hang limit|no limit; the compile thread's CPU clock, else the process's other threads at half a
core), past it OpenGL does not start`, or `rhi_gl: shaders: no compile thread (<why>); ...`;
`rhi_gl: shader <name>: compiling for N s (the window takes its events meanwhile): the compile
thread's CPU N s, the process's other threads N s; the last progress: <which>; N s without it of
the limit N s` at 2 s and every 10 s after; `rhi_gl: shader <name>: compiled in N s; the compile
thread's CPU N s[; start-up shader N]` for a compile of 2 s or more, or 100 ms or more in the
start-up set; `rhi_gl: shader <name>: no progress for N s, the limit (the GPU hang limit), in a
compile of N s (...; the last progress: <which>): OpenGL does not start`; `rhi_gl: shader <name>:
not made (the driver stalled compiling it; OpenGL does not start)` once; `rhi_gl: the abandoned
compile of <name> returned after N s (the compile thread's CPU N s of it): linked|not linked|no
program[: <the log's first line>]; its thread releases its context and ends`; `rhi_gl: the compile
thread|the after-the-start compile thread left in the compile of <name> has ended (N s after it
was given up on): its context destroyed[, its own 1x1 window destroyed][, the extra load of the
OpenGL library released] (<when>)`; `rhi_gl: shaders after the start: a second compile thread
(...) takes the modules ...`; `rhi_gl: shader <name>: a pipeline waited N s for its compile after
the start (made|...)`; at `rhi_shutdown` `rhi_gl: shaders: N compiled in N s (the compile
thread's CPU N s), the longest <name> N ms (on the compile thread)[; <name> given up on, M not
tried after it]` and `rhi_gl: shaders after the start: N queued, N taken by a pipeline (N waited
for, N s in all), N failed`. The renderer's `rd: VU shaders on OpenGL: ...` says which way the
start went. `tools/report_read.py` section 14 gathers them. Not verified on NVIDIA or on the
reporter's Intel driver (nothing here runs on them); the hold tests run the threads on llvmpipe.

**The start screen** (`port/rhi/gl/gl_start_screen.c`). A report: the switch to OpenGL on
an RTX 3090 finished after a long while (NVIDIA's compiler is slow on the set, not stuck), the
window black for the whole compile, which reads as a hang. The renderer's "Preparing graphics"
screen draws with its own shaders and pipelines (`sprite_ui_vs`, `sprite_ps`, `font_ps`), which are
among those being made, and a frame needs the rest of `rd_init`, so the backend draws one of its own
with no shader: the window's framebuffer 0 cleared black, the bar of the renderer's screen at its
place on the 4:3 layout grid (120..520 x 250..266) in its frame, track and fill colours, and the
line `Preparing graphics for OpenGL: N of M shaders` above it in 5 x 7 block letters (and, once
one compile has run 2 s, a second line below the bar: `Shader N for N s: the graphics driver is
working` while the compile makes progress by the rule above, or `Shader N for N s: no answer from
the driver for N s` while it does not), every shape a
scissored `glClearBufferfv` (the scissor box kept, the colour mask opened through the command code's
cache, framebuffer 0 left bound as the present leaves it), then `SDL_GL_SwapWindow`. N is the set's
shaders made, M its size (the dispatcher's numbering above). Drawn when a shader of the set begins
and between the compile's 50 ms slices, the first after 250 ms of the set, then at most every
100 ms (the renderer's screen's timing); only with the hooks set, a surface, no stalled compile,
and before the first command list or pipeline (`gl_start_screen_end`). A draw during a compile that
takes 250 ms or more (a driver whose clear waits for the compile on the other context) turns the
draws during compiles off for the rest of the set, so the pump keeps running; between compiles the
screen still moves. Without a compile thread or the parallel poll it moves between compiles only.
`ICO_GL_START_SCREEN=0` turns it off. Lines (direct): `rhi_gl: start screen: drawn after N s at
shader N of M (WxH; scissored clears, no shader: ...); then every 0.1 s at most, between compiles
and during one|between compiles only (each compile blocks the window)`; `rhi_gl: start screen: a
draw during the compile of shader N took N s (the driver held it for the compile): drawn between
compiles only for the rest of the set`; `rhi_gl: start screen: over at shader N of M after N s, N
screens drawn (the slowest N ms[, between compiles only after a slow one]); the renderer's own
screen from here on`; or `rhi_gl: start screen: not drawn (N shaders in N s: under 0.25 s, or no
window to draw in)`; `rhi_gl: start screen: off (ICO_GL_START_SCREEN=0) ...`. Not verified on any
hardware: whether a clear and a swap on the device's context during a compile on the shared
context waits on NVIDIA or Windows drivers is what the slow-draw line would show.
