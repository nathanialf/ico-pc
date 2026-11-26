# Reading a report

Run `tools/report_read.py` first on every report a player attaches, before reading the log by
hand. It reads what the log already holds and prints the tables a diagnosis starts from: which
build on which device and disc, how each run ended and what was running then, how the GPU's time
grew with the scene's load, which 10 s blocks showed fewer pictures than their CPU and GPU times
allow, the slowest stages and the stalls. The rest of the subject is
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
   names it, the game's rate from the 10 s lines, the graphics API, the video settings, the window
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
5. **The slowest stages**, by their lowest block's shown rate over the rate in force: the blocks,
   the median and lowest shown rate, the median G and C and the marked blocks, ten at most.
6. **Stalls by kind**: the present stalls and each piece's stalls (`list 0`, `aura`, ...), with
   their count, median and longest time and the median of each over its block's median; then the
   classes of the `stalls by what coincided` lines summed over the run.
7. **Gameplay**: the game's event journal (`game: <event>: ...`, the event being the words before
   its first colon) and the values lines (`gameplay: ...`): per kind the count and the last three
   lines. The journal's lines are read by this form alone, so a journal line keeps it.

Long lists stop at 200 rows with a count of the rest.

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
| `ico_pc: playing <serial> (<words>)`, `ico_pc: disc <serial> (<words>)` | the disc's start lines | the disc |
| `ico_pc: AppImage ...`, `ico_pc: start: the AppImage's files noted for the exit: ...` | `main_host.c`, `exit_bus.c` | an AppImage |
| `ico_pc: heartbeat <s> s \| vsync <n>, tick <n>, stage <n> ...` | `diag_host.c` | a block's time and stage |
| `window: <n> presents, <n> movie presents and <n> game frames ... in <s> s: <f> presented fps, <f> game fps; <n> vsyncs (<hz> Hz simulated) ...; framerate <r>, present <mode> ... display <hz> Hz ...` | `window_host.c` | a block's start, the shown rate, the frame rate, the present mode, the display |
| `window: perf scene: <scene>, <n> pictures (<n> keep frames): <f> of <f> fps (the game <f> of <f>), <bound>; the GPU's work <G> ms a picture ...; the render thread's own CPU <C> ms ...` | `rd_perf_rank.c` | the scene, the target, the game's rate, G, C |
| `window: perf ranked: <scene>: <f> of <f> fps (the game <f> of <f>), ...` | `rd_perf_rank.c` | the scene without a perf scene line |
| `window: where: <scene>: limit ...`, `window: where: GPU a picture <s> ms (work <G> ms) ...`, `window: where: CPU a picture: render thread <C> ms ...` | `rd_perf_where.c` | G and C without a perf scene line |
| `window: <n> replays: CPU <c> ms (max <m>): ... wait <w>, ... present <p>, ...; longest: ...; GPU <g> ms (max <m>) ...` | `window_host.c` | G and C, last |
| `window: worst second of the block: ... of the <R> a second in force ...` | `clock_trap.c` | the rate in force |
| `window: per second (...): <stage>: <G>/<tris>/<red>/<pres>/<longest> ... \| <stage>: ...` | [pictures a second](PLATFORM_DIAGNOSTICS.md#pictures-a-second) | the seconds (`-` none, `k` thousands) |
| `window: stall: a present of <ms> ms ...`, `window: stall: <piece> <w>x<h> <ms> ms against the block's median <ms> ms ...` | `window_stall.c` | the stalls |
| `window: stalls by what coincided: <n> in the block, <n> of them hangs ... by class: <class> <n>, ...; ...` | `stall_coincide.c` | the classes |
| `rd: <attempt>: on ...`, `off ...`, `trying it ...`, `trying them ...`, `every trial ...`, `the in-play judge ...` | the attempts' own lines | the attempts' states and the open self-tests |
| `<backend>: device lost`, `window: the graphics device was lost; quitting` | `vk_device.c`, `window_host.c` | a lost device |
| `ico_pc: CRASH: <signal> (<code>) at <where>`, `ico_pc: while: ...`, `ico_pc: the last step: ...` | `diag_host.c` | a crash |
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

## The test

`report_read` (`tools/test/report_read_test.py`; no build, no game) runs the tool with `-I` from the
build folder over four fixtures and compares each whole output with its `.expected` file:

- `phone/`, a report folder: a log in the per-second form with a flat stretch and an erratic one
  above it, a block short of the rate its CPU and GPU times allow, stalls and a values line; a
  start that lost the device inside the discard-free twins' start-up self-test; last-run files,
  mark files and a form whose disc the log contradicts;
- `deck/`, packed into a zip at test time: two runs in the form without per-second lines, a
  stage 22 block at 42.5 of 60 a second, both ending with SIGBUS after the run's end began; the
  form's disc contradicted, its platform and version agreeing;
- `appimage_end.log`: the AppImage's unreadable end with the quit's kind, and journal lines;
- `odd.log`: unknown and cut lines, which must not stop it.

Each case also names lines its output must hold, and no output may hold a section's failure line.
`--write` rewrites the `.expected` files after a deliberate change.
