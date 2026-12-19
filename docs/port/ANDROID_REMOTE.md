# The remote: driving a test phone over adb (release candidates)

A release candidate on Android carries a remote: the build host drives the game with plain adb,
and reads exactly where the game is from a status file and the system log. No touch on the
screen, no reading of the human log with grep. It exists in release candidates alone (see [The
release build holds none of it](#the-release-build-holds-none-of-it)). The host's side is
`tools/phone_run.py` ([The host's tool](#the-hosts-tool)); the whole loop, from connecting to
reading the results and checking a release build, is [The phone loop from a clean
checkout](#the-phone-loop-from-a-clean-checkout).

**Measuring how the game plays: `new-game-through`.** The slowdown the phones report is in the
new game's opening scenes (the horsemen, the boat, the hall, stages 41, 42, 43, 45 and 40 on the
European disc), and the opening before the title (stage 1, its lamp scenes) is a place to measure
the lamps. The plan plays all of it through: nothing is sent from the start until the game has
reached the title by itself and the bench's run at the title (the opening's lamp pictures) has
ended by itself; then New Game is chosen with the game's own menu presses, and nothing is sent
until the boy is in play in the first room. The status is recorded once a second from the
start's first status on; then the bench runs at a pause on the first room's play frame and the
frames the bench kept from the scenes ([The host's tool](#the-hosts-tool)).

**What skips game content**, and is for comparing builds on one frame, not for measuring how
the game plays ([What skips game content](#what-skips-game-content)): the commands `skip` and
`play` (Start through every scene), `skip-opening` (the boot's opening), and the plans
`first-room-bench` (a save state loaded in the first room), `frame-file-bench` and `frames-bench`
(frame files, no game at all).

| path | what it holds |
| --- | --- |
| `port/platform/window_remote.h`, `window_remote.c` | the window's side: the command files taken, the commands run, the status written, the manifest, the system log lines |
| `port/platform/remote_cmd.h`, `remote_cmd.c` | the commands' parser, the presses' pad scripts, the helpers' decisions (pure C) |
| `port/platform/remote_status.h`, `remote_status.c` | the status's text, the change rule, the system log line, the manifest, the atomic write (pure C) |
| `port/input/remote_touch.h`, `remote_touch.c` | the remote's fingers: a SPOT's place on the touch layout in use, checked against the touch mapper's own classification, drag's straight line, the fingers' ids (pure C) |
| `port/input/input_sdl.c` (`ico_input_sdl_remote_finger`, `ico_input_sdl_remote_touch_now`) | where the remote's fingers go into the touch handling, and the touch screen's state for the status (rc Android builds alone) |
| `port/input/pad_host.c` (`ico_input_camera_given`) | the camera stick the game's last read of the pad was given, before and after Invert camera X / Y and Mirror (every build: a copy of a few bytes per read) |
| `port/render/rd_rc_paths.h`, `rd_rc_paths.c` | the start-up state of each renderer path a release candidate turns on behind a self-test |
| `port/platform/window_bench.h` | the bench's side of it: its report, a frame kept by a command, a run by a command, a stop |
| `tools/phone_run.py` | the host's tool: connect, install, launch, commands, waits, the phone's health, the pull, the settings for a measurement, a sequence of plans, a release build's check |
| `tools/phone_report.py` | the runs' reader: summary, rows, the staircase, compare, history, under, the rate per scene |

## Why a command file

The commands come in as files the host writes into the app's own files folder,
`/sdcard/Android/data/com.defnf.icopc/files/remote/`. An Android broadcast or an intent with
extras was the other way. A file was chosen because:

- **Nothing is exported.** A broadcast receiver the shell can reach must be exported (one that is
  not exported takes no broadcast from another user id, the shell's included), so any app on the
  phone could send to it unless it asked for a permission the shell holds. A file needs no
  component at all: `AndroidManifest.xml` declares no receiver and no service, and the gate
  checks that (`rc_tools_gate`).
- **Only adb and the app write there.** From Android 11 on, the shared storage's
  `Android/data/<package>/` folders are closed to other apps, the ones with full storage access
  included; the shell user (adb) and the app itself can write there. Before Android 11 an app
  holding the storage permission could also write into it; the commands only press buttons and
  time the bench, and they exist in release candidates alone.
- **The release's Java and resources are untouched.** The channel is native code inside the rc
  conditions; a broadcast would have needed Java in the activity, which every build's dex holds.
- **It does not depend on the frame rate.** The window looks at the folder at most every 100 ms
  of its own pumps (`POLL_MS`); a command waits in a queue, and a press is held for Main ticks
  the game counts, not for wall time.

`adb shell` can write the file in one step through a temporary name, which is how
`tools/phone_run.py` writes it:

```
adb shell "echo '5 press cross 3' > /sdcard/Android/data/com.defnf.icopc/files/remote/.cmd-5.tmp && mv /sdcard/Android/data/com.defnf.icopc/files/remote/.cmd-5.tmp /sdcard/Android/data/com.defnf.icopc/files/remote/cmd-5.txt"
```

A file named `cmd-<id>.txt` is taken when its last line ends in a newline (a file seen without
one is read again at the next look, and refused after 5 s); its lines are queued in order and the
file is removed. Files are taken in the order of their ids; a file whose id is not above the
highest taken is removed unread. The files in the folder when the app starts are this start's
(`tools/phone_run.py` removes the old ones before it starts the app), which is how
`skip-opening` reaches the boot before it reads the option.

## The commands

A line is `<id> <verb> [arguments]`; `<id>` is a number from 1 to 2147483647 the host chooses,
increasing (`remote_cmd.h`, header comment; `ico_remote_parse_line`). `#` starts a comment.

| command | what it does | done when |
| --- | --- | --- |
| `ping` | nothing | at once |
| `press BUTTONS [TICKS]` | holds BUTTONS (names joined by `+`: `cross`, `circle`, `square`, `triangle`, `start`, `select`, `l1`, `r1`, `l2`, `r2`, `l3`, `r3`, `up`, `down`, `left`, `right`) for TICKS Main ticks (default 3, at most 3600), then lets go | the tick after the last held one has passed |
| `hold BUTTONS` | holds them until `release` (the presses after it add to them) | at once |
| `release` | lets go of everything, the remote's fingers lifted; the touch controls, keys and pads are the pad again | at once |
| `stick l\|r DIR\|X,Y [TICKS]` | a stick pushed for TICKS (default 3): `up`, `down`, `left`, `right`, `up-left`, `up-right`, `down-left`, `down-right`, `centre`, or `X,Y` from 0 to 255 (128 the centre) | as `press` |
| `idle TICKS` | nothing pressed for TICKS ticks; while the remote's fingers are down, a wait alone (no pad script: the fingers keep the pad), its result naming the camera stick | as `press` |
| `finger ID down SPOT` / `finger ID move SPOT` / `finger ID up` | the remote's finger ID (1 to 9) put down, moved or lifted on the touch screen, into the port's own touch handling ([The fingers](#the-fingers)); the result names the camera stick the game was given and what the touch screen holds | two Main ticks after it (the game read the pad after the touch step that took it) |
| `drag SPOT SPOT TICKS [HOLD]` | a finger of the remote's own down at the first SPOT, moved in a straight line to the second over TICKS Main ticks (1 to 3600), held there HOLD ticks (default 3, 0 to 3600), lifted; the result names the camera stick the game was given before the lift | the finger lifted |
| `skip-opening` | Skip the opening on for this process alone (never written to the settings) | at once; it applies only when its file was in the folder before the start |
| `title [TICKS]` | Start through the opening and the attract movie, the title's own presses on its other screens, until the title menu is up | the menu is up; failed at the bound (default 3600 ticks, and 10 minutes) |
| `play [TICKS]` | from the title: New Game (as the screen offers it), then Start through every scene and movie | the boy is in play |
| `skip [TICKS]` | Start through scenes and movies | the boy is in play |
| `new-game [TICKS]` | from the title: the title's own presses to New Game (Start only through the opening and the attract movie at the title: the movie the idle title gives way to is skipped back to the title, never taken for the new game); nothing after it, so the new game's scenes play untouched | the game left the title for a stage that is not the attract movie and the last press is off the pad |
| `pause` / `unpause` | Start in play / on the pause menu | the pause menu is up / not up |
| `state-load SLOT` / `state-save SLOT` | save states' slot 1 to 4 ([SAVES.md](SAVES.md#loading-a-state-from-its-checkpoint)); a save needs the pause menu | the save states' own result |
| `graphics-api NAME` / `graphics-api keep` / `graphics-api revert` | NAME (`vulkan`, `opengles`, or another renderer the build lists; `gles` is OpenGL ES): Options > Graphics' Graphics API row set to it and Apply chosen, the Graphics page's own path ([PLATFORM.md](PLATFORM.md#opengl-es-on-android)); the switch is on trial: `keep` chooses Keep (the setting written, as on the page), `revert` Revert; with neither, the page's countdown goes back. Between Vulkan and OpenGL ES the app restarts (the command does not end in its run: `tools/phone_run.py run es-switch` follows the new run, then sends `keep` or `revert`). Refused while a switch runs, for the renderer running, and for a name the build lacks | NAME: the switch's result, on trial (`done`) or gone back (`failed`); `keep`, `revert`: at once / the switch back ended |
| `blind-ab NAME [SECONDS]` / `blind-ab stop` | the blind test ([PICTURE_GATE.md](PICTURE_GATE.md#the-blind-test)): the switch NAME (`glowhold`, the rows of `port/platform/blind_rows.h`) flipped between its two pictures at random gaps of 4 to 8 s while the game plays, nothing on screen saying which is live; each flip and each of the owner's "I saw it change" inputs (a tap on the screen's top quarter, or F8 on a keyboard) logged (`window: remote: blind: ...`); it ends by itself after SECONDS (10 to 3600, default 600), `stop` ends it now with its summary as the result. Refused while one runs (`stop` first) | NAME: at once (the run goes on in the background); `stop`: at once, the summary |
| `asan-check heap` | the AddressSanitizer build's own check ([ANDROID_DIAGNOSTICS_ASAN.md](ANDROID_DIAGNOSTICS_ASAN.md#the-addresssanitizer-build)): a 16-byte block written one byte past its end; the sanitizer reports a heap-buffer-overflow into `files/asan/asan.<pid>` and, with its default options, ends the run there. `failed` when the byte past the block was not poisoned (the heap is not the sanitizer's); refused in every other build | the run ends with the report (the default); with `halt_on_error=0` in the options file, at once (`done`) |
| `asan-check arena` | the same build's check of the game's own blocks (the allocator's marking, `ico2/fumi/ios/memory.c`): a 24-byte block from the game's allocator read one byte past its end, then read after its release; the sanitizer reports a use-after-poison for each. `failed` when the byte past the block was not poisoned (the game's blocks are not marked) or the allocator gave no block; refused in every other build | the run ends with the first report (the default); with `halt_on_error=0`, at once (`done`, the result saying whether the released block was poisoned) |
| `bench-keep KIND` | the newest frame the renderer holds, kept for the bench as KIND | at once |
| `bench-file KIND NAME` | the frame file `remote/NAME` (an `.rddump`) kept as KIND | at once |
| `bench-run [ROWS]` | the held frames timed now (the bench's own run: its lines, its CSV, its cap); ROWS (one word) the rows each frame times beside its baseline: families `effects`, `scene`, `shadows`, `glow`, `nodual`, `floor`, `adreno`, `all`, or parts of row names with `_` for a space, joined by `+` or `,` ([rows chosen by the host](ANDROID_DIAGNOSTICS_BENCH.md#rows-chosen-by-the-host)); every row without it | the run ended (the pump is held meanwhile) |
| `bench-file KIND NAME` | the frame file `remote/NAME` (an `.rddump`) kept as KIND, its CSV rows carrying the dump's own frame number | at once |
| `bench-save` | every frame the bench holds now and keeps from here (by itself or by `bench-keep`, not one from a file) also written to `remote/frames/<kind>-<frame>.rddump`, for the rest of the process ([frame files](ANDROID_DIAGNOSTICS_BENCH.md#frame-files-every-build-timed-on-the-same-frames)) | at once (the frames held now written) |
| `frame-save NAME` | the newest frame the renderer holds written to `remote/frames/NAME` (an `.rddump`); nothing kept for the bench | the file written |
| `bench-run [ROWS]` | the held frames timed now (the bench's own run: its lines, its CSV, its cap); ROWS (one word) the rows each frame times beside its baseline: families `effects`, `scene`, `shadows`, `glow`, `nodual`, `all`, or parts of row names with `_` for a space, joined by `+` or `,` ([rows chosen by the host](ANDROID_DIAGNOSTICS_BENCH.md#rows-chosen-by-the-host)); every row without it | the run ended (the pump is held meanwhile) |
| `bench-stop` | a run in progress stops at its next poll (taken at once, even while the bench runs) | at once |
| `held-at STAGE:TICK[,STAGE:TICK...]` | moments whose frame is kept in memory ([held frames](#held-frames)): at the first pump in stage STAGE (the disc's own number) at Main tick TICK or up to 90 ticks later; at most 16 in all; best left in the folder before the start | at once (the moments taken) |
| `held-worst` | for the rest of the process, each stage's slowest picture so far kept in memory ([held frames](#held-frames)) | at once |
| `held-save` | every frame held written to `remote/frames/` (`worst-<stage>-<tick>.rddump`, `at-<stage>-<tick>.rddump`) with the index `remote/frames/held.tsv`, each freed once written | the files written |
| `snap` | Settings' Save a picture for a bug report (its dump follows in about 3 s) | at once |
| `quit` | the app closes through its own quit event (taken at once) | at once |

KIND is the bench's frame kind (`bench_plan.h`): `lamps-volume`, `lamps`, `dark`, `sun`, `pause`,
`boat`, `hall43`, `hall45`, `room3`, `effects`, `play3`, `deja`, `title` (the title screen: kept
by `bench-keep title` alone, the bench never picks it itself) (every kind of `bench_plan.h`; the
`remote_cmd` test fails when a kind has no name here). The kind decides which of the bench's rows apply
([ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md)).

**The presses.** A press is a pad script (`port/input/pad_script.h`) loaded at the next Main
tick: the game reads it at its own reads of the pad, the line `<tick> <buttons> lx ly rx ry` from
the tick after the command begins, the rest (the buttons `hold` keeps) from the tick after the
last held one (`ico_remote_press_script`). It does not depend on the frame rate, on the touch
controls or on adb's input injection. While a script is loaded the pad is the remote's: the
touch controls, the keys and the pads do nothing until `release`. The status says whose the pad
is (`pad=`).

**The helpers.** `title`, `play`, `skip`, `pause` and `unpause` decide a press at each pump from
what the game shows (`ico_remote_go`): Start where a scene, a movie or the opening plays, the
title's screens through the presses of issue 179's test build (`diag179_plan.h`
`ico_d179_journey_press`: the boot's signs, the title menu's cursor read from the game, the
vibration choice, the New Game screen's Start, Back on the Continue path). A press is 3 ticks;
the next waits for the screen to change or 40 ticks (`ICO_REMOTE_PRESS_GAP`).
`title` and `new-game` wait through the boot, before the game's first stage (stage 0, from the
window's opening to the first stage switch about a second later): the boot is not past the title
(the remote takes a command from its opening, so a command sent at the app's start can arrive
there; it waits with its timeout like any other).

**The boy in play** (`control=1`, `ico_remote_control`): past the title's stage, the play
layout in front, no movie, no load, nothing paused (`systemStatus[5]`) and the boy there. A
scene's own layout (an opening shot, a cutscene, the letterboxed camera at a room's start) is not
play.

**The bench and the remote.** While the remote holds the pad, the bench runs nothing at the
title or the pause by itself. Once the remote keeps a frame, the frames the bench had kept by
itself and not run are let go, and it keeps and runs none by itself for the rest of the
process: a run by command times the remote's frames alone (`window_bench_remote_drives`,
`window_bench_keep_now`). A run the bench began by itself before (at the title, with the
opening's frames) is stopped with `bench-stop`; `tools/phone_run.py` does that for its plans.

## The fingers

`adb shell input swipe` reaches Android but not the game: the port takes fingers from a direct
touch screen alone (`input_sdl.c` `touch_finger`, `SDL_TOUCH_DEVICE_DIRECT`), and adb's injected
events come from a virtual device; the phone's touch screen node is closed to adb's shell user.
And `press` and `stick` are pad scripts the game reads after the port's input code, so they
never exercise the touch layout, the look pad, Invert camera X / Y or Mirror. The commands
`finger` and `drag` put the remote's own fingers into the port's touch handling where the
screen's fingers go, past that device test (`ico_input_sdl_remote_finger`: the layout editor
while its page is open, the menus' taps, then the touch mapper, `port/input/touch.h`), so
everything after it (the buttons, the stick, the look pad, the merge with the other controls,
Invert camera X / Y and Mirror in the pad host) runs as for a finger on the glass.

**SPOT**, a place on the game window:

- `X,Y` with a `.` in either: fractions of the window's width and height, 0 to 1 (`0.8,0.6`),
  the coordinates SDL's finger events carry.
- `X,Y` whole numbers: window pixels (`2400,900`), the window's size as the touch layout has it
  (`window_host.c` `touch_layout_update`, `SDL_GetWindowSizeInPixels`); a pixel past the window
  is refused.
- A touch control's name: `up`, `down`, `left`, `right` (the D-pad's keys), `cross`, `circle`,
  `square`, `triangle`, `l1`, `r1`, `l2`, `r2`, `select`, `start`, `l3`, `r3`, `stick`, `look`
  (the look pad). The place is the control's middle on the layout in use (the player's edits,
  the size, the safe area and a fold included): a button's middle, the stick's home, the look
  pad's area's middle, each checked against the mapper's own classification of a finger going
  down there (`ico_remote_touch_role`); when another control covers that middle, the point of
  the control nearest it that the mapper gives to the control. A control that is Off, or L3 and
  R3 while their settings leave them out, is refused, and so is a control another one covers
  whole. `NAME:DX,DY` adds an offset in the control's own radius, -4 to 4: the look pad's and
  the stick's full push (`look:1,0` is the look pad pushed fully right, `stick:0,-1` the stick
  fully up), a button's half width and half height.

The coordinates are the window's as the phone shows it: the game runs in landscape, so `0,0` is
the top left of the landscape picture, whichever way the phone is turned. The touch layout spans
the whole window, not the game's picture, so a letterboxed or pillarboxed picture changes
nothing: a SPOT by name follows the controls wherever the layout put them. The places a command
used are in its result, in window pixels.

**The fingers' ids**: finger 1 to 9 are `finger`'s, `drag` has its own; each carries the high word
`REMO` (`ico_remote_finger_id`), which no screen finger's id has, so the remote's fingers and the
owner's own on the glass work together (both at once is fine: they are separate fingers to the
mapper).

**The pad.** A finger reaches the game through the live pad. A `finger ID down` or a `drag` while
the remote's pad script is loaded (`pad=remote`, after a `press`, `stick` or helper) ends that
script first (`pad=live`; its line `the remote's pad script ended: the pad is the live controls'
for the fingers`); while `hold` keeps buttons it is refused (those buttons would be let go: hold
a button with a finger instead). While the remote's fingers are down, the verbs that load a pad
script (`press`, `hold`, `stick`, `title`, `play`, `skip`, `new-game`, `pause`, `unpause`) are
refused, `idle` waits without one, and `release` lifts every finger of the remote where it is.
`finger` and `drag` are refused (failed) when the touch controls take no touch: Touch controls
Off, or a gamepad connected with them on Auto (the status's `touch=` `acts:0`). The window losing
focus or the layout editor opening or closing lets go of every finger in the mapper, the
remote's too, while the remote still counts its fingers down: `finger ID up` (harmless then) or
`release` puts it right.

**The result** of `finger`, `drag` and a finger-held `idle` names the camera stick of the game's
last read of the pad (`ico_input_camera_given`), and what the touch screen holds:

```
before the lift camera stick 0,128 (pushed 255,128, live, Invert x, Mirror off, read 5129); touch holds look; dragged look (<x>,<y> px) to look:1,0 (<x>,<y> px) over 30 ticks, held 10, lifted at 5130
camera stick 128,128 (pushed 128,128, live, Invert none, Mirror off, read 5140); touch holds r2; finger 1 down at r2 (<x>,<y> px)
```

**The debug camera tools.** While Free Camera or the Camera Editor is open with no second
controller, the first player's pad reads as the second controller's
([GAME_FEATURES.md](GAME_FEATURES.md#gameplay-options), "The debug camera tools' second
controller"), the remote's pad scripts included: `stick r left 30` turns the free camera, `stick l
up 30` moves it, `press down` and `press up` move the editor's cursor, `press triangle` leaves the
editor, `press select` leaves Free Camera. An `idle` or a script ending between them does not
disconnect the second controller. With fingers, the touch stick and the look pad are floating: a
finger put down and held still pushes nothing, so use `drag` (`drag stick stick:0,-1 30 60`
moves the camera forward, `drag look look:-1,0 30 60` turns it) or `finger ID move` after
`finger ID down`. The `camera stick` in a result is the first controller's, which the game is
given centred while a tool has the pad.

`camera stick X,Y` are the right stick's bytes the game's camera turns by (Invert camera X / Y
and Mirror applied), `pushed X,Y` the same stick before both (0 left or up, 255 right or down,
128 the centre), then its source (`live`, `script` or `no frame`), the axes Invert turned and
Mirror. Pushed right fully, the stick given is 255 with neither, 0 with Invert camera left/right
or Mirror alone, 255 with both; Invert camera up/down turns y alone. A test asserts the
direction from these words, without judging pictures. The same numbers are in the status
(`cam_stick`, below), rewritten at least once a second.

## The status

`remote/status.txt` is rewritten whole at each change of state and at least once a second
(`ICO_REMOTE_EVERY_MS`): written to `status.txt.tmp` and renamed over it, so a reader sees the
last file or the new one, never part of one (`ico_remote_write_atomic`; the folder is not synced,
so a power cut may leave the older status). While the bench holds the pump, its poll between
replays keeps the status written. One `key=value` a line, in this order, the last `end=1`
(`ico_remote_status_text`):

| key | value |
| --- | --- |
| `seq` | one more at each write; a reader that sees it stand still for long knows the window's loop is held |
| `version`, `commit` | the build's label and commit (`ico_version.h`, `ico_build_commit.h`) |
| `run` | this start's id: its local time and process id |
| `uptime` | seconds since the process started (the heartbeat's clock) |
| `stage` | `opening`, `title`, `menu` (another screen of the title), `play`, `scene`, `pause`, `movie`, `loading`, `other` |
| `stage_no`, `screen` | the game's `stage_no` and `current_layout_id` (the log's `menu screen` numbers) |
| `control` | the boy is in play (above) |
| `first_room` | `stage_no` is the first room's (the European disc's stage 3, through the disc's own number) |
| `pause_menu` | the pause menu is up (the pause menu's layout; the heartbeat's `pause` is another flag, set nearly always) |
| `scene` | a scene's layout or a movie |
| `movie` | a movie plays |
| `main_tick`, `vsync` | the Main ticks and the vsyncs counted |
| `pictures` | the replays' records the window took |
| `fps`, `gpu_ms` | the pictures presented in the last second and their mean GPU time (`none` without one) |
| `thermal`, `headroom` | Android's thermal status 0 to 6 and its headroom as the app reads them (`window_thermal.h`; -1 and `none` when not read) |
| `battery_c` | the battery's temperature from `/sys/class/power_supply/battery/temp`, or `none (why)` where the system does not let the app read it |
| `path.<name>` | each rc path's start-up state (below) |
| `bench` | `idle`, `running`, `ended` (a run ended this process) or `off` |
| `bench_phase`, `bench_frame`, `bench_frames`, `bench_percent`, `bench_round`, `bench_rounds`, `bench_text` | while it runs: timing (`frame F of N`, the percent of its blocks), checking the pictures (`round R of M`) or getting ready, and the screen's own words (`ico_remote_bench_words`) |
| `bench_kept`, `bench_held`, `bench_runs` | frames kept this process, of them held for the next run (the cap left them), runs ended |
| `bench_list` | every frame kept this process, in the order kept (a run reorders the frames it takes): `<kind>@<stage>#<frame>:<held\|run>` joined by `,`, as `play3@3#5130:run,boat@42#13994:held` |
| `bench_ended` | the last run's stop words and why |
| `pad` | `remote` while a press script is loaded, `live` (a `finger ... down` or `drag` ends a loaded script: [The fingers](#the-fingers)) |
| `touch` | `none` before a touch screen is known; else `fingers:F remote:R shown:S acts:A editor:E holds:H`: the touch mapper's fingers down and the remote's of them, the touch controls drawn (an opacity above 0), taking touches (not Off, no gamepad with Auto), the layout editor open (the fingers are its), and what the fingers hold (`stick`, `look` and the buttons joined by `+`, `none`) |
| `cam_stick`, `cam_stick_pushed` | port 0's camera stick the game's last read of the pad was given (`X,Y` bytes, Invert camera X / Y and Mirror applied) and the same before both, as it was pushed |
| `cam_stick_from`, `cam_stick_turn`, `cam_stick_mirror`, `cam_stick_reads` | that frame's source (`live`, `script` (written bytes, neither applied) or `none`: no read yet, or no pad in the port), the axes Invert turned (`none`, `x`, `y`, `x+y`), Mirror (1 on), and the game's reads of the pad so far |
| `cmd_seen` | the highest command id taken |
| `cmd_queued`, `cmd_running`, `cmd_running_verb` | waiting, running |
| `cmd_last`, `cmd_last_verb`, `cmd_last_state`, `cmd_last_result` | the last command that ended: `done`, `refused` or `failed`, with the words |
| `load`, `load_tick` | the last state load: `exact slot N` or `checkpoint slot N (a state of V)`, and the Main tick it ended at |
| `ready` | nothing queued or running and no bench run: a command is taken at once |
| `held_mode` | the held frames asked for: `off`, `worst`, `at` or `worst+at` |
| `held_frames`, `held_mb` | the frames held in memory now (not yet written by `held-save`) and their MB |
| `held_worst` | each stage's worst so far: `<stage>@<tick>#<frame>:<ms>/<own>` joined by `,`, `ms` the score that kept it, `own` the copied frame's own GPU time (`-` until its record came), `:saved` once written, as `40@11716#11716:57.40/58.10:saved` |
| `held_at` | each moment: `<stage>@<tick>:pending`, `:missed` (its stage went past the tick and the late bound), `:refused` (no frame could be kept), or `<stage>@<tick>#<frame>:held` / `:saved` |
| `trial` | Android's renderer switch by a restart ([PLATFORM.md](PLATFORM.md#opengl-es-on-android)). `none`; on the trial start, `waiting-title` (the title's menu not up yet), `loading` (the moment loads), `opening` (the Graphics page awaited); then the page's countdown, `waiting-button` (it waits for the first button or tap) or `counting`. `graphics-api keep` and `revert` sent before the countdown exists are held until it does; `phone_run.py run es-switch` waits for `waiting-button` or `counting` before it sends one |

**The rc paths** (`rd_rc_paths.c` `rd_rc_path`, and the window's two): `remote` and `bench` (on
or off), then the renderer's paths behind a self-test, each `on`, `off (...)`, `failed: <its
self-test's words>`, `not applicable: <words>` or `not run yet`: `fog-fill`, `fog-early`,
`mblur-pass`, `mblur-local`, `soft-fold`, `aura-move`, `aa0-pairs`, `turn-all`, and
`native-draw` (`on`, `counting only`, `off`). Each is read from the path's own state
(`rd__*_on`, `rd__*_test_state`); the self-tests run at the renderer's start, so the first
statuses may say `not run yet`.

**The system log.** Each change of state also goes to the system log under the tag `IcoRemote`,
one line of the status's state fields (`ico_remote_status_line`):

```
seq=41 stage=play stage_no=3 screen=56 control=1 first_room=1 pause_menu=0 scene=0 movie=0 main_tick=5120 fps=11.8 bench=idle bench_frame=0/0 bench_runs=0 bench_held=0 cmd_seen=7 cmd_last=7 cmd_last_state=done load_tick=4980 ready=1
```

and a manifest's line, `manifest bench_run=1 rows=41 frames_timed=1 files=3`. A host can block on
one with logcat itself instead of reading a file in a loop:

```
adb logcat -T 1 -s IcoRemote -m 1 -e 'bench_runs=1 .*ready=1'
```

## The manifest

When a bench run ends, `remote/manifest.txt` is written the same way (`ico_remote_manifest_text`):
`run`, `bench_run` (its number this process), `where` (`at the title`, `at the pause`, `by a
command`), `ended`, `frames`, `frames_timed`, `rows` (the CSV's rows of this run, the
header written before each frame's rows left out), `variants`, `variants_timed`, `pictures_compared`, `pictures_differing`, `seconds`,
`held` (frames held for the next run: pause again to time them), `list` (the kept frames, as the
status's `bench_list`), `files` and one `file=` line for each file to pull, a path under the files folder:
`logs/ico-pc.log`, the run's `logs/bench-<time>.csv` and its first differences'
`logs/bench-pictures-<time>-<n>.zip`. Then `end=1`.

## Held frames

The bench can only time frames it holds. Its own picks keep one frame a scene at a fixed rule,
which is not where the slow seconds of a play-through are (a run's `scenes.csv` shows them: `tools/phone_report.py under`).
The held frames keep exactly those moments, release candidates alone (`bench_held.h` has the
rules, `window_held.h` the window's side):

- **Moments** (`held-at STAGE:TICK,...`): the newest frame the renderer holds is kept at the first
  pump in that stage at that Main tick or up to `ICO_HELD_AT_LATE` (90) ticks later; a stage seen
  only past that is `missed` (said once in the log). The moments are best left in the folder
  before the start (`tools/phone_run.py` does), so the commands are taken before the opening's
  first picture and nothing is sent during the play-through.
- **The worst mode** (`held-worst`): for each stage, the picture with the largest GPU time seen
  so far there is kept, and replaced when a worse one comes. A picture's score is the median GPU
  time of it and the two pictures before it in a row (`ICO_HELD_RUN`), so one picture's hitch or
  upload cannot take the stage's place; a picture of the pause, of a movie or around a bench run
  ends the row and does not count; the first 30 pictures of a stage (its load and fade) do not
  count; a stage's frame is replaced only by a score more than 0.5 ms or 2 % above it
  (`ICO_HELD_MARGIN_MS`, `ICO_HELD_MARGIN_PCT`) and at least 30 pictures after its last copy
  (`ICO_HELD_GAP`).
- **Which frame.** A replay's GPU time reaches the window in its record, after its frame closed;
  the renderer's ring holds the last two closed frames, and on the Pixel 4 XL a record comes
  several frames after its frame (the bench's own picks follow the same way). The copy takes the
  measured frame where the ring still holds it, else the newest frame it holds, and the log line
  says which and how many frames after the measured one. The copied frame's own GPU time is
  added when its own record comes (`own` in the status and `own_ms` in `held.tsv`).
- **What keeping costs.** The copy is the bench's own keep: `rd_dump_retained_frame_mem`, one copy
  of the frame's dump bytes on the game thread, made by the pump after the record that asks for
  it carries its GPU time, so the measured picture is over on the GPU before the copy begins. Its
  milliseconds and bytes are in its log line (a frame of the play-through is about 5 to 16 MB;
  the time is not measured here). The records of the frames up to `ICO_HELD_GUARD` (4) after the
  newest closed at the copy, the pictures the copy may have delayed, are not counted. Nothing is
  written while the game plays: the frames stay in memory until `held-save`.
- **The memory.** At most `ICO_HELD_SLOTS` (16) frames: one a stage for the worst mode (at most
  `ICO_HELD_WORST_STAGES`, 10 stages) and one a moment; at most `ICO_HELD_BYTES` (160 MB) held
  at once and 64 MB a frame. A frame that does not fit is not kept and the log says why; a
  replaced frame's bytes are given back first; `held-save` frees each frame it writes.
- **The files.** `held-save` writes each held frame to `remote/frames/` through a temporary name
  and a rename, and rewrites `remote/frames/held.tsv`, one line a frame written this process:
  `name`, `source` (`worst` or `at`), `kind` (the bench kind it is labelled with for
  `bench-file`: the stage's scene kind, `play3` for the first room in play, `lamps` for the
  title's stage, `boat` for any other; a label for the CSV, the rows offered come from the
  frame's own commands), `stage`, `tick` (the Main tick at the copy), `frame` (the dump's own
  number), `gpu_ms` (the score), `picture_ms` (the measured record's own), `own_ms`,
  `record_frame`, `bytes`, `copy_ms`, `at_tick` (a moment's asked tick).
- **The bench's limits** are not touched: a held frame is not one of the bench's kept frames (its
  13 a process, `ICO_BENCH_FRAMES`, its 192 MB, its 160 rows a frame, `ICO_BENCH_VARIANTS`, and
  its 300 s cap stay its own). The frames are timed later by `frames-bench`, one `bench-file` a
  frame, a fresh start where the bench's bound of frames a process is reached.

## What skips game content

These are for putting every build on one frame, so two builds can be compared. They do not
measure how the game plays, because the scenes the players report slow are skipped or never
drawn:

| what | what it leaves out |
| --- | --- |
| `skip`, `play` | every scene and movie of the new game (Start pressed through them) |
| `skip-opening`, `--skip-opening` | the boot's opening scene before the title |
| `first-room-bench` | everything before the first room: it loads a save state there |
| `frame-file-bench`, `frames-bench` | the game itself: they time frame files |
| `new-game-through --skip-opening-scenes` | the opening's lamp scenes before the title (Start through them) and the bench's run at the title |

`new-game-through` without it sends nothing from the start until the bench's run at the title
has ended, then only the title's own menu presses to New Game (Start through the attract movie
when the idle title gave way to it, back to the title), and nothing after New Game until the boy
is in play.

## The deterministic start

Every build should be benched on the same picture. There are three ways, from the most exact:

1. **A frame file.** `bench-file KIND NAME` times the bytes of a frame dump pushed to the phone:
   the same commands for every build, whatever the game does. The renderer under test draws them
   as it draws a kept frame (the bench writes kept frames to a file and replays it). A build
   reads a dump of version 3 to its own whose command record has its size (`rd_dump.c`), so the
   bytes are the same input on each build that reads them; one that cannot read them says so in
   its bench lines. What it does not time: the game's own work on the frame (the CPU's part, the
   uploads of a live frame). `tools/phone_run.py run frame-file-bench`.
2. **A save state, then a fixed number of ticks.** `state-load` puts the game's whole memory back,
   the Main tick with it ([SAVES.md](SAVES.md)); then `idle N`, `stick l up M` and `bench-keep`
   take the newest frame at a fixed tick after the load (the status's `main_tick` against
   `load_tick`). On the build that made the state the load is exact, and the game is a function
   of its inputs and the vsync count ([REPLAY_CAPSULE.md](REPLAY_CAPSULE.md#what-a-replay-reproduces)),
   so the same ticks give the same game. Not proven exact: what the game took from the wall clock
   or the sound device's clock (a stream's timing, a disc read against the vsyncs), and which
   frame is the newest at the pump after the tick (the render thread's timing). A state of another
   build loads exactly only where its translation holds; else the load continues from the state's
   checkpoint, the room's start from the game's own load, which is not the same start: the status
   says `load=checkpoint ...` and `tools/phone_run.py` refuses to bench it unless asked
   (`--allow-checkpoint`). States are not promised to resume exactly across versions before 1.0
   ([SAVES.md](SAVES.md#loading-a-state-from-its-checkpoint)).
3. **A new game, then presses.** `play` reaches the first moment of control by the game's own
   screens: the same route every time, but its timing follows the disc reads and the frame
   rate, so the frame at a tick differs from run to run. It is for making the state of way 2.

The replay capsule's inputs ([REPLAY_CAPSULE.md](REPLAY_CAPSULE.md)) need an anchor state, and a
phone keeps none, so they are not a start on the phone.

## Keys from adb and keyboards

Keys sent with `adb shell input keyevent` reached SDL (the bench counted them as a key) but never
the game. The window samples the keyboard once a pump, after every event the pump took; a key
whose press and release came in one pump was never seen down, and adb's key events come within a
few milliseconds of each other, while a pump on a phone drawing 11 to 15 pictures a second is 70
to 90 ms. A quick tap on a real keyboard was lost the same way. `port/input/key_hold.c` keeps such
a key down until the game's next read of the pad after its press ([INPUT.md](INPUT.md#devices)),
in every build: it is a keyboard fix, not a release candidate's tool. The commands above do not
use keys; `phone_run.py run release-check` drives a release build, which has no remote, with
them ([The host's tool](#the-hosts-tool)).

## The host's tool

`tools/phone_run.py` (Python's standard library alone; run with `python3 -I`):

```
python3 -I tools/phone_run.py --device HOST:PORT status
python3 -I tools/phone_run.py --device HOST:PORT thermal [--json]
python3 -I tools/phone_run.py --device HOST:PORT cmd press cross 3
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run new-game-through --label LABEL --walk 60 --pauses 4 --paused-blocks 3 [--cool-headroom 0.60 --cool-timeout 1200 | --no-cool]
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run first-room-bench --label LABEL --slot 4 --settle 30 --walk 60 --kind play3
python3 -I tools/phone_run.py --device HOST:PORT run frame-file-bench --label LABEL --frame first-room.rddump --kind room3
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run frames-capture --label LABEL
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run worst-capture --label LABEL [--at-from RUN --at-worst 2 --at-gap 90]
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run frames-bench --label LABEL --frames DIR --rows effects
python3 -I tools/phone_run.py --device HOST:PORT pull --label LABEL
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs set effect_motion_blur=false effect_softening=false --label LABEL
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs set preset=enhanced framerate=uncapped vsync=on --label LABEL
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs restore --label LABEL
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run sequence --label LABEL --frames DIR --step frames-bench --step frames-bench:floor --step new-game-through
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run release-check --label LABEL --apk FILE --watch-seconds 600
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run touch-look --label LABEL --drag-ticks 15 --drag-hold 10
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs run new-game-through --label LABEL --env ICO_VK_PREROTATE=0
python3 -I tools/phone_run.py --device HOST:PORT --out phone-runs surfaceflinger --label LABEL
```

**Switches for a start (`--env`).** `run`'s `--env NAME=VALUE` (again for each) gives every start
of the run a renderer or graphics backend switch: NAME is `ICO_VK_`, `ICO_RD_` or `ICO_RHI_` and
capitals, digits or `_`, VALUE one word of letters, digits and `_.,:+-` (anything else refused
before adb is called). Before each start the tool writes the lines to `<files>/remote/env.txt`
(through a temporary name), or removes the file when the run has none, so a file a crashed start
left never reaches the next run. The game reads it at the window's opening, before the renderer
and its graphics device are made (`window_remote.c` `window_remote_env_early`, the rule in
`remote_cmd.c` `ico_remote_env_line`), removes it, and puts each line it takes into its
environment for that start alone, over what the start had (a `[dev]` key's value too); a line
each in the log. The run's `run-manifest.txt` records them (`env`). It is a release candidate's
alone (the file is not read by a release build). The platform switches the phone prices this way
are listed in [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#platform-switches-for-one-start).

**The Graphics API asserted (`--expect-api`).** `run`'s `--expect-api vulkan|opengles` names the
API the run must measure on. After each start (`launch`), and in a plan with no start of its own
(`frame-file-bench` without `--restart`, `frames-bench --no-restart`) before its first
`bench-keep`, `bench-file` or `bench-run`, the tool greps the app's log for the start's line
`window: Graphics API NAME (...)` (`window_host.c`: the API chosen, or `(automatic, after ...)`
for a fallback; the last such line counts; `... applied from the menu` is not a start line). On
another API, or with no such line after `API_WAIT_TICKS` reads a tick apart (30), the run fails
there (`FAILED (api): the start's Graphics API is opengles, not vulkan (--expect-api): nothing
measured`) and the failure's stop follows. With or without it, `run-manifest.txt` records the API
read (`api=`, `not named` without the line) and the one asked (`api_expected=`); `rate` prints them
in its header. `release-check` starts a release build its own way and is not checked. The
`new-game-through` plan waits only on the status's fields (`stage`, `bench`, `bench_runs`,
`bench_list`, `control`, `first_room`, `uptime`) and the bench's `manifest.txt`, which the game
writes on both APIs, so it runs on OpenGL ES unchanged (the tool's test runs it on a log that
names `opengles`). A video setting is not a switch of the run: `set vsync=false --label L` (or
`framerate=...`) before it and `restore --label L` after it change `config.toml` (`SET_KEYS`).

**The compositor's view (`surfaceflinger`).** `surfaceflinger --label LABEL` (no restart: the game
as it is) keeps `adb shell dumpsys SurfaceFlinger` in `<out>/<label>/surfaceflinger.txt` and
prints how the hardware composer took each layer: the game's layers (the `SurfaceView[...]` of
the app's package) with their composition type, and every layer the compositor drew with the GPU
(`CLIENT`); `DEVICE` is a display overlay plane, no GPU work of the compositor's. new-game-through
takes the same capture once in play, after the play seconds and before the pause (a step line
`SurfaceFlinger in play: the game's layers: ... DEVICE; layers drawn by the compositor's GPU
(CLIENT): none; 6 layers in all (surfaceflinger.txt)`). The table read is Android 12's form (each
layer's name on its own line, its row with `| Comp Type |` on the next); a dump of another form
says `no hardware composer layer table read`, and the whole text is kept either way.

`cmd` takes the remote's verbs alone (`REMOTE_VERBS`, the game's own list in `remote_cmd.c`; the
`phone_run` test compares the two) and refuses another before adb is called. Touch by command,
the game in play with the touch controls taking touches (`touch=... acts:1`):

```
# tap R2 (down, then up: each done two Main ticks after it, so R2 is held for about two ticks)
python3 -I tools/phone_run.py --device HOST:PORT cmd finger 1 down r2
python3 -I tools/phone_run.py --device HOST:PORT cmd finger 1 up
# hold R2 while dragging the look pad right: the drag's result names the camera stick
python3 -I tools/phone_run.py --device HOST:PORT cmd finger 1 down r2
python3 -I tools/phone_run.py --device HOST:PORT cmd drag look look:1,0 30 10
python3 -I tools/phone_run.py --device HOST:PORT cmd finger 1 up
# read the stick with a finger held on the look pad (the status, rewritten each second)
python3 -I tools/phone_run.py --device HOST:PORT cmd finger 2 down look
python3 -I tools/phone_run.py --device HOST:PORT cmd finger 2 move look:0,1
python3 -I tools/phone_run.py --device HOST:PORT cmd idle 30
python3 -I tools/phone_run.py --device HOST:PORT status | grep '^cam_stick\|^touch'
python3 -I tools/phone_run.py --device HOST:PORT cmd release
```

- **The connection.** The fixed address first (`--device`, else `$ICO_PHONE`); when it does not
  answer, the phone's wireless debugging services by mDNS (`adb mdns services`) on the same
  address, whose port changes when wireless debugging is turned off and on. A dropped connection
  is tried again at each health check.
- **The waits.** A wait reads `status.txt` and blocks on the `IcoRemote` lines (`adb logcat -s
  IcoRemote:I`) with a timeout; a command's wait ends on its `cmd_last`. While the status says
  `bench=running` a command's timeout does not count down: the run holds the game's pump and the
  command waits behind it (a title run the game began by itself lasts up to the bench's cap,
  300 s on a phone). `bench-run`'s own wait counts down throughout.
- **The phone's health**, checked during every wait: the status's `seq` standing still for 20 s
  (`--hung-after`: the window's loop is held) once the game's Main tick has begun (before it the
  app may be preparing its graphics, minutes on a phone's first start, without turning that
  loop; the opening's own stage loads do not hold it: the window writes the status each second
  of its pump whatever the game is loading, and the bench's poll writes it while a run holds the
  pump; a status standing still while the app's process is gone, or while the app's log already
  ends its run with `ico_pc: the run ended: ...` (the system's crash dump can hold the process a
  while), is `FAILED (crashed)`, not held), and every 5 s the connection, the app's process
  (`pidof`: gone means a crash or a close), the activity in front (`dumpsys activity`) and the
  battery's temperature (`dumpsys battery`). Above `--max-temp` (42.0 C by default) the bench is
  stopped with `bench-stop` and the run ends. Each failure names its kind.
- **A fresh start** (every plan that restarts the app): the stale command files removed, the
  start's own commands written, the app stopped (`am force-stop`), then `pidof` read once a tick
  until it names none of the processes it named before the stop (at most 30 s; a process still
  there refuses the start, `FAILED (failed): the app's process N still there 30 s after its
  stop: no new start beside it`), then `am start`. The line says how long each step took: `the
  app stopped (process 4610 gone 0.1 s after it); started 0.4 s after the stop`. Two starts that
  began about a second after a stop each met a GPU fault in their first seconds (one of them a
  device loss), so no start is made beside a process still closing; the game's own line at the
  start says how long before it the previous process ended
  ([CRASH_LOGS.md](CRASH_LOGS.md#the-gpu-drivers-fault-lines)).
- **The battery guard**, every plan: the level and status (`dumpsys battery`) read before the
  start, at every health check and between benches. Under `--min-battery` (30 %) nothing is
  started, installed or sent (`FAILED (battery-start)`). Under `--stop-battery` (15 %), or when
  the phone is not charging (status other than 2 or 5) and the level has fallen under
  `--falling-under` (25 %), the run stops gently: a bench run stopped, the game paused where it is
  in play, the latest bench run's files pulled into `<label>/at-battery/`, the game quit (stopped
  if it does not close), and the line says `FAILED (battery): ...; battery stop: ...`. The game's
  load on a phone can drain the battery faster than its charger fills it.
- **The plans.** `new-game-through` (how the game plays): restart the app (data kept), then no
  command at all until the status says `stage=title` (the opening plays to the title by
  itself), until the bench's run at the title begins (at most `--title-bench-wait`, 60 s; none
  begins when no frame of the opening was kept, said in the summary) and until it has ended by
  itself; its files pulled into `<out>/<label>/title/1/` and each of its frames' baseline (the
  CSV's first row of the frame: the picture and GPU ms) named in the summary. A run that reached
  the bench's cap leaves frames held (the manifest's `held`), and the game begins another run at
  the title by itself for them: while any is held, still nothing is sent, the next run is waited
  for (its start at most `--title-bench-wait`, its end at most `--bench-timeout`) and pulled into
  `title/2/`, `title/3/`, ..., its new frames' baselines named, at most `--title-benches` runs
  (default 1). The default keeps the title's time-out out of reach: on its menu with nothing
  pressed the title gives way to the attract movie after 300 Main ticks (the game's 30 a second:
  `(60 - systemStatus[0] * 10) / systemStatus[1] * 10` in `ico2/script/src/op.c` `tick()`), and
  a bench run holds the game, so the count runs only between runs and during the files' pull; a
  phone run with two title runs reached it (the title at Main tick 2685, the movie at 2979). A
  last run that leaves nothing held has its files pulled after New Game is sent. At the bound with
  frames still held the summary says so and the plan goes on (the game may begin one more run
  before it takes New Game; the command's wait does not count it). With
  `--skip-opening-scenes`: `title` and the title run stopped instead. Then `new-game`, then no
  command at all until the status says `control=1` and `first_room=1` and keeps saying it for
  `--control-settle` Main ticks (30; on a phone a scene's change was seen to show the
  play layout, and `control=1`, for three or four ticks, the first room's among them, before
  its letterboxed shot) (every scene plays in full), the status written once a second from the start's first one to
  `<out>/<label>/scenes.csv` (`uptime`, `stage_no`, `stage`, `screen`, `control`, `first_room`,
  `fps`, `gpu_ms`, `main_tick`, `thermal`, `battery_c`); then `stick l up` for `--walk` ticks,
  a wait (nothing sent, at most `--keep-timeout`, 120 s) until `bench_list` holds the first
  room's play frame (`play3`, kept by the bench after 60 pictures of play), `--play-seconds`
  (25) of play with nothing sent and the status recorded (the log's 10 s blocks of play in the
  first room; the summary names it `stage 3 play` apart from the room's shot), the paused hold
  (`pause`, then nothing sent for `--paused-blocks` whole 10 s blocks of the log, 3 by default:
  (N + 1) x 10 s of the status's uptime, the block the menu opened in being part play; then
  `unpause`; 0 skips it): the status recorded meanwhile reads `stage=pause`, so `scenes.csv`'s
  rows say `pause` and the summary names the range `stage 3 pause` apart from `stage 3 play`
  and the room's shot, and the log's blocks are `stage 3 pause` (`phone_report.py rate` names
  them `paused`); the summary's step says how many status reads were paused, and `NOT PAUSED`
  when none was; then `pause`, `bench-run` (the bench's own order: the first room in play first, then the effects'
  frame, then the scenes' frames as kept: the boat, the halls) and a pull; while the manifest's
  `held` is above 0, `unpause`, `pause`, `bench-run` and a pull again, at most `--pauses` runs
  (default 4). Its summary names each stage's range of pictures a second and GPU ms:
  `stage 41 10.2-14.8 fps GPU 52.1-70.3 ms, stage 42 ...`. The plans below skip game content
  ([What skips game content](#what-skips-game-content)).
  `touch-look` (no restart: the game as it is, best in play so the camera turns): refused
  unless the status's `touch=` says `acts:1`; then `drag look look:1,0`, `look:-1,0`,
  `look:0,1` and `look:0,-1` (over `--drag-ticks`, 15, held `--drag-hold`, 10), each result's
  camera stick read: pushed the drag's way (past 191 or under 64 on its axis, the other within
  one of 128), the stick given that turned by Invert camera X and Mirror on x (each once) and
  Invert camera Y on y (within one), from the live pad; the four rows in
  `<out>/<label>/touch-look.txt` and the summary `each stick as expected`, else `FAILED` naming
  the ways.
  `first-room-bench`: restart the app (data kept), `title`, stop a bench run the
  app began by itself, `state-load`, `idle`, `stick`, `bench-keep`, `bench-run`, pull.
  `frame-file-bench`: push the frame, (`--restart` first), `bench-file`, `bench-run`, pull.
  `frames-bench --frames DIR [--rows ROWS]`: every frame of DIR (its `manifest.tsv` in order,
  else each `*.rddump`, the kind from the name's head, else `--kind`, default `room3`; a manifest
  SHA-256 that is not the file's refused before anything is sent) pushed once into the remote
  folder (passed over where `sha256sum` on the phone gives the same SHA-256; each push checked
  the same way); a fresh start with the opening skipped (`--no-restart` leaves the app as it is),
  `title`, a title bench stopped; then for each frame the battery read (above `--max-temp` the run
  ends; with `--cool-to C` it waits, nothing sent, until the battery is under C, at most
  `--cool-timeout` s), `bench-file`, `bench-run` with the rows, a pull, the frame's rows cut from
  the process's one CSV into `<label>/frames/<name>.csv`, and a line in `<label>/frames.txt`
  (name, kind, number, SHA-256, bytes, rows, baseline, how the run ended, the battery, and the
  bench's `holds` words for it); a new start where the bench's bound of frames a process is
  reached. `tools/phone_report.py compare` matches two such runs frame by frame.
  **The thermal gate** (`new-game-through`, `frames-bench`, and those steps of a `sequence`,
  each before its own start): numbers made at different thermal states are not comparable (one
  scene's GPU time a picture moved by a third between two play-throughs of nearly one build, one
  started cool and one started at Android's thermal status 2), so the phone is let cool first.
  Android's thermal status (0 none, 1 light, 2 moderate, 3 severe ...) and its thermal headroom
  (1.0 the throttling point) are read: from the running app's status (`thermal=`, `headroom=`:
  the game's own reads of Android's figures) while its process is there, else (and for a figure
  it lacks) from `adb shell dumpsys thermalservice`, which needs no root: its `Thermal Status:`
  line, and the headroom made as Android makes it for `PowerManager.getThermalHeadroom`, from the
  dump's current temperatures of the SKIN sensors (type 3) against each one's SEVERE hot
  threshold (the fourth of its static thresholds): (T - severe + 30) / 30, the largest of them.
  Unless the status is 0 and the headroom at most `--cool-headroom` (0.60), the app is closed (the
  game's `quit` where the remote answers, else a force stop), no key is sent (the screen is left
  as the phone keeps it: a power key could bring up the lock screen in front of the next start),
  and the figures are read again every 30 s until they pass, at most `--cool-timeout` s (1200,
  which also bounds `--cool-to`'s wait). A phone that does not cool in that time gets a clear
  line (`GAVE UP after ... s`) and the run starts all the same, marked started warm. With
  neither figure readable the gate says so and does not wait; `--no-cool` skips the wait (the
  figures are still read). A `frames-bench` whose app the gate closed starts fresh even with
  `--no-restart`. `<label>/run-manifest.txt` (key=value lines, `end=1` last) records the gate's
  words (`cool_gate`), how long it waited, `started_warm` (0 or 1), and the figures at its first
  read (`thermal_first`), at the start (`thermal_start`) and at the run's end (`thermal_end`, the
  app's status then); the summary line names the gate's words and the figures at the end.
  `thermal` prints the figures alone and the default gate's decision; it only reads.
  `frames-capture`: as `new-game-through` (nothing skipped: the opening to the title, the new
  game's scenes, play in the first room), with `bench-save` sent first and the title bench
  stopped once begun (its frames written at their keep); `frame-save` at the horsemen
  (`horsemen-41`, stage 41, `--capture-after` s in, default 10), the first room's letterboxed shot
  (`room3-shot`, 3 s into it) and the pause (`pause`); the frames pulled into
  `<label>/frames/` with `manifest.tsv` (name, kind, stage, number, effects, bytes, SHA-256,
  build, commit, settings from `config.toml`'s `[video]`, source) and `config.toml`. A build
  without `bench-save` (the command refused): `snap` (the picture for a bug report, its frame 3 s
  after the command, at least 5 s apart) at each frame the bench keeps and at each moment, each
  zip's own frame and presented picture taken from `dumps/`; their manifest says
  `not checked`.
  `worst-capture`: as `new-game-through` (nothing skipped), with `held-worst` (and the
  `held-at` moments of `--at-from`) left in the folder before the start, so each stage's
  slowest picture is kept from the opening's first picture on; the title bench stopped once
  begun; then `new-game`, nothing sent until the boy is in play in the first room, `--walk`,
  `--play-seconds` of play, `pause`, `held-save`, and the frames and `held.tsv` pulled into
  `<label>/frames/` with `manifest.tsv` (frames-bench's columns, then `tick` and `gpu_ms`),
  `config.toml`, `scenes.csv` and the log. A build without held frames refuses `held-worst`
  and the plan ends at once. A failure after the start writes what is held (`held-save`) and pulls it into
  `<label>/at-failure/frames/` before the usual failure's steps.
  `--at-from RUN` (`worst-capture`, `frames-capture`): the moments of a previous run's
  `scenes.csv` (the file, its folder or its label under `--out`): each stage's `--at-worst` (2)
  seconds with the largest GPU ms (of the seconds whose Main tick moved) at least `--at-gap`
  (90) Main ticks apart, each at the middle of its second (the row's tick less half the ticks
  since the row before: a row's figures are the second before it), at most 16 in all, sent as
  `held-at` commands of 8 moments left before the start. A second's tick is the same moment
  in another run only where the game's own time ran the same; the summary names each frame's
  tick for the check.
  `new-game`: restart and `play`. `--apk` installs first (`adb install -r`), `--skip-opening`
  leaves a `skip-opening` command for the start, `--rows ROWS` gives every `bench-run` of the
  plan its ROWS (a run aimed at one piece times only its rows on every kept frame).
- **The settings for a measurement** (`set`, `restore`): `set KEY=VALUE ...` changes `[video]`
  keys of the app's `config.toml` (motion blur and screen softening off for a measurement at
  "both off", say). The app is stopped first (the file is read at its start and written by its
  menus) and its process waited for; the file is pulled into `<out>/<label>/config-<UTC
  time>.toml` (`--label`, default `settings`) before any change; each key's own line is
  rewritten (its indentation kept; a key the section lacks is added after the section's last
  line); the result is checked to differ from the copy in those lines alone, pushed through a
  temporary name in the app's folder, moved over `config.toml` and read back (bytes that differ
  fail the call). Only the keys a measurement is made at, from the file `port/config/config.c`
  writes, are taken, each with its own values: `preset` (`original`, `enhanced`, `custom`),
  `framerate` (the Frame rate row: `original`, `uncapped` or a whole number 30 to 1000, the
  values `port/game/video_options.c` reads; written quoted, as the game writes it), `vsync`,
  `show_fps`, `downsample` (`off`, `box`), `upscaling` (`off`, `fsr1`, `fsr3`),
  `upscaling_sharpness` (0 to 100), `upscaling_quality`, `effect_glow`, `effect_glow_mode`
  (`original`, `smooth`), `effect_depth_of_field`, `effect_softening`, `effect_motion_blur`,
  `effect_motion_blur_mode`, `effect_motion_blur_strength` (10 to 100 in tens), `effect_fog` and
  `effect_cinematic_bars` (`vsync` and these true or false, on or off). Any other key, a value outside its list,
  or a key of another section is refused before the phone is touched. `restore` puts the oldest
  copy saved under the label back (`--from FILE`: that file), the file it replaces saved first
  as `config-<time>-before-restore.toml`. Nothing outside the app's folder is written, no save
  is touched and the app's data is never cleared. `new-game-through`, `frames-bench` and every
  `sequence` step pull `config.toml` into the run's folder, so `phone_report.py` says what each
  run was made at.
- **A sequence** (`run sequence --step PLAN[:ROWS] ...`): the steps in order, each its own fresh
  start (the plan's own launch and settle), its own label `<label>-<n>-<ROWS or PLAN>` and its own
  rows; `--frames DIR` and every other option shared. Between steps the battery is read (above
  `--max-temp` the sequence ends; `--cool-to C` waits, nothing sent). The first failure, a GPU
  fault at a step's start included, ends the sequence with that plan's own stop. After each step
  its `config.toml` is pulled and its folder read by `phone_report.py` (the settings and the
  frame rate of a play-through, the frames timed of a `frames-bench`); `<out>/<label>-sequence.txt`
  indexes the steps, and the one summary line names each step, its folder and its numbers.
- **A release build** (`run release-check --apk FILE`): a release has no remote and no bench, by
  design ([The release build holds none of it](#the-release-build-holds-none-of-it)), so it is
  driven with keys and read from its log. An APK whose name holds `-rc<N>` is refused before
  the install, and so is a run whose log names a release candidate's version. The app is stopped
  and its process waited for; a remote command file (`cmd-1.txt`, `ping`) and a bench command
  file (`cmd-2.txt`, `bench-run`) are left in the remote folder, the time and size of
  `status.txt` and `manifest.txt` and the bench's files in `logs/` noted; the settle; `am start`.
  The log is read on the phone once a tick (`grep` of the milestone lines `stage_no A -> B` and
  `menu screen A -> B`, the New Game screen's `newgame:` lines, the disc's boot file from the
  start's `ico_pc: playing` line, else the game journal's `disc_tables` line): the disc's boot
  file picks its region table (`port/core/region_<disc>.c`: the title's stage,
  the title menus', the vibration choice's and the scenes' screens, confirm and back). Keys go in
  with `adb shell input keyevent`: SDL's Android glue hands a key from a device that is not a
  controller to the keyboard, and the game's default keyboard bindings take Space for Cross, E for
  Circle, R for Triangle, Enter for Start and the arrows for the d-pad
  ([INPUT.md](INPUT.md#devices); [Keys from adb and keyboards](#keys-from-adb-and-keyboards)
  says why a quick key is kept down for the game's read). Keys, not taps: the touch overlay's
  buttons and a tap on a menu row both depend on the screen's layout and the Touch size row,
  while a key's meaning is the bindings' alone. The presses are the rc remote's own journey to
  New Game without its cursor read: the opening plays untouched to the title menu; the menu with
  New Game alone, confirm; the menu with Continue, a move and confirm (Down first, then Up),
  and Back from any screen a confirm led to that is not on the way (the save files, the
  Settings menu); the vibration choice, confirm; the New Game screen, Start; the attract movie
  after the menu, Start; a boot sign held 30 ticks before the menu, Left, confirm and Start in
  turn; 3 ticks between presses. Once the stage has left the title, nothing is pressed for
  `--watch-seconds` (600) while the health checks run (the process, the app in front, the heat,
  the battery). Then `logs/ico-pc.log`, `ico-pc-previous.log`, `last-run.txt`,
  `last-run-previous.txt` and `config.toml` are pulled into `<out>/<label>/`, and the remote
  folder is read again: the proof that nothing debug answered is no `status.txt` or
  `manifest.txt` written, no bench file and no frame file, both command files still there
  untaken, and no `window: remote: ` or `window: bench: ` line in the log; any of them fails the
  run (`a debug path ANSWERED: ...`). The game is stopped (a release takes no quit command) and
  the two command files removed. The report, printed and kept as `release-check.txt`, comes from
  the log alone through `tools/report_read.py`'s own reading: the version, the start-up checks'
  time, each unit's start-up verdict, the 10 s blocks by stage (GPU ms a picture, median and
  most; pictures a second shown, median and least) and the run before's GPU driver lines. A
  heat, battery or GPU fault stop pulls the same files into `<label>/at-<kind>/` and stops the
  game.
- **The GPU fault stop**, every plan, on unless `--no-gpu-fault-stop`: after each start the app's
  log on the phone is read (`grep`) for `the run before's GPU driver lines: N` or `loss ladder:
  N` with N from 1 (the game's start lines: the kernel GPU driver's faults of the process
  before, [CRASH_LOGS.md](CRASH_LOGS.md#the-gpu-drivers-fault-lines), and the starts in a row
  that lost the graphics device), and so is every `ico-pc.log` a plan pulls. At the first the
  run stops gently as the battery guard does (a bench run stopped, the game paused where it is
  in play, the latest bench run's files pulled into `<label>/at-gpu-fault/`, the game quit) and
  the line says `FAILED (gpu-fault): ...; GPU fault stop: ...`. No wrapper around the tool is
  needed for it.
- **The pull.** The manifest's files, `status.txt` and `manifest.txt` into `<out>/<label>/`.
- **The end.** One line, `phone_run: <label> <plan>: ok: ...` with the load, the frame kept, the
  bench's end, its rows and differences, the battery and the folder, or `FAILED (<kind>): ...`.
  Exit 0, 1 on a failure, 2 for a bad call. A failed plan leaves the app as it is (it is not
  stopped; a bench run in progress ends by itself): the last status is printed whole, the latest
  bench run's files are pulled into `<out>/<label>/at-failure/` and the line says `the app left
  as it was at the failure (last status: ...)`, and then the game is quit so the phone is not left drawing unattended (`then the game quit`).

### Screenshots of the title

`tools/phone_shots.py run --label LABEL --ref PNG` takes screenshots of the title menu and scores each
one against a picture that is right, such as the Vulkan run's title on the same phone. It is for
artifacts that come and go picture by picture, which one screenshot cannot settle.

- The start is `phone_run.py`'s own. `--env NAME=VALUE` gives that start's switches.
- After the start it sends the title helper, waits for the status's screen `--screen` (`12`, the
  title menu), and then takes `--count` screenshots (12). They are one every `--every` seconds (3),
  counted from the first, and are saved as `<out>/<label>/shot-<n>.png`. The status's screen is
  read beside each, and the app's log is pulled at the end.
- Before the first screenshot it reads the run's log for its Graphics API (the last
  `window: Graphics API NAME` line; the status file does not name it) and, on OpenGL ES, the VU
  record's path (`record stores` or `record targets` from the pre-pass self-test's line, with the
  ways that failed the self-test). With `--expect-api vulkan` or `--expect-api opengles` the run
  fails there, before any screenshot, when the API is another one or the log names none, and the
  line names what it found. So no series is taken on the wrong API by mistake.
- `--no-start` takes the screenshots from the app as it is.
- The score: both pictures are scaled to 380 x 180 (bilinear), and the score is the fraction of
  pixels where red, green or blue is more than 40 levels apart. Above `--streak-at` (0.10) a shot
  is `streaks`. A clean title scores near 0.005, and a title with the OpenGL ES streaks 0.34 to 0.41.
- One line is printed for each shot, then `phone_shots: LABEL: streaks in K of N title pictures
  (scores ...; settling, the first S s of a title screen: none | SCORE ...; other screens: none |
  screen S SCORE ...); API NAME[, record ...]; the reference REF`. Only the title's pictures
  (status screens 12 and 13, the title menu and its options) are counted in K of N; a shot
  taken on another screen is listed apart with its screen.
- `--load-state` (with `--state-wait S`, 20) adds an in-play sample after the shots: the title's
  last `window: where: stage` line kept, F9 pressed (`adb shell input keyevent 139`: the quick
  slot's state loaded), the log waited for a new `state: loaded slot` line (120 s at most, else the
  run fails); a state saved on the pause menu loads paused (the status's `stage=pause`): S seconds
  waited there and the last where line kept, then the helper's `unpause` and the status waited for
  `stage=play`; S seconds waited in play and the last where line written after that kept. The game loads a state at the title only (elsewhere the log says
  `state: refused load slot 1: the disc is busy`), and the title times out into the attract movie
  (screen 55) about 22 s after it appears, so with `--load-state` no shot is taken later than
  `--title-timeout` (22) less `--state-margin` (5) seconds into the title; when the status's screen
  has left the title all the same, Escape is pressed and the title screen waited for before F9. A
  `state: refused load` line after F9 is tried once more the same way, and a second refusal fails
  the run naming the line. The summary ends `; title: <line>; loaded state paused: <line>; loaded state in play: <line>`
  (the paused part only for a state that loaded paused; `none` for a line the log does not have).
- The title has phases: its camera shows more of the castle later, so its pictures take more
  triangles, draws and GPU time (on the Pixel 4 XL, 30k triangles and 242 draws a picture against
  34k and 294; a block of 31k and 273 to 275 between them takes 37 to 43 ms, a phase of its own).
  A run's shots can land in any, so the summary ends with the pulled log's title phases: the
  log's 10 s title blocks without keep frames, consecutive blocks with the same thousands of
  triangles whose draws a picture stay within a twentieth of the phase's first taken as one, each
  named by its draws and triangles with its mean GPU time a picture (`; title phases (...): 242
  draws, 30k triangles: GPU 34.5 ms (2 blocks); ...`). Two runs compare only within a phase of the
  same triangles and draws (a tenth of the draws alone once took the 31k block into the 34k
  phase: 40.5 ms for a phase whose own blocks read 38.1 and 38.2).
- The title fades in from black, its menu rows first and the logo glowing in after them, so its
  first shots score high on every API (0.99, 0.1 to 0.66 and 0.92 at 0, 3.5 and 7 s; the shot at
  10.5 s is the settled title). A shot taken less than `--settle` seconds (10) after the tool
  first saw its screen in the status is not counted: the summary lists it under `settling, the
  first 10 s of a title screen`. Each shot's line gives the seconds into its screen.
- `score --ref PNG PNG...` scores pictures already taken (all counted, no API).

### The flicker hunt

`tools/phone_shots.py flicker --label LABEL [--env NAME=VALUE]... [--ab NAME=VALUE]...
[--expect-api vulkan|opengles] [--title-wait 30] [--play 60] [--no-state] [--state-wait 5]
[--peek N[,P]]` hunts a
picture that flickers with no one's eyes, through the flicker watch's lone pictures
([ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md#the-lone-pictures), on Vulkan, OpenGL and
OpenGL ES). Each run:

- starts the app plainly (no `skip-opening`: the opening plays and is watched) with
  `ICO_RD_BENCH_OFF=1` and `--env`'s switches (with `--peek`, also `ICO_RHI_GL_SWAP_PEEK=N[,P]`:
  [the swap peek](ANDROID_DIAGNOSTICS_FLICKER.md#the-swap-peek), OpenGL ES): the bench keeps no
  frame and never starts by itself, so it neither holds the picture nor lays its line over it, and
  the title is watched as play is;
- waits for the title, `--title-wait` seconds there; then, unless `--no-state`, sends `title` (the
  title menu back: the title gives way to the attract movie after about 22 s, and a load there is
  refused) and `state-load 1`, its result waited for, leaves the pause menu when the state loaded paused, and plays `--play`
  seconds with the left stick up and the right stick turning the camera in turn (`stick`, 30 ticks
  a push);
- pulls the log into `<out>/<label>[-<n>]/ico-pc.log` and prints `phone_shots: LABEL[ +SWITCH]:
  lone pictures L of P looked at (along the top-left to bottom-right diagonal A, along the
  top-right to bottom-left B, one triangle of the first C, of the second D, elsewhere E; two shown
  in turn T; looked at in motion M); events V of W pictures watched; API NAME; the bench: not
  started[; swap peek: R presents read in K windows, X stepping from the present before at least
  twice as far as from the one before it (two pictures in turn), Y the other way (motion), Z the
  same as the present before]`, the log's lines summed, then the first lone pictures' lines.

With `--ab`, the A run without the `--ab` switches comes first, then one B run per switch with it
added. The list of switches to bisect on is in
[ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md#the-flicker-hunt). It exits 1 when a run failed or
the bench started in one (`window: bench: starts`).

## Reading the runs

`tools/phone_report.py` (Python's standard library alone; run with `python3 -I`) reads the
folders `phone_run.py` pulls, so that no figure is read off the raw rows by eye:

```
python3 -I tools/phone_report.py --dir phone-runs summary LABEL [--threshold 29.5]
python3 -I tools/phone_report.py --dir phone-runs rows LABEL [--kind play3] [--top 20]
python3 -I tools/phone_report.py --dir phone-runs stair LABEL [--kind lamps]
python3 -I tools/phone_report.py --dir phone-runs compare LABEL_A LABEL_B [--threshold 29.5]
python3 -I tools/phone_report.py --dir phone-runs [--logs DIR] history
python3 -I tools/phone_report.py --dir phone-runs under LABEL [--fps 30] [--frames DIR] [--near 15]
python3 -I tools/phone_report.py --dir phone-runs rate LABEL [--target 45]
python3 -I tools/phone_report.py --dir phone-runs rate-compare LABEL_A LABEL_B [--target 45] [--near 0.1]
```

A run is a folder (its `ico-pc.log`, `bench-*.csv`, `scenes.csv`, `status.txt` and
`manifest.txt`, and the same under `title/`, `title/N/` and `at-failure/`) or one log or CSV;
`--logs DIR` adds a log of that folder named `...-LABEL.log` where it is larger than the run's
own (a run that failed before its last pull holds only the title's part). `--json` prints the
data of any of them for other tools.

- **summary**: the settings the run was made at (the preset, motion blur, screen softening:
  from the run's pulled `config.toml`, a key it lacks at the game's default; without one, the
  log's `video:` line and a release candidate's bench line saying Screen softening is Off, the
  softening else `not known`); the frame rate over the seconds of `scenes.csv` in which the game
  stepped (its Main tick moved) and the stage is not the menu: the mean and the median pictures
  a second, the share of seconds at or above `--threshold` (29.5) and under 20, and each
  stage's seconds under the threshold with its lowest; per stage, the pictures a second and GPU ms a picture (least, median, most) from
  `scenes.csv` (the seconds whose Main tick moved: a bench holding the pump is left out) and
  from the log's `window: compare: stage` blocks; the first room in play (the median of its play
  blocks); every path's state at start-up (the last `rd: <path>: on|off|off for the run|held|
  failed ...` line before the first block, a later plain `off` not hiding an `off for the run`,
  beside `status.txt`'s `path.*`); the picture size the start-up checks ran at (the size has
  differed from run to run with the same settings, the system bars shown or not); every `off
  for the run` line and every start-up line saying `failed`; the thermal status and headroom
  and the battery's temperature; the bench runs' manifests.
- **rows**: per kept frame (a frame is its kind and number; the CSV's header repeats before each
  frame, and of a frame found in several CSVs the longest copy is read), each row's paired
  median (`pair_ms`) and its alternations' range (`pair_lo_ms` to `pair_hi_ms`), or the old
  delta and its rounds' range where the paired columns are absent or empty, and a verdict:
  `SUSPECT` (the row's own flags `passes_up` or `loaded_up`, `slower` outside the frame's
  baseline spread, or `replaced_none` or `replaced_part`; in a CSV without flags, a row that removes commands with more passes than its
  baseline or slower outside its range), `INSIDE NOISE` (its range spans 0, or its size is under
  the frame's baseline spread: the baseline's picture IQR), `WIN` (faster than the baseline) or
  `LOSS` (slower). A row named on several frames says whether the frames outside the noise agree
  in sign (`agree - 4/6`, `DIFFER 1-/2+ /5`, `noise 8/8`). A row within half a millisecond of
  one or two refreshes at 60 Hz is marked `(a refresh apart?)` ([the bench's
  rows](ANDROID_DIAGNOSTICS_BENCH.md#the-cost-splits-rows)). Sorted by size. A row's name is
  printed whole: rows that differ only at the end of a long name cannot be told apart once cut.
  The `cal ms` column is the row's calibration time (the same fixed work timed at the end of
  every replay, [the calibration pass](ANDROID_DIAGNOSTICS_BENCH.md#the-calibration-pass)), and a
  line a frame gives the largest and the smallest of them over the frame's rows and baseline,
  which rows, their ratio, the baseline's own IQR and the GPU clock's range where the app could
  read it (`calibration: none timed` for a run without the columns).
- **stair**: each frame's picture built up one stage at a time, from the floor family's rows
  (a run made with `--rows floor`; the rows' names are `port/render/rd_floor.c`'s), read from
  the run's CSVs (a `frames-bench` run's `frames/<name>.csv`): `present` (floor E), `passes`
  (floor D), `+world` (lists 0-2), `+shadows` (list 3), `+lists 4-6`, `+crack fill`, `+glow`
  (list 7, the motion blur), `+aura` (lists 8-9), `+softening` (list 10's fold) and `all` (the
  baseline), each the baseline plus its row's paired median, and the baseline's IQR; a stage the
  frame did not time is `-`. Read steps of 3 ms and more: a row moves 0.5 to 1.3 ms between
  identical runs.
- **compare** of two `frames-bench` runs (a `frames.txt` each): the frames matched by name (the
  same file; another SHA-256 under one name is said), each frame's baseline change, and a section
  more: each frame's rows' `|B - A|` between the runs (the median, the 90th percentile, the
  largest and its row), and over every frame in the overall line. On one build twice it is the
  instrument's repeatability on identical bytes.
- **compare**: both runs' settings and frame rates (as `summary` says them, `A` and `B`), and
  `NOT THE SAME SETTINGS: ...` first, and in the overall line, when the preset, motion blur or
  screen softening differ or are not known in one of them: numbers made at different settings
  are never compared silently. Per stage, the change of the median block against a noise bound from the stages'
  own blocks (the larger of the two runs' IQR from four blocks, their range from two; one block
  has no bound); per frame kind, the baseline's change against the larger baseline IQR; the rows
  whose verdict changed; the paths whose start-up state changed (the native draw's check failing
  shows as `native draw (log): on -> failed (off for the run)`); one overall line: faster,
  slower, mixed or unchanged, by how much and on which stages, the first room in play, the paths
  changed, and the start-up checks' sizes where they differ. The pause's blocks hold the bench's
  replays and are left out of the overall line.
- **history**: one line a run folder: its label, version and commit, the first room in play, the
  lamps frame's baseline, the slowest stage (the highest median block, the pause left out), the
  size the checks ran at and the paths off for the run or failed.
- **under**: the seconds of the run's `scenes.csv` (those whose Main tick moved) with fewer
  pictures than `--fps` (30), by stage in the run's order: a line a stage (how many of its
  seconds, their GPU range, the tick of the worst) and a line a second (uptime, Main tick,
  pictures, GPU ms). With `--frames DIR` (a frames folder's `manifest.tsv`: `frames-capture`,
  `worst-capture`) each second names the frame of its stage whose tick (the manifest's `tick`,
  else the dump's frame number) lies inside the second's ticks (from the row before's tick, at
  most 30 back, to its own) widened by `--near` (15) ticks, or `NOT COVERED`; the stage lines and
  the last line count the covered seconds.
- **rate**: per scene of the run's log, from its 10 s blocks (the `window: N presents` line and
  the `window: perf scene:` line after it, read by `tools/report_read.py`), in the run's order
  and named by the log's own scene key (`stage 1 scene (logo)`, `title`, `stage 41 scene
  (op2)`, `stage 3 play (...)`; the first room's three named `first room letterboxed`, `first
  room in play` and `paused`): the blocks, the pictures shown a second (the blocks' mean and the
  lowest block), the GPU's work ms a picture (median, worst block), the render thread's own CPU
  ms a picture (median, worst), the pictures a second the times allow (the perf scene line's
  rate clause, median and lowest; `-` where the line has none), and the blocks under
  `--target` (45) with their share. The blocks inside a bench run (from `window: bench: starts`
  to `window: bench: ended`) and the first block after one (its 10 s overlapped the run) are
  left out and counted. Above the table, the settings the numbers were made at: the preset,
  resolution, frame rate, vsync and motion blur from the log's `window: WxH pixels, ...` line
  (else the run's `config.toml`, a key it lacks at the game's default), the screen softening
  from `config.toml` (else a release candidate's bench line saying it is Off, else `not
  known`), each with its source; a frame rate that changed between blocks (`THE FRAME RATE
  CHANGED`) and every `window: display changed:` line (`SETTINGS CHANGED`) in capitals, so a
  number is never quoted without what it was made at. Below the table the keep frames are taken
  apart, per scene and per block: during a stage load the game holds the picture (keep frames,
  presented at the rate asked, a few ms of GPU each), so the perf scene line's G and allowed rate
  mix them with the pictures drawn anew. Each block shows whether it holds a stage load (`load`:
  a `stage switch request` up to that stage's `game: stage:` line inside its 10 s), the keep
  frames' share, the full pictures' own GPU ms (mean and median, keep frames left out), the keep
  frames' GPU ms, and a time-weighted allowed rate (the keep frames at the rate asked, the rest
  of the seconds at the lower of the rate asked, 1000 / the full pictures' GPU ms and the rate
  clause's CPU part) with shown against it, `<0.9` under 0.9 of it. The full pictures' figures
  come from the line's keep frames clause where the build writes it, else the perf ranked line's
  split, else the perf rates line's vertex fit, which gives their mean only between bounds (a
  range `a-b`, `?` where a range straddles 0.9); a block under the target is listed `UNDER`
  whatever it holds. Per judged scene two verdicts apart: the full pictures' GPU ms against 1000
  / target (22.2 ms at 45) and shown against 0.9 of the time-weighted allowed rate. The last
  line is the verdict over the judged scenes (the kinds scene, title, play and pause): `every
  scene at or above 45.0` when each averages the target or more with no block under it, else
  `NOT every scene at or above 45.0:` and the list, then the judged scenes' blocks under the
  target holding a stage load and without one, counted apart (a load does not excuse a block).
  A loading screen, a settings page, `other` and a block without a perf
  scene line (a movie) are printed with `(not judged: ...)`. The stable-rate check of a build is
  `run new-game-through` at the settings set by `set`, then `rate` on its label. The phone's
  thermal state is printed beside the figures: Android's thermal status and headroom per block
  and per scene (`therm`, `headroom`: low-high over its blocks), read from the block's `window:
  thermal in the block:` line (else its `window: where: phone: thermal ...` token, else its
  `window: thermal:` line; `-` where none is read); the run's range in the header (every
  block's, the left out ones too); a line naming the scenes that ran at status 0, at 1, at 2 or
  more, with the status changing, and with none read; and, where the run's folder holds
  `run-manifest.txt`, the thermal gate's words and the figures at the start and the end
  (`STARTED WARM` in capitals when the gate gave up) and the Graphics API its start named
  (`--expect-api`). Then the tick split per scene, from the blocks' `window: perf ticks:` lines
  ([RENDER_PERF.md](RENDER_PERF.md#the-tick-split-line)): a tick's first pictures (`first`) and
  the pictures between ticks (`betw`), each side's pictures, `GPU ms` / `GPU md` (GPU work: the
  timed pictures' GPU span less the display wait, the scene line's G; the mean weighted by the
  timed count and the median of the blocks' medians) and `pic ms` / `pic md` (picture time, on
  the game's clock: from a picture's replay start to the next shown picture's; the same over the
  pictures with one), and the shown pictures with no alpha left out (keep frames, a tick's
  picture with none between). A scene whose blocks have no such line (Original's one picture a
  tick, a build before the line) reads `no perf ticks line`. At 45 shown of 30 ticks a second, two of
  every three pictures are a tick's first: a picture's mean is (2 first + 1 between) / 3, so a
  cut on the pictures between ticks alone counts a third.
- **rate-compare**: two runs' rate views side by side, per scene (matched by the scene's name,
  A's order then B's own): the blocks' mean pictures shown a second, the median of the blocks'
  GPU ms a picture, the pictures drawn anew's GPU ms, the thermal status and headroom; each pair
  `comparable` only when both runs held the scene at one thermal status, the same, with the means
  of the blocks' headrooms within `--near` (0.1), else `not comparable (thermal)` and why (a
  status apart, a headroom apart, the status changing inside the scene, not read); a scene in
  one run alone says so; the settings in capitals when they differ; a count last. The same
  scene's GPU time a picture moved by a third between two play-throughs of nearly one build made
  at different thermal states: a difference between scenes not comparable is not evidence about
  the code.

## The phone loop from a clean checkout

Everything the loop needs is in the repository: `tools/phone_run.py`, `tools/phone_report.py`,
`tools/report_read.py`, their tests and this page. What a run leaves (the pulled runs, the
captured frames, the logs) goes to a folder outside the checkout: a frame dump holds the game's
own content, which the repository's no-ROM check refuses, and `frames-capture` or
`worst-capture` makes the frames again from the phone. The phone's rules hold in every command
below: the app's data is never cleared, the app never uninstalled (`adb install -r` keeps the
data), no save deleted, and nothing written outside the app's own folder (the command files in
`remote/`, `config.toml` by `set` and `restore`).

1. **Connect.** Wireless debugging on the phone; then, with the phone's own address (keep it
   out of the repository) and adb's path:

   ```
   export ADB=/path/to/platform-tools/adb
   export ICO_PHONE=HOST:PORT
   export ICO_PHONE_OUT=/path/outside/the/checkout/phone-runs
   "$ADB" connect "$ICO_PHONE" && "$ADB" -s "$ICO_PHONE" get-state
   ```

   Every command below reads the three variables (`--adb`, `--device` and `--out` say them
   on the line instead). A port that changed is found again by mDNS on the same address.
2. **Build a candidate.** A label ending in `-rc<N>` carries the remote and the bench
   ([BUILDING.md](../BUILDING.md) for the toolchain):

   ```
   tools/package_android.sh <version>-rc<N>
   ```

   It writes `dist/ico-pc-<version>-rc<N>-android.apk`.
3. **The sequence.** The first start after the install on the fixed frames, then the floor
   rows, then the effects rows, then the play-through, each its own start, stopped at the first
   GPU fault:

   ```
   python3 -I tools/phone_run.py run sequence --label <version>-rc<N> \
       --apk dist/ico-pc-<version>-rc<N>-android.apk --frames FRAMES \
       --step frames-bench --step frames-bench:floor --step frames-bench:effects \
       --step new-game-through
   ```

   `FRAMES` is a frames folder with its `manifest.tsv`: `<out>/<capture label>/frames/` of
   `run frames-capture --label <capture label>` or `run worst-capture --label <capture label>`
   ([The host's tool](#the-hosts-tool)). The steps land in `<label>-1-frames-bench`,
   `<label>-2-floor`, `<label>-3-effects` and `<label>-4-new-game-through`, indexed in
   `<label>-sequence.txt`; the last line names each step's numbers.
4. **Read the result.**

   ```
   python3 -I tools/phone_report.py summary <label>-4-new-game-through
   python3 -I tools/phone_report.py rate <label>-4-new-game-through --target 45
   python3 -I tools/phone_report.py stair <label>-2-floor
   python3 -I tools/phone_report.py rows <label>-3-effects
   python3 -I tools/phone_report.py compare <older label>-4-new-game-through <label>-4-new-game-through
   python3 -I tools/phone_report.py compare <older label>-1-frames-bench <label>-1-frames-bench
   python3 -I tools/phone_report.py history
   ```

   `summary` and `compare` open with the settings each run was made at; a compare of runs made
   at different settings says `NOT THE SAME SETTINGS` ([Reading the runs](#reading-the-runs)).
   Two play-throughs are compared scene by scene with their thermal state beside them:

   ```
   python3 -I tools/phone_report.py rate-compare <older label>-4-new-game-through <label>-4-new-game-through
   ```

   Only the pairs it marks `comparable` say anything about the code; each measuring step
   waited for the phone to cool before it started ([The host's tool](#the-hosts-tool), the
   thermal gate), and a step marked started warm is read with that in mind.
5. **The settings toggle.** A measurement at other settings (motion blur and screen softening
   off, say), then the player's file back:

   ```
   python3 -I tools/phone_run.py set effect_motion_blur=false effect_softening=false --label settings-<date>
   python3 -I tools/phone_run.py run sequence --label <version>-rc<N>-off ...
   python3 -I tools/phone_run.py restore --label settings-<date>
   ```

6. **The release check.** The release's own package (a label without `-rc<N>`), driven with
   keys, read from its log, and the proof that nothing debug answers:

   ```
   tools/package_android.sh <version>
   python3 -I tools/phone_run.py run release-check --label <version>-release \
       --apk dist/ico-pc-<version>-android.apk --watch-seconds 600
   ```

   Its report is printed and kept as `<out>/<version>-release/release-check.txt`, beside the
   logs it was read from.

Each command ends with one line, `phone_run: ... ok: ...` or `FAILED (<kind>): ...`, and exits 0,
1 on a failure (the heat, the battery, a GPU fault, a timeout; the plan's own stop has run) or 2
for a bad call.

## The release build holds none of it

- `window_held.c` and `bench_held.c` (the held frames) likewise, all of `window_held.c` and its
  calls in `window_bench.c` and `window_remote.c` inside the same `#if`; their lines carry the
  bench's mark `window: bench: `.
- `window_remote.c`, `remote_cmd.c`, `remote_status.c` and `rd_rc_paths.c` are added to the
  program inside the root `CMakeLists.txt`'s `if(ICO_RC_TOOLS AND ANDROID)` alone (with
  `diag179_plan.c`, the title's presses, which the issue 179 variant has in the renderer's
  library already); `window_remote.c` is all inside `#if ICO_RC_TOOLS && defined(__ANDROID__)`,
  and so are its calls in `window_host.c` and `window_bench.c` and the bench's side of it.
- `remote_touch.c` (the remote's fingers) is added to the program inside the same rc block
  alone; `input_sdl.c`'s entry for them, its touch screen reader for the status and its include
  of `remote_touch.h`, and their declarations in `input_sdl.h`, are inside `#if
  defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__)`. The finger handling they share
  with the screen's fingers (`touch_finger_at`) is the release's own, split out of the SDL event
  so both call it.
- `ui_mouse_d179_menu` (the title menu's cursor) is compiled for issue 179's test build and an
  rc Android build alone.
- `tools/check_rc_text.py --label` fails a release package whose program holds the remote's line
  mark `window: remote: ` or its log tag `IcoRemote` (`REMOTE_MARKS`), as it does for the bench's.
- `rc_tools_gate` checks the sources, the CMake lines, the calls and the manifest (no receiver,
  no service); `rc_tools_binary` checks this build's program.
- The generic pieces outside the conditions are a getter of the save states' result callback
  (`ico_state_get_done_callback`, so the remote can hand every result on), the key fix above,
  and the camera stick's record in the pad host (`ico_input_camera_given`, a copy of a few bytes
  at each read, with one more conversion of the stick while Invert or Mirror is on), which the
  `remote_touch` test reads on every build.

## Lines

```
window: remote: on (a release candidate): run <run>; commands from <dir>/cmd-<id>.txt (adb alone writes there), the status in status.txt (...), a bench's files in manifest.txt, the changes in the system log under IcoRemote
window: remote: command <id> (<text>): begins at Main tick <t>
window: remote: command <id> (<text>): pressed 0x800 at Main tick <t> (stage <s>, screen <l>): <why>
window: remote: command <id> (<text>): done|failed|refused at Main tick <t>: <result>
window: remote: command <id> (finger 1 down r2): the remote's pad script ended: the pad is the live controls' for the fingers
window: remote: command <id> (drag look look:1,0 30 10): done at Main tick <t>: before the lift camera stick 255,128 (pushed 255,128, live, Invert none, Mirror off, read <n>); touch holds look; dragged look (<x>,<y> px) to look:1,0 (<x>,<y> px) over 30 ticks, held 10, lifted at <t>
window: remote: manifest.txt written for bench run <n> (<ended>): <f> files, <r> rows, <a> of <b> frames timed
window: bench: the remote drives the pad: no run at the title or the pause by itself while it does (bench-run runs the frames held)
window: bench: the remote keeps frames from here: <n> frames the bench kept by itself and had not run let go; ...
window: bench: kept <kind>: frame <n>, stage <s>, <bytes> bytes, taken by a command (frame 1 of at most 11 this run)
window: bench: bench-save: every frame kept from here also written to remote/frames/<kind>-<frame>.rddump for the rest of this process; <w> of the <h> held now written
window: bench: <kind> (frame <n>, stage <s>, <bytes> bytes) written to remote/frames/<name> for bench-file, <ms> ms on the game thread (<w> written this process)
window: bench: held: the worst mode on for this process: each stage's slowest picture so far kept (its score the median GPU time of 3 pictures in a row, the first 30 pictures of a stage not counted, ...); at most 10 stages, 16 frames and 160 MB held; nothing written until held-save
window: bench: held: 42:4413,40:11851: 2 moments added (2 in all): each kept at the first picture of its stage at its Main tick or up to 90 ticks later
window: bench: held: stage <s>'s worst so far: frame <f> at Main tick <t> kept (the newest the renderer holds, <k> frames after the measured frame <m>, which had left its ring), its score <ms> ms (the median GPU time of 3 pictures in a row; that record's own <ms> ms, replacing <ms> ms), <bytes> bytes copied in <ms> ms on the game thread; the records of frames up to <g> not counted (copy <c> of this stage; <n> frames held, <mb> of 160 MB)
window: bench: held: the moment stage <s>, Main tick <t>: frame <f> kept at Main tick <t2>, <bytes> bytes copied in <ms> ms on the game thread (<n> frames held, <mb> of 160 MB)
window: bench: held: the moment stage <s>, Main tick <t>: missed (first seen in stage <s> at Main tick <t2>, more than 90 ticks after it)
window: bench: held: held-save: <n> frames written to remote/frames/ (<bytes> bytes in <ms> ms), 0 failed; held.tsv lists every frame written this process
input: a key pressed and let go between two reads of the pad kept down for the game's next read (<n> so far)
window: remote: switch ICO_VK_PREROTATE=0 for this start, from remote/env.txt (a release candidate's measurement; not set before)
window: remote: remote/env.txt: a line refused: PATH is not a renderer or backend switch (ICO_VK_, ICO_RD_ or ICO_RHI_)
window: remote: remote/env.txt: 1 switch taken, 0 refused; the file removed (the next start is without them)
```

## Tests

| test | checks |
| --- | --- |
| `bench_held` (`port/platform/test/bench_held_test.c`) | the held frames' rules over made-up records: the moments read and refused, the bound of 16; the worst mode's settle, its median of three (a spike not taken), the run ended by a record that does not count, the guard after a copy, the margin and the gap, an arm moved by a higher score and dropped at a stage's change, the held frame's own time; the moments due, late and missed; the slots' bounds (10 stages, 16 frames, 160 MB, 64 MB a frame, a stage's own slot given back); `held-save`'s names, index line and status words |
| `remote_cmd` (`port/platform/test/remote_cmd_test.c`) | every verb with its arguments and defaults (`held-at`'s moments, `held-worst`, `held-save`, `finger`'s ids, moves and SPOTs, `drag`'s SPOTs, ticks and hold), the refusals (`finger` and `drag`'s too: an id out of range, a fraction over 1, half or mixed pairs, an unknown control, an offset past 4), the buttons', sticks' and SPOTs' words, the presses' pad scripts, the command files' names and completeness, the helpers' presses on every screen (the attract movie the idle title gave way to: `new-game` and `title` press Start back to the title, never report the new game); this page's commands table naming every verb, frame kind and control |
| `remote_status` (`port/platform/test/remote_status_test.c`) | the status's keys in order (the held frames' five last), the `touch` line (none, or its fingers, shown, acting, editor and holds) and the `cam_stick` lines, what is a change of state (the touch screen's fingers, shown, acting and editor are; what they hold and the camera stick are not), the system log line, the atomic write (whole, replaced, no temporary name left, a missing folder refused), the manifest, the bench's screen words |
| `remote_touch` (`port/input/test/remote_touch_test.c`) | the remote's fingers through the real touch mapper and pad host, no SDL: every control's place by name on the test phone's layout (3040 x 1440 at 560 dpi, with and without insets) and a monitor's at every size, the mapper giving it to that control; L3 and R3 refused until their settings bring them; an Off control and a control covered whole refused, a covered middle moved to a point of the control; pixels and fractions; `drag look look:1,0 30 3` read by the game tick by tick (the stick as pushed growing to 255,128, each read the live pad's), the stick given turned by Invert camera X and Mirror in the four combinations and by Invert camera Y down, decaying to the centre after the lift; a remote finger on each of the 16 buttons pressing it in the game's read and letting go; R2 held by one finger while another drags the look pad right (both in the same reads); a pad script's stick as written; the remote's ids apart from a screen's |
| `key_hold` (`port/input/test/key_hold_test.c`) | a key pressed and let go in one pump kept down until a read, let go after it, the bound, the focus lost |
| `phone_run` (`tools/test/phone_run_test.py`) | the host's tool against a fake adb: the waits, a timeout, the status standing still, the process gone, the app not in front, too warm, a fresh start waiting for the stopped process (started only after `pidof` names it no more, the line with both times; no process before the stop: no wait; one that never goes: refused and not started), the reconnect by mDNS, the manifest's pull, the first-room plan end to end; `frames-bench` over three frames (pushed once, the phone's same SHA-256 passed over, each frame's rows cut and indexed, a changed file refused, too warm before a frame, `--cool-to`); `new-game-through` with three frames at the title and one timed a run (three title runs pulled, nothing sent before the third ended, at `--title-benches 4`), the `--title-benches` bound (said, and New Game waiting out a title run longer than its timeout), the default of one title run (New Game after it, its files pulled after New Game), the paused hold (`pause` and `unpause` before the benches, its rows' stage `pause` and its own `stage 3 pause` range in the summary, none at `--paused-blocks 0`, `NOT PAUSED` when no read showed the menu), a failed run (the app not stopped, the last status, the files pulled); `worst-capture` with `--at-from` (an earlier `scenes.csv`'s slowest seconds a stage, apart, at their middle, eight a command; `held-worst` and `held-at` left before the start, nothing else sent before the title bench; the frames and `held.tsv` pulled into a manifest `frames-bench` reads; the moments and frames in the summary), a build that refuses `held-worst`, and the GPU fault stop (the run before's GPU driver lines and the loss ladder at the start, the game quit; `--no-gpu-fault-stop`; a pulled log read the same way); `set` and `restore` (the app stopped, the file saved before any change, the allowed keys alone, `framerate` (`original`, `uncapped`, 30 to 1000, written quoted; 29, 1001, 45.5 refused) and `vsync`, a key's own line rewritten or added at the section's end and every other line kept, the read back, the oldest copy restored); `sequence` (each step its own start with its rows, the index and one summary, a GPU fault ending it); `release-check` (a release's APK installed, the two command files left before the start, the keys decided from the log's lines through the menu with Continue and New Game alone, the logs read by `report_read.py`, nothing debug answered, the game stopped; a build that answers fails; an rc's APK or version refused); `touch-look` (the four drags in order, each result's camera stick checked against Invert and Mirror in six combinations, the rows written, an unturned stick failing, touch controls taking no touch failing before any drag, `--drag-ticks 0` refused); the tool's verbs the same as `remote_cmd.c`'s, each with a row in this page's commands, and `cmd` refusing another before adb; the thermal gate (`dumpsys thermalservice` texts written for the test in the HIDL and AIDL thresholds' words read into the status and the headroom from the SKIN sensors, the gate's decisions, the app's own figures first with no dump read, warm: the app closed and read until cool, never cool: given up and started warm, nothing readable: not gated, `--no-cool`, `run-manifest.txt`'s figures, `thermal` alone, `frames-bench` with the gate before its push and the figures at its end) |
| `phone_run_api` (`tools/test/phone_run_api_test.py`) | `run --expect-api` against `phone_run`'s fake adb: `new-game-through` end to end on a log naming `opengles` (the plan's commands as on Vulkan, `api=` and `api_expected=` in `run-manifest.txt` beside the gate's figures, kept at the end); `--expect-api vulkan` on an OpenGL ES start failing at the start with nothing but the failure's `quit` sent and the API still recorded; no line: `api=not named` after one read, or with `--expect-api` a failure after every read; a fallback's start line counting and a menu switch's not; `frame-file-bench` with no start checked before its `bench-file` (a wrong API failing with no bench command, the right one going on); `--expect-api metal` refused |
| `phone_report` (`tools/test/phone_report_test.py`) | the runs' reader over made-up runs: the CSV's old and paired columns, a header repeated and a shorter copy of a frame, a CSV with no header, each verdict, the signs across frames, a failed run's partial files and `--logs`, the compare's stages, baselines, verdicts and paths, two `frames-bench` runs matched by name with each row's spread, the history, `under` (the seconds under the rate by stage, a still tick left out, the covering frame by the manifest's tick or number and stage, `--fps`, `--near`), `stair` (the floor rows by `port/render/rd_floor.c`'s names, a stage not timed), a long row name printed whole, the frame rate and the settings in `summary` and `compare` (`--threshold`, the menu and still seconds left out, `NOT THE SAME SETTINGS`), `rate` over a log written in the test (each scene's mean, lowest, GPU, CPU and allowed rate, the blocks under the target, the bench run's block and the one after it left out, the first room's shot, play and pause named, a loading screen and a block without a scene line not judged, the settings from the log's window line and `config.toml`, a frame rate and a display change in capitals, the verdict line, `--target`, `--json`, no log, the script under `python3 -I`), the thermal status and headroom per block and per scene from the game's three line forms (not read as `-`), the run's range, the comparability line, `run-manifest.txt`'s gate (`STARTED WARM`) and API, the tick split per scene from made-up `perf ticks` lines (each side's pictures summed, GPU ms and picture ms weighted by their counts, the medians of the blocks' medians, a side not timed and a scene without the line as `-`, `--json`), `rate-compare` (comparable at one status with the headrooms within 0.1; a status apart, a headroom apart, a status changing, not read, a scene in one run alone; the count), `rows`' calibration (each row's `cal ms`, the frame's largest and smallest with their rows, their ratio and the clock's range; none timed in a CSV without the columns), the exits |
| `phone_shots` (`tools/test/phone_shots_test.py`) | the title screenshots' scoring over made-up pictures: the same picture scores 0 (clean), a band of 40 % of the pixels 60 levels apart scores 0.4 (streaks), 30 levels apart counts nothing, another size is scaled first; the `score` command's summary line; the summary counts the title's pictures (screens 12 and 13) apart from the others, and a title shot under `--settle` seconds into its screen (the fade-in) apart as settling; the log's Graphics API and VU record path read from made-up lines; `run --expect-api` against a made-up phone fails before any shot on another API and names the API and record in its summary on the one asked; a switch outside `ICO_VK_`, `ICO_RD_` and `ICO_RHI_` refused; skipped without Pillow; `--load-state` against a made-up phone presses F9, waits for the load's line and names the title's and the loaded place's `window: where: stage` lines in the summary, a state loaded paused sampled paused, unpaused by the helper and sampled in play; off the title (screen 55) it presses Escape before F9, a refused load is tried once more and a second refusal fails naming it, and no shot falls within `--state-margin` of `--title-timeout`; the title's phases from made-up title blocks (two phases apart by draws, a keep-frame block left out); `flicker` against a made-up phone: plain starts with `ICO_RD_BENCH_OFF=1` and the run's switches (`--peek` adds the swap peek's), the state loaded through `title` and `state-load 1` with the attract movie up (no key pressed), the A run and a B run per `--ab` switch, the log's lone, lone kind and event counts and the swap peek's presents summed and the lone lines printed, a run whose bench started fails, a bad `--ab` or `--peek` refused |
| `rc_tools_gate`, `rc_tools_binary` | above |

What no test here can show: the remote on a phone. The window's side is checked by compiling it
for Android with the rc conditions on; its first run is on the test phone.
