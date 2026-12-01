# What a loss or a crash names

What the log and the loss zip say about the drawing a device loss or a crash
stopped, beyond the pass ring ([RENDER.md](RENDER.md)) and the loss dump's
game frames: the copies of the start-up checks' own frames, the draw shape
audit of the optional GPU paths, the app's own system log lines on Android,
and what an Android player is told about the phone's own bug report. Every
part only reads what the renderer and the system already hold: no GPU work is
added, nothing drawn changes, no setting reads or writes anything.

Sources: `port/render/rd_loss_test.c` (`rd_loss_test.h`,
`rd_loss_test_pick.c`), `port/render/rd_shape.c` (`rd_shape.h`,
`rd_shape_live.c`), `port/platform/system_log.c` (`system_log.h`),
`port/platform/bugreport_words.c` (`bugreport_words.h`),
`port/platform/gsl_faults.c` (`gsl_faults.h`), the loss dump in
`port/platform/window_loss.c`, the run before's lines in
`port/platform/exit_info.c`. Tests: `rd_shape`, `rd_loss_test_pick`,
`system_log`, `gsl_faults` ([TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md),
[TESTING_PROGRAMS_2.md](TESTING_PROGRAMS_2.md)).

## The start-up checks' frame copies

The start-up self-tests replay frames the renderer builds itself (frame
number 0) and free them when they return, so a device loss inside one left
the loss dump with nothing to write ("no lost frame could be named (the
backend names no submission and the renderer holds 0 frames)", issue 179).
Now every replay of a frame numbered 0 that is not presented, until the
first replay of a game frame, is first copied into memory in the dump's
format (the bytes an `.rddump` holds: the command lists, the payload, the
textures, the meshes with their vertex streams and index lists, the target
records), on the thread that hands the replay over and before it does.

- Bounds: at most 4 MiB a copy (a bigger one is counted, not kept), three
  held (`RHI_FRAMES_IN_FLIGHT` + 1: the GPU is never further behind), the
  oldest replaced. The checks' frames are small: the largest, the index
  compaction's own test, is about 0.5 MB by its construction (8192 vertices
  of three quadwords and 24192 index values; not measured on a device).
- Each copy takes its replay's number after the replay (the pass ring's
  newest); a copy whose replay never began (the device already lost at its
  slot's wait) is dropped: it never reached the GPU.
- The copies are freed at the third replay of a game frame (every check's
  work is fenced by then) and at the renderer's shutdown, with one line:

```
rd: start-up check copies for the loss dump: 41 made (0 over 4096 KB, 0 not made), the largest 512 KB, 9.8 ms in all (the longest 0.61 ms); the 3 held freed as play went on
```

- What the GPU made of a frame (the VU pre-pass record, the compacted
  index lists) is not copied: a replay of the copy makes it again, and the
  compaction's plan is in the shape lines below.

At a loss the dump says which copies it holds and which one the backend
names (the submission whose wait failed, else the first not seen finished,
else, when the backend names none, the newest as a guess):

```
window: loss dump: start-up check copies: 3 held, oldest first: replay 27 (the discard-free twins' start-up test, 6 KB), replay 28 (the discard-free twins' start-up test, 6 KB), replay 29 (the discard-free twins' start-up test, 6 KB); the lost one is replay 29 (the newest copy: a guess, the backend names no submission)
window: loss dump: start-up check copies: none held (41 made, all freed as play went on)
window: loss dump: writing the start-up check copy of replay 28 to <logs>/loss-<stamp>-check-r28.rdtest
```

They go into the loss zip as `loss-<stamp>-check-r<replay>.rdtest`, beside
the game's frames when the named submission is a copy's, alone when the
renderer holds no game frame:

```
window: loss dump: no frame of the game; 4 files (the start-up check copies and the system log lines above) written to <logs>/loss-<stamp>.zip in 0.2 s
```

The `.rdtest` name keeps them out of the next start's loss bisect, which
replays only the zip's `.rddump` entries: no new GPU work follows a loss in
a check. `rd_replay_tool` reads an extracted `.rdtest` as it reads an
`.rddump`.

## The draw shapes of the optional GPU paths

On issue 179's Mali-G52 the index compaction's own start-up test passed
on a shape play almost never draws: one compacted draw a pass, its smallest
index value 0. Play draws several a pass, most with a smallest value that is
not a multiple of 4, and draws made of fillers alone. The audit notes, on
the CPU, from what the renderer holds already:

- every indexed draw that reads the compaction's list (its first index,
  count, and the plan's raised range of values: no list is scanned; a
  merged run is the one draw the GPU gets);
- every draw pass that takes a discard-free twin;
- every VU draw of an entry the zero-area cull marks;
- the compaction's planned draws whose every triangle the keep stage left
  out, from the counts it already reads back two frame slots later (one
  `uint32` a planned draw is kept beside the readback copy; a replay whose
  slot never came round has none).

Per render pass (the pass ring's sequence number): draws by path, the
compacted draws whose first index or smallest value is not a multiple of 4,
the least first index, the least and greatest value, the lists. Kept: a ring
of the last 32 such passes, a tally per start-up test (by the attempts'
names and the VU pre-pass record's test, which holds the compaction's own),
one for play; replays of other frames the renderer builds are in neither.
Cost: one uncontended atomic exchange and a few integer stores a noted draw,
about 3 KB of static data.

When a start-up test's replays end (play or another start-up test begins; another check's replays between its own end nothing), its coverage line:

```
rd: shape coverage: the VU pre-pass record's start-up test: drew 6 render passes; compacted 6 draws (0 passes with 2 or more, 0 with a first index and 0 with a smallest value not a multiple of 4, 0 of 24 planned draws read back all fillers); twins 0 draw passes; zero-area cull 0 draws; play so far: 0 render passes; compacted 0 draws (...); twins 0 draw passes; zero-area cull 0 draws
```

followed, when play has drawn a class the test did not, by `; play has
drawn what this test did not: <classes>`. In every 10 s block that drew any
(after `window: index compaction: ...`'s place, before it):

```
window: optional paths' draw shapes in the block: 2 render passes; compacted 8 draws (2 passes with 2 or more, 6 with a first index and 6 with a smallest value not a multiple of 4, 1 of 8 planned draws read back all fillers); twins 0 draw passes; zero-area cull 2 draws; play has drawn what no start-up test drew: draws of entries the zero-area cull marks
```

The classes' words: `compacted draws`, `two or more compacted draws in one
render pass`, `a compacted draw's first index not a multiple of 4`, `a
compacted draw's smallest value not a multiple of 4`, `planned compacted
draws of fillers alone`, `draw passes through a discard-free twin`, `draws
of entries the zero-area cull marks`; `nothing` for none. At a loss, before
the copies' line:

```
rd: shapes at the loss: the last 3 render passes with a draw of an optional path (of 3), oldest first; the replays now: the discard-free twins' start-up test
rd: shape pass: replay 28, frame 0, in the discard-free twins', pass 500, lists 0: compacted 7 (first index from 0, values 0..104, 5 first and 5 smallest not a multiple of 4), twins 7, zero-area cull 0
rd: shapes at the loss: the discard-free twins' start-up test so far: <tally>
rd: shapes at the loss: play so far: <tally>
```

## The app's own system log lines (Android)

Libraries in the game's process write to Android's log, not to the game's
log file: the user-space graphics driver among them (Qualcomm's under the
tag `Adreno-GSL`, as in a published logcat of a Vulkan app on an Adreno,
[stackoverflow.com/questions/61402160](https://stackoverflow.com/questions/61402160);
what Arm's Mali driver writes there is not documented anywhere found), the C
library's `Fatal signal` line, the Java runtime's.

What an app may read, with no permission: logd gives a reader without log
credentials only its own uid's entries (AOSP
`system/logging/logd/SerializedLogBuffer.cpp`, `FlushTo`: `if
(!writer->privileged() && entry->uid() != writer->uid()) continue;`), and
every app may run `logcat` and connect to logd's reader socket (AOSP
`system/sepolicy/private/app.te`: `read_logd(appdomain)`; the macro in
`public/te_macros` allows `logcat_exec` and the `logdr` socket). `READ_LOGS`
is never asked for. The kernel's log, where the GPU kernel driver writes its
fault record, is closed to every app (`app.te`: `neverallow appdomain
kernel:system { syslog_read syslog_mod syslog_console };`): only the
system's own bug report holds it
([TROUBLESHOOTING.md](../TROUBLESHOOTING.md#adding-the-phones-own-bug-report)).

The command: `logcat -d -b main,system,crash -v threadtime --pid=<pid> -t
2000 ico-pc:S '*:V'` (the game's own tag left out: its log file has those
lines), the output's last 256 KiB from a line's start, after a header line.
One `logcat` process at a loss and at the start after a run that did not
end cleanly; nothing else, and nothing off Android (there the game's stderr
is its log, and a driver's messages to stderr are in it).

- At a loss: `loss-<stamp>-system-log.txt` in the loss zip.

```
window: loss dump: the app's own system log lines: 214 lines, 31 KB (0 KB older left out) in 85 ms, to <logs>/loss-<stamp>-system-log.txt
window: loss dump: the app's own system log lines not read: logcat gave no line (exit status 0)
```

- At the start after a run whose last-run file says it did not end cleanly
  (a crash, a loss, a hang, the watchdog, or no end written): the run
  before's pid read (logd still holds its lines while the system's log ring
  does), to `logs/system-log-previous.txt`, which the next report zip holds
  ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md)); the file of an older
  run is removed at every start first.

```
ico_pc: the run before's own system log lines (pid 21877): 1310 lines, 188 KB (0 KB older left out) in 140 ms, to system-log-previous.txt
ico_pc: the run before's own system log lines (pid 21877) not read: logcat gave no line (exit status 0)
```

A crash's own report zip is written in its signal handler, where no process
can be started: its system log lines reach the next start's file instead.

### The GPU driver's fault lines

Qualcomm's user-space driver logs a line under `Adreno-GSL` when the kernel
driver (KGSL) answers a submission (`IOCTL_KGSL_GPU_COMMAND`) with an error.
KGSL's dispatcher answers `EPROTO` (errno 71) to a context's first
submission after it recovered a GPU fault on that context (a hang it
detected and replayed or skipped), and `EDEADLK` (errno 35) to every
submission of a context it gave up on (invalidated), which the Vulkan
driver reports as `VK_ERROR_DEVICE_LOST` (the Pixel 4 XL's kernel,
`android.googlesource.com/kernel/msm`, branch
`android-msm-coral-4.14-android12`, `drivers/gpu/msm/adreno_dispatch.c`:
`adreno_dispatcher_queue_cmds` returns `-EPROTO` after
`test_and_clear_bit(ADRENO_CONTEXT_FAULT, ...)`, set by `retire_cmdobj`
for a command that took fault recovery, and `_check_context_state` returns
`-EDEADLK` for `kgsl_context_invalid`; the fault timer polls every 200 ms,
`_fault_timer_interval`). A fault the kernel recovers without a loss
leaves no other trace an app can read (the kernel's log is closed to it),
so each file of the app's own lines is counted, the times from the file's
first stamped line, the first four of each kind
(`port/platform/gsl_faults.c`, `gsl_faults.h`):

```
window: loss dump: the GPU driver's lines: 2 GPU faults the kernel driver recovered (a submission answered EPROTO, errno 71) at 1.34, 1.76 s; 2 submissions refused after it gave the context up (EDEADLK, errno 35: the device lost) at 2.61, 2.61 s; 0 other failed submissions (errno 0); times from the run's first system log line, in 78 lines
ico_pc: the run before's GPU driver lines: no GPU fault the kernel driver recovered and no submission it refused in 54 lines (no Adreno-GSL submission error: none on this driver, or not Qualcomm's)
```

Every start on Android also says how long before it the previous process
ended (Android's exit record of the run before, against this start's
clock) and whether that process's `/proc` entry is still there; the kernel
driver frees the ended process's GPU work and memory after that, which no
line measures:

```
ico_pc: the previous process (pid 4610) ended 0.7 s before this start (Android's exit record against this start's clock); its /proc entry gone (the kernel driver frees its GPU work and memory after that, not measured here)
```

A fault seen this way names no draw: the stall lines (`GPU clock: replay N`)
and the timestamp restart (`the clock went back`) in the game's own log
place it among the replays.

### The hung replay's new pipelines

A stalled replay's list 0 line ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md),
"The hung list's pipelines") is followed by a line over every list and the
pre-passes: the pipelines the replay bound (`rd_pipeline.c`
`rd__set_pipeline`, after its turns: the object the GPU runs) that were first
bound in it or the 2 replays before, each with the list it was bound in, its
binds and how it was made (`port/render/rd_perf_rare.c`
`rd_perf_rare_new_text`, kept by `rd_perf.c` `rd__perf_bind_note`; the words
after "made" are `rd_check_diag.c` `rd__cdiag_origin_text`'s, or "outside the
pipeline cache (a unit's own object)"):

```
rd: GPU clock: replay 331's pipelines new to it (every list): 2 of the 31 it bound in 296 binds first bound in it or the 2 replays before: pipeline 1048700 (vu_main_vs/vu_np_ps) first bound in replay 331, here first in list 5, 3 binds, made in the twins' queue's batch of 7 on 1 thread in 0.0 ms; ... (stall line 1 of the run)
```

The Pixel 4 XL's GPU hangs, three that lost the device and three it
recovered, came at the first draws of pipelines made just before, one of
them in the pass holding lists 3 to 6, which the list 0 line does not see.
Those the log could name were made on several threads at once, which the
device table's `adreno-640-qualcomm` row answers with compiles one at a time
([RHI.md](RHI.md), "One compile at a time"). A hang whose new pipelines were
all made alone or on 1 thread refutes that inference. CPU data only: a few
stores a bind, nothing asked of the GPU.

## The phone's own bug report

Android's end boxes (a crash, the watchdog, a GPU hang: `diag_host.c`
`fatal_text`; a device loss: `window_host.c`) end with a paragraph that
tells the player how to add the phone's bug report and what it holds (the
system's logs, the apps installed; Android's own confirmation says bug
reports "may include data you consider sensitive (such as app-usage and
location data)", AOSP `frameworks/base/packages/Shell` `strings.xml`
`bugreport_confirm`). The words are byte copies appended after the box's
existing `snprintf` (the crash box is made in its signal handler: no new
kind of call there). The steps for players:
[TROUBLESHOOTING.md](../TROUBLESHOOTING.md#adding-the-phones-own-bug-report)
(Android's: [developer.android.com/studio/debug/bug-report](https://developer.android.com/studio/debug/bug-report)).
