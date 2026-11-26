# The replay capsule

A report can carry the game as it was at a recent pause that the game itself made, plus the pad
inputs since then. The owner can then put the game back to that moment on his own machine and
play the same inputs again. The capsule has three parts:

- the anchor, a save state;
- its inputs, a pad script from the anchor's Main tick on;
- a manifest.

The decisions are in `port/game/capsule.h` (tested by `capsule_test`). The anchor is taken in
`port/game/state_host.c`, the inputs are written by `port/input/input_record.c`, and the report's
entries are added in `port/platform/report.c`.

## When the anchor is taken

The anchor is never taken on a timer during play. It is taken only at a pause that already
happens:

- **A stage change.** The anchor is taken at the first host poll after `stage_no` changed at which
  every load condition holds (`ico_state_conditions` without the pause rule): no stage switch
  (`systemStatus[6]`), the drive idle, no memory card command, no movie, not photo mode, the
  credits, the music gallery or a test room, and the journey not under Permadeath. So the room
  has loaded and its first ticks are starting. The run's first room counts as a change.
- **A card save.** The anchor is taken at the poll at which the disc's save-complete layout
  appears (`layout_save_complete`, the couch's menu).

Other limits:

- No anchor is taken at or before the title stage.
- A stage change less than 60 s after the last anchor is skipped and counted. The inputs since
  that anchor cover the new room.
- A card save is always taken.
- A trigger waits at most 30 s of polls for its conditions. After that it is dropped with a
  `capsule: no anchor ...` line (the first 8, then every 100th).
- Save states off (a sanitizer build, a build whose ranges are not bracketed) means no capsule.

A checkpoint the game makes in the middle of a room is not an anchor. The scripts call
`CheckPoint` in play (at an idol door, for instance), so a copy there would stop the game in play.
The checkpoints at a room's start fall in the stage change's anchor.

## What the anchor costs

The anchor is the same copy a save makes (`copy_live`, then `build_syms`), on the host loop's
thread, at the poll. Only the deflate and the file write run on the writer thread. These figures
come from the `state: saved slot` lines of real logs:

| device | copy on the host loop's thread | write on the writer thread | file |
| --- | --- | --- | --- |
| a Linux x64 desktop (`build-host/tmp/v096/evidence/state-roundtrip/logs/ico-pc.log`) | 22.1 ms | 711.1 ms | 12.2 MB |
| Windows x64, GeForce GTX 1660 (`build-host/tmp/v0111/evidence/203/report-v0105/ico-pc-previous.log`) | 24.0 ms | 634.1 ms | 12.8 MB |
| an Android phone, Adreno (`build-host/tmp/v01117/evidence/184/ico-pc.log`) | 263.9 ms | 1261.8 ms | 14.0 MB |

The symbols record's time is not in those lines. Each anchor logs both of its own costs, and the
write's when it is collected:

```
capsule: anchor taken at a <stage change|card save> (stage S, Main tick T): copy <ms> ms, symbols <ms> ms on the host loop's thread; writing capsule-<a|b> (anchor N of this run)
capsule: anchor written (capsule-<a|b>, Main tick T): file <bytes> bytes, write <ms> ms on the writer thread
capsule: the anchor of Main tick T could not be written (<why>): a report names the one before
capsule: no anchor at the <stage change|card save> (stage S): the load conditions did not hold within 30 s (<refusal>) (N so far)
capsule: waited <ms> ms for the anchor's write
```

The save-state code has no way to copy on a worker from a consistent picture of memory. The copy
is the snapshot: the game must be stopped while it is taken. So the stage change pays the copy:

- about a picture's time on a desktop;
- about a quarter of a second on that phone, as the new room's first ticks begin.

The memory is about 54 MB while the write runs, and is freed when the write is collected. At
most one anchor is written a minute, plus one per card save. That is at most about 14 MB of
writes a minute, and two sets of files (about 28 MB) on disk.

A save from the pause menu while an anchor's write is in flight waits for that write instead of
being refused as busy (`capsule: waited N ms for the anchor's write`). That is at most the write
time above.

## The files

The capsule's files are in the save states' folder (`<user folder>/states/<disc>/`). Two sets
take turns, `capsule-a` and `capsule-b`:

- `capsule-<x>.ics` is the state (the save-state file format);
- `capsule-<x>.txt` is the manifest;
- `capsule-<x>-inputs.txt` is the inputs.

A new anchor is written into the set that is not the last whole one. So a report made while its
state is being written names the set before it, whose inputs ended at the new anchor's tick.

The inputs file has these parts:

- the pad recording's header;
- a comment that names the anchor;
- the anchor tick's own line, the value the pad holds there. It is written even when that
  value did not change at that tick;
- a line for each tick whose value changes, exactly as the recording writes them
  (`port/input/input_record.h`);
- an end comment, written when a newer anchor is taken, when a save state is loaded (the tick
  goes back, so the lines after it would belong to another run), or when the program ends.

The inputs file is written even when the recording itself is off. At most 8 MB of lines are kept.
Players' recordings measure 8 to 15 KB a minute, so 8 MB is about nine hours.

Only port 0 is recorded, so a second player's controller or keys are not in it.

The manifest lists:

- the commit, the build id, the platform and the disc;
- the anchor's stage, Main tick, vsync, cause and time;
- the copy's cost;
- every simulation key with its value;
- the recording's header;
- the replay's steps.

## The report

The capsule's entries come last in every report (`ico_report_set_capsule`):

- `capsule/manifest.txt`;
- `capsule/inputs.txt`;
- `capsule/status.txt`, which gives the anchor, its inputs' ticks and whether they were still
  being added;
- `capsule/anchor.ics`, stored (its sections are already deflated), but only while the zip stays
  within 24 MB with it, under GitHub's 25 MB limit.

When the state does not fit, `status.txt` names its path and size, so it can be attached on its
own. A typical capsule adds about 12-14 MB for the state and a few KB to a few hundred KB of
inputs.

## Replaying a capsule

Use the same version (the manifest's commit) and the same disc.

1. Copy `anchor.ics` to `<user folder>/states/<disc>/slot4.ics`. Keep your own slot 4 first.
2. In `ico-pc.ini`, under `[dev]` ([CONFIG.md](CONFIG.md#dev)), set:
   - `start_stage=<the anchor's stage>`
   - `state_load_at=200:4`
   - `pad_script=<the folder>/inputs.txt`
   - `fixed_clock=1`

   The manifest prints the line with its own values.
3. Start the game. The start stage loads by about Main tick 135
   (`port/game/test/state_roundtrip_pad.txt`). At Main tick 200 the anchor loads. A load needs no
   pause ([PLATFORM.md](PLATFORM.md#saving-and-loading)), and the save-state round trip loads in
   play in the same way. The load puts the Main tick back to the anchor's tick, and the pad script
   plays the recorded lines from there.
4. Compare the run's `game:` lines ([GAME_JOURNAL.md](GAME_JOURNAL.md)) from the anchor's tick on
   with the report's.

An anchor whose tick is 200 or less cannot be loaded this way. The manifest then says to load
slot 4 by hand.

The pause rule of `ico_state_conditions` (`port/game/state_rules.c`, `NOT_PAUSED`) applies to a
save into a slot only. The anchor is never a slot, and the slot rule is unchanged. A load checks
the following, which an anchor meets as any state does when the version is the same:

- the header: build, platform and disc (`ico_state_header_check`);
- the live game's conditions at the load;
- the resume checks.

## What a replay reproduces

The game is a function of its inputs and the vsync count
([TESTING.md](TESTING.md#pad-scripts-recordings-and-the-trace)). With `fixed_clock` the vsyncs and
the audio follow the game's clock. The anchor holds the game's memory, the threads, the
scheduler and the audio engine's state. So the replay reproduces whatever depends only on those
and on the pad.

It cannot reproduce:

- anything the original run took from the wall clock or the audio device's clock: sound and
  stream timing (the original ran on the device's clock), and how long a disc read took against
  the vsyncs;
- the render thread's timing;
- a second player's inputs (port 1 is not recorded);
- a run under other settings: the load names each simulation key that differs.

The proof of a faithful replay is the journal. The replay's `game:` lines from the anchor's tick
on should match the report's lines: the same events at the same Main ticks, with the same
positions, capture paths and fight counts. The first line that differs names the tick where the
replay left the original. A tool that compares two journals line by line is a later step.
