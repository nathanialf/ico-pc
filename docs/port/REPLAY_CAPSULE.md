# The replay capsule

A report can carry the game as it was at a recent pause the game made itself, plus the pad inputs
since then. The owner can put the game back to that moment on his own machine and play the same
inputs again. The capsule has three parts:

- the anchor, a save state the game keeps in memory;
- its inputs, a pad script from the anchor's Main tick on, written as play goes;
- a manifest.

The decisions and texts are in `port/game/capsule.h` (tested by `capsule_test`). The anchor is
taken in `port/game/state_host.c`. The inputs come from `port/input/input_record.c`; the second
port is read back by `port/input/pad_script.c`. The report's entries are in
`port/platform/report.c`, and Share a bug report's in `port/platform/share_report.c`.

## Phones keep no state

On Android and iOS no anchor state is taken. There the copy would cost about 264 ms at each stage
change and hold about 54 MB, on phones that already run short of memory. The rule is in one
place, `ico_capsule_keeps_state` (`capsule.h`), by the save-state platform tag (`android-*`,
`ios-*`). So:

- no anchor memory is ever allocated there, and nothing is copied;
- at each anchor point the manifest and the inputs are still written;
- the capsule is the inputs, the manifest and the game journal;
- the manifest and the report's `status.txt` say "no state on this platform: its copy would pause
  the game";
- a request to write the state, and the low-memory release, do nothing there;
- the only anchor line is one at the start:
  `capsule: no anchor state on this platform (android-arm64): its copy would pause the game at
  each stage change; the capsule is the inputs, the manifest and the game journal`.

The desktops (Windows, Linux, macOS) keep the anchor as described below.

## When the anchor is taken

The anchor is never taken on a timer in play. It is taken only at a pause that already happens:

- **A stage change.** The anchor is taken at the first host poll after `stage_no` changed at which
  every load condition holds (`ico_state_conditions` without the pause rule): no stage switch
  (`systemStatus[6]`), the drive idle, no memory card command, no movie, not photo mode, the
  credits, the music gallery or a test room, and the journey not under Permadeath. So the room
  has loaded and its first ticks are starting. The run's first room counts as a change.
- **A card save.** The anchor is taken at the poll at which the disc's save-complete layout
  appears (`layout_save_complete`).

Other limits:

- No anchor is taken at or before the title stage.
- A stage change less than 60 s after the last anchor is skipped and counted. The inputs since
  that anchor cover the new room.
- A card save is always taken.
- A trigger waits at most 30 s of polls for its conditions, then it is dropped with a line.
- With save states off there is no capsule.

A checkpoint the game makes in the middle of a room is not an anchor. The scripts call
`CheckPoint` in play (at an idol door, for instance), so a copy there would stop play. The
checkpoints at a room's start fall in the stage change's anchor.

## What it costs, and where it lives

The anchor is the same copy a save makes (`copy_live`), on the host loop's thread. The
save-state code has no way to copy from a consistent picture of memory on a worker: the copy is
the snapshot, and the game must be stopped while it is taken. These figures come from the
`state: saved slot` lines of real logs (the line's `copy N ms`), where each copy goes into new
buffers; the logs, a state round trip on the maintainer's desktop and two reporters', are not in
the repository:

| device | copy on the host loop's thread |
| --- | --- |
| a Linux x64 desktop (the state round trip) | 22.1 ms |
| Windows x64, GeForce GTX 1660 (issue 203's report) | 24.0 ms |
| an Android phone, Adreno (issue 184's report) | 263.9 ms |

Phones take no anchor state (above), so only the desktop figures apply to anchors.

**The held buffers.** The buffers are made once, at the first poll of a run, before the game's
first room (`anchor_reserve`: the arena, the game's data and bss and the registered blocks, their
pages touched), so that pause does not fall at the first stage change, just as a room's sounds
start. Players' logs showed 120 to 324 ms for a first copy that made its own buffers. Every anchor
then copies into the buffers held, in place (`ico_capsule_buf` in `capsule.h`): no
allocation and no first-touch page faults, which are most of a fresh copy's time. On an Intel
Core i7-7700 desktop, copying the anchor's 52 MB of sections took 17 to 21 ms into new buffers
and 4 to 5 ms into held ones (a standalone `malloc` and `memcpy` measurement, six rounds). The
Steam Deck is not measured; each anchor's line names its copy time and which buffers it used.

**The symbols record** (`build_syms`, the part of a state that lets a later version carry it
over) is not built when the anchor is taken. It is built from the held copy only when a report
writes the state, on the host loop's thread just before the write starts, and the write's line
names its time. A stage change pays only the copy.

**Memory.** The copy stays in memory: one anchor, whose buffers are held from the first poll on
and take the next one. That is the save's raw sections, about 54 MB (the arena's 40 MB, the game's data and bss about 6 MB, the
registry 2 MB, the audio blocks 3 MB, the threads' stacks under 1 MB). On Android the system's
low-memory signal (`SDL_EVENT_LOW_MEMORY`, the lifecycle's low-memory step in `window_host.c`)
releases it at the next poll, the buffers made at the start too when no anchor was taken yet. The
next stage change takes a new one.

**Disk.** No state file is written during play. Only the manifest (a few KB) and the inputs
(8 to 15 KB a minute) are written as play goes.

**Lines.** Each anchor writes one line naming its copy time and its size. The window's 10 s
block adds one line for the anchors in it, so a long picture at a stage change can be laid to
it:

```
capsule: the anchor's buffers made at the start: <bytes> bytes, <ms> ms on the host loop's thread
capsule: anchor N kept in memory at a <stage change|card save> (stage S, Main tick T, vsync V): copy <ms> ms on the host loop's thread <into new buffers|into the held buffers>, <bytes> bytes held, the symbols record built only when a report writes the state; its inputs and manifest in capsule-<a|b>
window: capsule: N anchors in the block, <ms> ms on the host loop's thread (the longest <ms> ms at stage S), <MB> MB held in memory
capsule: the anchor's <MB> MB in memory released (the system is low on memory)
capsule: anchor written for <why> (capsule-<a|b>.ics, Main tick T): file <bytes> bytes, symbols <ms> ms on the host loop's thread before it, write <ms> ms on the writer thread
capsule: the anchor could not be written for <why>: memory ran out for the symbols record
capsule: no anchor to write for <why> (none taken yet in this run | released or not taken)
capsule: no anchor at the <...> (stage S): the load conditions did not hold within 30 s (<refusal>) (N so far)
capsule: waited <ms> ms for the anchor's write
```

## When the state is written

The state is written to disk only when a report is made in the running session
(`ico_state_anchor_write`):

- Settings > Save a picture for a bug report;
- F12's frame dump;
- an rc build's Share a bug report, which waits for the write (at most 10 s) before it offers its
  files.

The write runs on the save writer's thread, from the copy in memory. It also runs at a clean exit
when one was asked for and not yet done.

The automatic slow-scene captures do not write it. They are frequent, they are made without the
player asking, and a phone writes them in play. A 13 MB state each time is the cost this design
removes.

After a crash, a hang or a lost graphics device, the crash report has the manifest and the inputs
but no state. Its `status.txt` says that the state was not saved and why. A report describes
the anchor whose files it names (`IcoCapsuleSlot` in `capsule.h`): while a newer anchor's copy
goes into the held buffers, the anchor before stays the one described, with its own set, cause,
stage and tick, and its state reads `not saved: a newer anchor's copy was going into its memory
when this report was made` (or `... its memory went to a newer anchor's copy, which failed` after
a failed copy). Once the copy is done, the new anchor's state file is removed from its set and its
manifest written there while the anchor before is still the one described; then the switch
begins the new inputs file and moves the description to the new set. A report made during that
switch (a crash on another thread, or a hang report while the inputs file is opened) cannot be
sure its words and files are one anchor's, and its `status.txt` ends with `the pairing: not
certain: a newer anchor was being taken when this report was made, so these words and these files
may be of two anchors`. The report reads without a lock and never waits (the crash path), so this
line is how it says so.

## The files

The capsule's files are in the save states' folder (`<user folder>/states/<disc>/`). Two sets
take turns by the anchor's number, `capsule-a` and `capsule-b`:

- `capsule-<x>.txt` is the manifest;
- `capsule-<x>-inputs.txt` is the inputs;
- `capsule-<x>.ics` is the state, present only when a report wrote it.

A set's old `.ics` is removed when the set is reused, so a set's state is always its own
anchor's.

The inputs file has these parts:

- the pad recording's header;
- a comment that names the anchor;
- the anchor tick's own port-0 line;
- the port-0 lines as the recording writes them (`port/input/input_record.h`);
- the second port's lines, `p1 <tick> <buttons-hex> lx ly rx ry` or `p1 <tick> off`, written when
  its value or its connection changes. The first of them is at the anchor's tick. Yorda's
  controller or the second keyboard player (`port/input/kb2.c`) is the second port. The
  recording's own format, which other tools read, is unchanged;
- an end comment, written when a newer anchor is taken, when a save state is loaded, or when the
  program ends.

At most 8 MB of lines are kept. The file is written only while the pad recording is on: `[dev]
input_record` covers both the recording (`logs/input-<time>.txt`) and the capsule's inputs. The
recording is on by default in every window build (Windows, Linux, macOS, Android), so a default
install's capsule has its inputs and replays. With `input_record = 0`, and in the headless build,
where the recording is off by default, an anchor writes no inputs and removes an earlier run's
inputs file from its set, one line says so (`input: the replay capsule has no inputs: the pad
recording is off ...`), the manifest says `no inputs: the pad recording is off` in place of the
replay steps, and a report's `status.txt` says `inputs ... none: the pad recording is off`. The
anchor's state is still kept and written as above.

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
- `capsule/status.txt`: the anchor, its inputs' ticks, and whether the state was saved;
- `capsule/anchor.ics`, stored, but only when the state was written in that session and the zip
  stays within 24 MB with it, under GitHub's 25 MB limit. Otherwise `status.txt` names the file.

An rc build's Share a bug report adds the newest set's three files (the state only when it is
there) after its other files (`ico_share_report_add_capsule`). A state is about 12-14 MB; the
inputs are a few KB to a few hundred KB.

## Replaying a capsule

Use the same version (the manifest's commit) and the same disc.

1. Copy `capsule-<x>.ics` (or the report's `capsule/anchor.ics`) to
   `<user folder>/states/<disc>/slot4.ics`. Keep your own slot 4 first.
2. In `ico-pc.ini`, under `[dev]` ([CONFIG.md](CONFIG.md#dev)), set:
   - `start_stage=<the anchor's stage>`
   - `state_load_at=200:4`
   - `pad_script=<the folder>/inputs.txt`
   - `fixed_clock=1`

   The manifest prints the line with its own values.
3. Start the game. The start stage loads by about Main tick 135
   (`port/game/test/state_roundtrip_pad.txt`). At Main tick 200 the anchor loads. A load needs no
   pause ([PLATFORM.md](PLATFORM.md#saving-and-loading)). The load puts the Main tick back to the
   anchor's. The pad script then plays port 0 from its lines, and port 1 from its `p1` lines:
   connected exactly where they say, and not the live controller (`pad_host.c`).
4. Compare the run's `game:` lines ([GAME_JOURNAL.md](GAME_JOURNAL.md)) from the anchor's tick on
   with the report's.

An anchor whose tick is 200 or less cannot be loaded this way.

The pause rule of `ico_state_conditions` (`port/game/state_rules.c`, `NOT_PAUSED`) applies to a
save into a slot only. The anchor is never a slot, and the slot rule is unchanged.

## What a replay reproduces

The game is a function of its inputs and the vsync count
([TESTING.md](TESTING.md#pad-scripts-recordings-and-the-trace)). With `fixed_clock` the vsyncs and
the audio follow the game's clock. The anchor holds the game's memory, the threads, the
scheduler and the audio engine's state, and the inputs hold both ports. So a replay reproduces
what depends only on those.

It cannot reproduce:

- what the original run took from the wall clock or the audio device's clock: sound and stream
  timing, and how long a disc read took against the vsyncs;
- the render thread's timing;
- a run under other settings: the load names each simulation key that differs.

The kept Stage Setting values (Options > Developer > Keep stage settings between areas,
[GAME_FEATURES.md](GAME_FEATURES.md#keep-stage-settings)) are in no save state and in no report, by
design: they are the port's own words, not the game's. So a replay of a report made with kept values
in force shows the anchor's area as it was, takes each later area's own values from the next area load
on, and can part from the run there (the view scale and the hand camera's limits change play). Only a
run with Developer mode and the row On is concerned; the report's log names each value as it is kept.

When there is no state, the inputs file still says which buttons were pressed from the anchor's
tick on. Without the game as it was at that tick, though, nothing can be put back. A replay from
the player's own card save starts at that save's couch, not at the anchor, so the inputs do not
line up with it.

The proof of a faithful replay is the journal. The replay's `game:` lines from the anchor's tick
on should match the report's lines: the same events at the same Main ticks, with the same
positions, capture paths and fight counts. The first line that differs names the tick where the
replay left the original.
