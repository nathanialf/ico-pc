# The game journal

What happened in the game, one log line an event, and the gameplay values in effect with where
each came from. It exists so a report about how the game played (a Shadow that circles its portal,
a fall, a difficulty row) can be answered from the log alone. It only observes: no game function
changes and no game memory is written (`port/game/game_journal.h`).

## Where it runs

- `port/game/game_journal_live.c` reads the game into a sample once a Main tick. It is called at
  the end of `ico_gs_tick` (`port/game/gamestate.c`), which the achievements' poll runs once a new
  Main tick on the host loop's thread after the game's threads ran (`port/platform/host_loop.c`):
  every game thread is parked. A save state's load calls it after `ico_gs_rebaseline`.
- It reads plain fields: `stage_no`, `gameover_flag`, the boy's and the girl's records, her
  carrier's record, its enemy work's brain mode and its brain target, and the enemy kind list
  through `gobj.c`'s own walk. Root positions are computed in the file itself as
  `geometryManager.c` `GetRootPosition` computes them. `test_CURRENTROOT` is not called, because it
  writes the actor's root buffer and, for other kinds, a global the game reads.
- `port/game/game_journal.c` keeps the trackers, writes the lines and keeps the last ones for the
  report. It names no game symbol and is tested with synthetic samples (`game_journal_test`).

## The line form

Every line is

```
game: <event>: tick <Main tick>, stage <stage_no> "<stage name>"; <fields>
```

The event is the words before the first colon; `tools/report_read.py` keys a kind by them. A
count or number that belongs to one event (the capture's number) is the first field, never part
of the event. The stage name is the game's `stageData` name and is left out when there is none.
Positions are root positions in world units, `(x, y, z)` with y up, rounded. Distances along the
floor use x and z only.

## Events

| event | when | example |
| --- | --- | --- |
| `values`, `value <key>` | the block below | see [the values block](#the-values-block) |
| `stage` | the first tick of a new stage on which Ico can be read (or the next stage change, then `Ico not placed`) | `game: stage: tick 1003, stage 5 "st05 (NEXT)"; entered from 4 "st04 (TEST)" 1 ticks after it began; Ico at (40, 0, 0), Yorda here; in the room before falls 0, downs 0, Shadows killed 0, captures 0; values of tick 1001` |
| `capture` | her act becomes the carried one with an enemy as her carrier (gamestate.c's test) | `game: capture: tick 1006, stage 4 "st04 (TEST)"; 1, Shadow label 2100 (model 23, from generator 77) took her at (400, 0, 100), Ico 374 units away; 1 Shadows active` |
| `capture end` | the carry ends | below |
| `fight`, `fight end` | the first active Shadow on the enemy list; no Shadow for 3 s, the stage left or a state's load | `game: fight end: tick 1209, stage 4 "st04 (TEST)"; 2, no Shadow for 3 s; lasted 94 ticks (3.1 s); Shadows came 4 (at most 3 at once), killed 2, gone otherwise 2, left 0; captures 0, Ico down 0` |
| `fall` | Ico or Yorda leaves the FALL act (5) | `game: fall: tick 1212, stage 4 "st04 (TEST)"; Ico fell 300 units in 2 ticks from (40, 500, 0), landed in act mode 0` |
| `down` | the down act (0x15) begins | `game: down: tick 1213, stage 4 "st04 (TEST)"; Ico knocked down at (40, 200, 0)` |
| `death` | the DEAD act (0x16), or Ico's stone act (24) | `game: death: tick 1214, stage 4 "st04 (TEST)"; Ico, a fatal fall at (40, 200, 0)` |
| `save` | a card save completed (`ICO_GS_EV_SAVE_DONE`) | `game: save: tick 1216, stage 4 "st04 (TEST)"; a memory card save on the couch label 312` |
| `checkpoint` | `CheckPoint` kept the game block (`ICO_GS_EV_CHECKPOINT`) | `game: checkpoint: tick 1216, stage 4 "st04 (TEST)"; the game block kept (a script's checkpoint, an idol door or a couch; 1 this tick)` |
| `load`, `state load`, `new game` | a card load began, a save state was loaded, gflag 382 came on; each followed by the values block | `game: load: tick 1217, stage 4 "st04 (TEST)"; a memory card load began` |
| `game over`, `ending`, `movie`, `cutscene`, `weapon` | the game's signals (`port/include/ico_gamestate.h`) | `game: cutscene: tick 1216, stage 4 "st04 (TEST)"; part 3 skipped` |
| `journal full` | a kind's budget used up (once a kind) | `game: journal full: tick 1795, stage 4 "st04 (TEST)"; 400 down lines this run; from here every 100th is written` |

### The capture's end

```
game: capture end: tick 1088, stage 4 "st04 (TEST)"; 1, portal (she was taken in: the game over); carried 83 ticks (2.8 s), the dive from its tick 73 by Shadow label 2100 (model 23, from generator 77); motions carry run 66, carry walk 0, carry fly 6, run 0, fly 0, dive 11, other 0; travelled 1338 units (483 a second), straight line 100 units (path 13.38 times it), 0 jumps; turned 795 degrees, net 795 (2 full circles); path nodes 5; still 11 ticks; portal label 77 at (500, 0, 0), she ended 490 units from it; round the portal 2.0 times, nearest 0 units, reached it yes; flights 1, after-fly bit 0 rose 0, bit 9 rose 1; from (500, 0, 100) to (500, 0, 0); brain TO_GENE at the end
```

- How it ended: `portal (she was taken in: the game over)` when `gameover_flag` rises while she is
  carried; `rescued (pulled out at the portal)` when the carry ends after the dive began;
  `dropped (before the portal)` when it ends before; `cut off (...)` for a stage change, the
  objects going (a load, a movie) or a save state's load.
- The dive is the carrier's pit dive, the five SINK motions of `actEnemyKidnapEnd` and its twins
  (`ico2/fumi/src/enemy_act.c`): 948-952 on the European, Japanese, Korean and Chinese discs,
  899-903 on the North American disc, 901-905 on the August 2001 preview, 934-938 on the June
  2001 demo. Its tick counts from the capture's first.
- The carrier: its layout label, its model id (the enemy table row's model) and the generator it
  came from (`Act.mother`), `-1` for none. A second carrier in one capture is named with
  `N carriers in turn`.
- Motions: ticks in each kind of the carrier's motion (`ctrl.motion`), by each disc's motion
  table (`ico_journal_motion_kind`, the lists of `options.h` `ico_opt_shadow_speed_motion`);
  `other` with the last such motion number.
- Travelled: the carrier's path along the floor, with its speed. A step over 200 units in a tick
  is counted as a jump, not travel. The straight line runs from where it took her to the portal
  (to where it ended when no portal was named).
- Turned: the sum of the heading changes of the path, from steps of at least 0.5 units, and
  their signed sum (net). Full circles are the net over 360, rounded down.
- Path nodes: changes of the carrier's next way node (`wayNodeX`/`Y`/`Z`). Still: ticks with a step
  under 0.5 units.
- The portal: the carrier's brain target while it is a generator (kind 33), its label and
  position, how often it changed, and how far she ended from it. The brain mode is
  `brainModeTable`'s name at the end (`TO_GENE` while it heads for a portal).
- Round the portal: the angle the carrier swept round the portal's position, in turns; nearest:
  the closest it came along the floor; reached it: whether the dive began.
- Flights: the carrier's entries into the flying act (6). The after-fly bits: rises of bit 0 and
  bit 9 of its `flags20` word. The European family's brain restarts its route on bit 9 after a
  landing and the North American disc's on bit 0, so on that disc a flight with a bit 9 rise and
  no bit 0 rise is a route that was not planned again after the landing.

## The values block

At the first tick, a new game, a card load, a save state's load, and a stage change when any value
differs from the last block written. The stage line names the tick of the block in force
(`values of tick N`), so every stage has its values without a block each time.

```
game: values: tick 1001, stage 4 "st04 (TEST)"; 12 lines follow (start)
game: value tick_rate: tick 1001, stage 4 "st04 (TEST)"; 30 a second (60 Hz: the disc's only video mode)
game: value disc_tables: tick 1001, stage 4 "st04 (TEST)"; 73 rows (27938 records) read from SCUS_971.13 on the North American disc at the start (the disc's own)
game: value enemy_table: tick 1001, stage 4 "st04 (TEST)"; SCUS-97113's own, 45 rows built into the program (ico2/sugipon/src/enemyKind.c); read as the disc's own rows
game: value difficulty: tick 1001, stage 4 "st04 (TEST)"; normal (chosen normal; the journey's record, origin none, journey 0000000000000000): every row the game's own
game: value rows: tick 1001, stage 4 "st04 (TEST)"; shadow_speed=original shade_toughness=original ... permadeath=false (the journey's record)
game: value shadow_speed: tick 1001, stage 4 "st04 (TEST)"; x1.00, turn x1.00 on the walking, running and flying motions (the journey's record, row shadow_speed; x1.00 is the game's own)
game: value pit_time: tick 1001, stage 4 "st04 (TEST)"; original, the disc's pull-in 462 ticks (15.4 s), factor 1.00 (the journey's record, row pit_time; original is the game's own)
game: value hold_type: tick 1001, stage 4 "st04 (TEST)"; disc, in force toggle (the setting Hold type, [gameplay] hold_type; disc is the game's own)
game: value door_fix: tick 1001, stage 4 "st04 (TEST)"; off (the setting Doorway fix, [gameplay] door_fix; off is the game's own)
game: value stick_fix: tick 1001, stage 4 "st04 (TEST)"; off (the setting [gameplay] stick_fix; off is the game's own)
game: value variants: tick 1001, stage 4 "st04 (TEST)"; no_cutscene_look=false ignore_cutscene_cameras=false sword_colour=original weapon=original chain_swing_speed=4 chain_swing_damping=4 (the settings in [variants]; each the game's own)
game: value developer: tick 1001, stage 4 "st04 (TEST)"; developer mode off, free movement off
```

- `tick_rate`: Main ticks a second and the video mode with its source: the disc's only mode, the
  setting `[video] video_mode`, or the port's default 60 Hz when the key is not set.
- `difficulty`: the record's mode as classified and as chosen, its origin and journey, and the
  rows that are not Normal's (Normal's rows are the game's own). `rows` lists every row.
- `variants`: the six `[variants]` settings outside the record, a `*` on each that is not the
  game's own.

## Budgets and cost

- Each kind of line has a budget a run: stage 1500, capture 600 (start and end), fight 600, fall
  400, down 400, death 200, save and checkpoint 400, load 200, the other signals 800, values 3000.
  Past it every 100th line is written with `(line N of this kind; past its budget of B a run only
  every 100th is written)`, and `journal full` says so once.
- A line is at most 960 bytes. A long run of ordinary play writes a few hundred lines.
- A tick takes one sample: a dozen field reads, the enemy kind list (at most 32 active Shadows are
  listed, the walk stops at 256 objects) and a few float operations, no allocation and no I/O
  unless a line is written. The values are read only on a tick that may write the block.
  `game_journal_test` measures a tick with a capture in progress and three Shadows.

## The report

`game-journal.txt` in every report zip (`port/platform/report.c`, `ico_report_set_journal`): the
line counts, the last values block, and the last 160 lines, each kept to 480 bytes, oldest first,
from a static ring (`ico_journal_report_text`: static data and `snprintf` only, as the crash path
needs).

## What is not read

- The enemy table row of a Shadow (its kind) lives in `enemy.c`'s own work record, which no header
  declares; the journal names its model id instead.
- A checkpoint's cause (a stage script, an idol door, a couch) is not passed by `CheckPoint`'s
  signal; the line names all three.
- The flying carrier's landing-point search and the brain's mails (the way error that makes a
  Shadow stand 30 ticks) leave no field to read; the capture's `still` ticks and `path nodes` show
  their effect.
