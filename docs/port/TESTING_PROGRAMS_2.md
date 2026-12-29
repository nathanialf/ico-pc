# Test programs, continued

Cases added to programs whose entries are in [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md) (the repo
keeps every file under 256 KiB), and programs whose entries that page has no room for, by the
directory the program lives in. The entries read as that
page's do ([Reading the entries](TESTING_PROGRAMS.md#reading-the-entries)).

## tools

- `check_scene_rerun.py` (`scene_rerun_gate`, `scene_rerun_gate_selftest`; `rd_start_checks.cmake`,
  [RENDER_PERF_2.md](RENDER_PERF_2.md)): every start-up check of the table whose function reads
  SCENE's target runs again at a new SCENE size (`rd_fog_path.c` `kSceneRerun`) or has its reason
  in the script's `NOT_SCALED` (exact by construction at any scale, a property of the device, off
  in a release); the list in the table's order, no row in both lists, no stale row. The selftest
  finds a left-out check, a list out of order, a stale row and a row in both on synthetic sources,
  and passes a whole list.
- `test/phone_run_test.py` (`phone_run`; [ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-hosts-tool)):
  `tools/phone_run.py` against a fake adb written into the build folder: the status's parse, a
  command's id and its file written through a temporary name, a refused and a failed result, a
  timeout, the status standing still (no alarm before the first Main tick; a crash where the process is gone or its log's run ended), the app's process gone, the app not in front, too warm, the
  fixed address and a new port found by mDNS, the connection lost, the manifest's files pulled and
  a missing one refused, a new run told by its id, the first-room plan end to end through
  `main()` (the commands in order, the summary line; a load through the checkpoint refused), and
  `new-game-through` over a scripted opening and scenes (no command file written from the start
  until the title bench has ended, nor between New Game and the boy in play in the first room,
  none that skips content, the title bench's files and baselines, the opening's rows, the scenes' CSV, each stage's ranges in the
  summary, the paused hold after the play (`pause` and `unpause`, its rows' stage `pause` and its
  own range in the summary, none at `--paused-blocks 0`, `NOT PAUSED` when no read showed the
  menu), a pause again while frames are held, the bound `--pauses`); three frames at the title
  with one timed a run (three title runs waited for and pulled into `title/1` to `title/3`, nothing
  sent before the third ended, each run's new baselines, at `--title-benches 4`), the bound
  `--title-benches` (said in the summary; New Game sent while the game begins another title run,
  its wait not counting the run), the default of one title run (New Game sent after it, its files
  pulled after New Game when nothing is held, the bound said),
  and a failed run (exit 1, the app not stopped, the last status printed, the latest bench files
  pulled into `at-failure/`); the thermal gate before a measuring run (`dumpsys thermalservice`
  texts written for the test read into the status and the headroom made from the SKIN sensors,
  the gate's decisions, the app's own figures first, warm: the app closed and read until cool,
  never cool: given up and started warm, nothing readable: not gated, `--no-cool`, the figures in
  `run-manifest.txt`, the read-only `thermal` verb, `frames-bench` with the gate before its push).
- `check_drop_ledger.py` (`drop_ledger_gate`, `drop_ledger_gate_selftest`; `rd_ledger.cmake`,
  [SCENE_LEDGER.md](SCENE_LEDGER.md#the-gate)): every place that leaves a model's draw out names a
  ledger reason. The reasons of `RdLedgerReason` and `rd_ledger.c`'s words agree in number and
  each reason has a hook call outside `rd_ledger.c`; every early return of `rd_create_vu_mesh` and
  `rd_draw_vu_mesh` and `rd_tex.c`'s `store` follows an `rd__ledger_` call in its block;
  `rd_note_cull_drop`, `visWalk`, `rd__vis_frame`, `rdtex_find`, `rdtex_replace` and
  `pac_hostBuild` call their hooks; the counted drop sites (the game's object, node and part box
  tests each followed by `REG_CULL_DROP`, the packet box test's remapped zeros and its callers,
  `regHostMesh`'s return without a mesh, the stream's batch cap and the packet notes, the stage
  animations' display flag tests each followed by `STAGE_HOST_HIDE` and their idle rows, the
  draw filter's callers each followed by a hook, the visibility test's NOP) keep their counts;
  the packet box test cannot return 0; the texture reasons and their words agree. The self-test: the rule finds an unledgered early return in a synthetic
  function and passes a ledgered one.
- `code_hash_a64.py --selftest`, its corpus (`code_hash_a64_selftest`): the twins' corpus
  (`tools/test/code_hash_a64_corpus.txt`): every function's hash under rules 1, 2 and 3 is the
  file's, every pair hashes alike or apart as the file says, and every decoder line's written
  registers under rules 3 and under rules 1 and 2 are the file's, as `code_hash_corpus` checks
  the C twin.
- `state_legacy_table.py check`, its rules (`state_legacy_tables`): a table's code hashes are of
  the current rules, or of rules 2 with a `hash_rules_kept` line saying why; a format 3 records'
  table (`record 3`, `hash_verify_rules 2`) holds the files its place asks for: the newest
  release's its symbol file, the one before it its `locals.z`, an older one neither.
- `test/state_legacy_gate_test.py` (`state_legacy_gate`, [PLATFORM.md](PLATFORM.md#saving-and-loading)):
  the Android package gate on the game's code (`tools/state_legacy_table.py gate`) over a fake
  release library and table and a new library, each a small ELF with a yielding game function,
  an indirect caller, one that holds no frame and a port function, their symbol files and lld
  style maps naming real game source files. The same code passes; the yielding function changed
  with its file unchanged fails naming it, its file and `code_changes.txt`; it passes with its
  file in the changed list, or recorded in `code_changes.txt` with its new hash (not with
  another); the indirect caller is gated, the leaf is not; the new library holding an erratum
  843419 patch site where the release had the load passes, rules 2 telling the two apart and
  rules 3 not. A yielding static of one name in two places is gated by its ordinal (`gRep#1`
  changed fails naming it, `gRep#0` not). A function pointer (`namesake_cases`): `gRep#0`'s start
  held in the data by a relative relocation, `gRep#0` changed with its file: the gate fails
  (`states holding the start of gRep#0 (held by construction in the game's data at 0x3f00)`, a
  section line placing `ico_gdata` there) while the
  new tree's `state_xbuild.h` lacks `ICO_XB_NAMESAKE_RULE`, passes with it (`gRep#1` unchanged
  tells them apart; the release's `gRep#0` and `gRep#1` of different code), fails with it when
  both changed and when the release's two had one code, passes recorded in `code_changes.txt`; a
  function the release's `taken.z` lists and this build lacks fails as gone, and passes proven in
  `not_held.txt`; `objcheck`'s functions gone from the objects (`gone_cases`): a static the
  release's text of an object's source defined and its code took the address of, renamed in the
  objects, fails (`pipeline_progress` as `window_pipeline_progress`), and does not when it is
  kept with a forward, moved to another object given, never taken or only called there, is
  listed when
  `not_held.txt` proves it, and is not judged when two files of the release define the name
  and its library held one; `start_verdict`'s table, each refusal a case of its own (counts two then three,
  an unknown hash, more than `NAMESAKE_MAX` namesakes). A port wait a game function calls, which yields
  (`pWait`): changed, it fails naming it (`FAIL the port's pWait`); recorded in
  `code_changes.txt` with its new hash, it passes; listed in `not_positions.txt`, it passes,
  named with its proof. A port function ending in a call right before
  one whose address the code takes (`pEnd` before `pNext`): changed, it is noted and passes. A game
  function changed with its file fails when a thread is started with it (`iosThreadCreate`,
  its first argument cast or not: `thread_cases`) or it is a wait the threads sleep in.
  `state_carry_check.py legacy` on the load's answer for a word inside a function held by the
  saved data alone (`inside_cases`): one refused fails for a release and is listed for a release
  candidate, an answer without the count is an error; one on a waiting thread's stack fails for
  a release whose table has `frames.z` and is listed for one whose table has not; a table without `frames.z` fails for the last.
  The functions a paused thread can sit in (`frame_cases`, `frame_words`), on hand-made code: the
  yield and what reaches it by a call, a tail, `b.cond` or `tbz` branch or by running on; a call
  or jump through a register; an import that calls back or is not known; stdio once `funopen` is
  imported; two of one name judged apart.
  A repeated name's function from another file at the same number with the same code (`home_cases`,
  `gate_homes`): fails naming both objects; recorded in `code_changes.txt` with the object here it
  passes, with another it fails; its code changed too, it is not judged; the last release's table
  without `homes.z` fails; a file moved to another target is the same (`same_home`).
  The read-only windows a state holds by construction (`port/state_legacy/README.md`): which
  addresses the code makes no state can hold (`dead_at_make`), on hand-built code: left in x9
  at a return or a `blr`, or with fewer than 64 words before the call, dead; at a `cbz`, `tbz`
  or a loop's way back, a branch out of the function, a `br`, in x0 to x7 at a call or return,
  kept in x19, x28 or x30, stored, put in a SIMD register, behind an unknown instruction or past
  64 words, held; the decoder's cases (CCMP and CCMN, PRFM, an LSE atomic's Rs, EXTR's Rm,
  BFXIL, SETF8 and RMIF, MADD's Ra). The object rule (`local_cases`): a window word inside a
  switch table of the release's `locals.z`, its window grown into the constant before it and
  the new library padding the table: without `locals.z` it fails naming the window; with it,
  found by its object, or by its bytes when numbered second; without `ICO_XB_LOCAL_RULE` in the
  new tree, with its bytes changed, gone (its window's bytes still there), two of its key with
  its bytes, or an object of no given size at its ordinal (never taken, as the loader's
  `exact`), it fails naming the object. `rohold_rows` on a build whose symbol file names the
  table records the word a paused frame's code makes into it with the object as its window,
  and with the window grown into the constant when unnamed; `locals.z`'s rows and the row
  holding a word; `tools/android_syms_lines.py relro`'s objects from a small map (a
  `.rodata..L` one and a `.data.rel.ro` one named without their counters, one holding a symbol
  and the merged strings left out). The sources alone (`source_cases`): a function gone, a second
  static of its name, one of two gone and both of two changed fail; one of two changed, a comment,
  one moved to another file, kept behind an attribute or settled in the records do not. A second
  function of a name a waiting thread's stack can hold a word inside (`source_namesakes`,
  `frame_names`) fails too, and so does an unchanged game file's function that uses a port
  function made a macro, gone or given another prototype, or a port macro or inline function
  of another text (`source_port_calls`); not for a comment, a prototype moved to another header the
  game includes, a header it does not include, or with the game's file changed too.
- `state_legacy_sources` (`tools/state_legacy_table.py sources`, no build; the files only a release
  candidate compiles left out, `rc_sources`): the same rules on this
  tree against the newest Android release's sources from git, skipped where the clone lacks its
  commit (`port/state_legacy/README.md`, "Before a merge").

- `test/report_read_test.py` (`report_read`, [REPORT_READING.md](REPORT_READING.md#the-test)):
  `tools/report_read.py` with `-I` from the build folder over `tools/test/report_read/`, each whole
  output against its `.expected` file: a report folder (a log in the per-second form, flat then
  erratic above 52k triangles, a block marked short of its CPU and GPU times' rate, stalls and
  their classes; a start that lost the device inside the discard-free twins' self-test; last-run
  and mark files; the form's disc contradicted), the same kind of report as a zip made at test
  time (10 s blocks only, the stage 22 block at 42.5 of 60 marked, two SIGBUS ends after the run's
  end began), a bare log with the AppImage's unreadable end and journal lines, a log of
  unknown and cut lines, and four 10 s blocks without a perf line whose tick rate is their
  median, not the first block's. Each case's named lines must be in its output and no section may fail.
- `test/pic_log_read_test.py` (`pic_log_read`, [REPORT_READING.md](REPORT_READING.md#the-test)):
  the per-picture table from `pic_log_test` (the C ring's own text) read by `tools/report_read.py`
  as a file, a folder and a zip, the pictures section the same all three ways and equal to
  `tools/test/pic_log_read.expected` (stage 5's four slow pictures named by the GPU time, the
  queued time, the walk and the step rule's two holds before one; the pictures with two in
  flight; the holds by rule); then the explanation's rule on rows made in the test.

## port/config/test

- `config_test.c`, added: the first-run template's `zoom_keep_on_cut = false` (`config`).
- `sim_keys_test.c`, added: `gameplay.zoom_keep_on_cut` listed with the default `"false"` (20 keys
  of one default text), its carry harmless; a state saved before the key existed is the same with
  it off and a difference with it on (`sim_keys`).
- `config_test.c`, added: the first-run template's `yorda_look = "off"` (`config`).
- `sim_keys_test.c`, added: `gameplay.yorda_look` listed with the default `"off"` (19 keys of one
  default text), its carry harmless; a state saved before the key existed is the same with it off
  and a difference with it on (`sim_keys`).
- `config_test.c`, added: the first-run template's `zoom_type = "hold"` and `camera_reset = "off"`
  (`config`).
- `sim_keys_test.c`, added: `gameplay.camera_reset` listed with the default `"off"` (18 keys of
  one default text); a state saved before the key existed loads with it off and is refused with it
  on (`sim_keys`).
- `sim_keys_test.c`, added: `gameplay.zoom_type` listed with the default `"hold"` (17 keys of one
  default text); a state saved before the key existed loads under Hold and is refused under Toggle
  (`sim_keys`).

## port/game/test

- `zoom_toggle_test.c`, added: Keep zoom between shots (`ico_zoom_cut`,
  [GAME_FEATURES.md](GAME_FEATURES.md#keep-zoom-between-shots)): off, the game's reset under both
  types; on, the zoom kept only while the look-around's R2 test wanted it the tick before (R2 let
  go, a toggle turned off, the boy's pad or the camera's own pad, a stage start: the reset); a copy
  of the European arm's shot change and zoom step through a cutscene of three 60-tick shots with R2
  held (Hold) or pressed once (Toggle): off, each cut back to none; on, the zoom stays at its top
  through both cuts (`zoom_toggle`).
- `options_test.c`, added: `zoom_keep_on_cut`'s default, `true`, setter and reload; the text scan
  of `camera-root.c` (the shot change's `ico_zoom_cut` line, its declaration, no
  `debug_zoom_per = zoomBase;` left) and the simulation key (`options` and its six disc runs).
- `yorda_look_test.c`: Look at Yorda's rules (`port/game/yorda_look.h`,
  [GAME_FEATURES.md](GAME_FEATURES.md#look-at-yorda)), CPU only, linking the real `camera_reset.c`:
  Off answers 0 over 2000 pseudo-random ticks (and a toggle left on is gone); Hold follows L3, not
  without control or with her hand; Toggle on a press, held without repeat, off on the next press;
  a toggle ends without control, with her hand taken, on a new stage and with a Camera reset (Hold
  keeps looking; Camera reset off changes nothing), and an L3 held through each is no press; the
  Main tick clock (a pause keeps the toggle, L3 down at the first tick back is held, a load's
  rewind); a state's load ends a toggle; the game's side (`yorda_look_live.c`, compiled in with
  the game stubbed) on every disc body: the head turn and the camera on her or on the script's
  call-camera target in the look block's order, the script's flag (none on the June 2001 demo),
  her other stage in that body's order of reads, nothing while R1 runs that itself, nothing off,
  without control, with the stick locked by a script (a toggle ends), Free movement, the Debug
  camera, her hand, the European body's capture cut, on a pass the boy's objects did not run or
  without him; under Free movement one log line a run, at the first L3 the look would have taken
  (none with L3 up, the option Off, without control or with her hand), and the look back once it is
  off; `yorda_look.state` one FRESH block of four ints whose bytes copied back resume the
  toggle (`yorda_look`).
- `capsule_test.c`: the replay capsule's decisions and manifest ([REPLAY_CAPSULE.md](REPLAY_CAPSULE.md)),
  CPU only: nothing at the title; the first room, a stage change and a card save each give one
  anchor once the load conditions hold and the writer is free; a stage change within the minute
  after an anchor skipped and counted, a card save not; a save outranks a waiting stage change; a
  trigger whose conditions never hold dropped after its 1800 polls; save states off forget a
  trigger; the manifest's identity, anchor, cost, every simulation key, the recording's header and
  the replay's `[dev]` line with the load tick 200, and its cut; the 10 s line's clause (none,
  three anchors' count, total, longest and stage and the bytes held, none again); the platform
  rule (the five desktop tags keep a state, `android-arm64`, `android-x64` and `ios-arm64` none)
  and a stateless manifest's text, with no cost and no replay steps; with the pad recording
  off, `no inputs` and no replay steps on a phone and a desktop; the manifest's cost before
  the symbols record is built and after, new buffers and the held ones; the held buffers (the
  same buffer and capacity while large enough, a new one for a larger section) and their making at
  the start (`ico_capsule_reserve`); the anchor a
  report describes (`IcoCapsuleSlot`): a newer anchor's copy running or failed leaves the anchor
  before described (its set, cause, stage, tick and its own state words), only a finished copy
  moves the report to the new set, and a new anchor goes into the set not described; a report's
  reads of the slot are one anchor's with no switch, not while a switch is under way, not when a
  whole switch happened between their start and end, and are again after it (`capsule`).
- `pad_script_test.c`, its port 1 case (`pad_script`): `p1` lines into their own timeline, port 1
  connected and read through libpad exactly where they say, off at an `off` line and before the
  first, port 0 unchanged, their errors, a script without them leaving port 1 to the live input.
- `input_record_test.c`, its anchor case (`input_record`): the replay capsule's inputs with the
  recording on, loaded as a pad script, give the session's value at every tick from the anchor
  on; with it off, none: no file, an earlier run's file at the path removed, the status `off`; the first line is the anchor's tick, also where the pad did not change; a newer
  anchor ends the one before; a state's load ends it with its comment; the recording itself is as
  without an anchor; the second port (present, gone, back, a value change) read back as the
  script's port 1 at every tick from the anchor on, and no `p1` line in the recording.
- `report_test.c`, its capsule case (`report`): the capsule's manifest, inputs and state (stored)
  byte for byte and a status saying the state is in the zip; a state said to be 30 MB left out
  and named in the status; a state held in memory only (a crash's report): the manifest and the
  inputs, and a status saying so.
- `share_report_test.c`, its capsule case (`share_report`): the newest capsule set's manifest and
  inputs after a full list, its state only once it is there, none without a capsule.
- `game_journal_test.c`: the game journal ([GAME_JOURNAL.md](GAME_JOURNAL.md)), CPU only, the
  game's side (`game_journal_live.c`) compiled in with the game stubbed: every line in the reader's
  `game: <event>: tick T, stage S` form; the values block at the first tick, again at a stage change
  only when a value changed (Shadow speed Faster: the difficulty line names the row), at a card
  load and a state's load; four captures (two circles of a portal then the dive and the game over:
  `portal`, the turn, the full circles, the path nodes, the motions; the dive then let go:
  `rescued`; let go on the way: `dropped`; a state's load: `cut off`); a fight's Shadows came,
  killed and gone; a fall's height, a knock-down and a death; a couch save, a checkpoint and a
  skipped cutscene; the knock-downs past their budget and its note; the report's text and its cut;
  every disc's Shadow motions; and the cost of a tick with a capture and three Shadows
  (`game_journal`).
- `variants_test.c`, its developer-mode load (`variants` and its disc runs): a state saved with
  Developer mode on, loaded with it off (`ico_variants_developer_state_loaded`): achievements off
  as after the Debug menu's use, all seven bound switches back at this run's values (seven
  changed, none the second time), a variant on now giving its own value.
- `options_test.c`, added: `yorda_look`'s default, words, setter and reload; text scans: `boyact.c`
  names none of it (no `yorda_look`, no helper, no `|| look`, the four R1 tests for her other stage
  as shipped), `trace_host.c` calls `ico_yorda_look_tick` once; the simulation key (`options` and
  its six disc runs).
- `camera_reset_test.c`: Camera reset's press and stick mute (`port/game/camera_reset.h`,
  [GAME_FEATURES.md](GAME_FEATURES.md#camera-reset)), CPU only: off passes the stick through tick
  for tick over 2000 pseudo-random ticks (no reset, no cut); a press resets once with the cut
  marked, a held press does not repeat, a new press resets again; a stick held at the press reads 0
  until both its values are 0; no reset while not live, a press held from there is no press, and
  not live ends a mute; a reset ends a Zoom type Toggle latch (R2 still held is no new press) and
  leaves Hold's zoom; a copy of the arm's use (the two angles at rest in the press's tick, easing
  back as the game does when off); `camera_reset.state` one FRESH block whose bytes copied back
  resume the mute (`camera_reset`).
- `options_test.c`, added: `camera_reset`'s default, words, setter and reload; a text scan of
  `camera-ico2.c` (four `ico_cam_reset(` hooks, each right before the arm's own look-around test)
  and the simulation key (`options` and its six disc runs).
- `stage_tool_keep_test.c`: Keep stage settings between areas (`port/game/stage_tool_keep.h`,
  [GAME_FEATURES.md](GAME_FEATURES.md#keep-stage-settings)), the module, the Debug menu's gate, `ZFog.c`
  and the matrices whole, on each of the seven discs in one run: the row or Developer mode off (the
  area's record bit for bit, nothing made again); each field alone over two area loads, the rest the
  area's own, and on the 2001 discs nothing past 0x130; the lights and the filter word made again only
  for their words; a room's writes outside the tool's stretch not kept, a kept value written over by a
  room back in the next; a value put back let go (float steps up and down, a direction rewritten
  without a turn); a state's load, the Light Tool open there with nothing pressed; Load Settings (a
  whole record in one tick); the title, the model viewer and a film left alone; one log line when a
  value becomes kept and one when it is let go; the row and Developer mode off forgetting; another tool's pass; the
  real Fog Tool moved with the pad and the next area's fog table; every word the tools' tables name in
  `GsBase.c`, `Shadow.c` and `ZFog.c`, and Light Tool's vectors, a field of the module, and the calls
  in `model_viewer.c` and `state_host.c` (text scans) (`stage_tool_keep`). CPU only, under a second.
- `options_test.c`, added: both `InitIcoMisc` copies call `ico_stage_tool_stage_loaded` right after
  its pack and `ico_yorda_trip_stage_loaded` and before `fog_MakeFogClut` (a text scan); `config_test.c` and
  `sim_keys_test.c`: `developer.keep_stage_settings`, `false`, its carry harmless.
- `settings_test.c`, `settings_discs_test.c`, added: Developer > Keep stage settings between areas
  right after the Debug menu, on every disc, with Developer mode only; Off by default, Right On with
  its key set and saved, its note on the cursor, Left Off (`testStageKeep`).
- `zoom_toggle_test.c`: Zoom type's latch (`port/game/zoom_toggle.h`,
  [GAME_FEATURES.md](GAME_FEATURES.md#zoom-type)), CPU only: Hold returns the game's R2 test over
  2000 pseudo-random ticks of the bit, a script's zoom, the source's liveness, the source and the
  camera mode; Toggle's press and release (in, and stays in), the second press (out), a level held
  50 ticks (one flip); the clears (a script's zoom, a press held through it doing nothing after,
  the source not live and R2 still held when it is live again (a press), a new source, a new camera
  mode, a stage start, R2 held into a new stage); a copy of the camera arm's step choice
  (`camera-root.c`, whose lines `options_test` finds four times) giving the game's steps under
  Hold over 2000 random ticks and Toggle's steps over a press;
  Toggle to Hold while zoomed (cleared), Hold to Toggle while held (no flip); the June 2001
  look-around's test; `zoom_toggle.state` one FRESH block whose bytes copied back resume the latch
  (`zoom_toggle`).
- `options_test.c`, added: `zoom_type`'s default, words, setter and reload; the text scans of
  `camera-root.c` (four `ico_zoom_held(` tests, no `else if (p->now & 2)` left, the two resets,
  the source numbers) and `camera-ico2.c` (the June 2001 look-around's `ico_zoom_wanted`), and the
  simulation key (`options` and its six disc runs).

- `stage_disp_test.c`: `stage_DispAnimation`'s row skip (`StageAnimation.c` compiled in) on each disc
  its main body serves: the European disc leaves row 66 out, the Japanese, Korean and Chinese discs
  row 62, the North American disc none, so its row 66 (`deja_lightning.bga`, the dream's room) is
  drawn; each walk ran to its end. `stage_PlayBgAnimation`'s next frame for a row of step 2 from
  frame 10 at 60 Hz: 12 on every disc at the game's frame step 2; at a frame step of 1, 11 on the
  Japanese and North American discs (the frame-rate formula their builds use) and 12 on the
  European disc (`stage_disp`).

- `game_speed_test.c` (`game_speed`): Game speed's keys, the row's step around both ways, Fast
  forward's switch, the speed the row was left at against those it passed, over a save and a reload, values outside, and neither
  key in `ICO_SIM_KEYS` (a text scan).

## port/input/test

- `key_hold_test.c`: a key pressed and let go before the game read the pad
  (`port/input/key_hold.c`, [INPUT.md](INPUT.md#devices)) over made-up pumps: kept down in its
  pump's sample and until a read came after its press, then up; a pump with no read keeps it; a
  key held past a read let go at once; a release with no press seen, a repeat, a new press of a
  kept key; the bounds (`ICO_INPUT_TAP_MAX_CALLS` samples, 0.5 s) and their count; the focus lost
  (`key_hold`).
- `pad_hold_test.c`: a controller's press that came and went between two reads (`port/input/pad_hold.c`,
  [INPUT.md](INPUT.md#devices)): events, samples, the binding step and `scePadRead`: taps, a held
  button, press-release-press, a double tap, mashing, triggers and their stages, a bound stick
  direction, a shortcut, the drops, the 0.5 s bounds, a progress screen, the presses' line, a recording and its replay (`pad_hold`).
- `pad_tap_sdl_test.c`: the same through SDL's virtual controllers and `port/input/input_sdl.c`, both
  players, and what is pressed under a progress screen, before a state's load and as the focus goes
  (`pad_tap_sdl`; the window build).
- `pad_kind_test.c`: the kind of controller pressed last (`port/input/pad_kind.c`,
  [INPUT.md](INPUT.md#devices)): every value of SDL 3.4.18's gamepad type to its kind (Xbox 360,
  Xbox One, Steam: Xbox; Switch Pro, Joy-Con pair: Nintendo; GameCube: GameCube; a single
  Joy-Con: Joy-Con; PS4 and PS5: PlayStation 4 / 5; the rest PlayStation) and name; with the pad's
  mapping (`ico_pad_kind_of_sdl`), a single Joy-Con without shoulder buttons Joy-Con without
  shoulders and every other type its type's kind, shoulders or not; the id table
  (`ico_pad_kind_of_ids`: the Stadia controller and the Amazon Luna controller over USB and
  Bluetooth and the three NVIDIA SHIELD ids whatever the type, ids without a row, the Fire game controller's among them, left to
  the type); the pictures Auto names for each kind,
  values out of range, the kind a sequence of reported presses leaves (keyboard, mouse and touch
  PlayStation) and the changes counted once each, and whether the last press came from a
  controller (`ico_input_last_press_from_pad`: not before any press, not after a key, a mouse
  button or a touch, yes after a pad's press of an unchanged kind) (`pad_kind`).
- `pad_caps_test.c`: what each connected controller can do (`port/input/pad_caps.c`,
  [INPUT.md](INPUT.md#what-each-controller-can-do)): records set, read and cleared per slot, the
  any-pad queries (an RGB light, an axis trigger, the PS5 slots by the real type), the properties
  read again after the open, the log's text form (both types when they differ), a slot
  reused, slots out of range, and the `ICO_PAD_FAKE` test fake from the environment and from
  text; the start summary's controller field with four fake pads with long names (whole records
  or none in every room, the ones left out counted, the summary's later fields never cut)
  (`pad_caps`).
- `pad_light_test.c`: the light bar (`port/input/pad_light.c`,
  [INPUT.md](INPUT.md#the-light-bar)): each state's colour and level, the pulse's bounds, the
  cross-fade's ends, the hit's flash, the save's swell, the idol doors' flicker and its ends, the
  game over's fade reaching exactly off, also with the game-over screen paused (then Continue,
  Quit to the title, New Game), a real pause holding the flash, the swell and the pulse, an exact
  load's rebase (no stuck game over or flicker, no event from counters that jumped, a state on the
  game-over screen off), the events' order, an inactive step, the colour a function of the struct
  alone (other machines and the program's copy stepped between its ticks, a copy made mid-way); the
  sender over a fake (a change only, at most one send each 100 ms, a new pad, a failed send
  stopping its slot, Off, the release constant) and the light's re-reads after a connect
  (none and no line while Light bar is off); the hit's flash on the pad with the step and the
  sender together (every phase of a 7 ms pump against 30 ticks a second, the colour changing every
  tick around the hit: full red at most 100 ms and a pump late, shown at least 300 ms less that);
  the summary line (none in the first minute or a minute without a send, at most one a minute, its
  text, two pads with a refusal, a short buffer)
  (`pad_light`).
- `pad_invert_test.c`: Invert camera X and Y (`[input] camera_invert_x`, `camera_invert_y`,
  [INPUT.md](INPUT.md#the-virtual-pad)): the keys read and written, the superseded
  `mouse_invert_y` read as `camera_invert_y` and a change of the row from it kept; no source's
  step turning its stick, the pad host turning port 0's merged stick whichever source won;
  Mirror x Invert X on screen and Invert Y under both mirrors for the controller, touch's look
  pad, the mouse and the keys; every reader of the pad through `scePadRead` (the camera's bytes
  negated, the menus' bytes unchanged, photo mode's read as pushed, Free movement's y as pushed,
  port 1 never turned); touch's buttons, overlay and layout editor the same with the rows on
  (`pad_invert`).
- `remote_touch_test.c`: an rc build's remote fingers (`port/input/remote_touch.h`,
  [ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-fingers)) through the real touch mapper and pad host,
  no SDL: every control's place by name on a phone's layout (3040 x 1440 at 560 dpi, with and
  without insets) and a monitor's at every size, the mapper giving it to that control; L3 and R3
  refused until their settings bring them, an Off control and one covered whole refused, a
  covered middle moved to a point of the control; pixels and fractions; a drag of the look pad
  read by the game tick by tick, the camera stick given (`ico_input_camera_given`) turned by
  Invert camera X and Mirror in the four combinations and by Invert camera Y, decaying to the
  centre after the lift; a finger on each of the 16 buttons pressing it; R2 held while another
  finger drags the look pad; a pad script's stick as written (`remote_touch`).
- `trigger_feel_test.c`: the resistance step on a DualSense's staged trigger
  (`port/input/trigger_feel.c`, [INPUT.md](INPUT.md#the-resistance-step-on-a-dualsense)) through
  a fake sender: the 47-byte packet byte for byte against the recorded layout, the gate by real
  type and vendor, a packet only on a change, the clears (binding, option, close, quit), a
  refusal, the rumble's re-send after a packet, the log text (`trigger_feel`).

## port/platform/test

- `gpu_access_linux_test.c`: the graphics device's access on a Linux desktop
  (`gpu_access_linux.c`, [PLATFORM.md](PLATFORM.md#graphics-device-access-on-linux)) over fake
  roots under the build folder and fake process calls: not ChromeOS (a plain system with an
  openable node), no node (ChromeOS's newer kind with an empty `/dev/dri`), the node's group not
  held and not listed (`no-group`), listed but not held (`not-live`, also with a group name that
  starts like the user's and the user's first group from `/etc/passwd`), openable, held yet
  refused (`denied`); a process with 70 groups, the node's the 68th (held when every group is
  asked, never `no-group`; with only the first 64 known, or the groups not read,
  `ICO_GPU_ACCESS_GROUPS_UNREAD` and "could not be determined"; the real calls give this
  process's own count whatever the room); each case's log text and summary exactly, and the
  case names; the second log line (`ico_gpu_access_env_text`: two driver settings from a fake
  environment and two Vulkan drivers in the fake root exactly, a file that is not `.json` left
  out, none of either, a 16-byte buffer); `testFilesHidden`: whether the Files app hides the dumps
  folder, only over a fake ChromeOS root and only under a dot folder (`gpu_access_linux`; Linux
  hosts).
- `gl_switch_rule_test.c`, continued ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)): issue 243,
  Automatic's walk, its time (`ico_auto_walk_spent`: three tries of 0.21, 0.33 and 0.30 s read
  "3 tries that did not start, 0.84 s"; the start counts each from `open_window` and says it in
  the line that ends a search on the processor) and the two window tests' ini naming
  `backend=vulkan` (a chosen renderer never walks, so CI's lavapipe runs start on it at once);
  the walk
  (`ico_auto_walk_next` over fake linked lists): a Vulkan that did not start (its first swapchain
  or its device) goes to OpenGL, then OpenGL ES, then nothing; a software Vulkan goes to OpenGL
  and the refusal stays on; every API software ends on Vulkan with the refusal off; OpenGL ES
  held by a compile goes back to the software OpenGL with the reason; a build of Vulkan alone
  goes back to it at once; the player's choice is not walked; Windows walks Direct3D 12 then
  OpenGL with no OpenGL ES and no refusal, a marked Direct3D 12 skipped; and `window_host.c`
  calling the walk and the refusal with the build and the choice; issue 253, `testDisplayOnly`:
  the video drivers without a window manager by name (`ico_window_display_only`: kmsdrm and
  vivante, no desktop driver, SDL's own spelling only) and the start's window
  (`ico_window_start_place` over fake display lists): on kmsdrm the default Windowed 960x720
  becomes Fullscreen at the display's desktop mode 640x480, Borderless and Fullscreen too, the
  first listed mode with a size when the desktop mode is unknown, the size asked when nothing is
  known, nothing changed on a desktop driver; and `window_host.c` with `window_place.c` making every try's
  window at the rule's place, asking SDL for no window mode there and holding the row
  (`gl_switch_rule`).
- `remote_cmd_test.c`: an rc build's remote's commands (`new-game`: nothing pressed once the game
  left the title; the attract movie the idle title gave way to is Start back to the title, the
  switch to it waited out, neither taken for the new game, and `title` the same) (`remote_cmd.h`,
  [ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-commands)): every verb with its arguments and
  defaults (`bench-run ROWS`: every row without it or with `all`, a family and a part of a
  name, families in any case; refused: two words, an empty item, a character not taken), the
  refusals word for word in part, the buttons' and sticks' words both ways, the
  presses' pad scripts (a hold's buttons as the rest), the command files' names and completeness,
  the helpers' presses on every screen and the boy in play; `held-at`'s moments kept as given,
  `held-worst` and `held-save`, and their refusals; `finger` and `drag` with their SPOTs (a
  control's name and offset, window fractions or pixels) and refusals; `graphics-api` with a
  name, `keep` and `revert`, refused without a word, with two, with a capital or a `.`, and at
  16 characters; the commands' section of
  ANDROID_REMOTE.md naming every verb and frame kind, its fingers' section every control
  (`remote_cmd`).
- `bench_held_test.c`: an rc build's held frames (`bench_held.h`,
  [ANDROID_REMOTE.md](ANDROID_REMOTE.md#held-frames)): `held-at`'s moments read and refused and
  their bound of 16; the worst mode over made-up records (nothing in a stage's first 30 pictures,
  the median of three so one picture's spike is not taken, a record of the pause ending the run,
  the guard after a copy, the margin and the gap before a replacement, an arm moved by a higher
  score and dropped at a stage's change, the held frame's own GPU time from its own record); the
  moments due, late and missed; the slots' bounds (10 stages, 16 frames, 160 MB, 64 MB a frame,
  a stage's replacement giving its bytes back); `held-save`'s names, its index line and the
  status's words (`bench_held`).
- `remote_status_test.c`: the remote's status (`remote_status.h`,
  [ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-status)): every key once and in order, a value's line
  breaks flattened, `none` where nothing was read, a short buffer; what is a change of state and
  what is not; the `touch` and `cam_stick` lines; the system log line; the atomic write into a folder under the build folder (whole,
  replaced by a second write, no temporary name left, a missing folder refused); the manifest;
  the bench's screen words (`remote_status`).
- `code_hash_corpus_test.c` (`code_hash_corpus`): the arm64 code hash's C twin against the
  Python twin's hashes on their shared corpus (`tools/test/code_hash_a64_corpus.txt`, the
  argument): real functions of two Android builds of one game source (the bird's brain thread
  with the linker's erratum 843419 patch site and its stub in one; `GetCloth4D`,
  `gameblock_read`, `debug_Menu` and `reg_DispMultiPri`, whose page registers rules 1 and 2
  lost; two more patch sites) and variants (another stub instruction, a stub store, a stub that
  does not branch back, no stub to read, the site's ADRP off page offset 0xff8 / 0xffc, another
  stack slot, a real write of each page register). Every hash under rules 1, 2 and 3 is the
  file's, each pair hashes alike or apart as the file says (the builds' pairs alike under rules
  3 and apart under rules 2; every variant apart under rules 3), 43 instructions' written
  registers under rules 3 and under rules 1 and 2 are the file's, and the patch sites found are
  one in the rc's bird and none in the release's; the carry verdicts (whether an ADRP's page
  can be held by a paused thread, `ico_code_a64_page_carried`) of every ADRP of eight real
  functions and of 16 hand-made ones (callee-saved or scratch register across a call, an
  argument, a tail call, MOV and ADD of 0 copies, a store, LDAR and PRFM that write nothing, an
  unknown word, an overwrite, a return, a jump table) equal the Python twin's. The paused-frame
  analysis (`state_frames.c`, [SAVE_STATE_VERSIONS.md](SAVE_STATE_VERSIONS.md#across-versions) **By where it is
  held**) against its Python twin (`FrFn`, `fr_sources` in
  `tools/code_hash_a64.py`) on the same entries and the functions of a bird thread's yield
  chain (frame 0's `ico_fiber_yield`, `ico_sched_sleep`, `_ACTWait`, `iosThreadMain`,
  `thread_main`, `_mco_main`, `SleepThread`, and the shrink-wrapped `ico_sched_signal_sema`):
  every entry's frame setup or refusal and its word (`frame`), x19-x28's sources at the bird's
  eight waits and x19-x28, x0 and x8's at every call of the chain (`sources`); the test asserts
  it read every entry's frame and at least 400 sources.
- `state_frames_test.c` (`state_frames`): a paused fiber's frames from its saved bytes
  (`state_frames.c`) on hand-made functions laid out as a bird thread's chain: an entry frame
  with minicoro's dummy return address at the stack's top, a producer with ADRPs into x25 and
  x26 kept across its call, a middle frame that touches neither, frame 0 that saves x25 and
  loads its own. The chain unwinds into four frames at their calls; x26 in the switch's
  registers is frame 0's and the middle's entry value, the producer's ADRP two frames up; x25
  in frame 0's save slot is the producer's ADRP. A tail call that
  leaves no frame (the producer calls a function that branches to frame 0) and two functions of
  one name unwind; a return address after no call, x30 and the return address apart, a frame
  pointer not the frame's, an address in no function, the entry's frame pointer wrong and the
  dummy return address with a saved x29 not 0, the dummy return address below the stack's top,
  a call its function makes with its frame popped and a frame record below the stack pointer
  (each with the rest of the chain valid) are refused, each named. Alloca, a register
  written and not saved, one written before it is saved, a frame set up away from the entry
  (shrink-wrapped), a signed return address, no frame record, a store over its own save slot, a
  branch out of the function with its frame set (a cold part) and a write of x29 after the setup
  are refused at their words; a tail call with the frame popped is followed.
  Sources: an ADRP through a MOV with a 64-bit load on the other path, an ADRP through ADD #0
  with a 32-bit write excluded, a 64-bit constant (FOREIGN), a copy of xzr passed over and not
  counted, an argument, a call's result, the caller's register, an ADD of an offset. The analysis' own refusals: a setup
  word storing no save, an access through x29 after its reload, a call with the frame popped
  and an unreached word (a landing pad), each at its word.
- `state_legacy_test.c`, its later cases (`state_legacy`): a format 2 table kept at rules 2 loads
  when its manifest says why (`hash_rules_kept`); the format 3 records' tables load with their
  code hashes alone (rules 2 and 3, address order, a few apart, no texts), and their symbol file
  cuts every function they hash. The compiler-private objects (`ico_legacy_locals`): the newest
  table's `locals.z` gives 563 in address order, `pac_MakePacket`'s two switch tables at
  0x42d5d0 and 0x42d5e8 and `file_LoadFile`'s jump tables at 0x42cfcc among them; the table
  before it keeps its own, and 11 words its states can hold, whose bytes the newest library has
  in more than one place, each lie in an object the newest table has unchanged under the same
  name and number; the table before that keeps none, gives none and loads; a `jumps.z` row the test adds beside it is
  merged in address order; either file cut short is refused, naming it. `frames.z`
  (`check_frames`): the newest table's names the yield and both `thStart` and none of 504 `snprintf`
  copies; the table before it has the file too, a table without it gives none.
- `state_leftover_test.c` (`state_leftover`): a word inside a function that differs here
  (`ICO_XB_STALE_RULE`, `ICO_XB_NUMBER_RULE`), builds A (it saved) and B (it loads) with statics
  `g_sel`, saved, checked and put through the restore's own scan. In live stack (`test_cases`): one
  more in front, changed or gone, kept as it is when A's table says no thread sits there; refused
  when one can, when the table does not say or is another build's, or when there is none (asking for it when it was not
  read). Refused: A's own edited while another file brings one of its shape that calls something
  else, its name held once or twice in A; one of the same shape in front, whose number and hash
  agree, held inside or by its start, also by the record's count alone. As many in both: the word
  goes to its number, by the table, the record's count, or an older record that names them all. In
  the arena with a copy in dead stack it is kept without a table; with one in live stack the table
  decides. A page start inside such a function (`test_pages`): refused in live stack, kept in dead
  stack; the page its own ADRP makes is kept with it. The package's judge (`test_judge`) on a table
  whose `frames.z` says no, says yes, is missing or is cut short.
- `state_name_test.c`, its later cases (`state_name`): a legacy table kept at rules 2 is read
  (its record says rules 2) and B loads the state; a table of rules 1 is not read
  (`test_legacy`). A format 3 record of rules 2 whose functions hash apart from B's under those
  rules is refused by them and loads through its build's table of code hashes
  (`IcoXbNow.xlate`: each function's row the record's hash and the current rules'), its return
  address translated; a table of another build (one row not the record's hash: `another
  build's`) or checking by other rules is not used, and a function whose current-rules hash
  differs too is refused with `(its instructions differ)` (`test_xlate`). A function pointer in
  the arena to the first of two statics `g_sel` whose code B changed (`ICO_XB_NAMESAKE_RULE`):
  refused without the saving version's functions (`want_namesakes`), loaded with A's symbols and
  hashes and named as B's first `g_sel` (the second unchanged at its number); refused when both
  changed, when B's first holds A's second's code, when B holds one `g_sel`, and for a return
  address inside the changed one (`test_namesake`). Every refusal of the rule a case of its own
  (`test_namesake_cases`): A's two namesakes of one code with B's first changed, three namesakes
  two of one code, a namesake added in front (two then three), the saving table's start of that
  number not the record's, the table without a namesake's row and without the changed one's own. A word on a thread's
  stack at a page start between two named objects, where a 16-byte anonymous constant follows
  an 8-byte one that B put elsewhere: placed by its 8 bytes from the word on, found once in B,
  counted and kept for the log (old and new place, the saving build's nearest symbol, where the
  save found it, the bytes); those bytes twice in B: refused (`lie here more than once`); the
  neighbour kept beside it: the two-sided window places it, none by forward bytes; eight 0x07
  bytes from the word on, found once: refused (one repeated byte); the word a page word too
  (a function with a live frame makes its page by ADRP) and an ordinary address in the arena:
  refused; a page word alone: its ADRP here translates it; a word inside an object that moved
  whole: translated; two words that block: both counted and named (`test_window_page`). A page
  word on fiber 1 that two ADRPs of the function it waits in (f_p) make in A and that are two
  pages in B: the save records only the ADRPs whose page a paused thread can hold, judged on A's
  words (`ICO_XB_CARRIED`): the first's page consumed by an ADD (not recorded), x25 kept across
  the call: x25's page, nothing to resolve; both held (the first stored): refused; neither: no
  producer, an ordinary bss address. The same record without the flag (as made before the rule) goes
  by its version's table (`carry.z` bits): the first dead there although B stores it, taken
  from x25's and counted (2 producers, 1 held, 1 not); both held by the table: refused; no
  table: refused. 17 producers whose 17th makes another page here: every one counted, refused
  (`test_page_split`). A bird thread's chain reduced to four functions (an entry, a producer
  with ADRPs of the bss's first page into x25 and x26, a middle frame touching neither, frame 0
  saving x25), its fiber's control page and stack laid out as minicoro leaves them: in B the two
  ADRPs make two pages, and the word is resolved by where it is held: the switch's saved x26
  (passed through frame 0 and the middle) takes x26's page, frame 0's save slot of x25 takes
  x25's; the places, the word marked for the fiber (no translation
  there, the bss's address off the fibers) and the two log entries checked. Without the fibers'
  bytes: refused, wanting them; a 64-bit load on one path, the page in frame 0's padding (`a stale
  page word in a stack slot that no rule resolves`, naming the fiber slot and the word), the page
  in d8, the page in the producer's save slot of its caller's x25 (minicoro's start): refused,
  each named; without frame 0's save, the two context slots take the two pages; a 32-bit write
  of x26 on one path is passed over when the heap image's page lies above 4 GB and refuses below
  it (the line says which side ran); a page in the middle frame's outgoing stack argument that
  frame 0 reads after its wait: refused; x26 from an ADRP the
  record names for no page: refused; from one it names only for another page of the fiber:
  passed over; from two named ADRPs that make two pages here: refused; the page a variable's
  address too, apart here: each place takes its ADRP's page; both ADRPs making one page with the
  variable's address apart from it (an earlier release's scheduler page): each place takes that
  page, the value off the fibers the variable's address; a state not Android's: not tried; a setup word storing the
  page with the sp move, a load through x29 after its reload, a call with the frame popped:
  refused by the analysis; the middle frame's outgoing word holding the page, whoever reads it
  or none (the reviews' counter-examples: frame 0, its tail callee or a later call reading it,
  frame 0 reaching it through its record's x29, through x10 or through x19, frame 0 running past
  its last word, and the shapes where nothing reads it): refused with the stale-word line; a
  stale copy one word below frame 0's stack pointer: left as it was (the one place no frame
  holds); the page exactly at frame 0's stack pointer, a local of a frame 0 that moves its stack
  pointer before it saves its record: refused, its frame's word (`test_page_place`). A
  function branching to its own `.cold` part with a page in a scratch register: the ADRP is a
  producer; the same branch to another function (a tail call): not; the cold part's own ADRP
  into x19: a producer too (`test_page_cold`). The
  owner's forward-bytes word of a state not Android's: not placed (`test_window_page`). A
  function pointer read as a return address (`test_after_call`): g_end ends in a BL, g_next
  follows it and a fiber's control page holds g_next outside its saved registers, B's g_end
  different. The save names no position and B loads; a save reading the whole page as a frame's
  (as older saves did) names g_end a position: refused without the state's bytes (`want_regions`), loaded with them (`not_held`
  1, the control page offset named); g_next in a live stack word too: refused, the place named
  (`a return address after a call`, `sp+0x8`), and the save names it a position too;
  a word inside g_end in the arena: refused, named (`inside it (+0x4) in the arena at +0x8`);
  the arena said to be plain data: B loads, and the restore's own scan with the verdict's
  translation leaves the word as it was and counts none without a translation (the check
  and the restore agree over the word); the same with g_end gone in B.
  A word inside a compiler-private switch table no symbol names (`test_local`, the load's
  object rule `ICO_XB_LOCAL_RULE`): A's 24-byte table follows a 2-byte constant and another
  table repeats its first 20 bytes, so the word's window grows into the constant; B pads the
  table by 4 bytes. Without the saving build's objects the window is missing and the state
  refused; with them (`IcoXbNow.old_local`, its `locals.z`) the word goes to the same offset in
  B's object of its key and ordinal, or in the one of its key with its bytes when B numbers it
  second (counted in `locals`); its bytes changed, the object gone (its window's bytes still
  there) or two of its key with its bytes: refused, naming the object. A build whose symbol
  file names the table (`test_local_named`): the save names the word by the object's ordinal
  and contents though its name is held once; B finds it at its ordinal or numbered second,
  refuses two with its bytes or changed bytes. `test_masked`'s private `.data.rel.ro` table is
  saved by its contents too. Its ordinal an object the symbol file gives no size, two sized
  ones with its bytes: refused (`in more than one place`).
- `dump_zip_test.c`, its scene ledger case (`dump_zip`): with a ledger text set
  (`ico_dump_zip_set_ledger`, [SCENE_LEDGER.md](SCENE_LEDGER.md#the-report)) a capture's zip that
  takes the log holds `scene-ledger.txt` byte for byte beside it; one without the log holds
  neither; with none set the zip is the frame and the log.
- `report_test.c`, its scene ledger case (`report`): with a ledger text set
  (`ico_report_set_ledger`, [SCENE_LEDGER.md](SCENE_LEDGER.md#the-report)) the report holds
  `scene-ledger.txt` byte for byte; with none set the next report has no such entry.
- `dump_zip_test.c`, its per-picture case (`dump_zip`): with the table's text set
  (`ico_dump_zip_set_pictures`, [REPORT_READING.md](REPORT_READING.md#the-per-picture-table)) a
  capture's zip that takes the log holds `pictures.txt` byte for byte beside it, its text made in a
  block of the size asked for.
- `report_test.c`, its per-picture case (`report`): with the table's reader set
  (`ico_report_set_pictures`) the report holds `pictures.txt` byte for byte, read one line a call
  until the reader's end; with none set the next report has no such entry.
- `pic_log_race_test.c` (`pic_log_race`): the per-picture ring read while a writer thread laps it
  (`port/platform/pic_log.h`: one writer, readers taking each row by its sequence number): the
  table formatted beside the writer 200 times or until 20000 rows are printed (the threads
  time-sliced on one CPU print most of the table each time), every printed row's frame, triangles, draws, CPU and
  GPU times those of its replay number (a row torn between two writes fails), some rows printed and
  some left out and counted; no sleep, the writer stopped by the reader or after 400 million rows.
  A reader without its recheck and a writer without its "being written" mark both fail it.
- `pic_log_test.c` (`pic_log`, [REPORT_READING.md](REPORT_READING.md#the-per-picture-table)): the
  ring past its 8192 rows (the newest kept, oldest first, the header's counts, the end line), a
  row being written left out and counted, a picture's and a held row's lines word for word with
  `-` where nothing was measured and `~` before an estimated queued time, the reads in whole lines
  (none into a buffer under a line), the whole text cut at a line, and the rate clause at its 0.9
  boundary (against 1000 / max(G, C), against the rate in force, G not timed, nothing known), and
  the keep frames' clause word for word (with pictures drawn anew, keep frames alone, none, a
  buffer too small).

- `state_fiber_test.c`, its `misses` case (`state_fiber`): another build's load counting the
  program words it cannot translate by their place ([SAVE_STATE_VERSIONS.md](SAVE_STATE_VERSIONS.md#across-versions)
  **The record**, `IcoStateMiss`). A fiber that wrote a deep frame and yielded is saved, and its
  image restored with a translation of this program's image onto itself that leaves a 64-byte
  hole; one word into the hole is planted at a time. With none planted nothing is counted. The
  deepest saved word and the last word below the saved stack pointer less 128 bytes (the split
  `ico_state_stack_dead_bytes` gives, the one the save's soft scan uses) are each counted dead,
  the verdict (`ico_state_miss_refuses`) keeps the load, the loaded line's counts read word for word
  and the fiber resumes to its end. The first word of the red zone, a word 64 bytes below the stack
  pointer, one 8 bytes above it and a callee-saved register of the switch context (x19 on arm64,
  rbx on x86-64; the layout checked through the saved stack pointer next to it) are each counted
  live with their fiber, place and offset, and the verdict refuses with the first one named word
  for word. A restore without a translation (a state of this build) leaves the planted word as it
  is and counts nothing. Under the address sanitizer the deep frame may lie on its fake stack:
  the dead cases are then skipped with a line. A place of the translation's own
  (`IcoStatePlace`, a page word resolved by where it is held) at 8 bytes above the stack
  pointer is checked, left out of the scan and set to its value, counted nowhere; a second copy
  of the word 16 bytes above is translated without the slot's mark and a live miss with it; a
  place whose saved word is another refuses the restore.
- `state_reloc_test.c`, its `misses` case (`state_reloc`): the same counting over synthetic
  regions. `ico_state_stack_dead_bytes` at each boundary (no stack pointer, one below 128, the live
  part starting at the base, 7 and 8 bytes into a word, rounding down, all of it dead); an arena
  with a translated word, two without one and one outside the image: one moved, two live with the
  first named at its offset, the refusal and the counts word for word; the game's data adding to
  the count without taking the first's place, and alone named at its own offset; a stack region
  whose two deepest words lie below the stack pointer less 128 counted dead, the words at sp - 128
  and sp + 16 live, the first named 128 bytes below the stack pointer; the dead words alone kept
  with the counts word for word; a new place clearing the dead range; a word read from a copy
  counted by its own address (the saved registers, the scheduler's table); a number kept as it
  is (`keep_code_numbers`' identity point) not counted while the word beside it is; no miss record refuses
  nothing; a scan of this build (no translation) moves the word by the delta and counts nothing.
- `last_run_skin_test.c` (ctest `last_run_skin`, a program of its own; CPU only): the skin check's
  counts in words (`port/platform/last_run_skin.c`, issue 217,
  [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-last-run-file)): the pipelines field's
  words and the summary's short form word for word on a phone (`(a tile-based phone GPU: none
  compiled)`) and elsewhere, nothing with the check off or without counts, the largest counts
  within `LAST_RUN_SKIN_SHORT_MAX`, a short buffer cut and terminated, none left untouched.
- `ahead_mark_test.c` (`ahead_mark`): the next picture submitted ahead, its mark on the install
  (`port/platform/ahead_mark.c`, [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-last-run-file)):
  the state table: `on` after a device loss, a GPU hang, the watchdog or a crash (whatever
  Android's reason), or with no end written and Android's crash, native crash or no response:
  blocked for the running version, its line word for word; of another version: cleared; `on` after a
  clean end, no end written with no record or an ordinary close by Android's reason (user
  requested, user stopped, low memory, signalled, its resources, the freezer, an update, other),
  or an end not read: cleared, not held off; `blocked` of the running version kept, of another cleared;
  no mark: nothing and no line; other text: cleared. Then on files in the build folder: the
  process's start with no mark says nothing and the in-effect write makes `on <version>` once a
  process, its line once; a loss with the order in effect blocks the version, kept at the next starts
  of it (a clean one and a close from the recent apps between), cleared and on again at the first
  start of the next version; a close from the recent apps (no end, Android's `REASON_USER_REQUESTED`), no
  record, a low-memory kill, an update and a signal: not blocked; Android's native crash with no
  end of ours: blocked.
- `exit_bus_test.c` (`exit_bus`): the AppImage's files unreadable while the game closes
  (`port/platform/exit_bus.c`, [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-appimages-files-at-the-exit)):
  the table built from a maps text (readable file mappings under the folder; outside it, a folder
  whose name only starts the same, anonymous, APPDIR as written, the cap and its count), the lookup
  by address (a range's end outside it) and the verdict (before the quit or not `BUS_ADRERR`: a
  crash); a maps text taken after a lazy detach (paths without the folder) that finds nothing by
  path, so a table read at the fault would call the Deck's fault a crash, while the start's table
  still holds the address; the end's line word for word and cut
  short; the trust's words (no mark, no FUSE, not the mount's root); the quit's kinds and words
  (the menu row, a signal, an event with the signals watched or not); the new end parsed back and
  classed as a clean end by the marks, a crash as a crash, neither blocking (a mark is a record).
  On Linux: the quit signals' handler in
  front of a stand-in for SDL's; a file mapped from a noted folder made resident (one range, its
  bytes, the helper thread's result and line), one outside not; the handler's own lookup
  (`ico_exit_bus_at_fault`) after the quit by the start's table noted from the Deck's maps
  (`ico_exit_bus__note_maps`), which this process's maps do not hold, so it can fail where the
  detach child is skipped; a file without the mark refused,
  and one with it in a plain folder refused with the FUSE words; each folder check alone (a plain
  folder neither on FUSE nor a mount's root, `/proc` a mount's root and not FUSE); children that note a folder, latch a quit, write the
  window's clean end, cut the file and read its page from an atexit handler: status 0, the quit's
  and the end's lines, last-run's own end, no report zip, the next start's lines, a SIGTERM named
  with its sender; the folder a tmpfs detached with `umount -l` before the fault, in a user
  namespace (reported skipped where the system allows none: then only the maps fixture covers the
  detach); two threads faulting at once, six runs, always status 0 and one end line; a second
  thread's fault while the thread that claimed the end holds after writing last-run's end (a
  tests-only hold, `ico_exit_bus__test_hold`): status 0, one end line, naming the claimant's
  address and not the other's; and as crashes exactly as before (status 3, `CRASH`, `crash
  (signal <n>)`, a report zip; the one-pass blend's record names the crash at the next start): no quit, the file outside the folder, no clean end, a SIGSEGV.
  Writes under the build folder. CPU only.
- `vu_zero_mark_test.c` (`vu_zero_mark`), `nodiscard_mark_test.c` (`nodiscard_mark`),
  `fastps_mark_test.c` (`fastps_mark`), `onepass_mark_test.c` (`onepass_mark`),
  `compact_mark_test.c` (`compact_mark`): the five attempts' marks on the install
  (`port/platform/*_mark.c`, [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-last-run-file)),
  a record of the run before, never a gate, through the shared checks of
  `port/platform/test/mark_record_check.h`: every stage (trying, counting, on, failed, blocked, a
  mark without a version, a text not known, a release's version with its commit, the twins'
  clipper line) at every end kind and with the running version, another one and a release's:
  never blocked, the file removed, the line the attempt's head and `a record of that run, not a
  gate: tried again`; no mark: `not tried`. The start's step on files in a folder of its own: every
  stage after a lost device, a crash, a cleanly closed loss, a close from the recent apps list, an
  ANR and a clean close: 0 returned, the file removed, no `_BLOCK` variable, the mark's path and
  version exported, the record's line; no mark: no line. `vu_zero_mark` also tests the end kind
  from last-run.txt's end and Android's record and the stage table the rate card's start rule
  reads; `compact_mark` the reporter's install after his first start (its five marks word for
  word, `clean, after: graphics device lost`): every one tried again and removed at the same
  version and at the next, the compaction's line word for word. CPU only.
- `last_run_test.c`, its skin case (`last_run`): `last_run_summary_text_with` with the skin check's
  figure between the resets and the free memory word for word, none or `""` as before, issue
  217's reporter's figures with the phase cut and the stage and tick whole, a long phase cut with
  the figures kept; then the run's file with a fake source (`last_run_set_skin_source`): the
  pipelines field holding the words before the note, the summary made again by the beat that sees
  the figure change and only then (the hook's calls counted), the report's words
  (`last_run_skin_now`), and with the check off or no source nothing in the field or the words.
- `perf_secs_test.c` (ctest `perf_secs`; CPU only): pictures a second by stage
  (`port/platform/perf_secs.c`, issue 179,
  [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#pictures-a-second)): a 10 s block at 25 a
  second with a 0.4 s hitch (its second 15), a stage change inside a second (the second keeps the
  stage of its first step) and the next block's start in the stage then, the part second at the
  end, pictures before any step (`?`), a quiet end, a block under 1 s, seconds past
  the 64 held counted apart, no second begun (no line) and a short buffer; the lines word for
  word.
- `perf_secs_test.c`, its seconds' GPU times and present intervals (`perf_secs`): each second's
  timed pictures' medians (GPU span, VU triangles, reduction, present pass) and longest present
  interval, the block's intervals (p50, p90, the longest; over 2, 3 and 4 ticks of the game's pace
  rounded to whole ticks, 2.5 ticks counted as 3; no tick clause without a pace), the first interval
  of a block from the block before's last present, a block with no present, records and intervals
  past the 2048 held counted, a pass of 0 ms left out of its median, the pictures line alone as
  before; the lines word for word.
- `stall_coincide_test.c`, its table (`stall_coincide`): the block's stalls against the pieces'
  shares (the largest share first, a piece with no name, the stalls naming none), a stall's row
  waiting for its two timed replays after, a row still waiting carried into the next block and
  written there with what it has, a block with only a carried row writing no share line, 13 rows in
  parts of 12 and 1, rows past 256 counted, the 2 s triangles' most (the span's edge, the ring's
  last 256), a pass stall's row naming its pass, a replay whose present and pass both stall counted
  once in the share line (and its piece once, the second stall's when the first named none), the
  count starting again in the next block; the lines word for word.
- `power_read_test.c` (ctest `power_read`, a program of its own; CPU only): the battery for the log
  (`port/platform/power_read.h`, issue 179) from strings in the test: the sysfs numbers (a sign,
  spaces, none, too long), the status and type words, a sample from the sysfs texts (uA and uV as mA
  and mV, a level over 100 refused, every file missing), a sample from the Java side's four ints
  (`INT_MIN` for no current, the status numbers), a block's currents (past 12 counted), voltages,
  level and status, the once and block lines word for word, a short buffer cut; the source picked
  (`power_pick`: the one giving a current first) and a reading's freshness (`power_fresh`, 2.5 s).
- `vmstat_read_test.c` (ctest `vmstat_read`, a program of its own; CPU only): the kernel's memory
  events a block (`port/platform/vmstat_read.h`, issue 179) from strings in the test: a newer
  kernel's text (allocstall by zone and the two refault counts summed, a count of a near name not
  taken), an older kernel's (one allocstall, one refault, no compaction or swap counts, no last
  newline), a text with none of the counts, the block's line (growth, not in the file, a count gone
  back) word for word, a short buffer cut.
- `play_note_test.c` (ctest `play_note`, CPU only): the longest run of frames not presented and the
  longest time between two pictures over a block's end, the major page faults of `/proc/self/stat`'s
  text with a name that holds brackets; the mount that holds a folder among nested, look-alike and
  escaped ones; a log read back whole, with a stray byte, and with 6000 foreign bytes, in pieces.
- `progress_window_test.c` (ctest `progress_window`, CPU only): the first run's progress window with
  fake SDL calls: the plain window; the plain renderer failing as on a display without a matching EGL
  configuration, the video system started again and the Vulkan window opened fullscreen; neither, with
  both reasons in the words.
- `sys_cell_test.c`, its new-copy case (`sys_cell`): `sys_cell_get_new` gives nothing before a
  write, the copy once, nothing again until the next write.
- `rd_vu_zero_test.c`, its longest clause (`rd_vu_zero`): the 10 s clause with every refusal
  reason, the shared lists and a checked picture at seven-digit counts fits `RD_VU_ZERO_TEXT_MAX`
  whole (the window's buffer).
- `linux_clocks_test.c` (ctest `linux_clocks`; Linux only, CPU only): the clocks and the heat a
  Linux system shows (`port/platform/linux_clocks.h`, issue 253) over trees it writes in the build
  folder, word for word: a Mali's devfreq entry beside a memory controller's, a CPU cluster, a zone,
  the clocks changed between two readings, a system that shows nothing, a short buffer.
- `ratecard_env_test.c` (ctest `ratecard_env`; CPU only): the start-up self-tests' record in the
  user folder (`port/platform/ratecard_env.h`, issue 253): there after the logs folder is emptied,
  one found in `logs` removed, beside the activity file without a user folder; the rate
  card's file in `logs`.
- `thermal_read_test.c` (ctest `thermal_read`, a program of its own; CPU only, not on Windows):
  the phone's heat and clocks (`port/platform/thermal_read.h`, issue 179) over fixture trees it
  writes in the build folder: the parsers (millidegrees and degrees, kHz, cpu lists, garbage), the
  zones chosen by type (a type of none of these, a garbage temperature, an unreadable one when not
  root, two hundred zones: four chosen, the scan capped at 128), no thermal folder, the CPU
  clusters from cpufreq's policies and from each core's folder, a second's reading, the once, token
  and block lines word for word.
- `rd_perf_where_test.c` (ctest `rd_perf_where`, a program of its own; CPU only): where the time
  went (`port/render/rd_perf_where.h`, issue 179) from a made-up block of the boat scene's shape:
  the seven lines word for word, a piece of 0 ms left out, a list not timed pass by pass, an effect
  without a name, the window's texts absent, no timed picture, a short buffer; the rate card's
  line from the reporter's card of issue 179 (118.29 ns a vertex, 541.76 ns a triangle, 0.003 ms
  a pass): each term `about` on its own, never `at most` or `at least` (list 0: 91.1k triangles
  about 49.4 ms; 273.3k corners about 32.3 ms, inside the triangles', not added; one pass; the
  card's units account for about 49.4 of 49.0 ms, the triangles and the passes; list 3: the
  triangles alone, about 6.6 of 15.0 ms), and `no rate card figure` (no `account for`) for no
  card, none given, another graphics API, an item not measured, one at or below 0, another unit,
  the other pre-pass state (both terms), an empty pass of another size, a list not timed pass by
  pass; with the pre-pass off on both the figures without the pre-pass vertex's words and the
  triangles alone accounted for; no VU or shadow
  volume triangles.
- `perf_secs_test.c`, its phone case (`perf_secs`): the second's last reading, `-` a second with
  none, the block's thermal line, nothing with no reading, the next block from nothing.
- `stall_coincide_test.c`, its phone case (`stall_coincide`): the reading at the row's end.
- `attempt_ledger_test.c`, its where case (`attempt_ledger`): the rows on with their counts, the
  judge's row in any reported state, a row not on left out, nothing taken from the block line.
- `report_test.c`, its marks case (`report`): issue 179's mark files (`vu-zero-mark.txt`,
  `ahead-mark.txt`, `nodiscard-mark.txt`) go in byte for byte when they are there; one not there,
  and all three once removed, have no entry.
- `share_report_test.c`, its marks case (`share_report`): the three mark files last, each when it
  is there; every kind, four zips and the marks fill `ICO_SHARE_REPORT_MAX`.
- `hotkeys_test.c`, its stage case (`hotkeys`): a stage change in the block leaves the stats
  period at 10 s (the block is not cut), before and after the window's own seconds (a stage, then
  another) give their line, the line word for word.
- `attempt_ledger_test.c`, its stalls clause (`attempt_ledger`): the clause names the stall lines'
  rule (`a present over 100 ms or a pass over 8 times its block median and 40 ms`), the Adreno
  row's second count left out where the row is not applicable.
- `stall_coincide_test.c`, its small medians (`stall_coincide`): a piece whose median is under
  0.1 ms left out of the judgement (0.1 kept, 0.099 left out), the VU triangles' ratio only
  against a median of 1 or more.
- `perf_hint_test.c`, its refused line (`perf_hint`): a session refused for three threads on a
  system that gives an update rate: one create call, off, never asked again (no session of other
  threads asked for), the line with the rate word for word; no rate, one thread, and refused after
  a session was made: one call each, the line's words.
- `pace_policy_test.c` and `window_scene_test.c`, the presents line's words (`pace_policy`,
  `window_scene`): the GPU span named as the median of the last 8 timed replays; the GPU gap
  line's stalls named as presents blocked over 50 ms; the hint on the block's mean GPU work
  whatever the median passed, no step named under R^2 0.80 (`fit: R^2 0.75, under 0.80`), the
  fit's R^2 or `the work flat` in its words; every variant of the hint swept with its figures at
  their widest (the GPU's time at and past its 9999.9 ms clamp, the game's rate up to its 999.9
  clamp, the widest scales, each kind of fit): the longest under the window's 512 bytes, a time
  past the clamp printed as the clamp, a rate past it no hint.
- `pace_rate_test.c` (`pace_rate`; [DISPLAY.md](DISPLAY.md#further-presents-and-the-game-step)):
  the pacing's rates per picture time. The timer path's decisions are the window's own
  (`pace_policy.c` `pace_timer_next`, the function `window_present.c` calls a turn of its loop),
  with `pace_policy.c`'s step rule, allowance and estimates, around models of the render thread
  (its plan with the real pending state: a picture posted is pending until taken,
  `pace_rt_plan_since`), its slot ahead, the submit thread and the GPU. The 2x case (NTSC and PAL,
  Frame rate 60 on a 60 Hz mailbox and vsync off uncapped): for the GPU's 9-90 ms a picture against
  the render thread's 5, 12 and 17 ms of reads, the rate at least 0.9 of the most the stages allow
  (60, `1000 / (G + gap)`, and `(2P - S) / C` pictures a frame with the closing step's S), the
  longest interval at most two required ones, the latency, the game's own rate within 0.5 % and no
  lag dropped in every cell (90 ms included), at most one picture waiting behind the one on the GPU
  where pictures queue, at most 1 % of the steps late below two periods a picture. The cells marked
  one at a time (Arm's GPUs on Android) model its hand-over for the rate alone; its order and count
  are `rd_submit_order`'s. The Steam Deck's waterfall (a 5 ms closing step, reads of 17-20 and 25
  ms, a 14.7 ms GPU): the window before PERF (planned step by step, the plan blind to a picture
  just posted) under the line (43, 37, 31, 31, 30 a second), the window now over it (49, 47, 44, 42,
  34). OpenGL and OpenGL ES on Wayland with vsync on (`testWayland`: 60 Hz, Uncapped, swaps that never
  wait; pictures of 16, 20, 25 and 27 ms): at least 0.95 of the most the stages allow, never more shown
  than the display's refreshes nor more made than 16 in 15 of them; and a cap of 144 on
  a 144 Hz display, which must keep its own gap (without it the light pictures must run past the
  display's rate). The route's two decisions are the window's own functions (`pace_timer_gap`,
  `pace_present_gpu`; their tables in `pace_policy_test.c`, the window's calls read from its source in
  `gl_switch_rule_test.c`). The same route with the thread off its processor now and then, and with
  in-betweens that hold it (`testUnwaitedFewCores`), and the vsync lock with the limit on a present's
  wait for the picture before (`testLockBounded`):
  [DISPLAY_ALLOWANCE.md](DISPLAY_ALLOWANCE.md#the-rule). The game beside a picture's reads (`testBeside`: the steps wait for none, or one a second
  does; 90 Hz, GPU pictures of 24.8 and 27.1 ms): 0.95 of the GPU's rate shown (0.93 with the frame
  slots apart), 0.98 of the game's frames presented, its rate within 0.5 %; planned as if every step
  waited, the cells of 16 ms reads and a 14 ms closing step must fall short.
  Frame rate Original at PAL and NTSC: 0.9 of `min(the tick's rate, 1000 / max(G + gap, C))`
  in every cell; the Mali-G52 boat's spread of spans gives 1 over their mean. Frame rate Original
  with reads longer than a step (`testOriginalSlowReads`, issue 248: OpenGL on llvmpipe, whose walk
  is the whole picture): a step a simulated vsync, the frame's close waiting for what is left of
  the picture's reads beside which the tick ran (`ICO_RD_DECOUPLE=0`), the gate and `pace_owed_resync` on the step's wait and the reads' typical time; walks of
  20, 60, 90, 139, 200 and 300 ms with a 20 ms present, PAL and NTSC: the game's rate within 0.5 %
  and no lag dropped, the pictures at least 0.9 of `1000 / (walk + present + a frame)`; the rule
  before (nothing owed) under 0.6 of the game's rate from 139 ms (the sabotage); 20 ms owes nothing;
  one 3 s stall is still dropped; the rule's arms one by one; with the close beside the reads, the
  game's rate with nothing owed and no fewer pictures. The tick beside the
  walk (`testOriginalBeside`): walks of 2 to 300 ms and ticks of 3 to 30, the gate asked as the window
  asks it (`pace_original_ask`), against the picture handed over at the close: neither fewer pictures
  nor a slower game, the game at its rate, no step later (two cells may be, by their tick and 3 ms at
  most, for more pictures), a job a little under two frames not waited for; a walk shorter than
  its tick, the whole job in the frame: the same pictures and no wait. The close does not wait for the
  reads, and the pictures are no fewer than where it does. The sabotage: asked once, or told of an
  earlier picture's reads while this one's are open, the gate loses pictures in at least 8 cells. Pictures bound by the GPU on OpenGL ES's path (`testOriginalGpuBound`: 20 to 70 ms
  of GPU, the present returning at the end of the picture before): 0.98 of the pictures the GPU can
  make, never under the hand-over at the close, the game at its rate, no step a period late, every frame left
  out counted as busy, and the screen's frame older than without the wait only where more pictures
  come (but for 45 to 50 ms of GPU); a present that returns at its own picture's end
  (`testOriginalOwnEnd`) keeps its gain. Original's
  uneven pictures (`testOriginalUneven`: 100 to 150 ms with long ones of 260 to 340 among them, a rise
  from 30 to 200, 400 throughout): no more lag dropped and no fewer pictures than with the owed lag
  unbounded. Pictures the processor draws at every other frame rate (issue 243), `pace_lock_vsync` at
  60 and 120 and the timer path at 60, 120, 144, 240 and Uncapped, in OpenGL's order and Vulkan's:
  `testSlowPictures` (20 to 400 ms: the game's rate within 0.5 %, no lag dropped, the lag at most 1.1
  pictures and four steps, the pictures at least 0.95 of `min(1000 / D, (1 - S / P) / W)`; at 130 and
  150 ms the skip before under 0.65 of the game's rate, on the lock's own code too), `testSlowUneven`,
  `testSlowSteps` (steps of 8 to 18 ms: the speed attainable, the longest gap, the pictures' floor),
  `testPlayLog` (four stretches of play by their blocks' own reads, submits and step times: every
  block at the game's speed but for the lag's bound, no second more than that ahead; the rule before
  reaches over 1.4 times the speed in a block, as the log did),
  `testSlowRules` (the skip's, the owed lag's and the allowance's arms one by one) and
  `testFastUnchanged` (reads of 12 to 30 ms: the run with the skip before, picture for picture).
  Only these judge the lag by `pace_owed_resync` on the timer path; the other cells count any lag
  over 100 ms as dropped. The step rule's
  pieces: `pace_step_frame_planned`'s cases, `pace_step_end_by_ns`, `pace_rt_plan_since`, a hold
  step by step that the frame planned whole passes, the trace's and the 10 s line's words.
  Two cells reach the decisions the others do not: a 50 ms closing step every other frame (the
  late skip: the game's 29.97 frames a second and no lag dropped, at Frame rate 60 and uncapped, G
  9 and 20 ms) and a 25 ms one every other frame at Frame rate 60 with a 30 ms GPU (the present
  allowance: at most 1 % of the steps late, none a period late). Mutations of `pace_timer_next` it
  catches: a new frame's wait dropped (56 failures), the idle ask dropped (50), the gap's end past
  the deadline (6), the further rule dropped (the model did not end within minutes here), the late
  skip dropped (8), the allowance dropped (1); the model's pending state off (60). OpenGL ES on
  the phone (`testPhoneGl`, `testPhoneEsPlay`: no submit thread, the slot ahead on): 0.95 of
  `min(60, 1000 / G, (2P - S) / C a frame)` with the swap's wait read as the GPU's
  (`PaceRtAsk.presentGpu`), the swap returning at once and at the picture before's GPU end, the
  pipe carried 50 s ahead and not, and the phone's own first-room play times (G 21.9 ms, C 14.6
  and 15.6 ms, S 6.6 ms: 45.6 and 45.5 a second of 45.7); the swap's wait read as the presents
  behind falls under (the sabotage; under 0.95 in 2 of 8 cells, and at the phone's times 44.3 and
  43.7 a second under that cell's bound, 0.98, where the phone showed 36.6 to 39.4). Every cell runs the allowance its API runs
  (`pace_budget_paced_mode`: paced with vsync off or a mailbox, OpenGL and Direct3D 11 neither).
  Hitches on a display queue (`testFifoHitch`: two late steps as the phone's logs have them, one
  hitch, three, and a load's run of 45; G 8 to 26.6 ms): from 3 s after the last 0.95 of the rate
  without them. The hold still there (`testFifoOverload`: in-between presents that block 28 ms
  make under 1 step in 100 half a period late, a third without the allowance, beside long steps of
  the game's own too, `testFifoOverloadLong`;
  `testFifoSlowOverrun`: 0.05 to 0.3 ms too slow a step, the rate changing once in 16 s at most)
  and let go again (`testFifoHeldHitches`: held at one a step, a hitch every 5 s;
  `testLockHitches`: the lock at two a step, too slow and light, with hitches). Two processors
  (`testFewCores`: the game thread off its own for 9 to 17 ms in 1 step in 200 and in 40, in no wait
  of its presents, G 20.5 to 26.5: 0.95 of the rate with none lost and 0.9 of the most;
  `testFewCoresOverload`: in-betweens that keep it off 28 ms each, under 1 step in 30 half a period
  late; `testStallsGameSpeed`: 1 in-between in 50 to 1 in 5 holding it 90 or 120 ms, the game no
  slower than with no late step excused and at 0.98 of its speed). No submit thread on a
  backend not OpenGL ES (`testOtherBackends`: desktop OpenGL, Direct3D 11 with its wait for room in
  the present queue, Vulkan with the submit thread off and a mailbox; 48 cells, each with the pipe
  carried 50 s ahead and not): the newer GPU end within two of the GPU's longest pictures lately and
  the reads after every idle ask and hand-over, 0.98 of the rate without the lead, 0.97 of the rule
  before's, no more late steps (even pictures); the rule before shows 30.0 in every carried cell.
  Uneven ones (`testOtherSpikes`: G 30 ms, 2 % of the reads 20 ms longer, forty seeds, the three
  backends' shapes): late steps within 0.25 % of the steps of OpenGL ES's rule in the same cell, 0.97
  of its rate, no lower than the rule before's rate. A window not
  selected (`testUnselected`: a minute of reads of 51 ms and 37 ms of GPU, every third present
  waiting 50 to 60 ms, then G 14.4 and 25 ms at 60 Hz): 0.95 of 60 and 0.9 of `1000 / G` from 1 s
  after it (the idle ask's pull-back's work), no late step more, where the rule before runs 8 s ahead
  and shows 30.0; the hand-over's bound by the lead alone, which passes 7 s without it.
- `rd_submit_queue_test.c`, its hand-overs (`rd_submit_queue`, `testHand`): the pictures on the GPU
  at each hand-over by 0, 1 and 2 (more as 2), the reads that could not tell counted apart (`not
  known`, its words after the others'), the waits and their mean, the 10 s clause word for word,
  nothing with none, the sums cleared by the take.
- `rd_submit_order_test.c` (`rd_submit_order`; `port/render/rd_submit_thread.h` "one picture on the
  GPU at a time"): the real `rd_submit_thread.c` and `rd_submit_queue.c` on their own thread, the
  RHI calls the test's (a GPU that runs submissions one after another for G ms on a clock moved only
  by the threads' costs: a submit 0.7 ms, a wake-up 0.2 ms, a present call 0.1 ms, and the GPU ends
  waited for; the ahead order's waiter waits for the next picture's submit, as on a device), the
  device the table's evaluation of a logged identity. Rate cells at G 9, 17, 20, 38 and 54 ms, 200
  pictures each, each bar what the order reaches on this clock: the Mali-G52 MC2 on Android one at
  a time, between 0.99 and 1.01 of `1000 / (G + 0.9)` (the order's cost stated); the owner's
  PowerVR, an Adreno 740, an Apple M2 Mac through MoltenVK and an RTX 3090 (all marked tile-based in
  the faked limits) in the order before the rule, at least 0.99 of `1000 / G`. Frame rate Original
  with the verdict on (the Android three): the Mali between 0.99 and 1.01 of `1000 / (G + 1.0)` (the
  ahead order held off, `RD_AHEAD_OFF_ONE`), the others at least 0.99 of `1000 / G` (the ahead
  order running). The game's step at Original while a present call runs with a job posted behind
  it: the gate reads busy and the step goes on at the tick's rate (a stale present-alone would
  drain the next job's 38 ms GPU wait inside the step). Beside the rates, the counts: the clause
  `0 in 200, 1 in 0, 2 in 0; 199 waited` on the Mali, `1 in 199` and no wait elsewhere, the
  pictures on the GPU, the start lines, present-alone under mailbox and FIFO. A backend that cannot
  tell (reads -1, `RHI_WAIT_NONE`): the rule said not in force at the start, the order and rate as
  before it, `199 not known`; a timeline sync whose read fails at the start: not in force, the
  line naming the failed read and not the fence sync; the timeline sync with the frame slots one at
  a time (`RhiLimits.slotOverlap` false): not possible this start, its line saying so, no wait; one
  that makes no wait: none counted. Of the review's eight mutations
  of `rd_submit_thread.c`, six fail a rate cell (the rule on every device: 30; its wait on every
  device: 20; the rule off on Arm: 10; present-alone not cleared: the step's rate; the ahead order
  not held off: 5; a wait on the picture two before: 5); the two that change only a count (waited
  counted whatever the wait returns; the count taken before the wait) fail the clause's cells.
- `rd_one_gpu_test.c` (`rd_one_gpu`, `port/render/test/rd_one_gpu.cmake`): one picture on the GPU at
  a time asked for by the tests' seam (`rd__submit_test_one_at_a_time`) on lavapipe's real Vulkan
  backend, the renderer's own thread started; twice: as the driver is (the timeline semaphore, the
  slots apart) in force with the line `submit thread: one picture on the GPU at a time: on (a test's
  choice ...)`, and under `ICO_VK_FAKE_API=1.1` (the fence sync, the backend's `submission sync: a
  ring of N fences` line) not in force with `... asked for by a test's choice (...), not possible on
  this driver: no timeline semaphore (the fence sync ...` and no `on` line.
- `attempt_ledger_test.c`, its skin-phone case (`attempt_ledger`): the row `the skin check's own
  pipelines left out on a phone` (`ico_attempt_decide_skin_phone`) not applicable with the check
  off and off a phone, each with its words, on with its start words, its two counts in the block
  line word for word and taken per block; in every device class on the Adreno 740 classes (on
  Android), not applicable elsewhere.

- `speed_group_test.c` (`speed_group`): the game steps of one pace over a loop on a clock of its
  own: 1x begins every step at the same nanosecond as the loop without the rule (50 and 59.94 Hz,
  quick, slow, with hitches); 2x to 4x make that many steps a pace at the same paces; a device with
  time for 2.5 steps; a step over the period; the switch in a group; Original's due time, one picture
  a group and none waited for; the block's words. The speed reached: through the vsync lock's own
  `pace_lock_vsync` and `pace_lock_pass` at 60 and 120 pictures, and on a loop with a deadline, at 50
  and 59.94 Hz, with steps that wait for the picture's reads: a phone's heavy room (12 ms a tick, 15 ms
  of reads) reaches 1.9 at 2x; pictures of 25 ms beside steps of 6 ms reach 1.95 at 2x and 2.4 at 4x
  on 50 Hz, on either thread; ticks of 24 and 26 ms, which only just keep up at 1x, still gain; the
  speed each device has to reach is worked out in the test from the rule's arithmetic; a device with room for all of it shows a picture every period; none is
  slower than at 1x, the pictures never stop, and the audio gets one vsync a period. The lock's grid
  over periods with no picture. A 50 Hz disc under FIFO on a 60 Hz display, through
  `pace_timer_next`: never without a picture for more than a group, a step and two refreshes. A swapchain
  made again in a group changes neither its steps nor its periods.
- `window_speed_test.c` (`window_speed`): Game speed's window side over the real rules with the game's
  switches, its streams and the audio faked: the speed in force only while the player has the
  controls (each other state, `enable_game_pause` 0, `scpBoyControlReadDisable` alone, a game over on
  its way) on every disc; a voice begun in play holds 1x until its end, the end of a scene's, a loop
  and a hint voice do not, and one a load brought back under its pause menu counts by what follows;
  the steps of a pace and the audio's vsyncs, over several periods too; Original's gate with a picture
  under way; `window_host.c`'s calls and their order, and in `window_present.c` a picture's own time
  and the periods passed (text scans).

## port/rhi/test

- `rhi_vk_test.c`, its `waitSubmittedCell` (`rhi_vk`; the `_vk11` and `_vk10` runs take its
  fence-ring branch): `rhi_wait_submitted`, the submit thread's wait before its present
  ([RHI.md](RHI.md#the-interface) "Frame slots and the submit thread",
  `port/render/rd_submit_thread.h` "the GPU's end first"). A finished list: true at once, no wait
  left in `rhi_gpu_progress`. A list held on the host (`vkr_test_hold_next_submit`) waited for on
  another thread: while it blocks, `rhi_gpu_progress` names that submission, unfinished, with a
  wait time that grows, also after this thread's own fence wait for a finished slot came and went
  beside it (`rhi_wait_frame`: the progress pair of its own, so the GPU hang limit sees one
  submission's wait, `port/platform/gpu_hang.h`); it returns true only after the release 150 ms
  in, the submission then finished and no wait shown. The counter read the samples' lines log
  (`rhi_submitted_finished`, no wait): 0 for the held submission (asked by its value and with 0,
  which takes it as the newest, `rhi_last_submitted`'s), 1 after the release, -1 on the fence
  ring. The samples' wait (`rhi_wait_value_ns`): 0 at once for a finished submission and for 0;
  a held one waited for on another thread, seen by `rhi_gpu_progress`, returns 0 only after the
  release with the time it blocked, and while it blocks this thread submits the next list on the
  other slot (the ahead order's third thread, `port/render/rd_submit_thread.h` "ahead"): the
  submit lands with the next number, the wait and the watchdog's view stay on the held one, and
  the list finishes after the release with no validation error; a result forced to VK_NOT_READY comes back as 1 (the
  sample's unknown, `rd_submit_queue_test`), the device not lost, the next wait 0; on the fence
  ring `RHI_WAIT_NONE` with no wait. A wait whose result is forced to a device
  loss (`vkr_test_force_wait_result`) returns false with the device lost, and the next makes
  none. On the fence ring (the slots one at a time) it returns false at once.
- `rhi_vk_swapchain_test.c`, its `besidePresent` (`rhi_vk_swapchain`; skipped on the fence ring
  of `_vk11` and `_vk10`): a worker thread stands for the submit thread with the slot guard and
  the call guard set as the window's are. Slot A's picture is submitted with its GPU work held
  (released by a third thread 150 ms later) and the worker makes `rhi_wait_submitted` and then
  the present. Beside: this thread recycles slot B and acquires its image before the worker's
  wait ends (another image than A's: the swapchain's image to spare; the line prints the image
  count), and after the worker presented A's image submits and presents B's: no image left
  acquired, the last present shown. Rebuild: `rhi_resize_swapchain` from this thread while the
  worker waits returns only after the worker's whole job (its wait and its present) and makes
  one swapchain at the new size; the next frame draws on it. No validation error.
- `rhi_device_table_equiv_test.c` (`rhi_device_table_equiv`): `PRESENT_FREE` on every Vulkan
  identity on Android and on no other (no rule before the table: the row's own definition).

## port/ui/test

- `credits_headless.py`: Extras > Credits in the headless game (`credits_headless`).
- `font_coverage_test.c`: every character of the eight languages and the community translations
  (their tables and subtitles) has a glyph in Arimo, in Noto
  Sans JP's subset, in Noto Sans KR's or in Noto Sans TC's, a Japanese character the second font's
  own, a Hangul one the third's and a Chinese-only ideograph the fourth's, the Chinese face first
  or last by the language (`font_coverage`); `font_corpus/` holds the per-language text, `ja.txt`,
  `ko.txt` and `zh.txt` the Japanese, Korean and Chinese menus' text that no table holds.
- `font_edge_test.c`: the port's plain text at the output's resolution on a device (`font_edge`).
- `gallery_sweep.py`: every stream and a sample of every bank in one headless run
  (`gallery_sweep`).
- `gallery_test.c`: the music gallery's list from the base ELF's tables (`gallery`); with
  `--region jpn` or `--region kor` (`--jpn` is `--region jpn`), the European and that disc's 105
  `adpcmFile` paths compared row for row, then the list from that disc's tables and image
  (`gallery_jpn`, `gallery_kor`).
- `menu_region_test.c` (`text|look|rows <slug>`): the Japanese, Korean and Asian discs' menus: the region's
  layouts, rows and glyph rows against that disc's ELF tables, then the disc's own menu text table
  as `rows` does (`menu_text_jpn`, `menu_text_kor`, `menu_text_cn`); `rows` on the USA disc and the
  2001 discs, their own tables (`port/ui/menu_text_discs.c`) against the ELF's rows, drawn only
  with a translation in force (`menu_text_ntsc`, `menu_text_aug6`, `menu_text_jun26`), and each
  table row's place on the screen (`px`, `py`) against the ELF's row; with the
  disc's image, the glyph rectangles'
  ink, the sheets' light ink held to `kSheetInk[UI_SHEET_JA]`, `kSheetInk[UI_SHEET_KO]` or
  `kSheetInk[UI_SHEET_ZH]`, and the port's words' boxes against the disc's rows (`menu_look_jpn`,
  `menu_look_kor`, `menu_look_cn`; the Korean ink 252.8 fill, 41.8 rim, measured on the disc; the
  Asian disc's expectation is the Japanese numbers until `menu_look_cn` has been run on it).
- `menu_look_test.c`: the menus' Arimo text against the game's menu sheets from the disc
  (`menu_look`): the sheets' survey held to its record, the port's outline pinned (the European
  rows' rim grey 100, the falloff tables as `sheetref_default_look` reads them, eight levels, the
  solid threshold), each item's strip against its sheet rectangle within limits that pin the
  port's look; `menu_sheets.c`/`.h` decode the sheets. Three development modes run from the
  environment on the same binary instead of the checks (exit 0 unless a row does not resolve):
  `ICO_MENU_LOOK_REF46=1` measures the title's publisher plate (texProperty row 46, "Sony Computer
  Entertainment Europe Presents", and row 48, the copyright line) on each language's sheet once:
  the grey/alpha histogram, then per distance from the letters (0 the ink, 1..8 texels across in
  the row and down in the column) the mean alpha, the alpha-weighted darkness, the count, the
  variance, the alpha histogram and the agreement with the 4x4 and 8x8 Bayer orders at their best
  phase (the 8x8 told from the 4x4 by its fine pairs), the outline's alpha steps and grey, and the
  falloff normalised to the ink (`WX'`, `WY'`); `ICO_MENU_LOOK_INK=<grey>` lowers the ink rule
  (200), `ICO_MENU_LOOK_BG=g1,g2` adds backdrop greys to the pictures
  (`menu_look/ref46/<row>-<lang>.png`, x1 and x4 on black, the greys and 128).
  `ICO_MENU_LOOK_OUTLINE=1` draws the menus' words (Continue, New Game, Options, the save prompt,
  the card warning, one French row, the port's "Mirror mode", "Picture" and a note) in candidate
  looks through `sheet_ref.h`'s `SheetLook` (C1..C3 and C6 fixed tables, C4 the plate's measured
  profile, C5 the shader's constants) with the full and the faint rim, rim black and the
  language's grey, beside the plate's crop: `menu_look/outline/<candidate>.png`, `contact.png`
  and the legend `contact.txt`. `ICO_MENU_LOOK_COVERAGE=1` writes the outline design page's
  material: each of those words' strip coverage (before the rim, the dither's phase kept) and the
  English rows 46 and 48 as grey and alpha, binary PGM files under `menu_look/coverage/` with
  `index.txt` (each word's strip size and trim box, each row's sheet and corner).
- `menu_text_test.c`: the game's menu words and the port's rows drawn in the sheets' look; the
  Japanese, Korean and Asian sheets' gap between two letters following the text's size
  (`testGapFollowsSize`: the fitted texels at the menus' size, half at half the size);
  `testDiscTables`: the six other discs' tables (`menu_text_discs.c`) without a disc,
  each row inside the disc's rows, once, its rectangle and strip sane, `k` between 0.45 and 1, every
  European item reached or on the disc's absent list, and with the disc selected no row drawn
  without a translation, with one each row its item in the English lettering moved by `dx`, `dy`
  and set `k` times its size (a row that is a sprite of its own: in the European rectangle joined
  with the sprite's and cut to the row's room `x0` to `x1`, at the European size, from the edge
  `al` names, `ui_menu_text_spills`); `testRooms`: on the six discs in the three translations,
  from the tables and the committed marks (`menu_text_marks.h`, written by
  `tools/menu_text_rows.py marks`), every row's strip and its words' ink clear of each picture
  beside the row by the mark's clearance (a button picture, an arrow, the save preview's stg
  label), the strip's rows clear of each picture above and below it in its columns (the panel's
  slot tab and rule around the place name), inside the panel around it by the European margin,
  and no two lettered rows of one layout over each other, side by side or one above the other (the place name over stg, the saved screen's two choices, the overwrite
  question's margin, the button picture's gap); `testTranslationsFit`: every
  community translation's words in every row of the six tables and in the European table's five
  lettering columns, rasterised (`ui__menu_strip_raster`, `ui__menu_strip_em`,
  `ui__menu_strip_cut`): no stroke past any edge of the strip the row draws (left, right, top or
  bottom, the row's `dy` included) and no size under the readable floor on any disc (60 % of the
  item's em and of the European item's, `UI_MENU_FIT_FLOOR`; letters no narrower than
  `UI_MENU_FIT_NARROW` and two lines only in another disc's room, `ui__menu_strip_wx`,
  `ui__menu_strip_lines`; each word set in two lines or narrower is printed) (so Активировать is never cut nor Деактивировать tiny on the Vibration screen, nor
  Стандартные cut on the Japanese disc, nor the load header's descenders on the Japanese and Asian
  discs); a word that is the sheet's own (the digits)
  is lettered as the disc letters it and not measured; the
  Models viewer's counter drawn for 600 frames at 3x and 1x (`testCounterStream`: shelves
  reclaimed, no plain-font word, no second page, the steady rows in place; at 3x the counter's
  coverage and rim in rd's copy of the texture equal the page's over the strip and the sheet texel
  round it on every frame, and a frame that empties shelves uploads under a quarter of the
  texture); `testStaleRowReturns`: four upper rows at another size leave for 100 frames, their
  shelf is emptied meanwhile (the first row's old cell then holds other texels) and they come
  back with the same letters, no word in the plain font (`menu_text`); `testPauseRowsLook`: the
  PAL pause menu (Options, Back, End Game and three port rows lettered as Options) through the real
  `layout_texture.c` with the cursor on a port row and on Options, in English and French: every
  row's strip on the game's page set (faint in English, full in French), the rows off the cursor
  one colour, the row under it the same colour whether the game's or the port's.
- `settings_desktop_test.c`: Options > Extras > Add to the applications menu over a fake handler
  (`settings_desktop`, and on the other discs `_jpn`, `_kor`, `_cn`: the row and the disc's confirm
  button): hidden without a handler and on the pause menu, shown on the title right after Add to
  Steam with its words, Down from Add to Steam lands on it, Cross runs the handler once and its
  answer is the popup (done, failed, an unknown answer as failed), the page kept, the strings
  translated in every built-in language.
- `settings_dumps_test.c`: the bug-report dumps folder by its full path (`settings_dumps`, and with
  the other discs' lettering `_jpn`, `_kor`, `_cn`): the note, the press's popup and the notice after
  F12 name a Windows, an Android, a Linux and a Chromebook path whole in every language, the bare
  name without a host's path; ChromeOS's sentence only when the host says the folder is hidden; a
  path of 120 characters with one space inside the note's width, the popup's box and the screen, the
  note under Back; a path of 500 shown by its end; the notice queued once and held 8 s; the wrap
  over a text's own line break and a value longer than 95 bytes (`ui__settings_fmt`).
- `settings_kb2_test.c`: Controls > Keyboard for player 2 and Yorda's keys on Remap controls, the
  Shortcuts heading one item lower with the Player row and none in Yorda's view (`testShortcutRows`)
  (`settings_kb2`, `_jpn`, `_kor`, `_cn`; [UI.md](UI.md#remap-controls)).
- `settings_marks_test.c` (`settings_marks`, `_jpn`, `_kor`, `_cn`, `_ntsc`, `_aug6`, `_jun26`):
  the window marks (issue 255), CPU only over the shared fixture: the list component at 0 to 20
  items in its three column styles, then Remap controls in every language, as shipped and with two
  bindings a row (the marks a gap after the widest gamepad name, clear of every text, still while
  the list scrolls and in a capture), then every Settings page walked down and up from the title,
  the pause menu and with Keyboard for player 2 on; a row out of view without its mark fails, and
  so does a page left out of the walk that is not in the table of pages without a window
  ([UI.md](UI.md#lists)).
- `settings_invert_test.c`: Controls > Invert camera left/right and up/down (no Invert mouse
  up/down row; an old `mouse_invert_y = true` shown as up/down On), the menus with the right stick
  held, and photo mode taking the stick as pushed (`settings_invert`, `_jpn`, `_kor`, `_cn`;
  [UI.md](UI.md#pages)).
- `settings_free_move_test.c`: Developer > Free movement's note (issue 277): with the row Off and
  On it names L3 and the Look at Yorda row, by that table's own name, in the eight tables, and in
  English for a translation without its words; two lines at each disc's lettering
  (`settings_free_move`, `_jpn`, `_kor`, `_cn`).
- `settings_light_test.c`: Controls > Light bar: shown only while the `ICO_PAD_FAKE` pads include
  one with an RGB light (hidden with no query, no pad, a pad without a light, a Steam virtual pad
  reporting PS5), title and pause, phone and computer; after Vibration, On by default, its note,
  Right to Off saving `[input] light_bar = false` alone, read back; the fullest Controls page
  (`ICO_PAD_FAKE=ps5+light+axis`: Light bar and Trigger stages both shown, in that order around
  Button pictures) of twenty-two rows fits (`settings_light`, `_jpn`, `_kor`, `_cn`; [UI.md](UI.md#pages),
  [INPUT.md](INPUT.md#the-light-bar)).
- `settings_backup_test.c`: Options > Extras > Back up your data and Restore from a backup over
  a fake `UiBackupHost` (`settings_backup`, and on the other discs `_jpn`, `_kor`, `_cn`: the rows
  and the disc's confirm button): the rows hidden without a host and on the pause menu, shown on
  the title after Export textures with their words and notes, Down and Up between them, the page
  fitting; Back up: Cross asks once, the dialog's note, the progress, the host's pump on every
  `ui_settings_vsync`, the done popup once with the files and the name, the failed popup's
  reason, nothing for a closed dialog or a begin the host refused; Restore: the first press asks
  nothing of the host and shows what is replaced, the label asks again, the press runs out after
  8 s and when the cursor moves off, the second opens the dialog; the backup read: its popup
  (version, date, discs, another disc) once, the label and the note, the press that restores it,
  the progress, the done popup for a restart and for a close, nothing asked while the run ends,
  the backup dropped when the cursor moves off and after a minute, a refused one's reason; the
  strings translated and the row names fitting in every language.
- `settings_test.c`, `settings_extra_test.c`, `settings_extras_test.c`: the Settings menu over
  fake tables, CPU only (`settings`, `settings_extra`, `settings_extras`); `settings_extras_test.c`'s
  `testUnused` (Extras > Unused content over a fake `UiUnusedHost`: the link hidden without a host
  and, with one line, with no row; the rows per `available`; Cross calling `open` once and
  leaving on its layout; the reopen; nothing from the pause menu) and `settings_discs_test.c`'s
  `checkUnusedRows` (each disc's four rows and the link through the real CPU side over a fake
  DATA.DF engine); `settings_test.c`'s
  `testMasterRow` steps Audio > Volume, the volume the start-up music plays under
  too (the page's first row of eight, `100 %` by default, a tenth a step stopping at 0 % and
  100 % with the output's volume moved at once, `[audio] volume` saved as the number; from
  fourteen values a file may hold, each way, a tenth from the nearest tenth and the row
  shows it; no Audio row
  shows Heal, Ambience or `n / 8` or is labelled Start-up sound or Start-up music volume, and a
  file's old `start_music_volume` and `start_sound` change nothing and are kept beside a new
  volume);
  `testShowFps` steps Display > Frame rate counter (Off by default, Right then Left both switch it, the preset kept, `[video] show_fps` saved as `true`, a file's `true` read; the Display row list is nine rows with the new row after Frame rate, and the pause menu's Display page is eight with Video mode hidden, both in the Options window's slots ([UI.md](UI.md#the-window))); `ui_fps.c` itself is in the window build only and has no test (the number is `fps_counter_test`'s; a hand check: the corner, legible, off by default; on a phone with the touch controls on the top edge between the D-pad and Select);
  `testEffects` steps Motion blur round Off, Original (the default) and Smooth, each step saved as
  `effect_motion_blur` and `effect_motion_blur_mode` with the getters at once, the note under the
  row and the page fitting from both menus; `settings_test.c` also
  `testDownsample` (the Downsampling row right after Anti-aliasing on Picture and not on Display, Off by default, its note, Right and Left, the preset kept, `[video] downsample` saved and read), `testUpscale` (the Upscaling row right after Downsampling with Sharpness under it, hidden while Upscaling is Off, Off by default, its note, Right and Left, Sharpness 80 stepping by 10 and held at 0 and 100, the preset kept, `[video] upscaling` and `upscaling_sharpness` saved and read), the texture and model pack rows and the CRT rows on Picture, the dump rows and the Debug menu through the Developer page (five rows with Developer mode on, on every disc, two without), and `settings_photo_test.c` writing `settings_picture.png` and `settings_developer.png` beside the other pages; `settings_test.c`'s `testNotesFit` (every page's note in all eight languages wraps to at most two lines and is kept whole by the note row's 256-byte buffer); `settings_extra_test.c`'s `testGraphicsApi` (Options > Graphics: the link hidden with no renderer names and with one, shown after Effects with four; the Graphics API row's value text and the `video.backend` key through Right round Vulkan, OpenGL, Direct3D 12, Direct3D 11 and Automatic, Left wrapping, the key saved after leaving the page, an unlinked value shown as written and stepped from Automatic; with `opengles` listed last the row shows `OpenGL ES` and writes `opengles`, and `GLES` in the file shows as `OpenGL ES` and steps from its place) and `testGraphicsApply` (Graphics > Apply over a fake `UiGraphicsHost` running `vulkan`: Apply hidden without a host, for Automatic and Vulkan, with one renderer, shown for OpenGL with its note; Cross asks for `opengl` once; the countdown's Keep and Revert alone with the cursor on Revert and the note counting 10 then 9 s; 600 `ui_settings_vsync` calls at 60 Hz ask for `vulkan` with the timeout reason and put the value back to Automatic; Keep calls `kept()` and saves `[video] backend = "opengl"`; Revert and Triangle ask for the backend that ran and put the value back; a failed answer's popup names both renderers and puts the value the page found back (no Apply then); a refused one shows nothing and keeps the choice; a pending one is polled every frame with Cross ignored until it answers; `ui_settings_save_on_quit` during the countdown writes the value the page found, the countdown going on, and Keep then saves the choice; Automatic with the host's `automatic()` naming OpenGL offers no Apply while OpenGL runs and offers it on Vulkan; the strings translated in every language) and `settings_test.c`'s `testBuild` (the Main page's sixteen rows, the Display page's nine, the Picture page's eleven, the Effects page's nine (Back included), the Developer page's five, the Gameplay page's eleven (the Chains, Cutscenes and pause menu Difficulty links before Back), the Chains page's four, the Cutscenes page's four, Customize's six (its three links, Mirror mode, New Game+, Back) and its Shadows page's eight, Combat page's seven and Rules page's seven (each with Back), the Extras page's eleven with the Unused content link fifth, the Unused content page's five and the Graphics page's six: Graphics API, Graphics card, Apply, Keep, Revert, Back); `settings_adapter_test.c` (`settings_adapter`, and on the other discs `_jpn`, `_kor`, `_cn`: the row, `testDriverLossNote` and `testPopupsFit`; `testDriverLossNote`: the Graphics driver page's note after a loss, of three lines and more, stands higher and ends inside the screen in every language; `testPopupsFit`: every popup the port pushes, made as its call site makes it, in every language with the disc's lettering, has its box inside the screen, every line of its title and body inside the box across and down, and its text whole): Options > Graphics > Graphics card over a fake `UiGraphicsHost` with a fake `runningAdapter()`: the row and, with one renderer, the link hidden with no card names and with one, both shown with two and the Graphics API row hidden, the note, the page fitting; Right round the two cards and Automatic writing `video.adapter` (`""` for Automatic), Left wrapping, the key saved; a saved name the list lacks shown as written and stepped from Automatic; Apply hidden for the card running and for Automatic on Automatic's card, shown for the other card; Cross asks for `vulkan` on that card; the countdown hides the row; 600 vsyncs ask for the card before with the timeout reason; Keep saves `[video] adapter`; Automatic on the other card asks for `""`, Revert for the card before; a failed answer's popup names both cards and puts the value found back; the strings translated in every language; `testKeepWait` (a fake `switchSeconds()`: after a switch of 200.4 s the note asks for a button and 1000 vsyncs switch nothing back, Down starts the 10 s, which then run out after exactly 600 vsyncs with the timeout reason; a switch of exactly `UI_GFX_KEEP_LONG_SWITCH_SECONDS` counts at once; the waiting note translated in the eight languages); `testKeepWaitTap` (the same wait started by a tap on the touch screen, `ico_pointer_touch_down`, and not by one before the switch; 600 vsyncs after the tap go back); `testAndroidRow` (Android's two renderers, `vulkan` and `opengles`: the Graphics API row goes Automatic, Vulkan, OpenGL ES, Automatic on Vulkan offers no Apply, OpenGL ES does; the rc remote's `ui_settings_graphics_remote`: a name the build lacks and the renderer running refused with the setting untouched, Revert with nothing on trial refused, `GLES` applied as `opengles` with Apply's reason and on trial, Keep writing `video.backend`); `testSoftware` (issue 243, a fake `software()`: Automatic on Vulkan and moved on to OpenGL shows `Automatic (processor)` with the note of its own, a graphics chip `Automatic (OpenGL)` and `Automatic` with Apply's note, a chosen renderer running on the processor `Vulkan (processor)`, one stepped to and not running `OpenGL`; the start's notice: its title, the general text, the flag's, the Terminal line with the device's group (`video`, and `render` for none or an odd name), the Chromebook off and on again without the line, the log's; each of the eight strings within a popup's text in every language and translated, the flag and the Terminal line as typed in each, and the three ChromeOS notices in no language telling the player to shut Linux down, to use the Terminal icon's menu or to type a `systemctl` line); the Main page's row lists in the settings tests read sixteen rows (seventeen with the rc build's Share a bug report); `settings_extra_test.c`'s Graphics driver case (`testGpuDriver`, a fake host) checks the eight answers' popups (picker not opened, no picker app, file unreadable and the wrong memory page size, whose popup holds the host's own sentence, among them), the note's last-seen line for each driver (the phone's own, the first, one never started: the line first, the Adreno note after it, a failed driver's note kept, the note alone again without a line from the host) and the Add from the drivers folder row: hidden at 0 zips, shown at 2, Left and Right going round the names, Cross calling `installFileBegin` once for the shown zip with a second Cross ignored while it runs, the poll's popup; presses Right in photo mode through Deja vu and checks the popup's words (`ui__photo_film_word`)
  and holds the fixed row lists of Controls (14 rows) and Touch screen (9 rows);
  `settings_extra_test.c` opens the Touch screen page (`testTouchPage`: the link only with a touch screen, the three overlay rows' values and save, both pages fitting from both entries) and the Edit layout page over a fake editor host and a real editor (`testTouchEditorPage`: open, Back to the Edit layout row with the edits kept, locked while Touch controls is Off or without a host, Snap to grid and Grid size saved as `touch.snap` and `touch.grid`, Reset layout and Reset all layouts), and steps Controls > Hold type from the title and the pause menu (the disc's own first, then A, then B), checks the saved
  `gameplay.hold_type` and `hold_type_chosen` and that `ui_settings_install` sets `optionControlType` from it, a bare `"hold"` (the old first-run text) as the disc's own (`testHoldType`),
  checks Effects has no Water reflections row or note and keeps a file's
  `effect_water_sharp = true` or `false` line through a save as written (`testWaterRetired`),
  and Main's Disc row
  (`testDiscRow`: shown with more than one disc's game data only, its values and `[game] disc`, the page
  with all fourteen rows), and Main's Save a picture for a bug report (`testReportPicture`: shown with
  a host handler only, with developer mode off and on, directly above the Developer link, Cross calls the handler once and
  shows its popup, the page with all fifteen rows, the label fitting and translated in every
  language), and Share a bug report (`testShareReport`; in the default build `rc_tools_off`: on a
  phone with a share handler and every other row shown, Main has its fifteen shown rows (sixteen built), none of them the
  row and no English string its text; with `ICO_RC_TOOLS` the row below Save a picture, its note,
  Cross calling the handler once, hidden on a desktop and without a handler, sixteen shown rows (seventeen built) from
  26, the strings fitting and translated). Each also runs with `jpn`
  as the Japanese or Korean disc over the fixture's tables at that disc's numbers (`settings_jpn`,
  `settings_extra_jpn`, `settings_extras_jpn`; `kor` the same, `settings_kor`, `settings_extra_kor`,
  `settings_extras_kor`, with the numbers from the Korean region row): the rows it has not, Menu language, Circle
  confirming, Cross and Triangle going back, the title's rows, the notes' serial, the mouse,
  the prompts and the boot's hand-over to the title with Skip the opening
  (`testSkipOpeningTitle`).
- `settings_pads_test.c` (`settings_pads`, the European disc only, in the `settings_toml` lock): Options > Controls > Button
  pictures (`port/ui/settings_pads.c`), moved out of `settings_test.c` to keep that file under the
  256 KiB cap: Auto's set from the last pad kind (PlayStation 4 / 5, Stadia, Amazon Luna and
  NVIDIA SHIELD among them; the PlayStation 4 / 5 set only while the touchpad is one of Select's controller
  sources: Back alone gets PlayStation with no touchpad picture, the touchpad on another action
  too, given back to Select the set returns, chosen by hand it stays), the sets chosen by hand (Wii Classic Controller and Pro, Nintendo 64, Xbox One /
  Series, Dreamcast, Stadia, Amazon Luna, Amazon Fire, PlayStation 4 / 5, NVIDIA SHIELD, First
  Xbox, PlayStation) and their
  Select pictures, the values' widths (and, in every language, the ten Auto values and the
  translations' longest values at the stepped value's fit floor `LT_EXT_STEP_FIT_MIN`, inside the
  176 between the arrows), the row's twenty values from the title and the pause menu with the key saved,
  an incomplete set skipped, an unknown word read as Auto ([BUTTON_PICTURES.md](BUTTON_PICTURES.md#button-pictures)).
- `settings_settle_test.c` (`settings_settle`): the display rows whose change makes the targets again
  (`video_options.h` `ico_video_choose`), CPU only over the shared fixture and a pump of 20 ms: five
  quick presses on Resolution give the row each value at once and the window one change, the pause
  after the last press; the row, the page or the game left right after a press has it in force and
  saved; the pause ends with no page running; there and back is no change; Window mode steps from its
  waiting choice; a press back to a setting in force before in this run is in force at the next
  pump and a new one waits, whatever the last change took (40, 249, 251, 5800 ms); Vsync is in force at the
  press; without a window every press is.
- `settings_step_test.c` (`settings_step`, `_jpn`, `_kor`, `_cn`): Options > Picture stepping (issue 202),
  CPU only over the shared fixture (`hold` presses a button and holds it): holding Left or Right on
  Gamma (the press alone for 15 ticks, the first repeat at the 16th, one every 3 ticks after,
  release and hold again, the other direction, the stick's d-pad emulation, held at 1 and 100,
  1 to 100 in 98 repeats, presses with gaps never repeating), a wrapping row (Filter) held for 75
  ticks stepping once, L1/R1 by 10 on the four colour rows (held at 1 and 100, nothing on Filter,
  written on leaving the page), the rows that repeat, and Mirror mode's stick on the menus
  (`ico_pad_menu_stick_x`, `docs/port/INPUT.md`).
- `settings_photo_test.c`: the Settings screens through rd on a device, written as PNGs
  (`settings_render`, which also draws the Touch screen page, the editor page and the main page
  scrolled by nine Downs, `settings_main_scrolled.png`, the Picture and Developer pages, `settings_picture.png` and `settings_developer.png`, and Gameplay's Chains, Shadows and Cutscenes pages opened through Gameplay, `settings_gameplay_chains.png`, `settings_gameplay_shadows.png` and `settings_gameplay_cutscenes.png`, also at 1080p; the pause menu with the cursor on Options and on Achievements, in English and French, `settings_pause_stats_1080.png`, `settings_pause_stats_port_cursor_1080.png` and their `_fr` twins, where each row's halo per letter is measured off the presented picture and the rows off the cursor must match within 0.25, the row under it the same on Options as on Achievements, and the journey's lines on the right, which have nothing behind them, read over white and over black (`settings_pause_stats_white_1080.png`, `_black_1080.png` and their `_fr` twins: seven lines apart, each with enough dark pixels over white and light ones over black, the label and the value apart, `statsReadCheck`); the touch buttons keeping the disc's pictures through loads, `testTouchDiscCopy`: the slot table's stub driven by hand, never loaded the words, loaded and then unloaded the eight pictures from the port's copy with the same pixels, another texture in the slot never drawn, changed pictures copied again, a texture pack's picture of the sheet drawn from the slot while loaded and the words during loads, `settings_touch_disc_loaded_1080.png` and `settings_touch_disc_unloaded_1080.png`); with `--touch-boot` (`settings_render_touch_boot`) the touch buttons' pictures from a start's first draw alone, `testTouchBoot`: the copy kept in a file under `touch_boot_user` beside the test, a start played by naming the folder again with no sheet in a slot and the glyph rows' slots unset; the first start shows the words and writes the file when the sheet loads, the next shows the eight from the kept copy at its first draw with the first start's pixels and writes nothing when the sheet loads with the same pictures, changed pictures are copied and written again, a damaged file, another disc's and one written with the texture pack option's other state are not used and written again, and with no folder named no file is read, `settings_touch_boot_1080.png`; the file's bytes alone in `touch_disc_cache` (`touch_disc_cache_test`: the round trip, the size and every refusal); with `jpn` or `kor`, that disc's title and main page (`settings_render_jpn`,
  `settings_render_kor`); `cn` the same for the Asian disc (`settings_cn`, `settings_extra_cn`,
  `settings_extras_cn`, `settings_render_cn`, `ui_cn`, `gallery_cn`, `model_viewer_cn`); `ntsc`,
  `aug6` and `jun26` run settings_extra_test's game variants pages, the Options window
  (`testScroll`) and the boot's hand-over to the title with Skip the opening
  (`testSkipOpeningTitle`: the boot's layout 4 handing over to 51, the title 9; issue 160) only
  (`settings_extra_ntsc`, `settings_extra_aug6`, `settings_extra_jun26`: Cross
  confirms, the 2001 notes, the demo's 7-hit barrier, its toughness row without American and no
  Debug menu row; the window's edge moves through that disc's own cursor move).
- `settings_extra_test.c`'s `testSecondCard`: Options > Gameplay > Second memory card from the
  title and the pause menu, after the East Reflector door fix and before Film effect, Off by default; a
  registered listener hears the current value, Right turns it on with one call and sets
  `gameplay.second_memory_card`, the saved file has it, its note shows on the cursor, Left turns
  it off with one more call; the cleared page still fits. `settings_test.c`'s `testBuild` reads
  the Gameplay page's eleven rows, `testGameOptions` three Downs from the stick fix to Film effect, and
  `settings_discs` (every disc) shows the row from both entries.
- `settings_test.c`'s `testNewGameMouse` (`settings`): the New Game screen with the mouse
  (`ui_mouse_tick`, 640 x 480): a hover moves nothing; a click steps Difficulty, opens Customize
  (there a click turns Mirror mode On) and starts the game mirrored at Hard.
- `settings_test.c`: Gameplay > Chains' four rows (the Chain swing speed and Chain swing slowdown rows
  after Natural chains), their value text ("4 (original)", else the number), ten steps round
  4..10, 1..4 with the key written as the number and the achievements untouched, and their notes after
  Natural chains' note.
- `settings_extra_test.c`'s `testNaturalChains` and `testSkipOpening`: Options > Gameplay > Chains >
  Natural chains (the page's first row, before the chain rows) and Gameplay > Cutscenes > Skip the opening (the
  page's first row), each opened through Gameplay (`openGameplayPage`, `openLink` in
  `settings_fixture.c`) from the title and the pause menu, Off by default, Right on and the key,
  saved, the note on the cursor, Left off, the page fitting, Back to Gameplay and then to the main
  page.
- `settings_extra_test.c`'s `testVariantsPage` (`testVariants`, and `testVariantsOtherDisc` on
  `jpn`, `kor`, `ntsc`, `aug6`, `jun26`), from the title and the pause menu: no Game variants row
  on Extras; Gameplay's ten labels and the two links, no journey row on Gameplay or its Chains page;
  Light sword colour (shown with a light sword) and Stick stepped with their keys, kinds and notes;
  Gameplay > Cutscenes' five rows (Keep zoom between shots hidden on the 2001 discs), No cutscene look-around and Ignore cutscene cameras on and off
  with the achievements rule (the 2001 discs' own notes); `checkPageFits` on each; Developer's Debug
  menu hidden without Developer mode, shown with it (not on the demo) before Back, its note, unbound
  staying on Developer, bound opening the game's menu once and closing Options into the title or
  the game.
- `settings_difficulty_test.c` (`settings_difficulty`, and on every other disc
  `settings_difficulty_<slug>`): the New Game screen's Difficulty row and Customize's pages run by the
  real layout code: Normal, Hard (three knock-downs in a room), Easy round with their notes, nothing in
  force before the confirm; the left stick stepping Difficulty one step a push (held 60 ticks: one),
  toggling Mirror mode, and stepping Customize's Shadow speed; Customize opened on its first row, Shadows from it, Right on Shadow speed
  turning the draft Custom (no config key, the journey in force untouched), No Shadows' row and note,
  Back to Customize on the link and to the screen on Customize, Difficulty from Custom to Easy and back
  to the kept Custom rows, an edit back to Normal's rows; Rules: the count greyed while the limit is Off
  and not after, the limit around 0..9, Whole journey, Permadeath On and its note; START hands the draft
  to the journey (`ico_difficulty_begin`: its rows, Custom, a New Game's origin and journey, counts 0);
  a cleared Hard save's New Game+ starting at Hard, kept through Triangle and back, a cleared Custom
  save's at Custom, the title's at Normal; Mirror mode and New Game+ (`testScreenRows`: no draft
  rows, a step leaving the draft, kept by Difficulty, read-only greyed and refused);
  `testNewGamePlusKept`: on the North American disc and the 2001 discs a New Game+ journey's save
  continued in a new run is New Game+ again, a first journey's save continued after a New Game+
  game is not (with or without the title between), a save with no entry is not, the title clears
  the flag and the screen starts Off after a New Game+ journey; on the other four discs the title
  leaves `gFlagGameClear` alone; the screen's
  notes in two lines in every table; no
  Customize note naming achievements; the pause menu's read-only view (no link from the title, the link
  from the pause menu, the journey's values greyed with their note, a step ignored, Back to Gameplay on
  the link, the New Game pages the draft's again); the journey line's text and the journey events' pop-ups (a counted
  knock-down short of the limit, the limit and a Permadeath journey's end raise none; the refusal's does).
- `settings_test.c`'s `testNewGameScreen`, `testNewGameMouse` and `testNewGameStartFlags`: the
  screen's three rows round, Mirror mode and New Game+ set on Customize and applied at Start, the journey Normal after a plain confirm, the mouse's
  click on Difficulty's arrows and value (a hover moving nothing) and the start with Hard, and on every
  other disc Right then START putting Hard in force with that disc's Shadow toughness;
  `settings_discs_test.c`'s `checkDraftRows`: every draft row on Customize's pages shown on every disc,
  Hard's toughness, the toughness values the disc offers, the disc's toughness and No hints notes.
- `settings_test.c`'s `testFreeMovement`: Options > Developer > Free movement after the Debug
  menu, shown with Developer mode, Off by default, Right turning it on (`ico_free_movement`, the
  key set and saved), its note on the cursor, Developer mode off leaving the row's value and
  switching the movement off, Left turning it off; `settings_test.c`'s Developer page lists seven
  rows, Back included; `settings_discs_test.c` shows the row on every disc with Developer mode
  and walks Remap controls to its end: after the right stick's Right the Shortcuts heading passed
  and its six rows, then Ask Yorda for a hint on the hint discs (pal, jpn, kor, cn), Reset to
  defaults straight after Fast forward on ntsc, aug6 and jun26 (`settings_discs`,
  `settings_discs_<slug>`); `strings_complete_test.c` checks the three new strings, and the
  shortcuts' six, in the eight tables. `settings_speed_test.c`'s `testRemapShortcuts` (`settings_speed` and
  each disc's): the page's order (24 pad rows, the heading, the six shortcuts, the hint where the
  disc has hints, Reset, Back), every target once, the six labels within the 180-unit label
  column in the eight languages, the cursor passing the heading both ways, F8 captured for
  Achievements page and written as `achievements_page = "F8"`, Square clearing Save state
  (`state_save = "none"`), Reset putting F5 back.
- `settings_speed_test.c`'s `testSpeedSettled` (`settings_speed`): what Fast forward turns on: 2x to
  1x with Right by 3x and 4x keeps 2x; the row left at 3x by Back, at 4x by another row, and at 3x
  by a quit with the page open gives that speed.
- `settings_speed_test.c`'s `testGameSpeedRow`: Options > Gameplay > Game speed from the title and
  the pause menu: 1x, Right to 2x with its key, note and saved file, Left around to 4x.
- `settings_extra_test.c`'s `testScroll` (the Options window, [UI.md](UI.md#the-window)): Controls
  from the pause menu, with a touch screen, opens at the top with the down mark only (Effects and Display fit in the window and do not scroll); Down on the window's last row scrolls one
  row, Up on its first scrolls back; Up on the first row wraps to Back and Up on Back shows the end
  on the last row; Down on Back shows the top on the first row; three wheel notches move three rows
  across the edge; a click on a mark is Up or Down on the cursor's row; Characters from the pause
  menu keeps its swatches with their rows in and out of view and its marks right of the swatches; a
  reopen on Touch screen from the title, then Back, lands on Controls' Touch screen row with the
  window scrolled to it. `checkPageFits` (the fixture) checks a page's window at every step: the
  rows in view one slot each from `UI_SETTINGS_WIN_Y0`, at most `UI_SETTINGS_WIN_SLOTS`, Back in
  view and last, every row the rule shows in view on a page that fits, the marks shown exactly
  while rows are out of view that way, every row's note a pitch or more below the last row in view
  (Back), so a note never covers Back. `settings_discs_test.c`'s `checkLanguageNote` puts the cursor on the Main page's Language
  row from the title and from the pause menu on all seven discs: the note shown clear of Back on
  the European disc, then `checkPageFits`. `testGraphicsApply` checks the countdown (Back hidden: two
  rows, no window).
- `start_lettering_test.c` (ctest `start_lettering`): the start-up screen's lines in the white
  menu lettering (`start_lettering.h`, `menu_font.h` `UI_RIM_WHITE`) on the CPU: every lit texel
  white, the alpha the faint-rim menu style's texel for texel, the band wider and taller than the
  plain letters, one style for every language; every first-start line in every language table at
  16:9, 20:9 with a camera-cut inset and 4:3, fitted inside its box of the start-up screen's
  layout at no less than `UI_START_MIN_SCALE` of its size; the line drawer counting a line (no
  device, well under a second).
- `touch_disc_cache_test.c` (ctest `touch_disc_cache`): the touch buttons' kept pictures as a
  file's bytes (`touch_disc_cache.h`) on pictures built by the test: the round trip, a copy with
  pictures left out and a copy of none, the file's size for a disc's eight pictures, and every
  refusal with its reason (another disc's, another version's, the texture pack option's other
  state, a rectangle the running disc does not give the picture, and damage: a changed byte, cut
  short, bytes added, empty, no header).
- `strings_complete_test.c`: every language's table defines every `UiStrId`, none empty but
  `UI_STR_NONE`, each with the English entry's printf conversions; the four pack notes filled
  with each disc's serial (`ui_str_serial`); the sheet language's default and setter; the menu
  language's rule (`ui_lang.c`, its inputs stubbed); a community translation's table (an id it has
  not translated NULL, English at run time, at least half translated, its name in every table;
  in the Brazilian Portuguese one, rows cobra838 corrected or filled; the Gameplay pages' three
  names, Chains, Shadows and Cutscenes, in the eight tables' own words and NULL, English, in the
  three community tables),
  the translation in force (`ui_lang_text_resolve`: the European disc in English only, the six
  other discs whatever their language word holds, each disc's own language when none is set), Auto
  following it, the menu words over every sheet (`ui_menu_words_language`); the Japanese
  line-break rules (`strings_complete`).
- `subtitles_ru_test.c`: the Russian (bob-ttz) translation over the settings fixture: its 42
  subtitles (the CSV's records, Yorda's eight second-play only, two lines of 50 characters at
  most, a glyph each), the words `ui_subtitle_words` gives through `[game] text_language` and their
  layout in the band, the Language row's entry after the five (the English game data, the key,
  Auto, the menu words, back to English) and the five sheets' strips in its words, the same where
  its words are the sheet's own (`subtitles_ru`);
  on the six other discs the row, the key and the words (`subtitles_ru_jpn`, `subtitles_ru_kor`,
  `subtitles_ru_cn`, `subtitles_ru_ntsc`, `subtitles_ru_aug6`, `subtitles_ru_jun26`). The Language row's step after it is now Russian
  (cobra838), then Brazilian Portuguese, then English. `testLanguageRowOther` (the three
  translations' tests alike): with the translation in force the game's menu words come from the
  disc's own table on each of the six other discs.
- `subtitles_ru_cobra838_test.c`: the same for the Russian (cobra838) translation, a copy of
  `subtitles_ru_test.c`: its own 42 subtitles (his pull request's records, his words and not
  bob-ttz's, the same eight second-play only), `[game] text_language = "ru-cobra838"`, the
  Language row's eight entries (his the seventh, the key, Auto in his Russian from the file's key,
  an untranslated row in English, eight steps back to English, Brazilian Portuguese after it) and
  the strips with his words (`subtitles_ru_cobra838`, `subtitles_ru_cobra838_jpn`, `_kor`, `_cn`,
  `_ntsc`, `_aug6`, `_jun26`, in the `settings_toml` lock).
- `subtitles_pt_br_test.c`: the same for the Brazilian Portuguese translation (Igor Chagas,
  ichagas7, issue 157), a copy of `subtitles_ru_cobra838_test.c`: its 42 subtitles (his CSV's
  records, the same eight second-play only, two lines of 50 characters at most, a glyph each),
  `[game] text_language = "pt-br"`, the Language row's eight entries (his the eighth, the key,
  Auto in his Portuguese from the file's key, two untranslated rows in English, eight steps back
  to English) and the strips with his words (`subtitles_pt_br`, `subtitles_pt_br_jpn`, `_kor`,
  `_cn`, `_ntsc`, `_aug6`, `_jun26`, in the `settings_toml` lock).
- `ui_mouse_test.c`: the pointer's arithmetic in the menus (`ui_mouse`).
- `ui_test.c`: the embedded fonts, UTF-8, the runtime text; `testPickedOutline`: `kSheetInk`'s
  five European rows are the user's pick of 2026-11-08 (rim on, rim grey 100, fill 255, dither on;
  the falloff, levels, solid rule and Bayer matrix of that pick are `_Static_assert`s in
  `port/render/test/sheet_ref.c`); each language's own Deja vu string
  (`UI_STR_PHOTO_FILM_DEJA`); a Japanese popup body wider than the panel takes a second line, an
  English one keeps its one; the popups' timing in seconds at the default 50 Hz and at 60 Hz
  (`ui_popup_set_vsync_hz`) (`ui`); with `jpn` or `kor`, the glyph rows, the table sizes and the pad
  convention on that disc (`ui_jpn`, `ui_kor`); `testFpsCounterPixels`: the Frame rate counter's
  text (`ui_fps.h` `ui_fps_text_draw`) over light grey on a 2560 x 1440 Original present in each
  form, light letters in both, pixels darker than the grey around them with the menu outline and
  none plain (`ui_test_fps_plain.png`, `ui_test_fps_outline.png`) (`ui`).
- Helpers: `settings_fixture.c`/`.h`, `headless_common.py`.

- `settings_test.c`, `settings_extra_test.c`, `settings_discs_test.c`, added: Gameplay >
  Cutscenes' five rows with Keep zoom between shots after No cutscene look-around; from the title
  and the pause menu Off by default, Right On with `gameplay.zoom_keep_on_cut` set and saved, its
  note on the cursor, Left Off (`testZoomKeep`); shown on pal, jpn, kor and cn and hidden on ntsc,
  aug6 and jun26 (`kExpect` `cutZoom`, `testVariantsPage`) (`settings`, `settings_extra` and its
  disc runs, `settings_discs` and its disc runs).
- `ui_test.c`, its popups block (`ui`, `ui_jpn`, `ui_kor`, `ui_cn`): the shortened popup
  messages (the save states' checkpoint and other-version messages, the refused check, the
  restore and backup answers, the Steam failure's body) in every language, each line within the
  panel at the body's size (the save states' loaded message with its few words on going back on one
  line), and the Graphics driver's unreadable answer, a title, at the title's;
  issue 243's start notice (`soft_notice.h`), each cause in every language, kept whole, each line within the panel and its title at the title's size; and a popup
  held for a time of its own (`ui_popup_push_held`): 10 s outlasts the usual 4 s, holds to one
  vsync short of 10 s, the plain one queued after it then holds 4 s, and 0 s holds the usual
  time; with a clock (`ui_popup_set_clock`) a 20 s one is real time: at 3 vsync calls a second in
  after 0.33 s, up at 61 calls and gone at the 62nd (20.6 s), timed from its first vsync and not
  the push, not ended early by calls at 8 times the rate, a plain one still counting vsyncs.
- `settings_test.c`, `settings_extra_test.c`, `settings_discs_test.c`, added: Controls' seventeen
  rows with Zoom type and Camera reset between Hold type and Stick fix, shown from the title and the pause menu;
  `testZoomType` steps it from both (Hold, Right to Toggle with the key set and its note on the
  cursor, leaving the page saves `zoom_type = "toggle"`, Left back to Hold); every disc shows it on
  the title reading Hold; `testCameraReset` steps Camera reset the same way (Off, Right to On with
  `camera_reset = "on"` saved, Left back to Off), every disc shows it on the title reading Off
  (`settings`, `settings_extra`, `settings_discs` and their disc runs).
- `settings_test.c`, `settings_extra_test.c`, `settings_discs_test.c`, added: Controls' eighteen
  rows with Look at Yorda between Camera reset and Stick fix, shown from the title and the pause
  menu; `testYordaLook` steps it (Off, Right to Hold and Toggle with the key set and its note on the
  cursor, leaving the page saves `yorda_look = "toggle"`, Left back to Hold and Off, round from
  Toggle to Off); every disc shows it on the title reading Off (`settings`, `settings_extra`,
  `settings_discs` and their disc runs).
- `settings_states_test.c`, its reapply case (`settings_states` and its disc runs): a state saved
  in developer mode loaded with it off also marks the run (achievements off) and puts the bound
  Debug-menu switches back; one saved without it marks nothing.
- `pad_glyphs_test.c`: the button pictures' core (`port/ui/pad_glyphs.c`,
  [BUTTON_PICTURES.md](BUTTON_PICTURES.md#button-pictures)), CPU only: the embedded files read (each set's, by its table
  of shipped pieces, and the two full-pull pictures), each set complete, the pieces it does not
  ship missing (no fit, no atlas cell, `pad_glyphs_has` 0), each
  piece's aspect, fill colour and stroke colour (black; the Minus's grey) present at 96 rows, the
  alpha never past 0x80; the group fits with Select a group of its own; the
  Xbox B at 24 and 96 rows (the fill in its stem, the stroke left of it, the four corners clear,
  the upper hole's middle clear at 96 rows) and A (the fill in its left leg, the stroke's black in
  its hole, no blue); two squares turning the same way, the middle empty with `evenodd`, filled
  without; the 40 x 24 LB and the 24 x 32 b at their sizes with fill in their letters; LT, ZL and a
  curved shape in absolute forms drawing as the relative ones; a file reading as `xbox/cross.svg`
  drawing as it, byte for byte; eleven broken files (an element that draws, a transform, an arc,
  an open subpath, no viewBox, nine paths, a style property, a fill attribute, no
  closing tag, over 8192 bytes, over 512 commands) refused through `pad_glyphs_test_source` with a
  reason, their
  set incomplete and refused as the style in force, a set broken while in force falling back to
  PlayStation, the files back after; the atlas the menus upload (`pad_glyphs_atlas_cpu`) at 48
  rows with every piece the Xbox set ships inked (its Back on Select among them), an L3 raster failed (`pad_glyphs__test_fail_raster`) leaving L3 out
  alone with its cell clear and the rest kept, a Cross raster failed dropping the atlas; the raster
  range 1 to 256 rows; the Xbox, Nintendo and Wii Classic pieces' texels at 24 and 96 rows as
  before the reader took gradients and more paths (their hashes, before and after the tests that
  load other files), and the Wii Classic Controller Pro's eight with the hashes the Wii Classic
  files had before its L1 and R1 became the pressed L and R; the contributor's corrections of 12 December 2026 (`testCorrections`, 24 and 96 rows):
  the Wii Classic L1 and R1 byte for byte the full-pull pictures, the Pro's L1 and R1 the Nintendo
  L and R and its other six the Wii Classic files, the Dreamcast's L2 and R2 the Nintendo L1 and
  R1, its L1 and R1 not those (its C and Z), its D on Select a capital with a fit of its own, the
  Ouya's L1 .. R3 the Xbox files; the contributor's pictures of 14 and 17 December 2026
  (`testSelects`, 24 and 96 rows): Select in exactly the Xbox, Nintendo, Wii Classic Controller
  (and Pro), Wii Remote + Nunchuk, Dreamcast, Nintendo 64 and Xbox One / Series sets, each a
  capital, the Minus the same texels in the four Nintendo and Wii sets, the Xbox One / Series set's
  ten the Xbox texels and its View not the Back, the Nintendo 64's R and L the Nintendo R1 and L1
  texels and its Z not the L, its four C buttons told apart by their triangles' tips (the brown at
  the piece's own tip, the yellow at the other three), the Xbox and Xbox One LS and RS fitted as
  the Ouya's (no Select) and the Back's fit smaller, the Back drawn with Xbox in force and no
  Select picture with the Ouya; the contributor's pictures of 18 and 19 December 2026
  (`testDecember18`): the Stadia faces the Nintendo white letters at the Xbox places, the Luna set's
  ten the Xbox texels and its action button not the Back, the Fire A the Nintendo A and its B, X
  and Y the Dreamcast outlines, each file's colours, the touchpad's linear gradient #efefef half
  way, the 142-unit Options drawn at 256 rows, PlayStation 4 / 5 in force drawing Select only and
  Amazon Fire the faces and Select; Select also in the Stadia, Amazon Luna, Amazon Fire and
  PlayStation 4 / 5 sets; the contributor's pictures of 20 December 2026 (`testDecember20`): the
  NVIDIA SHIELD set's ten the Xbox texels, its Back, the Xbox Back and the first Xbox's three
  different pictures, the two files' ink boxes (102 and 92 units wide at 24 tall), the SHIELD
  arrow white and the first Xbox button's grey gradient and dark triangle, Select also in the
  First Xbox and NVIDIA SHIELD sets; the added sets (GameCube, Sideways Joy-Con, Ouya, Dreamcast,
  First Xbox, PSP/Vita, Wii Remote + Nunchuk, Wii Classic Controller Pro, Nintendo 64, Xbox One /
  Series) at 24 and 96 rows: an inked cell for every shipped piece within
  0x80 and none for the rest, each place's file by its colour, the Joy-Con's lit dot, PSP/Vita in
  force drawing L1 and R1 only; four paths on three rules painted in order, open strokes with
  `butt`, `square` and `round` caps (their ink boxes and corners), two open subpaths, an open
  subpath on a filled path filled as if closed with its stroke left open, and the
  refusals (an unknown cap, a `stroke-linejoin` other than
  `miter`, a path without a rule), `stroke-linejoin: miter` read with the same texels as
  without it; the
  two full-pull pictures (`stages/l_full.svg`, `r_full.svg`) at 24 and 96 rows: their ink boxes,
  the letter's grey and black stroke, the burst's radial gradient worked out at a texel near its
  centre and at its tip, the burst over the letter's foot; the reader's new forms (two paths, two
  rules, three paths with two on one rule, a gradient with and without its matrix, four stops, a
  linear gradient with and without its matrix and its colour along the vector) and each of their
  refusals with its reason (a linear gradient without `x2`, with no length, with a percentage, a
  radial attribute on it and a linear one on a radial gradient, two gradients); the source override (`pad_glyphs_set_source_override`) under PlayStation and Xbox: the
  piece drawn as the full-pull picture (`pad_glyphs_draws`, its aspect, height, own fit and draw
  key), the group's other pieces untouched, cleared, out of range, a refused picture never drawn,
  and the source atlas (`pad_glyphs_source_atlas_cpu`) (`pad_glyphs`).
- `gsl_faults_test.c` (`gsl_faults`; [CRASH_LOGS.md](CRASH_LOGS.md#the-gpu-drivers-fault-lines)),
  CPU only, writing under the build folder: lines in the form of a phone's loss counted (two
  `EPROTO` answers at 1.337 and 1.760 s from the first stamped line, two `EDEADLK` at 2.612 s, an
  ioctl of another kind and another tag's line not counted, twelve lines), another errno on a
  submission counted apart with its number, a run across midnight, six faults with four times
  kept and "and 2 more", the words with no fault, the scan through a file and a missing file
  (-1, nothing counted); the previous process's end line (0.7 s, its `/proc` entry gone, still
  there, not looked at, an unknown end).
- `system_log_test.c` (`system_log`; [CRASH_LOGS.md](CRASH_LOGS.md)), CPU only, writing under the
  build folder: the logcat command for one pid (`-d`, the three buffers, `--pid`, `-t`, the
  game's own tag left out) word for word and refused in a buffer too small; the tail copy of a
  three-line stream whole under its bound, over it the last line alone (the line the bound cut
  left out whole, the bytes left out counted), a bound ending exactly at a line's start keeping
  that line; nothing read off Android (`not read on this system`); the bug report's words
  appended after a blank line and cut to the box with its NUL, the end box naming the report zip
  or the log and ending with the words, a full box unchanged.

## port/ra/test

- `ra_client_test.c`: RetroAchievements in casual mode (`port/ra/ra_client.c`,
  [RA.md](RA.md)) against a fake server behind the send function: sign-in with a password and
  then with the kept token, the game's set (two achievements on a served story-flag byte and the
  served play-time word, one on an address the port does not serve, one leaderboard), the session
  and the unlocks, with the memory of two of the European disc's peek rows. Asserts: no memory
  read before a frame or idle, each unlock requested once while its condition stays true, the
  unserved address listed once and its achievement never asked for, the leaderboard never sent,
  every request's `h` field 0 (and at least three of them carried one), the User-Agent on every
  request and its form, the hardcore check on bodies and URLs, that `ra_client.h` names no
  rcheevos client type and no hardcore switch, and that `ico_ra_destroy` ends what rc_client
  still had scheduled with no request and no memory read: a set's load answered with no frame
  after it (its done function runs once, with 0) and an unlock without an answer waiting for its
  next try (one `ICO_RA_EV_SERVER_ERROR`) (`ra_client`).
- `ra_net_test.c`: rc_client's server calls through the network queue (`port/ra/ra_net.c`,
  [RA.md](RA.md) "The network layer") with a fake backend in the process, no network: a sign-in
  reaches the backend with RetroAchievements' URL, the form body, its content type and the
  client's User-Agent, and is answered from `ico_net_pump` only; the status mapping (HTTP status
  as is, no answer retryable, the rest not retried); no answer fails the sign-in; shutdown in the
  documented order answers the open sign-in once; the operating system text (`Linux
  <major>.<minor>`, no host name) and the User-Agent made from it; the Android and Apple system
  parts from `ico_os_version_text` (`Android 13`, `Android 8.1` of `8.1.0`, `macOS 15.2`, `iOS
  18.1`; a code name, an empty or non-ASCII text refused) and the User-Agents `ICO-PC/<version>
  (Android 13) rcheevos/12.5` and the like, printable ASCII (`ra_net`).
- `ra_host_test.c`: RetroAchievements in the running game (`port/ra/ra_host.c`, [RA.md](RA.md)
  "In the running game") with a fake backend, disc hash and popup and two of the European disc's
  peek rows, the account's file in the test's folder: without a backend the state is unavailable
  and nothing is opened; signed out with no file, 300 Main ticks make no queue and send nothing;
  a password sign-in sends the password once and writes the user name and the token,
  owner-only, never the password; the set loads with its summary (every address with its bytes
  and whether served; achievements checked and switched off): an 8-bit read of the European
  stage word (0x28FE74, "Map ID") from its 4-byte row is checked and fires, a 16-bit read at
  gflags' last byte passes the load and is switched off at the first frame, an unserved address
  is switched off at the load; an unlock raises
  one notice with the server's title and description and one award; a hit count saved in the
  save state's block and put back unlocks at the right frame, while a state without the block
  starts it over; sign-out deletes the file and sends nothing more; an unknown disc ends as
  unknown; a kept token signs in at start; a token without an answer keeps the file and is tried
  again only after `ICO_RA_HOST_RETRY_MS`; a refused token deletes the file and signs out;
  shutdown with a request held on the wire returns, and so does shutdown as the set's last
  answer arrives (the session's, held until the queue stops: rc_client has then queued the set
  for a frame that never comes, [RA.md](RA.md) "What the end frees"; a sanitizer build's leak
  check at exit is what fails); the whole log (rcheevos at every level)
  never holds the password, the token or a request body, names the user only in `ra: signed
  in as`, and names the backend at a queue's first request; a backend that does not open (as the
  Android one did when asked from the game's Main fiber) leaves a sign-in FAILED, not
  unavailable, and the next sign-in opens it and signs in; with a kept account the file stays and
  the queue is tried again after `ICO_RA_HOST_RETRY_MS`, then the token signs in; the set's list
  (`ico_ra_host_achievement_count`, `ico_ra_host_achievement`) is empty
  before the set, then all five of the fake set's with the server's titles, descriptions and
  points, 205 not checked from the load and 204 from the first frame, the rest locked; an unlock
  shows at the next vsync; past the end and after sign-out nothing. Off Windows the cases run
  in a child of the test's process, which prints the end of the log (the last 64 KiB) when the
  child does not end with 0: stderr is the log's file, where a sanitizer build writes its
  report too, and ctest shows only stdout (`ra_host`).

## port/net/test

- `net_queue_test.c`: the network layer's queue (`port/net/net_queue.c`, [RA.md](RA.md) "The
  network layer") with the system's libcurl against an HTTP server inside the test on
  the loopback address, through `ico_net_loopback` (the queue built with `ICO_NET_TEST_LOOPBACK`, which also
  lets plain http to the loopback address through; the program's `ico_net` has no such path). Asserts: a
  POST's body, Content-Type and User-Agent as the server got them (no `Expect` header; a line
  break in the User-Agent never makes a second header), a GET, an HTTP status passed through, a
  1 MiB reply whole, a reply one byte over `ICO_NET_REPLY_MAX` dropped as too large, a refused
  connection answered as no answer (retryable), the URL rule (http, other hosts, a port, user
  information refused with no connection), shutdown with one request on the wire whose reply
  the server holds open and three queued (all answered "closed" once, a submit from a callback
  during shutdown answered too; three rounds, `ico_net_destroy` returning within
  `ICO_NET_STOP_POLL_MS` plus 250 ms of slack at the quickest, not held under sanitizers; the
  earlier form waited on libcurl's progress callback, which slows to about one call a second while
  nothing arrives), a queue without a backend answering "unavailable", and every callback exactly once. No
  request leaves the machine. First, on every Linux host: the URL rule's cases, the header rule's
  (`ico_net_header_ok`: printable ASCII only, what the Android and Apple backends hand their
  system's classes), the reply ceiling of `ico_net_body_append`, which every backend appends
  through (exactly `ICO_NET_REPLY_MAX` kept, one byte more refused as too large), and shutdown
  through a fake backend that waits in `ICO_NET_STOP_POLL_MS` slices as the Android and Apple
  backends do (one request held, two queued: all answered "closed" once, `ico_net_destroy`
  within the bound plus 250 ms, not held under sanitizers). Skipped (77) after those when the
  system has no libcurl (`net_queue`).

## port/render/test

- `rd_start_frame_test.c` with `rd_start_frame.cmake` (`rd_start_frame`, `rd_start_frame_base`;
  `port/render/rd_start_frame.cmake`): the start-up checks at the size play has, at the Pixel 4
  XL's setting at half its size (the Enhanced window resolution in 1520x720, Full pixel, full
  height). `play`: the renderer made at the game's first frame (816x448, `ico_frame_make`) runs the
  blend's, the VU pre-pass's and the fog's rounds at SCENE 1522x720, and the game's first latch
  (`rd_reset_scene` at that frame) leaves SCENE's size as it was, begins no check
  (`rd__checks_begun`) and writes the one "none runs again" line with no round of re-runs before
  it; the frame of another aspect after it runs the checks that depend on the size. `base`: made
  at 512x512, the same latch is a new SCENE size (1520x720, then 1522x720) and 23 checks run
  again, which holds the test itself. No device: SKIP.
- `rd_check_record_test.c` (`rd_check_record`; `rd_ratecard.cmake`, CPU): the start-up self-tests'
  record's pure part (`rd_check_record.h`): the key's parts and "?" for one not given; no file and
  an empty one run; a verdict put, then a hit with its date and detail; another unit a miss; the
  key different in the device, the build or the inputs a miss each; a recorded failure replacing its
  own key's line; other units kept and a unit's keys past 8 dropped, the newest first; a line this
  program does not read run and dropped; why the record is not taken (the tests' word, a bad end
  before, the loss ladder, none); for every recorded unit of `rd_ckr_units` the start's own
  decision (`rd_ckr_choose`) on a fake record: a miss, a hit with its detail, a key changed (the
  driver's version), a bad end before and the loss ladder rerunning a recorded verdict, the unit's
  tests' word rerunning it, a recorded failure kept; every unit at two keys of the phone's length
  kept together in one file the size the renderer reads.
- `rd_pace_even_rate_test.c` (`rd_pace_even_rate`, CPU): the even cadence's rates per picture time (`rd_pace_even.c`'s plan, take and score) on a 90 and a 60 Hz panel after a 33 ms opening, with a GPU whose clock follows its busy share (a model: up over 90 % busy, down under 80 %, at most 1.34 times slower) and the phone's latch and its spread: pictures shown a second and the content's speed on the glass over the last 10 s of 20 s for GPU times of 18.8, 21.5, 24 and 27.9 ms; with the probe of one refresh fewer, two refreshes at 90 Hz where the GPU fits them at its full clock (44 or more a second, deviation under 0.05), three where it does not (its trials not kept), two at 60 Hz, never shown before the refresh aimed; the sabotage: without the probe three refreshes (under 31 a second) where two fit, which the requirement catches; with the GPU's clock held full, two without the probe.
- `rd_glass_test.c` (`rd_glass`, CPU), continued from [TESTING_PROGRAMS_RENDER_3.md](TESTING_PROGRAMS_RENDER_3.md): the on-glass line's pictures replaced for certain (more between two shown pictures than the refreshes between them less one: a gap of one refresh with one between, of two with two, of three with none) and the game's refresh named only where the display's is more than 2 % off it.
- `rd_release_mali_gate.cmake` (`rd_release_mali_gate`, `_enh`, `_full`: one setting a test on the list's
  first fixture, `-DSETTINGS`, `-DALL=1` for every fixture; `rd_onepass.cmake`, label `mali`): the
  release's defaults on a device without dual-source blending (the Mali's class:
  `ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_DYNAMIC=1`,
  its swapchain turned 90 degrees as the reporter's, `ICO_VK_FAKE_TRANSFORM=90`) against every
  renderer unit the previous release did not have (each unit's switch at 0, the native draw's
  too), over the fixtures of `port/render/test/fixtures/lists/release_mali.txt` at 1x, at
  Enhanced 2x and at Enhanced at the window's size with full height, presented at 1612x720, every
  arm `rd_replay_tool --game-selftests --repeat 3 --pass-dump --stats` (the one-pass blend chosen
  by its own device check, its install mark under the test's folder). Arms: base (every new unit
  off), exact (the release's defaults with the four units held to gates of their own off:
  `ICO_RD_NATIVE_DRAW=0 ICO_RD_TURN_ALL=0 ICO_RD_SOFT_FOLD=0 ICO_RD_AA0_PAIRS=0`), release (the
  build's defaults), and one arm a gated unit with only that one on (the native draw at every setting, the
  one-pass present at 1x, the softening in the reduction and the softening's pairs at the
  window's size), on the list's first fixture alone (each unit's own A/B holds its gate over its
  own list). Asserts: the one-pass blend on in base and release, the release's pairs in one
  pass at least the base's, its draws drawn twice at most the base's, its render passes at most
  the base's plus the two-step units' own (the softening's AA0 rows, the glow's reduction in two
  passes); exact against base every target byte for byte; each gated unit's arm against exact by
  its own gate on the targets it touches (the native draw every target by its "looks the same"
  gate from `rd_native.h`; the one-pass present the presented picture by `rd_turn_all.h`'s gate;
  the softening in the reduction SCENE, DISPLAY and the presented picture within
  `RD_SOFT_FOLD_TINT_LEVELS`; the softening's pairs AA0 within `RD_A0P_GATE_LEVELS`, the targets
  drawn from it after said, not gated), every other target byte for byte, its start-up check
  passed; a pair in one pass and a native draw over the list. No device: SKIP.
  Every arm but base carries the four units the device table's row `mali-held` holds back on a
  Mali off (`ICO_RD_FOG_EARLY=0 ICO_RD_RO_STENCIL=0 ICO_RD_REDUCE_WINDOW=0 ICO_RD_CLEAR_DUE=0`:
  the row reads the real GPU, so lavapipe would keep them), so each arm is what a Mali runs
  ([DEVICE_TABLE.md](DEVICE_TABLE.md)).
- The one-pass blend's proven cuts (`rd_onepass_test.c`'s `cuts`, `rd_onepass`; the device check's
  proven-cut frame through `rd_vuprepass_selftest_onepass`, `_onepass_dynamic` and
  `_onepass_provencut`, `rd_onepass.cmake`; entries in
  [TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md)): a code 36 cut drawn apart and
  proven in front of the eye is "class not in use" until the check's proven-cut frame passed (a
  kick drawn apart admitted meanwhile; `rd_op_apart_safe`), admitted under arm A and after a
  passed frame, kept for the run after a failed one, taken under `=plain`. On lavapipe the frame
  (form 36a, one triangle at model z 2 whose third corner lies past the frame) is the same bytes
  with a cut in one pass and its control differing, and such cuts are in use; with 127/255 in that
  frame alone (`ICO_RD_ONEPASS_SABOTAGE=provencut`) it differs, A the same bytes, such cuts kept in
  two passes for the run while the plain class stays in use
  ([PIPELINES.md](PIPELINES.md#the-one-pass-blend)).
- The checks' replays kept out of play's counts (`rd_start_checks_test.c`'s `quiet`,
  `rd_start_checks`): `rd__checks_quiet` true while another unit's check runs, false in play,
  between checks, in the unit's own check and in its unit's other checks. ICO_RD_NO_DUAL read
  once a renderer by the composites' entry (`rd_comp_spec_test.c`, `rd_comp_spec`: at most one
  read over the notes). The glow's mask and paste and the lean paste and motion blur entries
  drawn under Full pixel's crop by their own start-up checks (their third case, `crop`).
- The last step's dead depth after an unknown command (`rd_tail_depth_test.c`'s `testVerdict`,
  `rd_tail_depth`): a replay's verdict in its order (off, the self-test, the plan, the depth read
  after, an unknown command), and a command the store plan does not know met in an earlier replay
  keeping the depth for the run, with its words.
- The softening fold's gate at SCENE's own size (`rd_soft_fold_ab.cmake`, `rd_soft_fold_ab`): at
  the p4xl and nodual settings arm 1's start-up check words name its case at SCENE's own size and
  scale (`SCENE's own 5.938x2.812`, ...), not the two phone scales alone
  ([RENDER_PERF.md](RENDER_PERF.md)).
- `rd_adreno_ab.cmake` (`rd_adreno_ab`; `rd_bench.cmake`): `rd_replay_tool --bench 1
  --bench-candidates` on lavapipe over the fixtures of `port/render/test/fixtures/lists/adreno.txt`
  (the title's menu, the lightning, the Pixel 4 XL's play frame; a listed fixture that is absent
  FAILS) at the Pixel 4 XL's setting without the local read (`ICO_VK_FAKE_LIMITS=moltenvk
  ICO_VK_FAKE_NO_DST=1`) and the adreno rows alone (`ICO_RD_BENCH_ROWS=adreno`; `rd_adreno_rows.h`,
  [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-adreno-rows)), the motion blur by
  its swap (`ICO_RD_MBLUR_PASS=0`), and where the list names `CLERP` a second run with the constant
  form drawn (`ICO_RD_MBLUR_PASS=bench`) and that row alone: every variant ran, each row the list
  names offered and its `adreno: NAME:` line in the log saying what it drew (the motion blur by
  `fx_frame_ps`, the blend off, the empty draw, the states without Z write, each probe module
  drawn over SCENE in a pass of its own, or in SCENE's open pass or the reason none was open, each
  probe of the motion blur's pass drawn there in place of its draws (`MBPROBES`), its inside drawn
  alone with its edge rects left out (`MBEDGE`)), the exact rows' pictures the baseline's (`differing 0`), and the picture after the bench the one
  before it. No device: SKIP.
- `rd_vfetch_ab.cmake` (`rd_vfetch_ab`, `rd_gles_vfetch_ab`; `rd_vfetch_rows.cmake`):
  `rd_replay_tool --bench 1 --bench-candidates` over `fx-title-dark-0300` at 640x480 with the
  vertex fetch rows alone (`ICO_RD_BENCH_ROWS=vfetch`; `rd_vfetch_rows.h`,
  [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-vertex-fetch-rows)) and one
  alternation a row (`ICO_RD_BENCH_PAIRED=1`): on lavapipe rows a, b, d, e and f
  (`rd_vfetch_ab`); on llvmpipe's OpenGL ES 3.2 as the Qualcomm vendor with
  `ICO_RHI_GL_RECORD_TEX=1` all six, c too (`rd_gles_vfetch_ab`). Every variant ran, each row
  offered and no other, its `vfetch: NAME:` line saying what it drew, its picture check
  `differing 0`, its scratch picture read back with every texel drawn and row a's hash, the
  ranking line naming every row with every picture the same as row a's, and the picture after
  the bench the one before it. No device: SKIP.
- `rd_vu_pm_test.c` (`rd_vu_pm`; `rd_vu_pm.cmake`): the premultiplied passes' lean entries
  (`rd_vu_pm.h`): the entry a pass takes at its DrawCB (the factor As or FIX, the GS levels, the
  four alpha-test forms; the As factor with FBA by the four FBA entries, FBA beside FIX, the
  levels, PABE or the planes refused), the words read at run time leaving it, every refusal in its order, that
  the lean entries' set and this one never meet, `vu_ps`'s passes on the GS levels by the six
  planes entries (no `nd` form; without the levels refused), the passes the entries do not exist
  for, the
  shader's `VU_LEAN_PM_BITS` and `VU_LEAN_LOD_BITS` lines and the held mask's bits
  (`port/shaders/common.hlsli`, argv[1]), the names against the slots, the words. CPU only.
- `rd_vu_pm_ab.cmake` (`rd_vu_pm_ab`, `rd_vu_pm_selftest`, `rd_vu_pm_sabotage`; `rd_vu_pm.cmake`):
  the fixtures of `port/render/test/fixtures/lists/vu_pm.txt` at the Pixel 4 XL's setting with the
  native draw, with dual-source blending, without it (`ICO_VK_FAKE_NO_DUAL=1`) and on the Mali
  reporter's class (the mali fakes of [TESTING.md](TESTING.md)): `ICO_RD_VU_PM=0` against `=1`,
  both `--repeat 2` (`=1` waits for its pipelines at the second replay's start), the pictures
  byte for byte, run B no more draws or passes than run A ("stats: N draws, M passes": an add or
  a subtract is one pass on every device), the stats' passes through the entries above 0 over the
  list with dual-source blending (an FBA entry among them) and above 0 without it (the `_nodual`
  builds), the no-dual legs'
  state line naming "their _nodual builds against vu_np_ps_nodual, one pass each";
  `_selftest`: `=held` under `--game-selftests` (run A `=0` under it too, so the units the start-up
  checks turn on draw in both arms), the self-test passed in every leg with every
  entry drawn (the mali leg: passed), the same bytes (the play replay's passes not required: after the
  check its pipelines are made in the background, never waited for); `_sabotage`: refused, nothing through the entries, the same bytes;
  `rd_vu_pm_unmade` (`MODE=unmade`): the list's first fixture with dual-source blending, `=held`
  with `ICO_RD_VU_LEAN=0` and `ICO_RD_TWIN_FAKE_UNMADE=once`, the self-test passed with its
  entries' pipelines made in 2 replays or more, the same bytes; `rd_vu_pm_nevermade`
  (`MODE=nevermade`, `=1`): "held (self-test not run: pipelines not made (", never off for the run,
  nothing through the entries, the same bytes
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#a-checks-pipelines-made-before-it-draws)). No device: SKIP.
- `rd_vu_early_test.c` (`rd_vu_early`; `rd_vu_early.cmake`): the premultiplied passes' early
  twins (`rd_vu_early.h`): every premultiplied entry's twin (the `nd` forms refused, the `s`, `a`
  and `b` forms to the twin of the same factor, levels and form, and back), the Z write and the
  stencil refused in that order, the sabotage letting the Z write through and never the stencil,
  the lean entries' six twins (`nd` and the two-pass roles and keys refused; the alpha-test split's
  passes by AFAIL and the draw's Z write: the title's FB_ONLY with the Z write, pass a refused,
  pass b taken), every twin in the embedded table (its entry's SPIR-V word for word but one
  `OpExecutionMode EarlyFragmentTests`, an `OpKill`, the entry's defines with `ICO_VU_EARLY=1`),
  the hook before any self-test turning nothing, the names against the slots, the switch's words,
  and `port/shaders/vu_prelit.hlsl`'s attribute condition taking `ICO_VU_EARLY` (argv[1]). CPU
  only.
- `rd_vu_early_ab.cmake` (`rd_vu_early_ab`, `rd_vu_early_selftest`,
  `rd_vu_early_selftest1x`, `rd_vu_early_sabotage`;
  `rd_vu_early.cmake`): the fixtures of `port/render/test/fixtures/lists/vu_early.txt` at the Pixel
  4 XL's setting with the native draw, `ICO_RD_VU_LEAN=1` and `ICO_RD_VU_PM=1`, with and without
  dual-source blending (a lean entry's twin drawn by one fixture at least):
  `ICO_RD_VU_EARLY=0` against `=1`, the pictures byte for byte, the stats' passes through the
  twins above 0 over the list with dual-source blending and none without it; `_selftest`: both
  units `=held` under `--game-selftests`, the twins' self-test passed, the same bytes;
  `_selftest1x`: the same at Original 1x with the lean entries off (their check refused them on a
  Mali), where one twin alone is drawn and judged; `_sabotage`:
  refused, nothing through the twins, the same bytes (those three on the list's first fixture alone:
  the self-test draws its own frame)
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-premultiplied-passes-depth-test-before-their-pixels)).
  No device: SKIP.
- `rd_zero_cut_test.c` (`rd_zero_cut`; `rd_zero_cut.cmake`): lists 4-6's zero work's pure part
  (`rd_zero_cut.h`): the states it takes, the live rule a bound of every bilinear sample's term
  (random footprints, weights on a 1/16 grid, the four blends, TCC RGBA and RGB), the GS's
  arithmetic, an image's live box under REPEAT and CLAMP, a sprite's live box against a sweep of
  its pixel centres (dead, minified, flipped ST, the sabotage's smaller box), the runs (every live
  sprite in one, every box held, in order, at most four; the same runs as the rule summed whole,
  from under a quarter of its areas), the switch's words. CPU only.
- `rd_zero_cut_ab.cmake` (`rd_zero_cut_ab`, `rd_zero_cut_selftest`,
  `rd_zero_cut_selftest1x`, `rd_zero_cut_sabotage`;
  `rd_zero_cut.cmake`): the fixtures of `port/render/test/fixtures/lists/zero_cut.txt` at the Pixel
  4 XL's setting, with and without dual-source blending: `ICO_RD_ZERO_CUT=0` against `=1`, the
  pictures byte for byte, the stats' commands left out or cut above 0 over the list; `_selftest`:
  `=held` under `--game-selftests`, its self-test passed, the same bytes; `_selftest1x`: the same at 1x with
  the trilinear filter, whose textures have mip levels; `_sabotage`: refused,
  nothing left out, the same bytes
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#lists-4-6s-zero-work-not-drawn)). No device: SKIP.
- `rd_zc_fast_test.c` (`rd_zc_fast`, `rd_zc_fast_sabotage`; `rd_zero_cut.cmake`): the zero cut's
  sprite test from a footprint table (`rd_zc_fast.h`) against `rd_zc_sprite_cut`: the rule's
  thresholds at every (mtc, mta), 120000 answers over random images, boxes and sprites (REPEAT,
  CLAMP, minified, the sabotage's pad) the same, the kept tables found again only for the same
  bytes, the bound (eight tables and 16 MiB, the least recently used put out) and the free, the
  table quicker on 64 minified sprites of a 256 x 256 puff, the kept live boxes the same answers (60000 moving sprites)
  and no footprint read for a frame's second picture; the least alpha a footprint is live at and
  the kept cells at all 256 alphas, an image hashed once a stamp, a slot used again not answering for
  the image before; `_sabotage`
  (`ICO_RD_ZC_FAST=sabotage`, every footprint's maxima halved): differences seen.
- `rd_zc_judge_test.c` (`rd_zc_judge`; `rd_zero_cut.cmake`, CPU): the zero cut's sprite check timed
  in play (`rd_zc_judge.h`) on made-up pictures: off where it is the dearer, on where the GPU's
  saving pays (also against the sum where the GPU is the limit; a handheld's 10 ms check that saves
  the GPU nothing: off), a cost at one picture in 2, 4 or 8 turning nothing, the pictures' order and
  what makes a pair, a lost device keeping the arm, noise changing nothing in 19 runs of 20, each stage its own answer, timed again after
  60 s, a clock jump costing its pair alone, no trial outside the scenery or without GPU times, the
  lines' text; GPU times that hold the waits for the render thread (OpenGL without a busy clock): a
  check that pays not turned off for its time counted twice, one dearer than the whole span without
  it off, a saving seen in spite of the waits on, no pair of two kinds; and made-up records through
  `rd_zc_judge_run.c`: the busy times, the spans or the plain stamps by what the record says.
- `rd_zc_count_test.c` (`rd_zc_count`, `rd_zc_count_gl`, `rd_zc_count_gles`; `rd_zero_cut.cmake`; 77
  without a device): made-up pictures of 12 moving particle commands: the check asks the driver for
  the runs' draws and nothing else, hashes no byte of a known image, costs a command at most 30
  times its own recording on Vulkan, and gives the same bytes, also after a part of the image
  changed; then a trial in
  play, SCENE the same in both arms, the other timings held meanwhile, and on OpenGL a busy time in
  every timed record of the trial.
- `rd_zc_fast_ab.cmake` (`rd_zc_fast_ab`, `rd_zc_fast_ab_sabotage`; `rd_zero_cut.cmake`): the
  fixtures of `port/render/test/fixtures/lists/zero_cut.txt` at the Pixel 4 XL's setting, the zero
  cut on: `ICO_RD_ZC_FAST=0` (the reference at every sprite) against the tables, the pictures byte
  for byte and the stats' zero cut words the same, tables used over the list; `_sabotage`: a
  difference seen on at least one fixture
  ([RENDER_PERF_3.md](RENDER_PERF_3.md#the-zero-cuts-sprite-test-from-a-footprint-table)). No
  device: SKIP.
- `rd_menu_lean_test.c` (`rd_menu_lean`), `rd_menu_lean_ab.cmake` (`rd_menu_lean_ab`, `_sabotage`):
  the pause menu's textured draws by their own entries, the gate on the paused frame's forms and
  its refusals, the entries' names and slots, the shader file; the fixtures byte for byte against
  `sprite_ps` and `font_sheet_ps`
  ([RENDER_PERF_2.md](RENDER_PERF_2.md#the-pause-menus-draws-by-their-own-entries)).
- `rd_aa0_rows_later_checks.cmake` (`rd_aa0_rows_later_checks`; `rd_aa0_rows.cmake`):
  `fx-lightning-0300` under `--game-selftests` at the Pixel 4 XL's setting with
  `ICO_RD_AA0_PAIRS=1` and `ICO_RD_AA0_QUADS=1`, two runs: `ICO_RD_AA0_ROWS=1`, the two steps' check
  passed and the pairs' and quads' checks after it passed, none refused for the two steps;
  `=leak` (the mutant: the two steps not held off for them), both refused with "the decimation
  drawn in two steps in its arms". The verdict lines are printed. No device: SKIP.
- `rd_check_diag_test.c` (`rd_check_diag`; `rd_vu_lean.cmake`): a failed start-up check's
  diagnosis's CPU part ([RENDER_PERF_2.md](RENDER_PERF_2.md#a-failed-checks-diagnosis)): nothing
  recorded while off; a replay's passes from its begin, each key's words, the pipeline id and the
  DrawCB's words, a turn kept beside the given; the bound held; two replays compared (alike but the
  entry: 0 apart; a DrawCB word apart, named by its pass; a key's Z write apart; one pipeline id for
  two keys counted, but not for keys apart only in the depth and blend words the device leaves
  dynamic, `rd__key_dynamic_normalise`); the words of a pass, of the list cut at its room, of the frame drawn again both
  ways and "not run"; how a bound pipeline was made in a pass's words (not the cache's: "how not
  known"; alone, a batch, the background set, the twins' queue, with batch, threads and time).
  CPU only.
- `rd_onepass_check_ab.cmake` (`rd_onepass_check_ab`, `rd_onepass_check_sabotage`;
  `rd_onepass_screen.cmake`): the one-pass blend's device check of the screen draws' and the fog's
  pairs (`rd_onepass_check.c`) under `--game-selftests` at the Mali reporter's class (the mali
  fakes, 1x presented at 1612x720) on the first fixture of `lists/comp_spec.txt`, the blend not
  forced. `MODE=ab`: both arms "the same bytes" with pairs in one pass and the control differing,
  "in use", the summary "screen in use, fog in use"; the picture byte for byte against
  `ICO_RD_ONEPASS_SCREEN=0`, no more draws or passes. `MODE=sabotage`
  (`ICO_RD_ONEPASS_SABOTAGE=screen`: the taking arm drawn as the control): both arms "failed",
  "two-pass for the run", no screen or fog pair in one pass in play, the same picture.
- `rd_fog_straight_ab.cmake` (`rd_fog_straight_ab`, `rd_fog_straight_sabotage`), the settings: `p4xl`
  (the Pixel 4 XL's window without the local read), `desk3x` (Enhanced 3x), `nodual` (`p4xl`'s
  fakes and `ICO_VK_FAKE_NO_DUAL=1`: the fog in place, its colour and alpha passes,
  `fog_lut_ps_nodual` against `fog_straight_ps_nodual`), `mali` (the mali fakes with
  `ICO_RD_ONEPASS=plain`: the fog's pair in one pass, its carry by `fog_straight_ps_nodual`),
  `ndlocal` (`ICO_VK_FAKE_NO_DUAL=1` with the local read kept, the first fixture alone: the
  fog's depth path local, `fog_lut_local_ps_nodual`, which has no form of the entry). Each: every
  PNG the same bytes, the same draws and passes, the same fogs seen, arm 0 off with none by the
  entry, arm 1 on with none more than seen (none where its self-test did not pass); `nodual`,
  `mali` and `ndlocal`: the state line names `fog_straight_ps_nodual`; `ndlocal`: the self-test
  "not run: the fog's depth path is local", the state "off, nothing of it on the fog's depth
  path", 0 of 0 fogs by the entry, the fog drawn by the local read. Over the list: a fog by the
  entry at `p4xl`, a fog pass by the `_nodual` build at `nodual`, and at `mali` both a pass by it
  and a fog pair in one pass. `_sabotage`: `p4xl` and `nodual` (whose alpha pass reads the FBA
  the sabotage turns), refused with the entry drawn in the check's second replay (its words
  count the draws: the check caught wrong bytes, not a draw that never happened), none by it in
  play.
- `rd_vu_lean_ab.cmake` (`rd_vu_lean_ab`, `rd_vu_lean_selftest`, `rd_vu_lean_sabotage`), the legs:
  `dual`; `nodual` (`ICO_RD_NO_DUAL=1`, the two-pass blend forced); `fake` (`ICO_VK_FAKE_NO_DUAL=1`,
  a device without dual-source blending: `vu_np_ps` in its `_nodual` build alone, the unit's
  twenty role modules); `mali` (the mali fakes with `ICO_RD_ONEPASS=plain`: a pair the one-pass
  blend takes draws its colour pass, the carry, through a `_col` role module in one pass). Every
  leg: run B no more draws or passes than run A (outside `MODE=ab` run A under `--game-selftests`
  and the twins' fake as B, the unit off); `fake` and `mali`: the state line names "their
  twenty _nodual role modules"; `MODE=ab`: the mali leg's colour-role passes above 0 over the list.
- `rd_vu_lean_ab.cmake` (`rd_vu_lean_sabotage`), case added: the sabotaged failure's diagnosis lines,
  the failed arm's passes alike both ways (0 apart, 0 pipelines for two keys), the frame without the
  entries drawn again with its own pipelines after the frame without the probe (0 from the picture
  without the entries, as far from the one with them as the failure counted), and through pipelines
  made again without the driver's cache and through it, each as far from the picture with the
  entries as the failure counted (the fresh one 0 from the one without), binds turned.
  `rd_vu_lean_unmade` and `rd_vu_lean_nevermade` (`MODE=unmade`, `nevermade`): as
  `rd_vu_pm_unmade` and `_nevermade` above, `ICO_RD_VU_LEAN=held` with
  `ICO_RD_TWIN_FAKE_UNMADE=once` (passed, its entries' pipelines made in 2 replays or more) or `=1`
  (held, not run, never failed, nothing through the entries).
- `rd_native_round_selftest.cmake` (`rd_native_round_selftest`; `rd_native.cmake`): the blend's
  rounding in the native draw's start-up check (`rd_native_round.h`) through `rd_replay_tool
  --game-selftests --stats` on `fx-mali-frame` under the Arm fakes, six runs, each held to the
  rule that the measure only widens what passes (the check passed with its blend order case held
  to the bound, the native draw not off, and the line after the verdict naming both replays'
  classes, the bound and "under the GS arithmetic's bounds alone the check would have passed"):
  `ICO_RD_NATIVE_DRAW=1` with and without dual-source blending (lavapipe's own blend measured:
  "native draw: the blend rounds K in both replays (each: 36 samples, ...): the blend order case's
  bound B, the order case's 193" with K to nearest (B 49) or within a level (B 50) and some
  samples a level above the GS's floor), `=1` with `ICO_RD_NATIVE_ROUND_FAKE=down` (bounds 48 and
  192), and `=held` with `ICO_RD_NATIVE_ROUND_FAKE=nearest,down` (48 and 192, never the pair's own
  47 and 191), `=other` ("no bound in that arithmetic, the GS arithmetic's held") and `=unread`
  ("the blend's rounding not measured: ... the GS arithmetic's bounds held"). No device: SKIP.
- `rd_native_round_test.c` (`rd_native_round`; `rd_native.cmake`, CPU): the blend's rounding alone:
  the judge on each kind's own values, on the forest tint's cells as the Intel HD 2500 and the
  Adreno 640 logged them (to nearest, the exact half 21.5 down and up) and on a blender of 8-bit
  products (11 of the tint's 24 channels a level up, within a level), a sample a level under the
  floor or two above it otherwise; the lerp's values in each kind against a brute force over every
  nearby integer; both order cases' bounds in every pair of kinds against a brute force, each lerp
  its kind or the GS's floor, with the inputs equal (48 where the native draw rounds down, 49
  otherwise; 192) and the gate's 2 levels apart (48, 49 to nearest, 50 within a level; 192 or
  193), down's equal to `rd__native_lerp_blend_order_worst` and `rd__native_lerp_order_worst`; the
  hand-worked cases at a white kick (within a level 65 - 15 = 50, to nearest 65 - 16 = 49, down
  63 - 15 = 48); the margin to a real blend-order fault (the order reversed at least 54, the kick
  unblended 189, the cut unblended 178, the kick at twice its alpha 94, past the largest bound
  held, 50; no kick 0); the bounds held never under the GS arithmetic's 48 and 192 (not read and
  otherwise exactly them, the native draw down against a reference to nearest 48 and 192) and the
  line's words; the read on synthetic targets of nine sizes (the same samples and class at each,
  a changed interior texel named); code 36's cut rule's closed form a bound in every kind; the
  fake's words; the measure line's words.
- `rd_native_selftest.cmake` (`rd_native_selftest`), case added: in the `failed` run (the sabotage
  `missing`) the diagnosis's passes line with how a pass's pipeline was made, and the reference
  drawn again with its own pipelines, after a gathering replay, and through pipelines made again
  both ways, each 0 from the reference's own picture and as far from the native replay's as the
  gate counted, binds turned to pipelines made again.
- The effect units' A/Bs, what each holds besides its own switch: `rd_crack_work_ab.cmake`
  (`rd_crack_work_ab`, `rd_crack_work_gl`) both runs `ICO_RD_CRACK_STRAIGHT=0`;
  `rd_paste_spec_ab.cmake`, `rd_mask_spec_ab.cmake`, `rd_const_spec_ab.cmake` both arms
  `ICO_RD_GLOW_STRAIGHT=0`; `rd_mblur_spec_ab.cmake` and `rd_fx_blend_ab.cmake` both arms
  `ICO_RD_FX_STRAIGHT=0`; `rd_fx_plain_ab.cmake` both arms `ICO_RD_FX_BOX=0` and
  `ICO_RD_GLOW_STRAIGHT=0` (each straight-line
  or fixed-taps entry takes only the spec entry's draws, so on arm 1 alone it would split them
  into an inside and the rects beside it: more draws). `rd_crack_straight_ab` allows up to four
  draws more a split fill. `rd_fx_blend_ab` at p4xl and nodual without the local read
  (`ICO_VK_FAKE_NO_DST=1`: with it the fx plan draws the blended sprites by `fx_local_ps`);
  `rd_fx_plain_ab` and `rd_fx_blend_ab` allow none taken at orig and desk2x where the key's
  refusal is logged (lavapipe's desktop class draws by `fx_sprite_u_ps`, its UINT views), and
  `rd_fx_box_ab` wants its reductions seen and taken at p4xl and nodual alone, for that reason;
  `lists/fx_plain.txt` declares `fx-phone-4657`'s `fx_plain_seen>=1 fx_plain_taken>=1`.
  `rd_fx_straight_ab` wants each entry split at p4xlnd (the phone's: at p4xl the fx plan's local
  read takes both sprites). `rd_fog_straight_ab` and `rd_vu_lean_ab` (`=1`) replay twice
  (`--repeat 2`): the first fogged replay takes the fog's probe, drawn as at 1x, and the lean
  entries' pipelines are made at the second replay's start. `rd_vu_lean_ab`'s second leg forces
  the two-pass blend (`ICO_RD_NO_DUAL=1`): without dual-source blending `vu_np_ps` is never made,
  so no pass is drawn without the planes. `rd_sprite_straight_ab` both arms `ICO_RD_COMP_SPEC=1`
  (the composites' and levels' lean entry, which its shadow and reduce groups turn) and counts the
  present from the second context's once line (the stats are the first context's).
  `rd_lamps_ab`: colour loaded the same both ways (the fold's WORK0 passes begin after a swap,
  whose pass loads nothing). `rd_aa0_pairs_ab`, `rd_aa0_quads_ab`: the gate on AA0 from
  `--pass-dump` (the decimation's claim), the presented picture's difference printed.
- `rd_sstr_own_run_ab.cmake` (`rd_sstr_own_run_ab`, `rd_sstr_own_run_sabotage`;
  `rd_sprite_straight.cmake`): the reduction's sprite, its run flushed by its own command, by the
  straight-line entry of its case through its own run against its lean entry, over the fixtures of
  `lists/reduce_hw.txt` at the Pixel 4 XL's Enhanced window (3040x1440, full height,
  `ICO_VK_FAKE_LIMITS=moltenvk`, `ICO_RD_SOFT_FOLD=0`), both arms `ICO_RD_REDUCE_HW=1
  ICO_RD_SPRITE_STRAIGHT=1`, arm 0 `ICO_RD_SSTR_OWN_RUN=0`, arm 1 `=1` (`=sabotage`),
  `rd_replay_tool --pass-dump --stats`. Asserts: the same draws and passes; arm 0's own run off
  with none turned (the `--stats` clause on the `reduce` and `reducefades` lines); every target
  byte for byte, at least one draw turned over the list and the once line naming the entry; the
  sabotage (the own run's draw by `sprite_straight_flat_ps`) a target differing on each fixture
  where one turned, on at least one. No device: SKIP. `rd_sprite_straight_test`'s `t9OwnRun`
  holds the match itself: the run's own note in the window, never the next run's note, never
  outside the window ([RENDER_PERF_2.md](RENDER_PERF_2.md#straight-line-entries)).
- `options_test.c`, added: the log line `video: effects switched off: ...` names every Effects row
  that is off, and comes again only when the set changes.
- `long_call_test.c`: the renderer's long calls and the swap by the window's state (`port/platform/long_call.h`)
  on made-up times: no verdict before 16 calls, the limit from the run's median and the refresh, the
  line word for word, three lines a block, the time not selected (`long_call`).
- `window_events_test.c`: the window system's events that get a line, their words, and the ones that
  get none (`window_events`; the window build).
- `shot_note_test.c`: a capture's `scene.txt`, word for word (`shot_note`).
- `press_count_test.c`: what became of the presses, through the pad host's real reads: taps lost between two
  reads and the same taps kept for the next, held ones, ones a menu had, two pads, the bindings, the line
  word for word (`press_count`).
- `voice_note_test.c`: the voices cut short and called again, through the real sequencer, driver and
  SPU2 over a synthetic bank at half speed: a stop half way, a sound played out, a repeat inside and
  past 5 s, a loop's voice taken, a name kept from the voice's end, a save state loaded in between, an effect
  not noted, nothing before the install (`voice_note`).
- `place_line_test.c`: the save screen's name for each stage or none, the line word for word in two
  languages (`place_line`).
- `window_pause_test.c`: what the renderer is told of each closed frame, paused and in play, over every
  menu screen with and without a movie (`window_pause`).
- `cpu_who_test.c`: who had the processor in a 10 s block: the threads' names, `/proc/stat`'s text with
  and without steal, the line word for word (Android's refusal, a system without a waited time, a thread
  made in the block left out), when the thread list is searched, on Linux the reader over a made-up
  `/proc` tree (a refused `/proc/stat` not asked for again) and the log thread's tick over it, and a line
  from the system the test runs on (`cpu_who`).
- `view_block_test.c`: what was in view in a slow block: the line word for word standing still, moving with
  the fits, and with nothing known; the run's cap and its last line; the fits against an exact line, a
  player standing still, unrelated points and changed settings; which blocks are slow
  (`slow_judge_block_hz`): a cap under and over the display's rate, Uncapped, Original, the 5 % margin,
  and by its text that `window_perf_rank.c` takes its rate there (`view_block`).
- `window_pictures_test.c`: F12 and Settings' picture for a bug report through the real window, zip and PNG
  code with a made-up frame: the press returns while another thread makes the zip, the entries, their order
  and bytes, one dump a press, what comes later added after it, the notice after both, a frame too large to
  copy, a tick before that cannot be copied, a zip that cannot be written (`window_pictures`; the window build).
- `settings_state_key_test.c` (`settings_state_key`, `_jpn`, `_kor`, `_cn`, `_ntsc`, `_aug6`,
  `_jun26`): what the six shortcuts do by where the game is (`testFastForward`: 1x and the chosen speed in turn, nothing outside play)
  (`window_shortcuts.c`, `settings_states_key.c`) with the real rules of `state_rules.c`: play, the
  pause menu, Options, the Save states page, the title, a scene, a movie, a room change, the disc and
  the card busy, Permadeath, photo mode, a test room, off; key repeat and two shortcuts in one step.
  Every button and stick held through Quick save's pause: no choice, no cursor move, no sound, no menu
  drawn, the menu standing three ticks, its fades the game's again after. The loaded notice
  (`states_notice.c`) against the rules of `state_keys.c`: a load, Start, a load, loads in a row, and a
  checkpoint load's, whose offer is up exactly while the press goes back. The state Quick save makes
  holds the game's own fades (`testSavedFades`).
- `state_keys_test.c` (`state_keys`): the way back after a load by the shortcut: when it is open,
  and the kept moment put back byte for byte over a game of the test's (`state_kept.inc`): no copy
  made for it beside the load's own, none kept on a device with too little available, a checkpoint
  load's picture and when its way back opens; and by their text `perform_load` (it hands its backup
  over at the right place), `perform_load_key`, `perform_save`'s order, what a
  Quick save waits for and a load behind it, the picture dropped with a state not written and with a
  slot deleted, the low-memory signal and the main loop's word to the notice.
- `settings_states_test.c`'s `quickSave` (`settings_states` and its disc runs): "Quick save" once on
  the page, on slot 1's last line, empty and in use, from the pause menu and the title, in every
  language.
- `state_replaced_test.c` (`state_replaced`): the state the Quick save shortcut replaced, kept by
  the writer and swapped back with its picture; each rename failed in turn, and the program ended at
  each, with both states there and back in their places after `ico_state_swap_recover`; a whole Quick
  save and a whole Bring back ended at every file they touch, the next start too, for every mix of
  states with and without a picture, the new one's early, late or never there: each state keeps its
  own; a picture left without a state goes before the next save; `state_load_at`'s three fields.
- `state_roundtrip_headless.cmake` MODE back (`state_roundtrip_headless_back`): the headless game
  loads as the shortcut does and goes back, the hash of that moment equals the one before the load, and
  the run plays on for 60 ticks. Needs the disc image; skipped without it and on a sanitizer build.
