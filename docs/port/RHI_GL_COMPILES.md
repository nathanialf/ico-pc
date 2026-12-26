# OpenGL's shader compiles and its start screen

How the OpenGL backend ([RHI.md](RHI.md#opengl)) makes its shaders without holding the window:
the compile thread, the limit that follows the compile's progress, the modules compiled after the
start, an abandoned compile's end, the tests' hold, the program cache that keeps the linked
programs between runs, and the lines, then the backend's own progress screen. The wait hooks are [RHI.md](RHI.md#wait-hooks)'s; the start-up shader set and its count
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
  `ico_gl_compile` makes the new one current without a surface where the context's own kind
  allows it, else on its own window (`port/rhi/gl/gl_current.c`, `gl_current_take`). The kind is
  read on the window's thread with the device's context current (`gl_ctx_kind_read`): an EGL
  context (SDL has an EGL display and `eglGetCurrentContext` answers the device's context) whose
  display has EGL 1.5 or `EGL_KHR_surfaceless_context` and whose OpenGL is 3.0 or later (OpenGL
  ES: `GL_OES_surfaceless_context`). A GLX, WGL or macOS context is never asked to go current
  without a surface. The rule does not lean on SDL refusing the call: `SDL_GL_MakeCurrent`
  refuses a NULL window only while its video device's `gl_allow_no_surface` is false,
  `SDL_EGL_CreateContext` sets it and nothing clears it, so after one EGL context in the process
  (an OpenGL ES try of Automatic's search, a switch through OpenGL ES) the call for a GLX context
  reached `X11_GL_MakeCurrent`, which reads the NULL window: a crash
  there (`SIGSEGV ... at libSDL3.so.0 ... reading address 0x188`, last step `window: switch to
  opengl: starting the renderer`) at Options > Graphics > OpenGL > Apply after an Automatic start
  on a system of software renderers, and at every start without a Vulkan driver. Test:
  `rhi_gl_current` (a fake of SDL's make-current with that flag, whose GLX driver counts a NULL
  window as the fault). On OpenGL ES, where SDL makes no second
  window (Android), the context is made through EGL instead (`gl_egl_make`): SDL's display and
  config (`SDL_EGL_GetCurrentDisplay`, `SDL_EGL_GetCurrentConfig`), `eglCreateContext` sharing
  the device's context at its OpenGL ES version, current on the thread without a surface where
  EGL offers `EGL_KHR_surfaceless_context`, else on a 1x1 pbuffer of the same config. Before it,
  the context made for the game's window could not go current on the thread (the window's thread
  holds that surface current, and EGL lets a surface be current on one thread), so a Pixel 4 XL
  compiled all 150 start-up shaders on the window's thread (`no compile thread (its context could
  not be made current on the thread)`). The tests' `ICO_GL_FAKE_NO_HIDDEN_WINDOW=1` makes no
  hidden window (ctest `rhi_gles_compile_thread_egl`). Only when neither can be made does the
  context go current on the game's window, with a line saying so. A report on Mesa's Intel
  driver (HD Graphics 2500) ended in a crash at close inside the Vulkan driver's swapchain destroy
  after an abandoned compile whose context had been current on the game's window, which the switch
  had destroyed under it; whether that caused the crash is not proven, so the thread does not
  share the game's window. The thread keeps its own copies of the entry points it calls, the
  program cache's among them (`rhi_shutdown` clears `glf`). Its context counts as current only when it answers
  (`glGetString(GL_VERSION)` on the thread): SDL 3.4's EGL drivers that do not allow a context
  without a surface release the context and still return success for a NULL window (seen with
  its offscreen driver on Mesa: every compile on the thread then returned no program), so the
  thread then goes current on its hidden window. Its context current within 5 s, or the thread
  is left.
- `rhi_create_shader` hands it the text (`gl_compile_program`); the thread makes the program (from
  the program cache where it holds this text's, **Between runs** below), reads its link status and
  its log, and calls `glFinish` so the program is complete before the device's context uses it.
  The calling thread waits in 50 ms slices with the hooks' pump between them.
- **The limit follows progress, not time** (`port/rhi/gl/gl_cpu_clock.c`). The same report's
  driver took 49 to 54 s for one 314 KB vertex shader, on the CPU the whole time, and was given up
  on at the 15 s limit. A compile is now given up on only after `limitNs` (the GPU hang limit)
  without progress, judged in 1 s windows. **Progress is the judged compile thread's own work and
  nothing else**: its own CPU clock at 10 % of a core or more in a window; any other window is
  idle, and idle time adds up. The process's other threads never count: they hold the port's other
  compile thread (the start-up thread and the after-the-start thread compile at the same time, a
  VU module on a core for most of a minute on that driver), the render thread, the game's threads
  and the sound, and no portable clock tells a driver's helper threads apart from them. Counting
  them, as a first version of the rule did (at half a core or more), let a start-up compile blocked
  in the driver count as alive for as long as the other thread compiled, and a module a pipeline
  waited for in play count as alive for as long as the game kept a core busy, which could be for
  ever. Where the judged work has no thread clock the limit is the wall time, the rule before the
  clocks: a system that offers none, and the driver's own parallel compile polled from the calling
  thread (below), whose work runs on the driver's threads. A driver that compiles inside
  `glCreateShaderProgramv` on helper threads of its own while the calling thread waits idle is
  therefore given up on at the limit of wall time, as before the clocks. The process's other
  threads' CPU time is still read and written in the lines beside the thread's, for the reader of
  a log. The thread's clock is `pthread_getcpuclockid` (Linux, Android), `GetThreadTimes` on a
  handle opened from the thread's ID (Windows), `thread_info` on its Mach port (macOS); the
  process's is `CLOCK_PROCESS_CPUTIME_ID` or `GetProcessTimes`. The rule is a pure function of the
  clocks (`gl_progress_step`), tested on made-up clocks and on a spinning and a sleeping thread
  (`rhi_gl_cpu_clock`), and on llvmpipe with a held compile while another thread holds a core
  (`rhi_gl_compile_hold_others`, `rhi_gl_compile_hold_later`). A compile thread that keeps using
  the CPU is waited for as long as it does (the report's driver returned after 49 to 54 s of it);
  the window keeps taking its events meanwhile, and each window with progress calls the wait
  hooks' `moved` (`gl_compile_moved`), which moves the switch's 60 s watch
  ([PLATFORM.md](PLATFORM.md#diagnostics)): a later report's driver took 58.8 s for one vertex
  shader during Graphics > Apply, and past 60 s on its next run, where the watch, which counted
  only shaders made, ended the run while the compile still worked.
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
  context destroyed, its own window destroyed and the extra library load released, with a line.
  **One still inside the driver at exit** stays, and so does what it holds: `ico_window_close`
  (`port/platform/window_host.c`) asks `rhi_left_in_driver` after `rd_shutdown` and, while any is
  left, does not call `SDL_Quit` but quits every SDL subsystem except video, because SDL's video
  quit (SDL 3.4 `SDL_VideoQuit`) destroys every window still open, including the thread's hidden
  one, unloads the OpenGL library whatever its load count (`gl_config.driver_loaded` set to 0, so
  the extra load does not hold it) and closes the display connection the thread's context uses;
  a driver call that returned after that would run in unmapped code or on a closed display. The
  game's window is kept too where the left thread's context is current on it (no hidden window
  could be made). The process's end takes all of it. The failed-start paths that end SDL
  (`ico_window_open`) and the backend's own video (`gl_device.c`, the tests without a window) do the
  same. Line: `window: N OpenGL compile thread(s) still inside the graphics driver (given up on):
  SDL's video left to the process's end (its windows, the OpenGL library and the display
  connection kept)`, and `window: the game's window left to the process's end (...)` where it
  applies. A switch or a failed start that destroys the game's window still destroys it under a
  thread left on it; that happens only where no hidden window could be made, and the line at the
  thread's start says so.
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
  rule), which compiles them in the order asked while the start goes on. On OpenGL ES the second
  thread's queue is held while the start-up thread has a module queued or compiling, unless a
  pipeline waits for one of its modules (`gl_compile_later_held`, the line `shaders after the
  start: held while the start-up shaders compile`): on a Pixel 4 XL (Adreno 640) the first run
  with both threads took 88.4 s to the start screen's end against 59.3 s with the start-up thread
  alone, `vu_particle_vs` taking 4.49 s on 0.196 s of its thread's CPU (0.116 s on 0.115 s
  alone) while another thread held a core, so the driver ran one compile at a time and the start
  waited behind the VU modules (ctest `rhi_gles_compile_hold_order`). The first pipeline that
  names one (`gl_pipe_create`) moves its job to the front of the queue and waits for it with the
  same pump and limit; a module the thread could not make fails that pipeline. A module whose
  compile the thread was left inside (a wait for another module queued behind it gave the thread
  up) is the thread's: the pipeline that asks for it fails at once and the job is marked dropped,
  never freed, since the thread writes to it should the driver return and frees it then (line
  `rhi_gl: shader <name>: not made (its compile was left inside the driver on the after-the-start
  thread, given up on; the thread frees it if the driver returns)`); a merge build's
  failure turns the merge off, `rd_pipeline.c keepPipeline`, as on Direct3D 11). Waiting, not
  skipping the draw, was chosen: a skipped draw could leave the picture without that mesh for as
  long as the compile takes, a minute on that driver; the wait is the same as Direct3D 11's modules
  compiled at their first pipeline. Tested: the rule over every vertex shader (`rd_later`); the
  waits themselves only on llvmpipe's start and in a player's log.
- Without a thread (`ICO_GL_COMPILE_THREAD=0`, or no shared context) and with
  `KHR_parallel_shader_compile` or `ARB_parallel_shader_compile`, `glMaxShaderCompilerThreadsKHR`
  is set to the driver's choice and the calling thread polls `GL_COMPLETION_STATUS_KHR` with the
  same pump and limit (the program deleted past it; no thread clock to judge, so the limit is the
  wall time); a driver that compiles inside `glCreateShaderProgramv` anyway still holds the thread.
  Without either the compile blocks.
- **The tests' hold**: `ICO_GL_COMPILE_TEST_HOLD=<shader>:busy|blocked|file:<ms>[,...]` (up to four)
  makes a compile thread hold that shader's compile for the time before the driver's, spinning on
  the CPU (busy: a slow compiler) or asleep (blocked: a driver that does not answer), or asleep while
  the file `ICO_GL_COMPILE_TEST_HOLD_FILE` names is there (file: the test ends the hold, so the
  machine's load decides nothing), with a line for each. The window build's `gl_compile_hold_busy` and `gl_compile_hold_blocked` tests and the
  headless `rhi_gl_compile_hold_busy`, `_blocked`, `_later` (the after-the-start queue's take and
  abandon paths, the module left inside the driver, `rhi_left_in_driver`, a pipeline's wait while
  another thread holds a core) and `_others` (a start-up compile held asleep while the other
  compile thread works) use it under Xvfb ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).

- **A driver that compiles at the first draw** (`port/rhi/gl/gl_warm.c`, issue 243). Mesa's virgl
  hands a shader to the other side of the machine and calls the program linked: the link status is
  the guest's own, `GL_COMPLETION_STATUS_KHR` is always true (the extension is listed, the driver has
  no completion call behind it), and the graphics driver on the other side (Mesa's iris compiles on
  threads of its own after its link) is waited for by the first draw that names the program, the
  whole virtual device standing still. On such a device (the renderer's name begins with `virgl`;
  `RhiLimits.firstDrawCompiles`) every pipeline with a program of 64 KB of text or more (`GL_WARM_TEXT`: the
  3D programs, 300 KB each, took seconds there; the 200 small ones a moment each at their first use and
  minutes together at the start) is drawn with once when it is made: three vertices in
  its own state into a 4x4 target of its own formats, everything the shaders read zeros, then a fence
  waited for as a frame's is. The compile is then the pipeline's creation, as on the other graphics
  APIs: the start-up set and the self-tests count it (the screen moves from one pipeline to the
  next; it cannot while the device stands still), and play finds its programs ready. A pipeline made
  inside an open pass leaves the pass's state as it was (`gl_cmd.c` `gl_cmd_warm_draw`). While one
  is waited for, the compile threads wait behind it without using the CPU, so there a compile too is
  given the longer time ([RHI.md](RHI.md#opengl)) and not the hang limit. The watchdog counts each
  such creation as a call of its own (`rhi_patience_call`): one that does not return at all ends the
  run as a graphics hang, in the start, in a change of the graphics and in play. A careful start-up
  set is not stopped by a slow batch there, and a start closed inside one takes no step the next time
  (its note begins `first draw: `; the same pipeline three starts in a row is left out of the first
  draws, [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md)). Lines: `rhi_gl:
  first draws: this is a virtual graphics device: ...` at the start; `rhi_gl: pipeline <name>'s first
  draw (<vertex>, <fragment>) took N s: the driver compiled it there (first draws so far: ...)` from
  0.5 s; `rhi_gl: first draws: N pipelines drawn with when made, N s in all, the longest N s (...),
  ...` at the end. `ICO_GL_FAKE_LATE_COMPILE_MS=<ms>` (the tests) takes any driver as such a one and
  holds each program pair's first draw for the time; `ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS=<ms>` makes the
  draw's call itself take it. Tests: `rhi_gl_first_draw`,
  `rd_first_draw_{layout,tex,fog,selftest}`. Not covered: a state set after the pipeline (a dynamic
  blend, a texture's view) that makes the other side compile again; that is waited out in play.
- **A dual-source blend function that stays** (`gl_host_blend`, `port/rhi/gl/gl_cmd.c`). virgl sets
  the blend functions on the other side only with blending on, so the function of the last blended draw
  stays there; and a draw into more than one colour target under a dual-source function is
  `GL_INVALID_OPERATION`, blending on or not (`GL_ARB_blend_func_extended`). The other side refuses
  the draw and this side is told nothing: the VU pre-pass's draws into its three targets drew nothing
  behind the first glyph, its self-test read a black picture, and the pre-pass was off on every such
  device. Before a pass of several targets a point is now drawn into a small target of the
  backend's own with a plain function (`gl_warm_plain_draw`), only where a dual-source draw came
  since the last one. virglrenderer's log on the other side names a refused draw (`context error
  reported ... Unknown 1282`). Test: `rhi_gl_first_draw` with `ICO_GL_FAKE_DUAL_KEPT=1` (said once in
  the log), under which
  the backend refuses such a draw as the other side would.
- **The pre-pass's self-test there** compares two programs that virgl translated apart, without GLSL's
  `precise`: up to one byte in a thousand may be one level off (35 of 98304 on virgl over llvmpipe),
  and the log says how many. A failed test's next line says how far the pictures differ and how much
  of the first replay's record is 0 (all of it: the draws into the record were refused).
- **Between runs** the backend keeps the programs it links in a file of its own, the program cache
  (`port/rhi/gl/gl_binprog.c`; the file and its rules `gl_bincache.c`, `gl_bincache.h`). The
  driver hands a linked program back as bytes (`glGetProgramBinary`, core in OpenGL 4.1 and OpenGL
  ES 3.0) and takes them again without compiling (`glProgramBinary`). A driver whose own disk
  cache keeps nothing compiles every program again at every start: a report's Intel HD Graphics
  2500 under Mesa 25.0.7 took 49 to 59 s for one 300 KB vertex shader on two runs in a row, and a
  phone's compiler cannot be tuned by the game. The cache serves both profiles.
  - **The file**: `programs.glcache` (OpenGL ES: `programs.glescache`) beside the Vulkan cache file
    the window names (`rhi_set_pipeline_cache_path`: the [user folder](ARCHITECTURE.md#terms), the
    app's cache folder on Android). One file per profile whatever the shader set or the build, since
    each entry is found by its own inputs. A test's path gets `.gl` or `.gles` appended and nothing
    beside it is touched. The file holds a header (`ICOGLBIN`, the format `GL_BINCACHE_VERSION`,
    the entry count, the number of the run that wrote it, the build number, the driver text, the
    text of the build that wrote it), the entries (a key, the driver's binary format, the run and
    the build number that last used it, the bytes) and the seal of everything before it
    ([RHI.md](RHI.md)'s **The pipeline cache's seal**, `rhi_cache_seal.c`). It is written to
    `<path>.tmp`, put on the disk, then moved over the file in one step, so a run the system ends
    mid-write leaves the old file or the new one.
  - **The key** is what the driver makes the binary from, and nothing of the build:
    - the driver text, for the whole file: `GL_VENDOR`, `GL_RENDERER`, `GL_VERSION`,
      `GL_SHADING_LANGUAGE_VERSION` and the profile. Any of them different (a driver update, another
      GPU, the other profile) drops the whole file with a line naming the one that changed;
    - the driver's binary format, per entry: an entry whose format is none of those the driver
      lists (`GL_PROGRAM_BINARY_FORMATS`) is dropped at the start with a line;
    - the program's inputs, per entry: the stage, two 64-bit hashes and the length of the
      program's final text, after every rewrite (the version line, the y flip, the `gl_PerVertex`
      block, `gl_resource.c`, and on OpenGL ES the varyings padded for a pipeline's pair,
      `gl_pipeline.c` `gl_es_pair_programs`, so on OpenGL ES each program the pipelines actually
      link is an entry of its own), and the link word: a hash of the program parameters set before
      the link (`gl_binprog.c` `k_linkParams`, `GL_PROGRAM_SEPARABLE` and
      `GL_PROGRAM_BINARY_RETRIEVABLE_HINT`; the load and the compile both set them from that one
      table, so a parameter added there changes every key). The backend sets no attribute, output,
      sampler or block binding through the API: each is a layout qualifier of the text, so a changed
      binding is a changed text. A program's name is not in the key.
  - **A new build** therefore loads every program whose inputs it left alone and compiles only
    those whose text differs or is new. The build is kept out of the key for the cost of having it
    there: with the build's commit in the driver text, a Pixel 4 XL (Adreno 640, OpenGL ES 3.2)
    spent 109.88 s of a 126.4 s first start after an update compiling 140 start-up shaders the
    update had left alone, against 6.7 s for the start after it.
  - **How a stale binary is kept out**: a shader changed under the same name has another text and
    so another key (the old entry is never asked for); a changed binding likewise; another program
    parameter in the code is another link word; a driver update changes `GL_VERSION` (the file is
    dropped) and, where a driver updates without changing its strings, the driver's own check of
    the binary is what is left (the OpenGL 4.5 and OpenGL ES 3.2 specifications, 7.5 Program
    Binaries: a load may fail where the implementation finds a change of hardware or software
    configuration since the binary was made): `glProgramBinary` then leaves the link status
    false, the entry is dropped and the program compiled from its text (the refused line);
    another GPU changes `GL_RENDERER`. Two texts of one stage and length agreeing in both hashes
    by chance is the remaining case (`gl_bincache_key`: two 64-bit hashes).
  - **What the builds have stopped using** is dropped at a write. The file counts builds (the build
    number, raised by one when the file loaded was written by a build of another commit text);
    each entry holds the number of the build that last loaded or made it; at each write an entry
    that neither this build nor the `GL_BINCACHE_BUILDS_KEPT` (1) before it used is dropped
    (`gl_bincache_prune`, counted in the save's line). One build is kept because a room's programs
    are made in play, long after the start's write: what the last build used and this one has not
    reached yet stays. A program's first use by a new build marks the file to be written.
  - **The build-keyed files** (format 1, named `pipelines-<key>.glcache` or
    `.glescache`, one per shader set) are read once and taken over, not dropped: their entries were
    keyed by the same two hashes and length of the same final text and the stage, and every one was
    linked with the two program parameters above (`gl_bincache_link_first`; the code that made them
    set nothing else), so where their five driver lines are this driver's each entry is taken with
    that link word and is found by today's key of the same text. The old files are removed after
    the first write of the new one. With other parameters in `k_linkParams` those entries are not
    found and are dropped as unused (`rhi_gl_bincache_run` fails first to say so).
  - **Making a program** (`gl_prog_begin`, `gl_prog_end`, on whichever thread compiles: the
    compile thread, the after-the-start thread, the calling thread with the parallel poll or
    without either). With the cache on, the program of a key the file holds is made with
    `glProgramBinary` on a separable program; a binary the driver refuses (link status false
    after it) is dropped from the cache, counted, named in the log (the first 8) and the program
    compiled from its text. Any other program is compiled by hand: `glCreateShader`,
    `glCompileShader`, a program marked separable and `GL_PROGRAM_BINARY_RETRIEVABLE_HINT`, then
    attached and linked (`glCreateShaderProgramv` links inside the call, too late for the hint);
    the log of a failed one is the shader's then the program's, as `glCreateShaderProgramv` gives
    it. A linked program's binary goes into the cache. With the cache off (no path, as in the
    tests and tools, or no binary format) a program is made with `glCreateShaderProgramv` as
    before.
  - **A program from the cache is no compile**: it is not in the compile counts, the
    `compiled in` lines or the `shaders: N compiled` summary. A compile thread's slow line for a
    text the cache holds reads `loading its program from the program cache (or compiling it,
    should the driver refuse it)` in place of `compiling`. The hold, the limit, the pump and the
    progress watch are the same for a load as for a compile, and the switch's watch still moves
    with each shader made (the dispatcher's `made` hook).
  - **When it is written**: at each `rhi_pipeline_cache_save` (the window's after the start-up
    set, the renderer's batches) and at `rhi_shutdown`, only when an entry was made, dropped,
    evicted or first used by a new build since the last write. Past `GL_BINCACHE_MAX_BYTES` (64 MB) of binaries, the entries
    the fewest runs ago used go first (a tie goes to the earliest kept), with the count in the
    save's line. One binary past `GL_BINCACHE_ENTRY_MAX` (16 MB) is not kept. A file larger than
    `GL_BINCACHE_FILE_MAX` is not read. A file whose seal, header, counts or sizes do not hold is
    dropped whole with one line and the cache starts empty. The cache is held in memory for the
    device's life.
  - **Off**: without a path, and where the driver offers no program binary format
    (`GL_NUM_PROGRAM_BINARY_FORMATS` 0). Mesa's gallium drivers offer their one format exactly
    when their own disk cache was made (Mesa 25.0.7 `src/mesa/state_tracker/st_extensions.c`), so
    where Mesa's cache is off the game's is off too. The start's line `rhi_gl: shader cache: ...`
    (`gl_cache_note.c`) says what the driver reports, with the variables that turn Mesa's off or
    move it (`MESA_SHADER_CACHE_DISABLE`, `MESA_GLSL_CACHE_DISABLE`, `MESA_SHADER_CACHE_DIR`,
    `XDG_CACHE_HOME`, `INTEL_DEBUG`) as found. Example: `rhi_gl: shader cache: the driver offers 0
    program binary formats: Mesa's on-disk shader cache is off in this process
    (MESA_SHADER_CACHE_DISABLE not set, MESA_GLSL_CACHE_DISABLE not set, MESA_SHADER_CACHE_DIR not
    set, XDG_CACHE_HOME not set, INTEL_DEBUG not set; else a folder it cannot make, a Mesa built
    with the cache off, or a user ID not the real one); the game's own program cache needs such a
    format too and is off, so every start compiles every shader again` (ctest
    `rhi_gl_cache_note`).
  - **Lines**: at the start `rhi_gl: program cache: N entries, N bytes from <path> (driver
    <vendor>|<renderer>|<version>|<GLSL version>|<profile>; written by this build, "<commit>"|written
    by build "<commit>", this is "<commit>": each program is found by its own inputs, whatever the
    build[; the format before, read once: its entries taken by the same key of their text]); N
    program binary format(s)`,
    or `rhi_gl: program cache: empty (no file yet|an empty file|the file could not be read or is
    past the size limit at <path>): the programs this run compiles are kept for the next start
    (driver ...)`, or `rhi_gl: program cache: <path> dropped (<reason>; N bytes): starting empty`
    (the reason: the seal's words, `not a program cache file (no header)`, `format N, not this
    build's N`, `its header's counts are past the limits or the file`, `its driver text has no build
    line`, `an entry past the file's end`, `an entry's size is zero, past the limit or the file`,
    `an entry used by a build after the file's`, `two entries of one key`, `bytes after its last
    entry`), or `rhi_gl: program cache: <path> dropped (written for another driver: GL_RENDERER was
    "...", now "..."): starting empty`, or `rhi_gl: program cache: off: the driver offers no program
    binary format (the shader cache line says why), so every start compiles every shader`; for each
    file of the name before, `rhi_gl: program cache: N entries taken over from <path> (the name
    before, a file per shader set; written by build "<commit>"; each found by the same key of its
    text), N already held; the file is removed after the next write` or `rhi_gl: program cache:
    nothing taken over from <path> (the name before: <reason>); the file is removed after the next
    write`, then at that write `rhi_gl: program cache: removed <path> (the name before; this file is
    <path>)`; `rhi_gl: program cache: N entries dropped (their binary format is none of the N the
    driver lists now)`; `rhi_gl: program cache: the driver refused the kept program of <name>
    (format 0x..., N bytes): compiled from its text instead` (the first 8, the eighth ending
    `; further refusals are counted only`); at a save that has something new, and at the
    device's end when anything changed since the last line, `rhi_gl: program cache[ at the
    device's end]: N loaded from the cache, N compiled because their inputs changed or were new
    (N s of compile[: <name>, <name>, ...[ and N more]]), N refused by the driver, N not kept; N
    bytes written to <path> in N ms (N entries)|nothing new to write (N entries in <path>)|<path>
    could not be written (the file before kept)[; N dropped (N bytes) that neither this build nor
    the one before used][; N used longest ago dropped (N bytes) past the cap of 64 MB]`. The counts
    are the device's so far; the names are the first 8 (`GL_BINPROG_MISSES_NAMED`) programs
    compiled since the line before. `N s of compile` is the compiled programs' time from the
    driver's first call to the binary's read, on the thread that made them. A first start after an
    update that reads `270 loaded from the cache, 0 compiled` compiled nothing; one that names two
    shaders compiled those two.
  - **Tested**: the file's rules on the CPU (`rhi_gl_bincache`: the key with a changed text, a
    changed binding and a changed link word, a file read back whole, another build's file loaded
    whole and its entries found, the entries two builds left unused dropped, a file of the format
    before read once and written as this one, every truncation and every flipped byte of a file of
    either format, files sealed whole but wrong inside, 2000 fuzzed files, a driver change (the
    renderer, the version, the vendor, the profile), the formats, the merge, the eviction, the
    paths and the files of the name before), and on llvmpipe eleven devices in one process on each
    profile (`rhi_gl_bincache_run`, `rhi_gles_bincache_run`: every program compiled and kept, then
    every one loaded with the same bytes drawn, then the same through the compile thread and the
    after-the-start thread, then one binary damaged inside a sealed file, refused by the driver and
    compiled instead, then loaded again; then the file as another build wrote it, every program
    loaded; one shader's text changed under the same name, its programs compiled and its picture
    the new text's; the text before again, loaded; the format and name before at the window's
    path, every program loaded, the new file written and the old removed; the file as written two
    builds ago, the unused entries dropped; the start after it). Not run on any other driver:
    whether NVIDIA's, AMD's, Intel's Windows driver or a phone's take their binaries back, after
    an update as within a build, is what the start's and the save's lines would show.

Lines (written at once): `rhi_gl: shaders: compiled on a thread of their own (a context of the
same share group, without a surface|on a hidden 1x1 window of its own|made through EGL on SDL's
display and config, without a surface|..., on a 1x1 pbuffer of its own|on the game's window); the
window takes its events meanwhile; a compile is given up on after N s without progress (the GPU
hang limit|no limit; progress is the compile thread's own CPU, the wall time without its clock),
past it OpenGL does not start`, then for a context SDL made `rhi_gl: shaders: the compile
thread's context: not an EGL context (GLX, WGL or the system's own OpenGL): never asked to go
current without a surface|an EGL context that EGL and its OpenGL allow without a surface|...`,
or `rhi_gl: shaders: no compile thread (<why>); ...`;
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
window black for the whole compile, which reads as a hang. The renderer's start-up screen draws
with its own shaders and pipelines (`sprite_ui_vs`, `sprite_ps`, `font_ps`), which are among those
being made, and a frame needs the rest of `rd_init`, so the backend draws the same screen with no
shader, from the layout and rectangles both drawers share (`port/platform/start_screen.h`,
[PLATFORM.md](PLATFORM.md#the-start-up-screen)): the window's framebuffer 0 cleared black, the thin
bar at the bottom at the start's fraction (the shaders made, N - 1 of the set's M at shader N, are
the start's first segment, counted whether drawn or not, so the renderer's screen goes on from
there), the word `ICO` in 5 x 7 block letters in the centre box (the title letters' picture is a
hook, `drawPicture`, for a later textured-quad path), or during a switch the change's title
(`Changing the graphics`) in place of the word; and, once one compile has run 2 s, one line under
the centre: `Shader N for N s: the graphics driver is working` while the compile makes progress by
the rule above, or `Shader N for N s: no answer from the driver for N s` while it does not. Every
shape is a scissored `glClearBufferfv` (the scissor box kept, the colour mask opened through the
command code's cache, framebuffer 0 left bound as the present leaves it), then
`SDL_GL_SwapWindow`. Drawn when a shader of the set begins
and between the compile's 50 ms slices, the first after 250 ms of the set, then at most every
100 ms (the renderer's screen's timing); only with the hooks set, a surface, no stalled compile,
and before the first command list or pipeline (`gl_start_screen_end`). A draw during a compile that
takes 250 ms or more (a driver whose clear waits for the compile on the other context: the Pixel
4 XL's Adreno 640 on OpenGL ES held one 0.91 s, to the end of a 1.19 s compile) turns the draws
during compiles off, so the pump keeps running; between compiles the screen still moves. A compile
held over 1 s then tries one draw (one a compile), up to three slow draws in all: one that goes
through in under 250 ms turns the draws during compiles back on, a slow one holds the window's
events to that compile's end. The shaders' weight on the screen is a compile start's own when the
program cache had nothing at the first shader (`gl_binprog_loaded`). Without a compile thread or the parallel poll it moves between compiles only.
`ICO_GL_START_SCREEN=0` turns it off. Lines (direct): `rhi_gl: start screen: drawn after N s at
shader N of M (WxH; scissored clears, no shader: ...); then every 0.1 s at most, between compiles
and during one|between compiles only (each compile blocks the window)`; `rhi_gl: start screen: a
draw during the compile of shader N took N s (the driver held it for the compile; slow draw N of
at most 3): drawn between compiles[, and tried once in a compile held over 1 s| only for the rest
of the set]`; `rhi_gl: start screen: a draw tried during the compile of shader N (held N s) took N
ms: drawn during compiles again`; `rhi_gl: start screen: over at shader N of M after N s, N
screens drawn (the slowest N ms[, between compiles only after a slow one], N slow during a
compile, N tried again); the renderer's own screen from here on`; or `rhi_gl: start screen: not drawn (N shaders in N s: under 0.25 s, or no
window to draw in)`; `rhi_gl: start screen: off (ICO_GL_START_SCREEN=0) ...`. Not verified on any
hardware: whether a clear and a swap on the device's context during a compile on the shared
context waits on NVIDIA or Windows drivers is what the slow-draw line would show.
