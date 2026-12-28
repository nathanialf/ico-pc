# Reading a report

Run `tools/report_read.py` first on every report a player attaches, before reading the log by
hand. It reads what the log already holds and prints the tables a diagnosis starts from: which
build on which device and disc, how each run ended and what was running then, how the GPU's time
grew with the scene's load, which 10 s blocks showed fewer pictures than their CPU and GPU times
allow, the slowest stages, the stalls and, from the report's per-picture table, which pictures
were slow and which column explains each. The rest of the subject is
[PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-report-file)'s (what a report holds) and
[ANDROID_DIAGNOSTICS_LEDGERS.md](ANDROID_DIAGNOSTICS_LEDGERS.md)'s (the stall lines).

## Running it

```
python3 -I tools/report_read.py REPORT [--form-disc D] [--form-version V]
                                       [--form-platform P] [--form-gpu G]
                                       [--all-blocks] [--bucket K]
```

`REPORT` is the report zip as attached (read in memory, never unpacked), a folder holding its
files, or one bare log. A player's files are data: run it with `-I`, from a folder that is not the
report's, so nothing in the report can be imported. It uses the standard library alone.

- `--form-disc`, `--form-version`, `--form-platform`, `--form-gpu`: what the issue form says. The
  disc takes a region word (`pal`, `ntsc`, `jpn`, `kor`, `cn`, `jun26`, `aug6`) or a serial; the
  platform `windows`, `linux`, `macos`, `android`, `ios` or `steam deck` (Linux with the Deck's
  GPU); the GPU the words its name must hold. Each claim is checked against every run's log.
- `--all-blocks`: every 10 s block in the rate table, not only the marked ones.
- `--bucket K`: the triangle buckets of the load table, K thousand wide (4).

## What it prints

The sections come in this order. Each says what it could not find (`not found: no ... lines`), an
unknown line is skipped, and a section that fails on an input prints `== <section>: could not be
read from this input (...)` while the others still run.

1. **Identity**, per log: the version and commit, the start time, the platform (with Android's
   device line, and whether it ran as an AppImage), the GPU and its driver, the disc as the log
   names it, the game's rate from the 10 s lines (without a perf line, the median of the 10 s
   blocks' simulated vsync rates, so one block with resyncs does not set it), the graphics API, the video settings, the window
   mode, the display, the frame rate and the present mode. Then the lines of `report.txt` that say
   what ended the run, when it was written and the disc, then each form claim: `agrees`, `the log
   does not say`, or a line such as
   `MISMATCH: the form says disc 'pal', ico-pc.log says disc SCUS-97113 (the North American disc)`.
2. **How each run ended**, oldest first (`ico-pc-previous.log`, then `ico-pc.log`, then any other
   log), after the run before the oldest as that log's start lines tell it. For each run:
   - its own lines: the AppImage's unreadable end (not a crash); a crash with its signal and
     address, and `at exit: after the run's end began (line N: ...)` when an end-of-run line came
     before it with no 10 s block after it (else the last heartbeat's stage); the watchdog; a lost
     device, with `running then:` the attempts whose start-up self-test had begun with no verdict
     before the loss, the window's last start step and the last heartbeat; a clean exit; or no end;
   - the attempts' states at that moment: each attempt's newest state line (`on`, `off for the
     run`, `trying them`, ...) with its line number;
   - the quit's kind when the log names it; for an AppImage's crash after the end began in a log
     that does not, it says so;
   - the end as `last-run.txt` (for `ico-pc.log`) or `last-run-previous.txt` (for
     `ico-pc-previous.log`) has it, and as the next run's start lines have it, each naming a
     version that is not the log's;
   - then the attempts' mark files and the files not read (pictures, dumps, inner zips).
3. **Time against load**, from the `window: per second` lines: each second's median GPU span,
   bucketed by its median triangles a picture, for every kind together and then per stage kind
   (`play`, `scene`, `title`, `pause`, ...). A row holds the seconds, the GPU span's quartiles
   (the inclusive method), the share of seconds whose span is over the slot (1000 ms over the
   rate in force, below) and the longest present interval among them. A second takes the kind of
   its block's scene when its stage is the scene's, else the kind its stage last had (`?` when
   none). A log without per-second lines says so; its blocks are still in the rate table.
4. **Rate per 10 s block**: per block the shown rate (the presents line's presented fps), the
   rate in force, the picture's CPU time C and GPU time G, `1/max` = 1000 / max(G, C) and the
   expected rate min(rate in force, 1000 / max(G, C)). A block is marked `<0.9` when its shown
   rate is under 0.9 of the expected one; `short` is the expected less the shown. Without
   `--all-blocks` only the marked blocks are listed, after the counts.
   - The rate in force is the worst-second line's `of the R a second in force`; without it a
     numeric `framerate` (capped by the display), the game's rate for `framerate original`, the
     perf scene line's target, or the display.
   - C is the perf scene line's render thread's own CPU (`own`), else the `where:` line's
     (`where`), else the replays line's CPU less its fence waits and present calls (`replays`).
   - G is the perf scene line's GPU work (`work`), else the `where:` line's (`where`), else the
     replays line's GPU span (`span`).
   - `held`: the rules that held the in-between pictures in the block, as far as its lines say:
     `refused R` the present allowance's refusals (the presents line), `not idle N` the idle asks
     whose render thread was not idle by the step's deadline (the step rule line), and on the
     paced timer path `halved H, wake W (at most M ms, allowance A ms: from)`, the steps that
     halved the allowance's balance and the steps late by the pacer's wake alone, taken as on
     time, and the wake allowance the device measured with where it came from (a log before the
     measure: `wake W (at most M ms)`)
     ([the wake](DISPLAY_ALLOWANCE.md#the-rule)); `-` where the log has none of them. A block
     marked `<0.9` with many refusals and halvings is the allowance holding pictures the times
     allow.
5. **The slowest stages**, by their lowest block's shown rate over the rate in force: the blocks,
   the median and lowest shown rate, the median G and C and the marked blocks, ten at most.
6. **Stalls by kind**: the present stalls and each piece's stalls (`list 0`, `aura`, ...), with
   their count, median and longest time and the median of each over its block's median; then the
   classes of the `stalls by what coincided` lines summed over the run.
7. **Gameplay**: the game's event journal (`game: <event>: ...`, the event being the words before
   its first colon) and the values lines (`gameplay: ...`): per kind the count and the last three
   lines. The journal's lines are read by this form alone, so a journal line keeps it.
8. **Pictures**: first, per log, the 10 s lines' counts of the pictures on the GPU at each
   hand-over to it, summed over the run (the game thread's line, below). Then, from
   `pictures.txt` ([the per-picture table](#the-per-picture-table); a report folder's, a zip's or
   a bare table given as `REPORT`):
   - the rows, the pictures and the held rows, the time they span and the table's end line (none:
     the table was cut);
   - per stage (its number and layout kind), the presented pictures' shown interval: the count,
     the 10th, 50th, 90th and 99th percentiles (nearest rank), the longest, and how many are over
     twice the stage's median;
   - the pictures by `on_gpu` (the earlier pictures still on the GPU at their hand-over) and how
     many had two or more in flight (`on_gpu` 1 or more), with the rows where it was not
     measured;
   - the held (`H`) and left-out (`L`) rows by rule;
   - every presented picture whose interval is over twice its stage's median, with what explains
     it: of `queued_ms`, the CPU parts (`interp_ms` to `readback_ms`; not `cpu_ms`, their sum, nor
     `fence_ms`, which is inside `wait_ms` and `readback_ms`) and `gpu_ms`, the column furthest
     over its own stage median, named when that is at least a quarter of the interval's excess
     over its median; and the held rows since the presented picture before it, by rule (`held:
     step-miss x2 before it`). Both can be named; with neither, `no column explains it` and the
     column nearest to it.
9. **The split lines** ([RENDER_PERF.md](RENDER_PERF.md#the-split-lines)), per log over its
   blocks: the VU pre-pass's records that ended before the picture before ended (the counts
   summed, the lead weighted by each block's records that did; none at all reads as no record run
   beside the picture before's last work, or a driver that writes that stamp at the pipeline's
   end); the shadow levels' step and tent by level, a picture, and the stores by target, a
   picture, each block weighted by its timed replays (the stores: the entries each block named,
   the largest first, eight at most). Each part says when no block had its line.
10. **The bench** ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-bench-in-a-release-candidate)),
   per log: each run (where it started, how it ended, its pictures compared and differing, the
   differences saved), each frame with its kind and number, the baseline against itself, each
   candidate's delta against the baseline with whether it lies outside the baseline's quartiles
   (with every round's delta of one sign) or inside them, its GPU time likewise, its pictures
   differing of those compared with the first difference's repeat, box and pixels (a priced
   candidate: `priced only`), a difference's why (each factor changed and its count, the
   condition named or not), a picture check not run and why, a saved difference's zip, and then
   the candidates summed over the frames (frames, how many with the time outside, pictures
   differing of compared); and the live picture check's lines
   ([ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md#the-live-picture-check)): each picture kept in
   play with what was in flight, each one's verdict against its quiet redraw, a difference's why,
   and the check's end with the stages it checked and those seen with none; and the flicker
   watch's lines ([ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md#the-flicker-watch)): its start,
   each event (its frame and stage, the tiles' box, the jump's size and length, where the jump and
   the return fall against the ticks, what became of its picture), each stage visit's events
   line, the 10 s counts summed over the log (pictures watched and not, jumps armed and past the
   bounds, events, pictures kept in the jump and let go, jumps that did not return,
   whole-picture changes, things that moved, the bytes read back a picture and the render
   thread's worst time a picture; where the lines carry them, what the rule left out, the
   events shorter than its reach, the pass's bytes stored and texels read a picture and its GPU
   time measured over the timed pictures beside the piece before it), each event's verdict
   at the check (its picture against its quiet redraw, the native draw against the reference,
   the command), and the end line's events seen, kept and with a verdict. A log without
   `window: bench:` or `window: flicker watch` lines says so.

11. **The gap in numbers** ([RENDER_PERF.md](RENDER_PERF.md#the-gap-in-numbers)), per log over
   its blocks: the pictures and how their ends were seen (a blocked frame slot's wait, a counter
   read, not seen), the pictures recorded and handed to the GPU while the picture before was
   unfinished, the writes over an unfinished reader by kind (mesh ranges again, textures in
   place, the VU record), and from such a write's submission to that picture's end the shortest
   of the blocks' shortest and the range of their medians; blocks whose backend cannot read an
   end are counted apart (`not known`). A log without the line says so.

12. **The test build's answers** ([ANDROID_DIAGNOSTICS_TEST_BUILD.md](ANDROID_DIAGNOSTICS_TEST_BUILD.md#the-test-build-for-one-report)):
   the report's `diag179-results.txt` whole when it is there (the share zip's first file), else
   each log's `window: diag179: result:` lines; then per log the steps it ended by their state,
   the steps that lost the device with their notes (what was in flight, the breadcrumbs' passes)
   and the live configurations' lines, and the log's start line of the run. A log without
   `window: diag179:` lines says so.

13. **The renderer's units**: per log the device table's line (`rhi_vk: device table: ... N of
   the table's M rows: ...`), dual-source blending (absent where the log says `rhi_vk: no
   dualSrcBlend`), the start-up checks' time (`rd: start-up checks: their times ... | <ms> ms in
   all`), then one row a unit a release turns on (the tool's `UNITS`): its last start-up verdict
   before the first 10 s block (`rd: <unit>: ... on|off|held|failed|not applicable ...`, from its
   last state word on) and its 10 s lines (`window: <unit>: ...`: how many blocks, the last
   whole). The units not exact but held to their own gates, on in a release by the owner's
   ruling, are rows too: the native draw (its verdict `rd: native draw: on (start-up check: ...)`,
   not its parts' lines; its 10 s line is the render thread's `rd: native draw: on: N draws
   ...`), the one-pass present (`rd: present: turn all: ...`, `window: turn all: ...`), the
   softening in the reduction (`soft fold`) and the softening's pairs (`aa0 pairs`: no 10 s line
   of its own; its draws in play are the `a1x forms` line's "by the pairs entry"); the VU line's one-pass clause (`window: VU: ...; one-pass blend (...): P pairs a
   picture in one pass ... (R pairs kept two-pass a picture: <reason> <n>, ...)`) and the
   two-pass blend's draws drawn twice a picture over the blocks (`window: costs a picture:
   two-pass blend <n> draws drawn twice`). One command over a phone's ordinary log gives each
   unit's state on that device. A log without any of these lines says so.

14. **OpenGL's shader compiles**: per log the `rhi_gl: ` lines about the shader compiles: the
   compile thread's line, the compiles of 100 ms or more with the compile thread's CPU time
   against the wall time, the compiling-for lines, a compile given up on for no progress, the
   abandoned compile's return and its thread's end, the pipelines that waited for a module after
   the start, and the summaries ([RHI_GL_COMPILES.md](RHI_GL_COMPILES.md)). A log without them
   says so.

15. **SCENE's breaks**: per log, from each 10 s `window: costs a picture: ... SCENE's pass ended
   mid-picture N times (...)` clause, each reason's breaks and MB a picture as the mean over the
   blocks, then its names summed the same way: `after:` the first piece between the two passes,
   `begun again:` what the pass begun again changed (or who ended it with nothing between), and
   `under:` the effect in force as it began ([ANDROID_DIAGNOSTICS_LEDGERS.md](ANDROID_DIAGNOSTICS_LEDGERS.md#the-cost-counters)).
   A block from a build before the names counts its breaks as `unnamed`. A log without the clause
   says so.

Long lists stop at 200 rows with a count of the rest.

## The per-picture table

Every report (`pictures.txt` in `report-*.zip`) and every capture zip that holds the log (the
slow-scene and skin-check captures, F12's frame dumps, the loss dumps: `pictures.txt` beside the
log) holds the window's ring of the last 8192 rows: a row for each picture whose record the window
drained, and a row for each picture a pacing rule held or left out. At 60 pictures a second that
is about 2 minutes 15 seconds, at 110 about 74 seconds, less where held rows take a share. The
ring is fixed (768 KiB, no allocation a picture); a row costs a few stores
(`port/platform/pic_log.h`, `pic_log_live.c`). A report written by a crash handler streams the
table into its entry in whole lines; a row the game thread was changing as it was read is left
out and counted in the end line.

The table is lines starting with `# ` (the header: what each column holds and its unit, then
`# columns: ` naming the columns in order), one line a row, oldest first, and `# end: <n> rows,
<m> left out (changed while they were read)`. Values are separated by one space; `-` is a value
not measured (the header says why); `~` before `queued_ms` marks an estimate. The columns and
where each is measured:

| column | what | measured in |
| --- | --- | --- |
| `t_s` | the picture's hand-over (its replay's start on the render thread), else the moment the rule decided; seconds on the heartbeat's clock | `RdPerfRecord.startMs`; the decision's `ico_thread_now_ms` |
| `kind` | `P` presented, `K` a keep frame presented, `R` replayed and not presented, `H` a further picture held (its frame already shown), `L` a new frame not presented in its step | `RdPerfRecord.presented`, `.keep`; the rule |
| `stage`, `scene` | the game's stage number and its layout's kind when the row was written (a picture's two pictures after its hand-over, so a stage change can mark one or two pictures with the next stage) | `window_perf_rank_step` |
| `replay`, `frame` | the replay's number and the game frame it drew | `RdPerfRecord.replay`, `.frame` |
| `on_gpu` | the earlier pictures still on the GPU when the submit thread handed this one to it (0, 1 or 2; 1 means two in flight); `-` without the submit thread, where a read of them failed (the backend cannot tell), or not a picture | the submit thread's hand-over count (`rd_submit_thread.c` `gpuHandOver`), carried in `RdSubmitJob.onGpu` to `RdPerfRecord.handOnGpu` |
| `queued_ms` | from the picture's first submit to the GPU's first stamp of it, on the CPU's clock; `~` estimated from the slot wait's end where the clocks are not calibrated; `-` with no timestamps, or neither | `RdPerfRecord.gpuLateMs`, `.gpuLateValid` (`rd_perf_clock.c`) |
| `cpu_ms`, `interp_ms`, `wait_ms`, `acquire_ms`, `upload_ms`, `walk_ms`, `bind_ms`, `submit_ms`, `present_ms`, `readback_ms`, `fence_ms` | the replay's CPU time and its parts as the `window: <n> replays:` line has them; `fence_ms` the backend's waits for the GPU inside `wait_ms` and `readback_ms`; with the submit thread `submit_ms` and `present_ms` are that thread's | `RdPerfRecord.totalMs` to `.fenceWaitMs` |
| `gpu_ms` | the GPU's first stamp to its last; `-` not timed (no timestamps on the backend, or the replay's stamps not read) | `RdPerfRecord.gpuMs`, `.gpuValid` |
| `vu_tris`, `draws` | the VU triangles drawn and the draw calls | `RdPerfRecord.vuTris`, `.draws` |
| `interval_ms` | from the presented picture before's present return to this one's; `-` none | `RdPerfRecord.presentEndMs` |
| `rule` | `none` for a picture; for `H` and `L` the rule, below | `window_present.c`, `window_lines.c` |

The rules. The timer path names the rule that ended a step which presented nothing, and, in a
step that presented a picture, the rule that then held the next where the step had the time to
make it (`step-*` and `allowance` only: the Steam Deck's case of every further picture held; a
step's own end, the deadline, the gap or the render thread busy to the deadline, has no row):
`late-skip` and `slow-skip` (the late-present skip: the next step a whole period late, or the
presents slow), `fifo-hold` (a new frame held to the next vsync under FIFO), `not-idle` (the idle
ask: the render thread busy to the step's deadline), `new-not-idle` (a new frame's wait for the
render thread past the deadline), `deadline`, `slow`, `off-screen` and `cost` (the guard: the
step's time gone, the presents slow, the window off the screen, the last present's cost past the
deadline), `step-late`, `step-overrun`, `step-behind` and `step-miss` (the step rule's tests),
`allowance` (the present allowance), `gap` (the frame rate cap's next present past the deadline),
`even` (the even cadence). Frame rate Original's gate: `orig-late` (the step late) and, busy, by
what was busy: `orig-busy-render` (the render thread's walk), `orig-busy-slot` (its slot ahead,
the picture two before's job) and `orig-busy-submit` (the submit thread's job), `orig-busy` where
it is not known. The vsync lock, one row per slot without a present:
`lock-late-skip`, `lock-allowance`, `lock-behind`, `lock-off-screen`, and `lock-not-idle` and
`lock-new-not-idle` (a further present, a new frame's: left out, the render thread still on the
picture before). A step or slot whose present
found nothing to show (a movie, nothing closed yet) has no row.

### The rate clause

The `window: perf scene:` line of each 10 s block ends with the block's rate against what its
pictures' times allow (`port/platform/pic_log.c` `pic_rate_clause`, written by
`window_perf_rank.c`):

`; rate: shown 47.3 a second, the pictures' times allow 68.0 (1000 / max(G 14.7 ms, C 13.9 ms)), the rate in force 60.0: 79 % of the lower <0.9`

G is the line's GPU work a picture and C the render thread's own CPU a picture. Without GPU
times it reads `(1000 / C 40.0 ms; G not timed)`; with no rate in force known, `: 80 % of it`.
With pictures between the game's frames (any Frame rate but Original) the CPU's part is the rate a
pacing can reach, not 1000 / C: the step that closes a frame waits for the further picture's reads,
so the game's steps and the pictures' reads run one after another, (2P - S) / C pictures a frame (P
the step's period, S the frame's two steps' CPU, from the block's step CPU):

`; rate: shown 44.0 a second, the pictures' times allow 44.1 (the lower of 1000 / G 14.7 ms and the game's steps and the pictures' reads one after another, (33.4 - S 5.4 ms) / C 19.0 ms a frame of 33.4 ms), the rate in force 60.0: 100 % of the lower`

`<0.9` marks a shown rate under 0.9 of the lower of the rate in force and that allowed rate. The
rate table above keeps its own test, min(rate in force, 1000 / max(G, C)). A block with neither
time has no clause.

A block with timed keep frames (a held picture: during a stage load the game presents the same
picture at the rate asked, each a few ms of GPU) adds the keep frames apart, since G mixes them
with the pictures drawn anew (`pic_keep_clause`):

`; keep frames: 99 of the 397 timed pictures, their GPU work 5.7 ms a picture; the pictures drawn anew 25.1 ms a picture (median 24.5 ms)`

The median is over 1 ms bins, as the line's own `median`; `no picture drawn anew timed` where every
timed picture was a keep frame. `tools/phone_report.py rate` reads it for its time-weighted allowed
rate.

## The lines it reads

A wording change in any of these forms fails the `report_read` test, whose fixtures hold them
(`tools/test/report_read/`): change the tool and its fixtures together.

| line | written by | what it takes |
| --- | --- | --- |
| `ico_pc: version <label> (commit <hash>)` | `main_host.c` | the version |
| `ico_pc: started <date> <time> in ...` | `main_host.c` | the start |
| `ico_pc: summary: version ...; <platform>; GPU <name> (...); <API>; <video>; window mode <m>; ...` | [the summary line](PLATFORM_DIAGNOSTICS.md#the-summary-line) | platform, GPU, API, video, window mode (fields split on `;` outside parentheses) |
| `<backend>: <GPU> (<API> <version>; device <id>; driver <driver>); ...` | the backend's device line | the GPU and driver, before the summary |
| `window: device: <text>` | Android's device line | the device |
| `window: Graphics API <api>`, `video: <preset> preset: ...`, `window: display refresh: <hz> Hz, <w>x<h>` | `window_host.c`, `video_options.c`, `display_rate.c` | API, video, display |
| `video: effects switched off: <names or none>` | `video_options.c` | every Effects row that is off, at the start and when the set changes, whatever the preset |
| `ico_pc: playing <serial> (<words>)`, `ico_pc: disc <serial> (<words>)` | the disc's start lines | the disc |
| `ico_pc: AppImage ...`, `ico_pc: start: the AppImage's files noted for the exit: ...` | `main_host.c`, `exit_bus.c` | an AppImage |
| `ico_pc: heartbeat <s> s \| vsync <n>, tick <n>, stage <n> ...` | `diag_host.c` | a block's time and stage |
| `window: <n> presents, <n> movie presents and <n> game frames ... in <s> s: <f> presented fps, <f> game fps; <n> vsyncs (<hz> Hz simulated) ...; framerate <r>, present <mode> ... display <hz> Hz ...` | `window_host.c` | a block's start, the shown rate, the frame rate, the present mode, the display |
| `window: perf scene: <scene>, <n> pictures (<n> keep frames): <f> of <f> fps (the game <f> of <f>), <bound>; the GPU's work <G> ms a picture ...; the render thread's own CPU <C> ms ...` | `rd_perf_rank.c` | the scene, the target, the game's rate, G, C |
| `window: perf ranked: <scene>: <f> of <f> fps (the game <f> of <f>), ...` | `rd_perf_rank.c` | the scene without a perf scene line |
| `window: where: <scene>: limit ...`, `window: where: GPU a picture <s> ms (work <G> ms) ...`, `window: where: CPU a picture: render thread <C> ms ...` | `rd_perf_where.c` | G and C without a perf scene line |
| `window: <n> replays: CPU <c> ms (max <m>): ... wait <w>, ... present <p>, ...; longest: ...; GPU <g> ms (max <m>) ...` | `window_host.c` | G and C, last |
| `window: game thread: ...; submit thread: ...; the pictures on the GPU at each hand-over to it: 0 in <a>, 1 in <b>, 2 in <c>; <w> waited for the picture before's GPU end first, <x> ms on average` and, only where some were not known, `; <n> not known (...)` | `render_thread.c`, the clause `rd_submit_queue.c` (`rd__sq_hand_text`; none in a block without hand-overs) | the pictures on the GPU at each hand-over (0, 1, 2 earlier ones), those a read could not tell (summed apart: `<n> not known`), and the mean wait for the GPU's end before one, summed over the run |
| `window: worst second of the block: ... of the <R> a second in force ...` | `clock_trap.c` | the rate in force |
| `window: VU pre-pass: the record of <k> of <m> replays ended before the one before ended (its end stamped at the compute stage[, by <ms> ms on average where it did]; ...)` | `rd_perf_split.c` | the split section's records |
| `window: shadow levels a picture (<t> timed replays, <n> with the levels; ...): SHADOW0 step <s> ms, tent <t> ms; SHADOW1 ...; SHADOW2 ...; all <ms> ms in <p> passes` | `rd_perf_split.c` | the split section's levels |
| `window: stores a picture by target (<t> timed replays; ...): <class> [<target>] <colour>/<depth>, ... (<k> of <n>[ kept, more summed in the whole]; all <colour>/<depth> MB)` | `rd_perf_split.c` | the split section's stores |
| `window: the gap in numbers (<n> pictures; ...blocked until it in <w>, by the first counter read that found it done in <r> ...not seen in <u>): recorded while the picture before was unfinished <a> (of them <q> not yet handed to the GPU), submitted while it was unfinished <s>[ (not known at <h> hand-overs, <k> records)]; written while ...: mesh ranges again <o> of <p> pictures (<ok> of <pk> KB), textures in place ..., the VU record <o> of <p>; from such a write's submission to that picture's end: shortest <ms> ms, median <ms> ms (<n> writes, <w> of them ...)` or `...: no such write ...`, then `; mesh ranges written again in place while an earlier picture that may read them through the vertex stage was unfinished <o> of <p> pictures (<ok> of <pk> KB)`; `window: the gap in numbers: not known (<n> pictures; ...)` | `rd_overlap.c` | the gap section (the in-place part where a line has it) |
| `window: per second (...): <stage>: <G>/<tris>/<red>/<pres>/<longest> ... \| <stage>: ...` | [pictures a second](PLATFORM_DIAGNOSTICS.md#pictures-a-second) | the seconds (`-` none, `k` thousands) |
| `window: stall: a present of <ms> ms ...`, `window: stall: <piece> <w>x<h> <ms> ms against the block's median <ms> ms ...` | `window_stall.c` | the stalls |
| `window: stalls by what coincided: <n> in the block, <n> of them hangs ... by class: <class> <n>, ...; ...` | `stall_coincide.c` | the classes |
| `rd: <attempt>: on ...`, `off ...`, `trying it ...`, `trying them ...`, `every trial ...`, `the in-play judge ...` | the attempts' own lines | the attempts' states and the open self-tests |
| `<backend>: device lost`, `window: the graphics device was lost; quitting` | `vk_device.c`, `window_host.c` | a lost device |
| `ico_pc: CRASH: <signal> (<code>) at <where>`, `ico_pc: while: ...`, `ico_pc: the last step: ...` | `diag_host.c` | a crash |
| `diag: <code's name> (0x<code>, ...) at <library>+0x<offset> on thread <id> ..., left to that library's own handling`, `diag: the crash report's handler had been replaced by ...` | [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md) (Windows, issue 247) | a fault in another library; the last such line before an end with no `CRASH:` names that end |
| `ico_pc: WATCHDOG: <why>` | `diag_host.c` | the watchdog |
| `ico_pc: exit: the quit came from <kind>`, `ico_pc: exit: <reason>` | `exit_bus.c`, `main_host.c` | the quit's kind, a clean exit |
| `ico_pc: the end: the AppImage's files could not be read ...` | [the AppImage's files at the exit](PLATFORM_DIAGNOSTICS.md#the-appimages-files-at-the-exit) | the AppImage's end |
| `window: performance profile (the run's end`, `audio: SDL output closed`, `rd: submit thread: ended`, `<backend>: pipeline cache unchanged` or `written` | the end of a run | the run's end began |
| `window: start: <step>` | `window_host.c` | the last start step |
| `ico_pc: the previous run: <field>: <value>`, `ico_pc: the previous run ended: ...` | [how the previous run ended](PLATFORM_DIAGNOSTICS.md#how-the-previous-run-ended) | the run before's version, phase, end and attempts |
| `game: <event>: ...`, `gameplay: ...` | the game's journal and values lines | the gameplay section |
| `last-run.txt`, `last-run-previous.txt`: `<field>: <value>   [<hash>]` | [the last-run file](PLATFORM_DIAGNOSTICS.md#the-last-run-file) | version, phase, end |
| `report.txt`: `what ended the run: ...`, `written ...`, `disc: ...` | `report.c` | the report's own words |
| `*-mark.txt` | the attempts' marks | printed whole |
| `window: bench: starts <where>: <n> frames ...`, `window: bench: ended (<how>) after <s> s: <f> of <n> frames, <v> of <m> variants with a timed replay, <c> pictures compared and <d> differing, <k> differences saved ...` | `window_bench.c` | the bench section's runs |
| `window: bench: frame <f> of <n>: <kind> (frame <number>, ...` | `bench_plan.c` | the bench section's frames |
| `window: bench: frame <f> \| the picture check's history: <n> targets' bytes written back before each compared replay (<names and sizes>; <k> KB), <r> replays started from them` (or `none (...)`, `not written back (<why>): ...`) | `rd_bench_run.c` | the bench section's frames: a frame whose picture reads the picture before compared from the same bytes |
| `window: bench: frame <f> \| <name> \| candidate: picture <m> ms against the baseline's <b> ms (its quartiles <q1>-<q3>; <d> ms: outside them, every round the same sign \| inside them), GPU ... \| pictures compared <n>, differing <k>[ (first at repeat <i>, box <x0>,<y0>-<x1>,<y1>, <p> pixels; most <p> pixels)]`, `... \| baseline \| the baseline against itself: compared <n>, differing <k>`, `window: bench: frame <f> \| <name> \| why (which condition, <k> differing of <n> as it ran): with <factor>: <k> of <r> differ; ...; the condition: <factor> ...`, `window: bench: frame <f>: the picture check not run: <why>`, `window: bench: frame <f> \| <name> \| the first difference saved in <zip> ...` | `bench_pic.c`, `window_bench.c` | the bench section's candidates and pictures |
| `window: bench: live check: kept picture <i> of at most <n>: frame <f> (stage <s>[, a cutscene], replay <r>[, between ticks at alpha <a> (...)]), <w>x<h>, ...; rank <k>[, in place of frame <g>'s (...): <reason>]; held <m> MB of at most <b> MB (...); in flight: <words>`, `window: bench: live <i> of <n>: frame <f> ([stage <s>, ]replay <r>, <w>x<h>): <verdict>; in flight: <words>`, `window: bench: live <i> \| why (which condition gives the live picture, <r> rounds each): ...` (where the bench stopped before its last condition: `<how> after <c> of <n> conditions: no verdict (of those tried: <w> give the live picture every round, <p> in some)`), `window: bench: live <i> \| the held target it reads: <target>, at list <l> command <c>, before any command of the frame writes it; its bytes not written back: <why>`, `window: bench: live <i> \| written back before each quiet redraw: <k> held target's bytes its picture read (<target> <w>x<h>, <n> KB in all)`, `window: bench: live <i> \| carried from the picture before, not kept: <targets>`, `window: bench: live check: <how>: <c> of <n> compared (<s> the same, <d> differing), <x> not compared, <k> differences saved; stages with a picture checked: <stages>; seen with none: <stage> (<why>), ...` | `window_live.c`, `bench_live.c`, `rd_bench_live.c` | the bench section's live picture check |
| `window: diag179: issue 179's test build: start <n> of the run, <part>; <k> steps the last start ended inside ...`, `window: diag179: step <id>: done \| lost the device \| not applicable \| skipped \| paused: <note>[ (<s> s)]`, `window: diag179: live: <id>: <configuration> ends: <numbers>`, `window: diag179: result: <line>` | `window_diag179.c`, `diag179_plan.c` | the test build's answers |
| `pictures.txt`: `# columns: <names>`, a row a line, `# end: ...` | [the per-picture table](#the-per-picture-table) (`pic_log.c`) | the pictures section |

## The test

`report_read` (`tools/test/report_read_test.py`; no build, no game) runs the tool with `-I` from the
build folder over six fixtures and compares each whole output with its `.expected` file:

- `phone/`, a report folder: a log in the per-second form with a flat stretch and an erratic one
  above it, a block short of the rate its CPU and GPU times allow, stalls, a values line and the
  three split lines in its last block; a
  start that lost the device inside the discard-free twins' start-up self-test; last-run files,
  mark files and a form whose disc the log contradicts;
- `deck/`, packed into a zip at test time: two runs in the form without per-second lines, a
  stage 22 block at 42.5 of 60 a second, both ending with SIGBUS after the run's end began; the
  form's disc contradicted, its platform and version agreeing;
- `appimage_end.log`: the AppImage's unreadable end with the quit's kind, and journal lines;
- `odd.log`: unknown and cut lines, which must not stop it;
- `tickrate.log`: four 10 s blocks and no perf line, the first with resyncs at 57.7 Hz: the tick
  rate is the blocks' median, 59.9 Hz;
- `units.log`: a release's lines from a phone without dual-source blending: the device table's
  line, the two-pass blend, each unit's last start-up verdict (a later line in play not taken
  for it), its 10 s lines (the native draw's render-thread line, the one-pass present's verdict
  under `present:`), the VU line's one-pass clause in two blocks and the two-pass draws a
  picture;
- `breaks.log`: two costs lines from a phone, one from a build before the breaks' names and one
  with them: each reason's names averaged over both blocks, the older line's breaks unnamed.

Each case also names lines its output must hold, and no output may hold a section's failure line.
Two direct checks read the tool's own functions: the hand-over clause's counts, and the split
section over two blocks (the counts summed, the lead and the levels weighted by each block's own),
and the bench section over one run of two frames (a candidate outside and inside the baseline's
quartiles, an intermittent difference with its box, a saved zip, a priced candidate, a check not
run, the candidates summed).
`--write` rewrites the `.expected` files after a deliberate change.

`pic_log_read` (`tools/test/pic_log_read_test.py`, given the `pic_log_test` program) reads the C
ring's own output: `pic_log_test` writes a table it built (stage 5 in play at 60 a second with
four slow pictures, one by its GPU time, one by its queued time, one by its walk, one after two
pictures the step rule held; a few with one or two pictures on the GPU before them; stage 6, a
scene at 30), and the tool reads it as a bare file, in a folder and in a zip; the pictures
section must be the same all three ways and equal `tools/test/pic_log_read.expected`, so a change
of the table's form on either side fails it. It then checks the explanation's rule on rows made
in the test (a column under a quarter of the excess, a column not measured, a hold and a column
both, an estimated queued time, holds going to the next picture only, twice the median not being
slower).
