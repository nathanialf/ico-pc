# Input

How a press reaches the game: SDL3 devices are sampled once per [vsync](ARCHITECTURE.md#terms),
the binding layer turns them into a virtual PS2 pad, and the host's
[libpad](ARCHITECTURE.md#terms) hands that pad to the game's own pad code as a DualShock 2 in port
0. A [pad script](ARCHITECTURE.md#terms) can stand in for the devices, and a recording writes what
the game read as a pad script. [ARCHITECTURE.md](ARCHITECTURE.md) places this layer among the
others.

## Files

| path | what it holds |
| --- | --- |
| `port/input/input.h` | the layers, the virtual pad, the binding tables and their API |
| `port/input/input_sdl.h`, `input_sdl.c` | the SDL3 device layer: keyboard, mouse, gamepads, touch events, rumble out (window build) |
| `port/input/bindings.c` | the default bindings and their config text, names, the per-vsync binding step, the mouse camera's stick |
| `port/input/input_config.c` | `config.toml`'s `[input]` and `[gameplay]` onto the bindings, the live table, the remap screen's capture and writer; `[touch]` onto the live layout edits and back |
| `port/input/kb2.c` | the keyboard for player 2: Yorda's keys onto libpad port 1, masked for port 0, port 1's presence, her rows |
| `port/input/shortcuts.h`, `shortcuts.c` | the shortcuts (Save state, Load state, Save states page, Achievements page): the press latch the window takes, the press and summary lines' text (see [The shortcuts](#the-shortcuts)) |
| `port/input/keys.def` | the keyboard keys a binding can name, with their SDL scancodes |
| `port/input/vpad.c` | the virtual pad's arithmetic: merge, dead zone, stick fix, mirror, quantisation |
| `port/input/pad_host.c` | libpad: the DualShock 2 the game reads |
| `port/input/pad_script.h`, `pad_script.c` | the pad script reader and its timeline |
| `port/input/pad-boot.txt` | a pad script from power-on through the boot signs and the title to New Game |
| `port/input/input_record.h`, `input_record.c` | the pad recording |
| `port/input/mouse_look.h`, `mouse_look.c` | the mouse capture rule, Escape's button, whether Start opens the pause menu (the page shortcuts), photo mode's look accumulator |
| `port/input/mouse_camera.h`, `mouse_camera.c` | the mouse camera's speed and range for the game's hand camera |
| `port/input/pointer.h`, `pointer.c` | the mouse pointer in the menus |
| `port/input/touch.h`, `touch.c` | the touch overlay's input mapper |
| `port/input/key_hold.h`, `key_hold.c` | a key pressed and let go before the game read the pad, kept down until that read |
| `port/input/pad_hold.h`, `pad_hold.c` | the same for a controller's buttons, triggers and stick directions, several presses one after the other |
| `port/input/pad_kind.h`, `pad_kind.c` | the kind of controller pressed last (`ico_input_last_pad_kind`): SDL's gamepad types mapped, for the button pictures; whether the last press came from a pad (`ico_input_last_press_from_pad`) |
| `port/input/trigger_stages.h`, `trigger_stages.c` | Trigger stages: each analog trigger's half pull and full pull, per pad, their merge, the capture on release, the log line's text |
| `port/input/trigger_feel.h`, `trigger_feel.c` | the resistance step on a DualSense's staged trigger: the 47-byte effects packet, the gate, the change-only sending per slot, the clear at close and quit, the rumble's re-send after a packet |
| `port/input/pad_caps.h`, `pad_caps.c` | what each connected controller can do, one record a gamepad slot: SDL type, RGB light, connection, trigger kinds, trigger rumble; the any-pad queries and the `ICO_PAD_FAKE` test fake |
| `port/input/pad_light.h`, `pad_light.c` | the light bar: the colour of a controller's RGB light from the game state, one step a Main tick, and the sender's rules per pad slot (see [The light bar](#the-light-bar)) |
| `port/input/touch_edit.h`, `touch_edit.c` | the layout edits (per posture and control), their config text and rails, and the layout editor's state machine |
| `port/input/CMakeLists.txt` | `ico_input` and the input tests |
| `port/input/test/` | the input unit tests |

Everything except `input_sdl.c` is plain C with no SDL, so the [headless
build](ARCHITECTURE.md#terms) and the tests link it (`port/input/input.h`, header comment;
`port/input/CMakeLists.txt`).

The layers, from the device to the game: `input_sdl.c` samples the devices into a raw snapshot
(`IcoInputRaw`), `bindings.c` turns it into a virtual pad (`IcoVirtualPad`), `pad_host.c` into
the DualShock 2 read buffer, and the game's own pad configuration (`ico2/fumi/ios/pad.c`,
unchanged) sits on top (`port/input/input.h`, header comment).

## Devices

`port/input/input_sdl.c` is the device layer of the [window build](ARCHITECTURE.md#terms); the
window (`port/platform/window_host.c`) drives it (`port/input/input_sdl.h`, header comment):

- `ico_input_sdl_init(path)` builds the scancode table from `keys.def`, loads the bindings from
  `config.toml` in the [user folder](ARCHITECTURE.md#terms) (defaults when the file is missing:
  `input: no <path>, default bindings`), opens the gamepads already plugged in, looks for a direct
  touch screen, and plugs the live pad into libpad (`ico_input_set_live(1)`).
- `ico_input_sdl_event(e)` takes one SDL event: keys by scancode, mouse buttons (SDL's middle
  and right swapped to the port's 2 right, 3 middle), motion, wheel, fingers, gamepad hotplug
  (`input: gamepad slot N "<name>" (<what it can do>)`, then, once a connection, the button
  pictures Auto shows for it and why, with the pad's USB or Bluetooth vendor and product ids:
  `input: gamepad slot 0: Auto button pictures GameCube (SDL gamepad type gamecube, ids
  057e:0337, kind GameCube)`, and `, by its ids` after the kind when the id table chose it; `input: gamepad slot N "<name>" removed`). Focus loss and going to the background release what is held.
  A key whose press and release both come before the next read of the pad (in one pump: a
  quick tap when the game makes few pictures a second, or Android's injected keys, whose down
  and up come milliseconds apart) is kept down until the game's next read of port 0 after its
  press (`port/input/key_hold.c`; `ico_input_pad_reads`, `pad_host.c`'s count of `scePadRead`),
  so the game sees it once, as a pad's press held that long; a key no read took in time (below)
  is let go. Lines: `input: a key pressed and let go between
  two reads of the pad kept down for the game's next read (N so far)` (the first 8, then every
  100th), `input: a short key press dropped: no read of the pad in time (N so far)`.
- A controller's press that came and went between two reads (`port/input/pad_hold.c`, one
  `IcoPadHold` a slot): the button and axis events go to it as they arrive, and the sample takes the
  buttons' state from it. A state is given until one read of the slot's port has seen it (port 0 for
  slots 2 and up), then the next that arrived, so press, release, press between two reads is a press,
  a release and a press over the next three; with nothing waiting it is the polled state. It is kept
  per source: every button, each trigger at half and through its stages (a full pull that came and
  went is one press of it) and each stick direction bound as a button. The sticks' and triggers' own
  values stay the latest, so a flick of a stick that is not bound as a button can still fall between
  two reads. A kept press must not act long after it was made, so it has bounds: one that no read took
  is dropped once it is over 0.5 s old and two samples have gone by without a read, or after 30
  samples (`ico_input_hold_over`, `port/input/input.h`: 30 vsyncs at full speed, in time as well
  because one pump may take 250 ms or block for seconds in a disc read; two samples so that one tap
  still reaches reads that are 0.5 s apart); one that came behind others is left out once it is over
  0.5 s old, and at most five states of a source wait (a release and a double tap), so mashing faster
  than the reads runs on for 0.5 s and one read at most after the player stops. The keyboard's and the
  touch screen's kept presses have the first bound too. Focus loss and a controller's removal drop
  what waits, and so does a save state's load (`ico_input_state_loaded`), with every press whose event
  is from before it; a button still held is held after it. A progress screen over the game or a
  renderer switch (`ico_input_sdl_covered`) drops, at the first sample after it, every press of a
  controller, a key, the touch screen or the mouse made under it, and a controller's button or a key
  pressed under it and still down counts only once it is let go and pressed again (a Cross tapped
  while the graphics are changed must not choose Revert). The menus read the pad through the same
  `scePadRead`, and the remap screen's capture and the shortcuts find their presses in the same
  sample, so theirs are kept too. The pad recording writes what the game read
  (`ico_input_record_sample` in `scePadRead`): a kept press is in it at the tick that read it, the
  format is unchanged, and a replay takes nothing from the hold. Lines (the first 8, then every
  100th): `input: a controller's press (a button, a trigger or a stick push) let go between two reads
  of the pad kept for the game's next read (N so far)`, `... behind others, faster than the game reads
  the pad, left out`, `... dropped: the game did not read the pad in time, or a screen or a loaded
  state came between`, and `input: a screen covered the game: what was pressed under it does not reach
  the game (N so far)`. How many were left out and dropped in a 10 s block is in the presses' line
  ([PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#presses-the-game-never-saw)).
- `ico_input_sdl_update()` runs once per vsync: sample up to 8 gamepads (buttons as 0 or 1, the
  triggers as 0..1; one snapshot per pad, `s_pad_raw`, and one with every pad merged by maximum
  and the sticks by the largest magnitude for the remap screen and the start sources), record
  the gamepads' new presses for the remap screen, take the mouse motion and the time since the
  last snapshot, run the binding step for the first player (slot 0's pad with the keyboard and
  the mouse; with the keyboard for player 2 on, without Yorda's keys) and again for the second
  (slot 1's pad, keyboard and mouse off in a copy of the bindings, merged with Yorda's keys while
  that switch is on: [below](#the-keyboard-for-player-2)), add Escape's button, merge the touch overlay's pad into the first, and hand the
  two pads to libpad (`ico_input_set_vpad`, `ico_input_set_vpad_for_port`); then send the
  rumble, each slot its port's motors (slots 2 and up follow port 0).
- Gamepad slots (`open_pad`, `pad_slot`): slot 0 is the first player's pad, slot 1 the second's
  (libpad port 1, which `ico2/fumi/src/girl_act.c` connects to Yorda while `girlControlMode` is
  set, on every disc: `subGirlControl` and its 2001 arms), slots 2..7 drive no port. A pad keeps its slot across a reconnection by serial, then
  path, then a GUID no other known pad shares; a different pad plugged in while a player's slot
  stands empty takes that slot. The log names the slot and what the pad can do
  ([below](#what-each-controller-can-do)).
- The kind of controller pressed last (`ico_input_last_pad_kind`, `port/input/pad_kind.c`), the
  Button pictures setting's Auto ([BUTTON_PICTURES.md](BUTTON_PICTURES.md#button-pictures)): every new press of a slot's
  pad (a button, a trigger or a stick past half, as the remap screen's edges are found, per slot)
  reports the kind of that pad's `SDL_GetGamepadType`: Xbox 360, Xbox One and Steam (A B X Y in
  the Xbox places) are Xbox, the Switch Pro Controller and a pair of Joy-Cons Nintendo, GameCube
  GameCube, a single left or right Joy-Con Joy-Con (the Sideways Joy-Con pictures), PS4 and PS5
  PlayStation 4 / 5 (the touchpad picture on Select, shown only while the touchpad is one of
  Select's sources: [BUTTON_PICTURES.md](BUTTON_PICTURES.md#button-pictures)), every other type (PS3, standard, unknown)
  PlayStation. Before the type, the pad's vendor and product ids (`SDL_GetGamepadVendor`,
  `SDL_GetGamepadProduct`) are looked up in `pad_kind.c`'s table (`ico_pad_kind_of_ids`): the
  Stadia controller `18d1:9400` is Stadia, the Amazon Luna controller `1949:0419` (USB),
  `0171:0419` (Bluetooth) and `1949:041a` Luna (SDL 3.2.31's `src/joystick/usb_ids.h`
  `USB_VENDOR_GOOGLE`, `USB_PRODUCT_GOOGLE_STADIA_CONTROLLER`, `USB_VENDOR_AMAZON`,
  `USB_PRODUCT_AMAZON_LUNA_CONTROLLER`, `BLUETOOTH_VENDOR_AMAZON`,
  `BLUETOOTH_PRODUCT_LUNA_CONTROLLER`, and `controller_list.h`'s `0x1949, 0x041a` "Amazon Luna
  Controller"; SDL types both pads as an Xbox 360 or standard pad, so only the ids tell them
  apart), and the NVIDIA SHIELD controller `0955:7210` and `0955:7214` (`USB_VENDOR_NVIDIA`,
  `USB_PRODUCT_NVIDIA_SHIELD_CONTROLLER_V103` and `_V104`, the two ids of
  `SDL_IsJoystickNVIDIASHIELDController` in `SDL_joystick.c`) and `0955:b400`
  (`controller_list.h`'s "NVIDIA Shield streaming controller") NVIDIA SHIELD. The Amazon Fire TV game controller has no id SDL knows, so its set is chosen by hand; a
  key
  press, a mouse button and a finger down on the touch screen report PlayStation. Before any press,
  and in the headless build, it is PlayStation. `pad_kind.h` mirrors SDL 3.4.18's
  `SDL_GamepadType` values so the mapping's test needs no SDL; `input_sdl.c` checks each with
  `_Static_assert`. A change writes `input: last pad kind Xbox (was PlayStation; the press:
  xboxone), change 1` (the first 8, then every 100th). `ico_input_last_press_from_pad` says
  whether that last press came from a pad (every report but `keyboard`, `mouse` and `touch`; 0
  before any press and in the headless build): the full-pull pictures follow it
  ([Trigger stages](#trigger-stages)). The buttons are read by position
  (`SDL_GAMEPAD_BUTTON_SOUTH` is Cross on every pad, SDL_gamepad.h's button comment: B on a
  Switch pad, A on an Xbox pad) and the port sets no hint that trades them, so the pictures are
  mapped by position too.

### What each controller can do

When `open_pad` puts a pad in a slot it reads, once, what the pad can do into that slot's record
(`port/input/pad_caps.h` `IcoPadCaps`, filled by `pad_caps_read` in `port/input/input_sdl.c`):

| field | read from | values |
| --- | --- | --- |
| `type` | `SDL_GetGamepadType` | `pad_kind.h`'s `IcoSdlPadType` mirror (`ps4`, `ps5`, `xboxone`, ...) |
| `realType` | `SDL_GetRealGamepadType` | the same values, from the device's GUID: under Steam Input, `SDL_GetGamepadType` of Steam's virtual pad is the type Steam wrote for it (it can say `ps5` for an Xbox-style virtual pad with no light and no trigger effects), the real type is the virtual device's own |
| `rgbLight` | `SDL_GetGamepadProperties`, `SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN` | a light SDL can colour (`SDL_SetGamepadLED`) |
| `connection` | `SDL_GetGamepadConnectionState` | `wired`, `wireless`, `unknown` (SDL's invalid as unknown) |
| `trigger[2]` | `SDL_GetGamepadBindings`: the bindings whose output is `SDL_GAMEPAD_AXIS_LEFT_TRIGGER` / `RIGHT_TRIGGER` | `axis` (bound to an axis input: an analog pull), `button` (a button or hat input: on or off, as a Switch Pro Controller's or a Joy-Con's), `none` (no binding); an axis binding wins over a button one |
| `triggerRumble` | `SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN` | rumble motors in the triggers |

The record is cleared when the pad's slot closes (`close_pad`, and every slot at
`ico_input_sdl_shutdown`) and replaced whole by the slot's next pad. The bindings array SDL
returns is freed at once (`SDL_free`). The types and the triggers are read only at the open; the
properties (light, trigger rumble, connection) can be read again: `ico_input_sdl_pad_caps_refresh(slot)`
(`port/input/pad_caps.c` `ico_pad_caps_refresh` keeps the rest of the record). SDL 3.4.18 raises
no event when a property is set after the open (its gamepad events: added, removed, remapped,
the touchpad, sensors, update complete, Steam handle), so the device layer re-reads on
`SDL_EVENT_GAMEPAD_REMAPPED` only, and a feature that needs a property set later (a Bluetooth
pad's light) calls the refresh itself a bounded number of times after the open. With SDL's
default enhanced reports the PS4 and PS5 drivers set the light before the open returns, over USB
and Bluetooth (read in SDL's source, not on hardware), so the refresh is a safety net. A change
writes one line, `input: gamepad slot N now (<the record>)`.

The slot's line carries the record:

```
input: gamepad slot 0 "DualSense Wireless Controller" (type ps5, wireless, light rgb, triggers axis/axis, trigger rumble no)
```

(`port/input/pad_caps.c` (`ico_pad_caps_text`): `light rgb` or `light none`, the triggers left
then right; `type ps5 (real xbox360)` when the two types differ). The pads SDL has connected at start are opened just before the start's summary line
(`ico_input_sdl_open_pads`, called by `port/platform/window_host.c` and again, without effect,
by `ico_input_sdl_init`), so the summary names each pad with the same text, whole or not at all,
the ones that do not fit counted (`ico_pad_caps_join`;
[PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-summary-line)).

The queries over every connected pad (`port/input/pad_caps.h`): `ico_pad_caps_any_rgb_light`,
`ico_pad_caps_any_axis_trigger` (either trigger on an axis) and `ico_pad_caps_ps5_slots` (bit n:
slot n's real type is PS5, so a Steam virtual pad that only reports PS5 is not counted). The window build exports them as `ico_input_sdl_light_present`,
`ico_input_sdl_axis_trigger_present` and `ico_input_sdl_ps5_slots` beside
`ico_input_sdl_touch_present`, in the `int (*)(void)` form a Settings row's query hook takes
(`port/input/input_sdl.h`); `ico_input_sdl_pad_caps_text(id, ...)` gives one open pad's text.
`ico_input_sdl_light_present` decides whether Controls > Light bar shows
([The light bar](#the-light-bar)); `ico_input_sdl_axis_trigger_present` shows the Trigger stages
row on Controls (`port/platform/window_host.c`, [below](#trigger-stages)); the slot's `trigger`
kinds decide which triggers are staged.

The test fake: `ICO_PAD_FAKE` in the environment makes pads appear connected without SDL, in the
pattern of the renderer's `ICO_VK_FAKE_*` device fakes (read at the first call into
`pad_caps.c`, `ico_pad_caps_reset` re-arms it; `ico_pad_caps_apply_fake` takes the same text
directly). Pads are separated by `,`, a pad's words by `+`: a type name as above, `light`,
`axis` or `button` (both triggers), `wired` or `wireless`, `rumble`, `real_` and a type name
(the real type where it differs; without it the real type is the type). The pads fill slots 0, 1,
... in order, and a pad opened later in one of those slots replaces the fake one. The log says
`input: ICO_PAD_FAKE=ps5+light+axis: 1 pad faked from slot 0`; an unknown word is named and
ignored. Example: `ICO_PAD_FAKE=ps5+light+axis+wireless,ps5+real_xbox360+axis` (a DualSense and a Steam
virtual pad reporting PS5).

Rumble: libpad maps the game's actuator bytes through `scePadSetActAlign`'s table (the small
motor on or off to 0xFFFF, the large motor's level times 257; `port/input/pad_host.c`
(`ico_pad_rumble_map`)); the device layer sends them to every open gamepad for 250 ms, re-issued
every 8 vsyncs while running, zero with `[input] rumble = false`, and with no controller to the
phone's vibrator (`port/input/input_sdl.c` (`send_rumble`)).

### The light bar

A controller with an RGB light that SDL can colour (the capability record's `rgbLight`, above,
never the pad's type: a Steam virtual pad can report `ps5` with no light) shows a colour that
follows the game. `[input] light_bar` (default `true`, the Controls page's Light bar row) turns
it off. Two parts, both in `port/input/pad_light.c` with no SDL:

The colour: `ico_pad_light_step` takes one Main tick of game state (`IcoPadLightIn`) and gives one
colour; it is deterministic per tick. `port/platform/host_loop.c` (`pad_light_poll`) steps the
program's copy (`ico_pad_light_host_step`) once for each new Main tick, after the achievements'
poll took the snapshot, with the tick `ico_gs_pad_light_in` (`port/game/gamestate.c`) fills from
`port/include/ico_gamestate.h`'s queries. The step is active while the snapshot is valid, the
boy's act is readable, the game is not paused (`systemStatus[5]`) and the stage is not the title;
an inactive step returns the last colour and does not advance time, so the title, movies, loads,
the game's pause menu, the port's menus, photo mode and the model viewer hold the light where it
was. The one exception is a game over: the game-over screen's layout sets `systemStatus[5]` on its
first call (`ico2/common/src/layout_action.c` `la_game_over_continue` and its two older copies),
so the game counts as paused from about a fifth of a second after the event for the whole
Continue / Quit screen; while a game over runs, an inactive step still advances its fade, so the
light reaches off on that screen on time. The states, first match wins:

| state | colour | source |
| --- | --- | --- |
| game over | fades from the current colour to off over `ICO_PAD_LIGHT_GAME_OVER_FADE_MS` (on the paused game-over screen too), then off until the next stage entry (Continue, New Game, a load through the game's own Load) or an exact state load | `ico_gs_game_overs()` (`ICO_GS_EV_GAME_OVER`) |
| taking a hit | `ICO_PAD_LIGHT_RED` at full for `ICO_PAD_LIGHT_HIT_MS`, then the state under it at once | `ico_gs_boy_hits()`: every blow that reaches the boy, whatever his act makes of it (a guard, a flinch, the down act), counted at the tick's snapshot (below) |
| idol doors opening | `ICO_PAD_LIGHT_BLUE_WHITE` flickering through `ICO_PAD_LIGHT_FLICKER_PCT`, a level every `ICO_PAD_LIGHT_FLICKER_STEP_MS`, until the scene has held the boy and let him go, the stage changes, an exact state load, or `ICO_PAD_LIGHT_IDOL_MAX_MS`; then a cross-fade | `ico_gs_spot_checkpoints()`: CheckPoint's signal (`ICO_GS_EV_CHECKPOINT`) while the disc's spot flag is up (`region.h` `gflag_ckpt_spot`, set by `scpSekizouCheckPoint`), and only with Yorda present; the hold is `scpBoyControlReadDisable` (`ico_gs_boy_control_off()`) |
| saving on a couch | `ICO_PAD_LIGHT_WHITE` swelling from the state under it to full and back over `ICO_PAD_LIGHT_SAVE_MS` | `ico_gs_saves()` (`ICO_GS_EV_SAVE_DONE`) |
| Yorda carried off | `ICO_PAD_LIGHT_RED` pulsing between `ICO_PAD_LIGHT_PULSE_MIN_PCT` and full, one `ICO_PAD_LIGHT_PULSE_MS` period (fixed: the game state has no sink depth) | `ico_gs_yorda_captured()` |
| holding Yorda's hand | `ICO_PAD_LIGHT_WHITE` at full | `ico_gs_yorda_held()` |
| Yorda present, not held | `ICO_PAD_LIGHT_WHITE` at `ICO_PAD_LIGHT_PRESENT_PCT` | `ico_gs_yorda_present()` |
| Yorda not with the boy | `ICO_PAD_LIGHT_AMBER` at `ICO_PAD_LIGHT_AWAY_PCT` | otherwise |

The hit: every blow on the boy passes `AttackMail` (`ico2/omori/src/attackhit.c`, each disc's
copy), which sets his `Act.attacker` and `Act.hitGroup` together and mails him 13; his
`_ACTCorrectMsg` (`ico2/fumi/src/commonact.c`) then makes it his guard (Automatic guard, a blow from
the front), a flinch (the DAMAGE act: a blow without the attack row's down bit, such as a Shadow
whose kind has a "Low" battle type in `enemyKind`, or the Queen's ball outside her room) or the down
act. The snapshot reads the pair (`IcoGsSnapshot.boy_attacker`, `boy_hit_group`) and the tick
counts a pair it has not seen as a blow (`gamestate.c` `blow_watch`): the game clears `attacker`
only while he stands, walks or runs (`ACTGame_BeforeFunc`), and `AttackGenerate` refuses a second
blow with the pair he holds, so a held pair is the same blow; the pair is kept over ticks his object
cannot be read and taken as it is at an exact load. The down act's hook (`ico_gs_knockdown`) counts
no blow: the light once counted only there and so missed every guarded blow and every flinch. Two
blows in one tick are one flash. A hit while Yorda is carried off shows the same red as the pulse's
peak.

The events are counters: a rise between two steps starts the event, so a backlog of ticks loses
none, and the first step after the program starts only takes the counts. The last four rows are
states: a change between them cross-fades over `ICO_PAD_LIGHT_CROSSFADE_MS`, as does the return
from the idol doors and from a game over.

An exact save-state load replaces the game's memory without a stage entry, so
`port/game/state_host.c` calls `ico_pad_light_host_rebase` right after `ico_gs_rebaseline`, with the
loaded game's tick: the counters are taken as they are (a counter that differs across the load is
no hit, save, idol door or game over), the hit's flash, the idol doors' flicker, the couch save's
swell and the game over end, and the loaded state's colour follows by a cross-fade from what was
shown. A state taken on the game-over screen (the snapshot's `gameover_layout_flag`, set at the
switch to that screen and cleared at the next scene) loads with the light off, as the screen left
it, until the next stage entry. On the June 2001 demo, whose death paths do not set that flag, such
a state loads with the state's colour instead. A load through the game's own Load, Continue and New
Game come through a stage entry, which ends the game over and the flicker as before.

The spot flag is up at five checkpoints that are not idol doors
(`ico2/script/src/`): `e3.c:1873` (`actE3CageFallDemo`, which raises it by hand) and `st13c.c:1685`
(`actSt13cCageFallChk`, the cage room's cutscene, by hand), and through `scpSekizouCheckPoint`
`e3.c:3390` (`actE3CapsuleChk`), `st22a.c:206` (`actSt22aIntroChk`, the Cliff's intro) and
`st25a.c:406` (`actConte11`, the Queen stage's conte 11). Requiring Yorda present keeps out the
ones she is absent from. Nothing the game state holds tells them from the doors at the signal: the
doors are the `scpSekizou` copies (`script.c`) and the stages' `*SekizoChk` threads, which wait for
Ico and Yorda near the idol, and not every one of them sets `scpBoyControlReadDisable` before the
checkpoint (the June 2001 copies, `actE3St09aSekizoChk`). Telling them apart exactly needs a signal
from those threads, an `ico2/` edit; the light makes none: those threads wait in loops, and an edit
there would make older save states fall back to their checkpoint.

The sender: `ico_pad_light_send` (called by `port/input/input_sdl.c` `send_light` once a pump, with
`SDL_SetGamepadLED` behind the send function) gives each slot whose record says RGB light the
current colour, only when the 8-bit colour changed, at most once every
`ICO_PAD_LIGHT_SEND_MIN_MS`; a pad newly opened gets the colour at its first pump. A failed send
stops that slot until the pad reconnects. A Bluetooth pad may report its light after the open:
after a connect without one the device layer re-reads the record (`ico_input_sdl_pad_caps_refresh`,
SDL's `SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN` and the connection; silent unless they changed)
`ICO_PAD_LIGHT_CAPS_CHECKS` times, `ICO_PAD_LIGHT_CAPS_EVERY_MS` apart, then stops with one line.
The re-reads run only while `light_bar` is on: with it off a pad is never read again and nothing is
logged; turned on, the next re-read comes `ICO_PAD_LIGHT_CAPS_EVERY_MS` later and the count goes
on from where it was. (With Light bar off, a pad that reports its light only late keeps the row
hidden until it reconnects.)

Off and quitting: with `light_bar = false` nothing is sent; turning it off sends, and quitting
sends, `ICO_PAD_LIGHT_RELEASE`, which is `ICO_PAD_LIGHT_LEAVE_AS_IS`: nothing, the light keeps the
last colour the game gave it until SDL or the system sets another (SDL resets nothing when a pad
closes; a DualSense shows its player colour at the next connect). Turning it on again resends at
once.

The figures (`port/input/pad_light.h`):

| constant | value | what |
| --- | --- | --- |
| `ICO_PAD_LIGHT_RED` | `0xFF2010` | a hit; Yorda carried off |
| `ICO_PAD_LIGHT_BLUE_WHITE` | `0xB0E0FF` | the idol doors |
| `ICO_PAD_LIGHT_WHITE` | `0xFFF4E0` | a couch save; Yorda held; Yorda present |
| `ICO_PAD_LIGHT_AMBER` | `0xFF9A3C` | Yorda not with the boy |
| `ICO_PAD_LIGHT_PRESENT_PCT` | 35 | Yorda present's level, percent |
| `ICO_PAD_LIGHT_AWAY_PCT` | 30 | Yorda away's level, percent |
| `ICO_PAD_LIGHT_CROSSFADE_MS` | 1000 | a change between states |
| `ICO_PAD_LIGHT_HIT_MS` | 300 | the hit's flash |
| `ICO_PAD_LIGHT_SAVE_MS` | 2000 | the couch save's swell, up and down |
| `ICO_PAD_LIGHT_GAME_OVER_FADE_MS` | 2000 | the game over's fade to off |
| `ICO_PAD_LIGHT_PULSE_MS` | 2000 | the carried-off pulse's period |
| `ICO_PAD_LIGHT_PULSE_MIN_PCT` | 25 | the pulse's low point, percent |
| `ICO_PAD_LIGHT_FLICKER_STEP_MS` | 100 | one flicker level |
| `ICO_PAD_LIGHT_FLICKER_STEPS`, `ICO_PAD_LIGHT_FLICKER_PCT` | 8: 100, 55, 90, 100, 35, 80, 100, 65 | the flicker's levels, percent, repeated |
| `ICO_PAD_LIGHT_IDOL_MAX_MS` | 30000 | the idol doors' flicker at the longest |
| `ICO_PAD_LIGHT_SEND_MIN_MS` | 100 | the least time between two sends to one pad |
| `ICO_PAD_LIGHT_CAPS_CHECKS`, `ICO_PAD_LIGHT_CAPS_EVERY_MS` | 10, 1000 | the light's re-reads after a connect |
| `ICO_PAD_LIGHT_SUMMARY_MS` | 60000 | the summary line at most this often |
| `ICO_PAD_LIGHT_RELEASE` | `ICO_PAD_LIGHT_LEAVE_AS_IS` (-1) | what is sent on Off and at quit: nothing |

The colours, the two levels and the four durations of the table are the owner's; the pulse, the
flicker, the idol scene's cap, the sender's figures and the summary's period are the port's
choices.

The flash on the pad: the step turns red at the hit's tick with no fade in; the sender sends a
changed colour at the next pump unless the pad was sent one less than `ICO_PAD_LIGHT_SEND_MIN_MS`
ago, so full red reaches the pad at most that and one pump after the hit, and stays until the first
send after the flash ends, which is at least `ICO_PAD_LIGHT_HIT_MS` less that later (`pad_light_test`
`test_hit_on_pad`, every phase of the pump against the tick, with the colour changing every tick
around the hit). `SDL_SetGamepadLED` hands a changed colour to the driver at once (SDL's
`SDL_SetJoystickLED` passes an unchanged one on at most every `SDL_LED_MIN_REPEAT_MS`, 5000 ms in
`src/joystick/SDL_sysjoystick.h`); the
DualSense and DualShock 4 drivers queue the report for SDL's HIDAPI rumble thread, which writes it,
so the call does not wait for the write (SDL 3.4.18 `src/joystick/SDL_joystick.c`
`SDL_SetJoystickLED`, `src/joystick/hidapi/SDL_hidapi_ps5.c` `HIDAPI_DriverPS5_SetJoystickLED` and
`HIDAPI_DriverPS5_InternalSendJoystickEffect`, `SDL_hidapi_rumble.c`
`SDL_HIDAPI_SendRumbleWithCallbackAndUnlock`). One exception there: a DualSense not yet in SDL's
enhanced report mode makes the first call wait 10 ms (`SDL_Delay(10)` in
`HIDAPI_DriverPS5_InternalSendJoystickEffect`) and then refuses it, which stops the light on that
pad until it reconnects. A colour at a level
is each channel times the percent over 100, rounded.

The log (stderr and the log file): the first colour a pad takes,
`input: light bar: gamepad slot 0 "DualSense Wireless Controller" (wireless) driven, first colour FFF4E0`;
a pad that reported no light at its open and still none after the re-reads (with Light bar on, any pad without one, once per connection, about ten seconds after it connects or after Light bar is turned on; nothing with Light bar off),
`input: light bar: gamepad slot 0 "Xbox Series X Controller" reports no RGB light (SDL's RGB LED property false at its connection and in 10 re-reads 1000 ms apart); the light bar leaves it alone`;
a send SDL refused (the first 8, then every 100th),
`input: light bar: gamepad slot 0 did not take a colour (<SDL's error>); none is sent to it until it reconnects (1 failed so far)`;
and at most once every `ICO_PAD_LIGHT_SUMMARY_MS`, only when a colour was sent or refused in it, the colours each pad took, the longest single `SDL_SetGamepadLED` call and the events the light began,
`input: light bar: in the last 60 s gamepad slot 0 took 34 colours (the longest call 0.04 ms, 0 refused); events begun: 2 hit flashes, 1 idol-door flickers, 0 couch swells`.

While the menus' pointer is free and over a menu, the left mouse button is the pointer's click and
not Cross, so a click off every row never confirms the row the cursor is on; the remap screen's
capture still sees the press (`port/input/input_sdl.c` (`ico_input_sdl_update`)).

## Bindings

`port/input/bindings.c` turns a snapshot into a virtual pad. A binding table
(`IcoBindings`, `port/input/input.h`) maps each of 24 targets (the sixteen buttons in the pad's
bit order, then the eight stick directions) to up to four sources per device: keyboard keys,
mouse buttons (`left`, `right`, `middle`, `x1`, `x2`) and gamepad sources by position in SDL's
gamepad layout (`south`, `leftshoulder`, `dpup`, `lefttrigger`, the extra buttons `misc1` ..
`misc6`, the half-axes `leftx-` .. `righty+`, the full pulls `lefttrigger_full` and
`righttrigger_full`, ...; `gp_names`).

A new target or controller source needs a button picture (`port/ui/pad_glyphs.cmake`) or a row
with its reason in `tools/check_button_pictures_allow.txt`: the `button_pictures` test fails
without one.

`ico_bindings_step` (`port/input/bindings.c`):

- Gamepad: a source is down at half its range or more (the triggers through their stages while
  `trigger_stages` is on, [below](#trigger-stages)); the analog sticks take the radial dead zone
  (`ico_input_deadzone`: shorter than the zone is zero, the rest rescaled from the zone's edge);
  digital stick targets make a vector of length at most 1, merged with the analog stick by
  magnitude.
- Keyboard and mouse: buttons by their rows; the stick directions as digital vectors; while a
  walk key is down the left stick is scaled by `walk_scale`; the mouse camera's stick (below)
  merges into the right stick.
- The gamepad pad and the keyboard/mouse pad merge with `ico_vpad_merge`: buttons ORed, each stick
  the vector with the larger magnitude, a tie to the gamepad's.

The menus get their own button word (`IcoVirtualPad.menu_buttons`): the gamepad's face buttons
and d-pad by position whatever the remap says, and a source moved onto a face or d-pad target
keeps its own default target there (a shoulder moved onto Cross still works as a shoulder); other
sources and every other device as in play (`port/input/bindings.c` (`gp_menu_word`)). It reaches
the game through two bytes of libpad's buffer (below).

`ico_bindings_start_sources` records which devices hold Start; `ico_input_start_source` names
them for the movie player's skip line (`port/input/pad_host.c`, `ico_input_start_source`;
[FMV.md](FMV.md#the-pad-during-movies)).

### The config keys

The keys, their defaults and ranges are in [CONFIG.md](CONFIG.md#input). The defaults are the
same on every platform and live as config text, parsed by the same code as a player's file
(`port/input/bindings.c` (`default_text`, `set_defaults_from_text`)).

The rows live in `[input.kb]`, `[input.mouse]` and `[input.pad]`, one key per target name (`l2`,
`r2`, `l1`, `r1`, `triangle`, `circle`, `cross`, `square`, `select`, `l3`, `r3`, `start`, `up`,
`right`, `down`, `left`, `lstick_up` .. `rstick_right`, `hint`, an action: see below, and the five
shortcuts `state_save`, `quick_save`, `state_load`, `states_page`, `achievements_page`, `fast_forward`: [The
shortcuts](#the-shortcuts)), the value a name, a comma list or an
array of names, or `"none"`; `[input.kb]` also has `walk`. `[input.kb2]` holds Yorda's keys (her
rows' target names, the d-pad's and `walk`, keys only, every row empty by default) and `[input] keyboard_p2`
turns them on ([below](#the-keyboard-for-player-2)). The default rows are in
`default_text` (`ico_bindings_default_text`). Names are case-insensitive and ignore blanks and
underscores, with aliases such as `return`, `grave`, `lshift`, `pgup` (`name_eq`, `key_alias`).
An unknown key or a bad value is logged (`input: ignoring "<key> = <value>" (unknown key or bad
value)`), an unknown name as `input: <key>: unknown key "<name>"` (or `mouse button`,
`gamepad source`), more than four sources as `input: <key>: only the first 4 sources are used`, and
the rest still applies (`ico_bindings_set`, `bind_list`).

`hint` (`ICO_T_HINT`, Ask Yorda for a hint) is the one target that is neither a pad button nor a stick
direction: it has no bit in the pad frame and no default on any device. `ico_bindings_step` only sets
`IcoBindings.hint_down` (a key or mouse button of the row held, or a gamepad source while the gamepad
is on), and `input_sdl.c` hands it to `ico_hint_ask_note` (`port/game/ico_rows.c`) once for each
device snapshot of the first player; player two's step (a copy of the bindings) is not noted. The
game's side is [GAME_FEATURES.md](GAME_FEATURES.md#free-movement-and-ask-yorda-for-a-hint). A press
is therefore not part of a recorded pad (`input_record.c`) and replays do not repeat it.

A new `[input]` switch needs its field in `IcoBindings` (`port/input/input.h`), its default line in
`default_text` and its parse in `ico_bindings_set` (`port/input/bindings.c`), its name in
`scalar_keys` so `config.toml` is read (`port/input/input_config.c` (`apply_keys`)), and its write
in `ico_input_write_bindings`; the `input` test covers the parse, and
[CONFIG.md](CONFIG.md#input) lists the keys.

`port/input/keys.def` lists the keys a binding can name as `KEY(ID, "config name", SDL
scancode)`: physical positions, so WASD stays WASD on any layout. Escape, Android's Back and
Alt+Enter are reserved and not listed, nor are F11 and F12, the window's own keys
([PLATFORM.md](PLATFORM.md#hotkeys-and-dump-zips)); F5 to F10 are listed after the keys that were
there before them, so no key's number changed (`port/input/keys.def`, header comment).

`port/input/input_config.c` applies `config.toml`'s `[input]` keys and `[gameplay] stick_fix`
(`ico_input_apply_toml`), owns the live table the Settings menu's remap screen edits in place
(`ico_input_live_bindings`; a change applies on the next vsync), records every new press for the
remap screen's capture (`ico_input_note_press`, `ico_input_last_press`), binds one source with
swap semantics (`ico_bindings_assign`: one key, one action; the target that loses the source
receives the old row, unless it is a shortcut row, which is left without the source), and writes the tables back through `port/config` for each row or setting
that differs from the default or is already in the file (`ico_input_write_bindings`). It is kept
apart from `bindings.c` so that a build without `config.toml` does not pull in the TOML reader
(`port/input/input_config.c`, header comment). The remap screen itself is [UI.md](UI.md)'s.

### The shortcuts

Six targets after `hint` are actions of the port, not pad buttons (`port/input/input.h`,
`ICO_T_SHORTCUT_FIRST` .. `ICO_T_SHORTCUT_FIRST + ICO_T_SHORTCUTS - 1`): `state_save` (on the
pause menu), `quick_save` (in play too), `state_load` (all three save states' slot 1, one constant:
`port/platform/state.h` `ICO_STATE_SHORTCUT_SLOT`), `states_page` (the Save states page),
`achievements_page` (the Achievements page) and `fast_forward` (Game speed on and off,
[DISPLAY.md](DISPLAY.md#game-speed)). Their defaults are `[input.kb]` `state_save = "F5"`,
`quick_save = "F7"`, `state_load = "F9"`, `states_page = "F6"` and `fast_forward = "F8"`; the Achievements page has none, and no shortcut has a
mouse or gamepad default (`default_text`). Options > Controls > Remap controls lists them under the
heading "Shortcuts" ([UI.md](UI.md)). A file that never changed them gains no line: the writer
writes a row only when it differs from the default or the file names it (`ico_input_write_bindings`).
`quick_save` came later than the other rows: a file with no `kb.quick_save` line that gives F7 to
another action, to `walk` or to Yorda's keys keeps that, and the row has no key
(`port/input/input_config.c` `late_row_default`: `input: quick save has no key: ...`).
`fast_forward` and its F8, later still, follow the same rule.
Yorda's keys have no shortcut rows (`ico_kb2_row_read` refuses them: `input: ignoring
"kb2.state_save" ...`).

Delivery, as for the hint:

- `ico_bindings_step` sets `IcoBindings.shortcut_down`, bit n for a held source of shortcut n: the
  gamepad's while the gamepad is on, the mouse's while the mouse is on, and the keyboard's always,
  whatever `[input] keyboard` says (F5, F9 and F6 worked with the keyboard off when they were
  fixed keys, so they still do). `shortcut_pad_positional` bit n says every held source of it is a
  gamepad source whose default target is a face button or the d-pad (`gp_default_target`,
  `POSITIONAL_BITS`). A shortcut has no bit in the pad frame or the menus' word: a gamepad source
  bound to a shortcut alone gives the menus nothing, except a face or d-pad source, which the menus
  always read by position (`gp_menu_word`).
- `input_sdl.c` hands the bits of the first player's step (the keyboard, the mouse and slot 0's
  pad, `ico_kb2_player1_raw`) to `ico_shortcuts_note` (`port/input/shortcuts.c`), which latches the
  press edges; player two's step works on a copy of the bindings and is never noted, so the second
  controller never fires a shortcut.
- The window's main pump takes the latch after `ico_input_sdl_update`
  (`port/platform/window_host.c` (`shortcut_dispatch`), which hands it to
  `port/platform/window_shortcuts.c` (`window_shortcuts_act`); [PLATFORM.md](PLATFORM.md#hotkeys-and-dump-zips)).

The rules: nothing while `ui_settings_shortcut_blocked` gives a reason (Remap controls waiting for
a press or in the ticks after one, the touch layout editor, the game's Button configuration
screen); outside play (`ico_start_opens_pause` 0) a press whose bit is positional is dropped, so a
face button or d-pad direction given to a shortcut keeps its menu meaning in the menus; one save or
load at a time (while a save in play is under way or a request waits for its poll every other press
is dropped, and of two saves or loads in one step the first row's acts alone); Save state then goes
to `ico_state_request_save`, refused off the pause menu with a notice that names Quick save; Quick
save goes to `ui_state_key_press` (`port/ui/settings_states_key.h`: in play a pause of a
few ticks with the menu not drawn, the save there and play again) and Load state to `ico_state_request_load_key`, whose own rules and notices
decide ([PLATFORM.md](PLATFORM.md#the-save-state-quick-save-and-load-state-shortcuts)); the two pages go to `ui_settings_states_key` /
`ui_settings_achievements_key`, and when that asks for Start (in play) the window taps it through
the Escape latch (below). Fast forward goes to `ico_game_speed_toggle` (`port/game/game_speed.h`) in
play and is dropped elsewhere (`shortcut: Fast forward ignored: the game runs faster in play only`). On Android the pages open as on a computer (a controller's button, or a
hardware keyboard's key).

The log lines: `input: shortcuts: save state F5, quick save F7, load state F9, save states page F6,
achievements page none, fast forward F8` at start and after a remap that changed them is saved (keys by name, `mouse <button>`,
`pad <source>`, several joined by ` / `; written only when the text changed:
`ico_shortcuts_log`); `input: shortcut <name> pressed (<keyboard|mouse|pad> <source>) (<n> this
run)` for each press; `shortcut: <Name> ignored: <why>` for a press dropped by the rules above; the
pages' own `shortcut: Save states page ...` and `shortcut: Achievements page ...` lines
([UI.md](UI.md)). Each kind: the first `ICO_SHORTCUT_LINES_FIRST` (8), then every
`ICO_SHORTCUT_LINES_EVERY`-th (100).

### The keyboard for player 2

Two players on one keyboard: Ico's player on the keys of `[input.kb]`, Yorda's on her own, for the
game's two-player mode (Settings > Gameplay > Players 2, `girlControlMode`, which reads Yorda's
pad from libpad port 1: [GAME_FEATURES.md](GAME_FEATURES.md#players-on-the-2001-discs)). A second
controller does not turn two-player on; it only makes port 1 connected. So the keyboard's second
player only has to feed port 1 and make it connected (`port/input/kb2.c`):

- The switch: `[input] keyboard_p2` (`IcoBindings.keyboard_p2`, default off: a keyboard is on
  every computer and cannot be told apart by being plugged in), the Settings > Controls row
  Keyboard for player 2 ([UI.md](UI.md#remap-controls)). Off, nothing below happens and both
  pads are what they were before the switch existed (`input` test).
- Yorda's table: `IcoBindings.kb2` (a row of keys per target) and `walk2`, `[input.kb2]`, empty by
  default; a line is written only for a row that holds a key or that the file already names
  (`ico_input_write_bindings`), so a config nobody bound a key for Yorda in comes back byte for
  byte. `ico_kb2_assign` binds one key to one of her rows and takes it off her others; Ico's
  table is not touched. A key captured for one of Ico's rows leaves every
  row of hers (`ico_kb2_release`, from `ui__kb2_assign`: one key, one player), logged as
  `settings: remap controls: G taken for Ico, off Yorda's keys (1)`, with the switch on or off (kept
  with it off, the key would be masked from Ico once the switch is on again). A `[input.kb2]` line is read only for her rows and the d-pad's four
  (`ico_kb2_row_read`: the European disc reads her d-pad, a hand-written line only); any other
  target is ignored with `input: ignoring "kb2.start" (Yorda's keys: the game reads no start
  from her pad; her rows are the left stick, walk, Cross, Circle, Triangle, Square, R1 and the
  d-pad)`, so a hand-written row her pad does not read cannot take a key from Ico.
- The feed: `ico_kb2_player2` steps the second controller as before (Ico's gamepad table, keyboard
  and mouse off) and, with the switch on, steps Yorda's rows as a keyboard's (no gamepad, no mouse)
  on the shared key state and merges the two (`ico_vpad_merge`). The mouse stays Ico's.
- The conflict rule: with the switch on, `ico_kb2_mask` lets go of every key in Yorda's table in
  the copy of the keys Ico's step reads, so a key given to her stops driving him (the request's
  layout, Yorda on W A S D and Ico on the arrows, is a matter of binding). The start sources
  (the movie skip's log) still read every key.
- Port 1's presence: `ico_kb2_port1_present`: a second controller, or the switch on with at least
  one key in her table; on with none bound is not connected. A change is logged: `input: keyboard
  for player 2: on, 6 keys for Yorda, port 1 connected (keys)`, `input: keyboard for player 2: on,
  no keys for Yorda, port 1 not connected`, `input: keyboard for player 2: off, port 1 connected
  (second controller)` (the first answer only when the switch is on or a controller is there).
- Walk: a key gives the stick at full deflection, and the game counts a stick under 0.99 as walking
  (`ico2/fumi/src/girl_act.c` `subGirlControl` and its arms, the walk timer: `stick.mag < 0.99f ||
  (pad.now & 0x20)`), so Yorda also walks while her Circle is held; her walk keys (`kb2.walk`)
  give the stick at `walk_scale` as Ico's walk key does, a walk without Circle's other effects
  (her Circle is read for more than the walk, below).

Her rows on the remap page (`ico_kb2_rows`) are the inputs the game reads from her pad, on every
disc (the European body and the `_ntsc`, `_aug6`, `_jun26` arms):

| input | read at |
| --- | --- |
| left stick | `girl_act.c` `subGirlControl`: `iosPadGetStick` mode 0 (the European body with `debug_stick_simulate`, the arms with 0), its direction and size, `stick.y` in mode 38 (the ladder) |
| walk | the stick's size under 0.99 (the walk timer above; `commonact.c` `_ACTCommonMailTest`) |
| Cross (0x40) | `subGirlControl` modes 29 and 28 (a press: the jump back from a ledge) |
| Circle (0x20) | the walk timer while held; mode 15 (a press); `act-wish.c` `ACTGetWish_FromPad`'s wishes on it; `act-game.c` `ACTGame_CommonLoop` (`pad.trg & 0xF0`) |
| Triangle (0x10) | `subGirlControl` mode 29 (a press); `ACTGetWish_FromPad`: her two Players 2 wishes only while it is held, and its press wishes; `ACTGame_CommonLoop` (`0xF0`) |
| Square (0x80) | `ACTGetWish_FromPad` (a press: wish2 bit 44, for any actor); `ACTGame_CommonLoop` (`0xF0`) |
| R1 (0x08) | `subGirlControl`'s end (European: `flags20` bit 26 while held, for the boy's look); the arms' `subBoyCollision_<disc>` read her `pad.now & 8` themselves; `ACTGetWish_FromPad`'s hold wishes; never the hand-off (`_ACTCommonMailTest`'s toggle half is the boy's with Players 2) |

Not read from her pad: L1, L2, R2, L3, R3, Select and Start (the pause menu reads pad 0), and the
right stick (her pad is read with mode 0 only). The d-pad moves her on the European disc only, when
her stick is centred (`iosPadGetStick`'s `simulate`, `debug_stick_simulate` set at boot by
`ico2/common/src/debug.c` `debug_VariableInit`), as her stick keys do; it has no row. Her Square's
press is read, but no mode of hers is known to answer wish2 bit 44.

### Trigger stages

`[input] trigger_stages` (default `false`; Settings > Controls > Trigger stages) makes each analog
trigger two inputs (`port/input/trigger_stages.h`, header comment):

- the half pull, the plain names `lefttrigger` / `righttrigger`: on from `ICO_TRIGGER_HALF_ON`
  0.20, off at `ICO_TRIGGER_HALF_OFF` 0.10, so it stays on through the full pull;
- the full pull, `lefttrigger_full` / `righttrigger_full` (`ICO_GP_LTRIGGER_FULL`,
  `ICO_GP_RTRIGGER_FULL`): on from `ICO_TRIGGER_FULL_ON` 0.90, off at `ICO_TRIGGER_FULL_OFF`
  0.80. It is never on without the half pull.

Both thresholds are inclusive (on at `>=` the on value, off at `<=` the off value; NaN is
released; `port/input/trigger_stages.c` (`hyst`)). The device layer logs them once each time the
option goes on, at start or from the menu (`port/input/input_sdl.c` (`ico_input_sdl_update`)):

```
input: trigger stages on: half pull on at 0.20, off at 0.10; full pull on at 0.90, off at 0.80 (analog triggers only)
```

Off, nothing is staged: every trigger name, the `_full` ones included, reads at half (0.5) as
before the option existed, so a `_full` name in a file behaves as the plain trigger; the `trigger_stages`
test sweeps both triggers 0..1..0 in steps of 1/256 through `ico_bindings_step` and compares every
frame's pad with the option absent.

Only a trigger on an axis is staged (the slot's `pad_caps.h` record, `trigger` `axis`,
[above](#what-each-controller-can-do)). A trigger that is a button on the pad (a Switch Pro
Controller's ZL and ZR) gives both names together at half. The state is kept per slot and per
trigger (`IcoTriggerStages`, reset when a pad opens or closes in the slot) and sampled from that
pad's own value in `sample_pads` (`ico_trigger_stages_sample`, into the pad's snapshot's
`IcoInputRaw.stage`). The merge rule: the merged snapshot's bits are the OR of each pad's own bits
(`ico_trigger_stages_merge`), never a stage of the merged (largest) value, so one pad's half pull
and another pad's resting noise never add up to a full pull, and only a pad that crossed a
threshold itself turns a stage on. The merged snapshot is built by `ico_input_raw_merge_pad` and
feeds only the remap screen's capture and the start sources. Player 1 steps with slot 0's buttons,
triggers, sticks and stage bits (`ico_kb2_player1_raw`, with the merged keyboard and mouse) and
player 2 with slot 1's (`ico_kb2_player2`); a pad in slots 2 to 7 reaches neither player, and a
pad alone in slot 1 drives player 2 only.

Who reads what, with the option on (`port/input/bindings.c`):

| reader | word | the plain trigger | the full pull |
| --- | --- | --- | --- |
| Ico's actions (`iosPadConfCustom`, `ico2/fumi/src/boyact.c`) | play word (bytes 2-3) | 0.20 | 0.90 |
| Yorda with Players 2 (port 1's play word) | play word | 0.20 | 0.90 |
| the menus, the Options pages, the pause menu | menus' word (bytes 20-21) | 0.20 | 0.90 (on a non-face target) |
| photo mode (`port/ui/photo_ui.c`, `pad[0]`) | menus' word | 0.20 | 0.90 (on a non-face target) |
| the model viewer (`port/game/model_viewer.c`, `pad[0]`) | menus' word | 0.20 | 0.90 (on a non-face target) |
| the touch layout editor (`port/ui/touch_edit_ui.c`, the menus' buttons) | menus' word | 0.20 | 0.90 (on a non-face target) |
| the camera's zoom on R2 (`ico2/omori/src/camera-ico2.c`, `pad[0].now & 2`) | menus' word | 0.20 | 0.90 (on a non-face target) |

`pad[0]` is filled through the default table by `ExecKeyInput` (`ico2/sugipon/src/keyInput.c`),
and `iosPadRead` gives the default table the menus' word (`ico2/fumi/ios/pad.c` (`iosPadRead`)),
so every reader of the default table takes it. `gp_menu_word` reads the triggers' names through the
same stages as the play word (`ico_trigger_stages_on`): with the menus' word at 0.5 the camera's
zoom, the most used trigger in play, would ignore the half pull the option adds. In the menus a
light pull on L2 or R2 does what a half pull did before, which is the option's meaning there too.
A full pull on a face or d-pad target does nothing in the menus, which go by position (the
full-pull sources have no default target, `gp_default_target`). Nothing is bound to a full pull by
default.

The remap screen's capture, with the option on (`port/input/input_sdl.c` (`note_pad_presses`),
`ico_trigger_capture_step`): a trigger is captured when its pull is released, per pad, as the full
pull's source if the full pull was on at any time during the pull, else as the plain source; the
merged press of the trigger is not noted. Off, a trigger is noted on its press at half as before.
The remap page names the plain triggers "L2 (half)" and "R2 (half)" while the option is on and the
full pulls "L2 (full)" and "R2 (full)" (`port/ui/settings_remap.c` (`ui__pad_source_name`)). The
game's own button pictures and prompts show the PS2 button a source is bound to, never the source,
as for any remap, with one exception: while the option is on and a pad was pressed last
(`ico_input_last_press_from_pad`), a PS2 button whose first gamepad source
(`ico_bindings_pad_first_source`: the first set place of its `gp` row, the one the remap page lists
first) is `lefttrigger_full` or `righttrigger_full` shows that trigger's full-pull picture in the
prompts and photo mode, on any pad and under any Button pictures set
([BUTTON_PICTURES.md](BUTTON_PICTURES.md#the-setting), `ui_settings_pads_frame`).

`trigger_stages` is not a simulation key (`ICO_SIM_KEYS`, `port/platform/sim_keys.c`): a pad
recording keeps the frame after the bindings ([Recordings](#recordings)), so a replay does not
depend on it.

The seam for a resistance step on the trigger: `ico_input_sdl_full_stage_active(slot, trigger)`
(`port/input/input_sdl.h`) is 1 while that slot (0 or 1) holds a pad whose trigger is an axis, the
option is on and a gamepad row holds that trigger's full-pull source
(`ico_trigger_stages_full_bound`). Which pad it is (a DualSense by its real SDL type) is the
caller's to judge from the slot's `pad_caps.h` record: the
[resistance step](#the-resistance-step-on-a-dualsense) below.

### The resistance step on a DualSense

With Trigger stages on and a trigger's full pull bound, a Sony DualSense's trigger pushes back
between the two stages (`port/input/trigger_feel.h`, header comment). No row and no key: it follows
`[input] trigger_stages` and the bindings. Each pump, before the rumble, `input_sdl.c`
(`trigger_feel_update`) hands each player slot (0 and 1) to `ico_trigger_feel_step`: the effect a
trigger wants is the step while `ico_input_sdl_full_stage_active` is 1 for it and the pad is a
DualSense, else none.

**The gate** (`ico_trigger_feel_is_dualsense`): the slot's real type (`pad_caps.h` `realType`,
`SDL_GetRealGamepadType`, from the device's GUID) is PS5 and its vendor id
(`SDL_GetGamepadVendor`) is Sony's, `ICO_TRIGGER_FEEL_SONY_VENDOR` 0x054C. A Steam Input stand-in
can report PS5 through `SDL_GetGamepadType` while its real type is not, and a pad of another make
on SDL's PS5 driver may read the trigger bytes otherwise (SDL `src/joystick/hidapi/SDL_hidapi_ps5.c`
accepts several makers' pads); neither is sent a packet. A DualShock 4 never is: SDL's PS4
driver would read the same bytes as rumble and light. Android never sends one (`input_sdl.c` compiles
the sender out): SDL's HIDAPI is off there by default and its Android joystick driver answers an
effect as unsupported (`src/joystick/android/SDL_sysjoystick.c`, SDL 3.4.18). The return value of
`SDL_SendGamepadEffect` is the last gate (SDL has no capability property for effects): on Linux
without access to the pad's hidraw device SDL falls back to its evdev driver, which refuses, and so
do the Windows XInput, Raw Input and WGI drivers a Steam Input stand-in goes through.

**The packet** (`IcoDsEffects`, `ico_trigger_feel_packet`) is the pad's 47-byte effects block, the
layout of SDL's `DS5EffectsState_t` (`SDL_hidapi_ps5.c`) and Linux's
`dualsense_output_report_common` (`drivers/hid/hid-playstation.c`), with `_Static_assert` on its
size and offsets: byte 0 the enable bits, `ICO_DS_ENABLE_RIGHT_TRIGGER` 0x04 and
`ICO_DS_ENABLE_LEFT_TRIGGER` 0x08; the right trigger's 11 bytes at 10, the left's at 21; every
other byte 0, so byte 1's light, player-light and microphone bits stay clear and the light bar is
left alone. SDL copies the bytes as they are behind its USB report id or its Bluetooth header and
CRC and keeps no copy. A trigger block is a mode byte and ten parameters:

| effect | bytes | constants |
| --- | --- | --- |
| the step ("Weapon": resistance over a section, then it gives way) | `25 04 01 03 00 00 00 00 00 00 00` | `ICO_DS_TRIGGER_WEAPON` 0x25; zones `ICO_TRIGGER_FEEL_START_ZONE` 2 and `ICO_TRIGGER_FEEL_END_ZONE` 8 as the mask `(1 << 2) \| (1 << 8)` little endian; `ICO_TRIGGER_FEEL_STRENGTH` 4 of `ICO_TRIGGER_FEEL_STRENGTH_MAX` 8, sent as strength - 1 |
| none | `05 00 00 00 00 00 00 00 00 00 00` | `ICO_DS_TRIGGER_OFF` 0x05 |

The Weapon bytes are what the Linux tool dualsensectl builds for `trigger right weapon 2 8 4`, and
the zone and strength ranges (start 2..7, end after it up to 8, strength 1..8) are its and John
Klein's `TriggerEffectGenerator`'s; out-of-range values are refused at compile time.

**Against the stages.** The pad divides the travel into ten zones; mapped as `round(position * 9)`
(the `TriggerEffectGenerator`'s adapter), zone 2 is about 22 % of the pull and zone 8 about 89 %,
the nearest zones to the stages' `ICO_TRIGGER_HALF_ON` 0.20 and `ICO_TRIGGER_FULL_ON` 0.90, which
stay where they are. So the step starts just past the point where the half pull turns on and gives
way just before the full pull turns on. The zones are the pad's own positions and 0.20 / 0.90 are
SDL's axis values, so how closely they meet on a real pad is not known here.

**Only on a change.** A packet goes out when a trigger's wanted effect differs from what it was last
sent, never again while it stays (a change of the option, of the bindings, a pad opening); a
trigger that was never sent the step is never sent a clear, so with the option off (the default)
no packet is ever sent. Both triggers changing in one pump go in one packet (0x0C). The step is
cleared (0x05 on each trigger that holds it) when the option goes off, the full pull is unbound,
before the pad closes (`close_pad`) and at quit (`ico_input_sdl_shutdown`): SDL resets nothing on
a pad when it closes it, so a crash leaves the step on the trigger until the pad is turned off.
A refused packet stops the slot until its pad reconnects.

**Rumble.** SDL's driver sets byte 0's 0x01 / 0x02 (and byte 38's 0x04) on every packet while it
rumbles and leaves them clear otherwise ("Leaving emulated rumble bits off will restore audio
haptics", `SDL_hidapi_ps5.c` `HIDAPI_DriverPS5_UpdateEffects`), reading them as a mode; the Linux
driver sets them only when it updates the rumble, as flags. If the pad reads them SDL's way, the
port's trigger packet stops a running rumble. So each packet leaves the slot owing the rumble a
re-send, and `send_rumble` pays it on the same pump (`ico_trigger_feel_rumble_take`). SDL skips a
call whose values equal its last ones (`SDL_RumbleJoystick`, "Just update the expiration",
`src/joystick/SDL_joystick.c`), so the re-send hands SDL the running values with one of the
lowest 8 bits changed: the DualSense driver sends only the top 8 bits, so the strength is the same
and SDL sends it again. With no rumble running the debt is paid with no call.

The log, once per pad (on its first packet; a refusal is always said):

```
input: trigger resistance: gamepad slot 0 (DualSense, wired): sent (right trigger: resistance from about 22 % of the pull, giving way at about 89 %, strength 4 of 8)
input: trigger resistance: gamepad slot 0 (DualSense, wireless): refused (That operation is not supported): no resistance step on this pad until it reconnects
input: trigger resistance: gamepad slot 0 (type ps5, real type xbox360, vendor 28DE): not a Sony DualSense (a Steam Input stand-in or another maker's pad), no resistance step; the full pull still works
input: trigger resistance: gamepad slot 0: the step could not be cleared (...); a pad still on keeps it until it is turned off
```

The third line is written once for a pad that reports PS5 (either type) but fails the gate, when
a full pull is live on it. The fourth comes from a clear that failed: `close_pad` runs on SDL's
removed event, when an unplugged or switched-off pad is already gone, so that line after a
removal is expected (whether a pad that stays on keeps the step then is not known here).

### The extra buttons

SDL's `SDL_GAMEPAD_BUTTON_MISC1` .. `MISC6` are the gamepad sources `misc1` .. `misc6` (no
default target, nothing bound; `port/input/input_sdl.c` (`sample_pads`), `bindings.c`
(`gp_names`)): the remap screen captures them and names them "Extra 1" .. "Extra 6", with no
button picture. SDL documents MISC1 as, for example, the Xbox Series share button, the DualSense
microphone button or the Switch Pro Controller's capture button, and MISC3 and MISC4 as the
GameCube controller's left and right trigger clicks (`include/SDL3/SDL_gamepad.h`, the
`SDL_GamepadButton` enum, SDL 3.4.18). On a GameCube controller through an adapter, SDL's
mapping puts the analog trigger on an axis (`lefttrigger:a4`, `righttrigger:a5`) and the click at
the bottom of the pull on `misc3:b11` / `misc4:b10` (SDL `src/joystick/SDL_gamepad.c`, the
GameCube adapter mappings, and `src/joystick/hidapi/SDL_hidapi_gamecube.c`, "These two buttons are
for the bottoms of the analog triggers", at the `release-3.4.18` tag). So the click is a button of
its own, bindable as `misc3` / `misc4`, apart from the trigger's stages.

### The touchpad

`SDL_GAMEPAD_BUTTON_TOUCHPAD`, the click of a PlayStation 4 or 5 pad's touchpad, is the gamepad
source `touchpad` (`input.h` `ICO_GP_TOUCHPAD`, after `misc6`; `input_sdl.c` `sample_pads`,
`bindings.c` `gp_names`), shown on the remap screen as "Touchpad". It is Select's second default
source beside `back` (Share on a PS4 pad, Create on a PS5 pad): `bindings.c`'s default text reads
`select = ["back", "touchpad"]` and `ico_bindings_gp_default_target` gives it Select. A config
names a row only once it differs from the default or the file named it before
(`ico_input_write_bindings`), so a player whose file has no `[input.pad]` `select` line gets the
touchpad with Back, and one whose file has that line (a remap of Select, or of Back onto another
action, wrote it) keeps that line's sources; the remap screen can give the touchpad to Select or
anything else. SDL 3.2.31's `src/joystick/SDL_gamepad.c` maps a touchpad button for the PS4 and
PS5 pads (`touchpad:b11` in their HIDAPI and Android mappings) and for the original NVIDIA SHIELD
controller on Android (`touchpad:b12`), so that pad's touchpad is Select too. The start-up
screen's own touchpad handling (`port/platform/start_music_host.c`, SDL's touchpad finger events)
is separate and unchanged.

A press of an extra button bound to nothing shows nowhere but the remap screen's capture
(`bindings.c` `ico_bindings_press_seen`, `input_config.c` `ico_input_note_pad_press`): the device
layer notes it with `ico_input_note_capture_press`, so it does not change the last press that
photo mode's prompts follow (`ico_input_last_seen_press_kind`, keys and mouse or the pad's buttons),
and it is no press for the kind of controller pressed last (`note_pad_kind_presses`, the Auto
button pictures). With the shipped bindings no extra button is bound, so pressing one changes
nothing a player sees. Once a gamepad row holds it (any action), its press counts like any other
button's.

## The virtual pad and libpad

### The virtual pad

`IcoVirtualPad` holds the buttons (the game's logical word, active high), the menus' word and
four stick floats from -1 to +1, x to the right and y downwards (`port/input/input.h`).
`ico_input_vpad_to_frame` turns it into a byte frame: the optional stick fix, the mirror (stick X
negated on both sticks; the d-pad bits are not flipped here, because the menus are drawn pre-flipped, and the game's own d-pad to stick vector in `iosPadGetStick` swaps its Left and Right under `ico_opt_mirror()` instead; the menus take the stick's x back, below), then `ico_input_quantise` (0 to 128, the DualShock's idle; -1 to 0; +1 to
255) (`port/input/vpad.c`).

Mirror mode and the menus. The mirror is for the flipped 3D picture: the game steers Ico, the
camera, photo mode and the free camera with the negated x, and the d-pad's
synthesised stick vector is swapped to match (`pad_mirror_test`). The layouts (the title, the
pause and End Game menus, Options, the save, load and memory card screens, Continue, the ending's
save prompt and every screen after the ending up to the title, and the port's own pages) are drawn
unflipped (`port/render/rd_replay.c` `mirrorUi`), and they read Left and Right from the d-pad bits,
which are not flipped, and from the left stick through the game's d-pad emulation `lt_analog2Pad`
(`ico2/common/src/layout_texture.c`: below 20 is Left, from 236 Right). That one reader takes the
stick's x through `ico_pad_menu_stick_x` (`port/input/pad_host.c`): the byte unchanged with the
option off, its reflection 255 - x with it on (the frame's bytes are symmetric about 127.5, and the
two thresholds are each other's reflection), so the stick moves a menu's cursor the way it was
pushed in both modes. `pad[0].ana[2]` itself is left as the frame gave it, for the 3D readers. It
follows the option rather than the frame's source, so a recording of a mirrored run (its frames as
negated) replays as it ran. The first reflection of a run logs `input: Mirror mode: the menus take
the stick's left and right as pushed (they are drawn unflipped)`; `ico_pad_menu_stick_x_reflected`
counts them (`settings_step`).

Invert camera X and Y (`[input] camera_invert_x`, `camera_invert_y`, Options > Controls >
Invert camera left/right and up/down, [CONFIG.md](CONFIG.md#input)) are the one camera inversion
per axis. They apply in one place: `pad_host.c` (`camera_turn`, called by
`ico_input_frame_for_port` for port 0's live frame) negates the merged right stick before
`ico_input_vpad_to_frame`, reading the flags from the live bindings
(`ico_input_live_bindings`), so whichever source won the merge (the controller's stick after its
dead zone and its digital right-stick binds, touch's look pad, the mouse camera, the keyboard's
camera keys) turns alike. No source's step turns its stick (`ico_bindings_step`,
`ico_touch_update`, `ico_kb2_player2`), and port 1 (player 2) is never turned. It is not a
simulation key: the frame a recording keeps is the one after it, as with the mirror. A row's
change applies at the game's next pad read; the first live read and each change log `input:
Invert camera left/right on, up/down off (port 0's camera stick, every source)`. The superseded `[input] mouse_invert_y` (the Invert mouse
up/down row's key) is read as `camera_invert_y` when the file has no `camera_invert_y`
(`ico_bindings_set`, read first in `input_config.c`'s key order) and never written.
Every reader of port 0's right stick gets the negated stick: the game's camera
(`iosPadGetStick` mode 1 in `camera-ico2.c` and the cutscene look-around in `camera-root.c`,
`pad[0].ana[0]`, `[1]`), the model viewer's turn (`port/game/model_viewer.c`, which reads the same
bytes; one call of `ico_input_stick_as_pushed` on its bytes would give it the stick as pushed),
and the attract-mode idle check (`sampleModeNoContTimeOutMain`), which reads the stick's length
alone. Developer > Free movement moves Ico up and down by the stick's y (`ACTDebugMove`, `act.c`:
`dz` times `mag`), so while it is on (`ico_free_movement`) `camera_turn` leaves y as pushed (the
first frame logs `input: Invert camera up/down set aside while Developer > Free movement is on
(the right stick's up and down move Ico)`, `ico_input_free_move_unturned` counts them); x keeps
the negation, which only the camera reads there. The menus never see it: their stick is the left
one (`lt_analog2Pad` reads `pad[0].ana[2]`, `[3]`), their buttons and word are not sticks, the
remap capture reads the device's raw axes (`input_sdl.c` `note_pad_presses`), and touch's buttons,
its overlay (`IcoTouchDrawInfo`) and the layout editor (stepped with mode Off, merging nothing)
never pass through the pad host's turn. Photo mode reads its stick through
`ico_input_stick_as_pushed` (`port/ui/photo_ui.c`): `pad_host.c` keeps, at each read of port 0,
the frame's right-stick bytes and the same bytes without the negation (the stick fix and the
mirror as the frame had them), and when the bytes photo mode holds are that frame's, it gets
the stick as pushed, so only its own `[photo] invert_y` applies; its mouse look takes
`[photo] invert_y` too (`ico_photo_invert_y`). Other bytes (a pad script's frame, a read without
a controller) are left alone. The first undo logs `input: Invert camera X / Y: photo mode takes
the right stick as pushed`.

Mirror after Invert X. The mirror negates x after the turn (`ico_input_vpad_to_frame`), so the
camera gets x x (-1 with Invert X) x (-1 with the mirror) and the picture shows the game's turn
mirrored. The same for every source. Pushed right:

| Mirror | Invert X | frame's right x | the game's camera turns | on screen |
| --- | --- | --- | --- | --- |
| off | off | 255 | right | right |
| off | on | 0 | left | left |
| on | off | 0 | left | right |
| on | on | 255 | right | left |

Invert X turns the camera the other way on screen with the mirror on or off; Invert Y is never
touched by the mirror (`pad_invert` test, for the controller, touch, the mouse and the keys).

The stick fix scales a stick vector by 1 + 0.2 x d / 45, d the angle in degrees to the nearest
axis, so the off-axis divisor of the game's `iosPadNormalizeStick` (`ico2/fumi/ios/pad.c`)
cancels; it never shrinks a vector and is capped so neither component leaves -1..+1. No libm: a
small arctangent, accurate to 0.25 degrees (`port/input/vpad.c` (`ico_input_stick_fix`,
`atan01_deg`)).

`[gameplay] stick_fix` switches it; its default and the option's readers are
[GAME_FEATURES.md](GAME_FEATURES.md#stick-fix)'s.

### libpad

`port/input/pad_host.c` is libpad: a DualShock 2 in port 0, slot 0, when something feeds it, and
one in port 1, slot 0, while a gamepad sits in the device layer's slot 1 or the keyboard for player
2 is on with a key for Yorda (`ico_input_set_gamepad_present`, `ico_kb2_port1_present`); each port has its own virtual pad, mode, actuator table and
motors; the script, the recording, the keyboard and the mouse belong to port 0 (`port/input/pad_host.c`,
header comment):

- Feeds, in order: a loaded pad script, then the live virtual pad (when the device layer has
  plugged it in), else a released, centred frame (`ico_input_frame`). With neither feed,
  `scePadGetState` reports no controller, `ico2/fumi/ios/pad.c`'s `controler_stable_check` keeps
  the port's error flag set and never calls `scePadRead`, and the game runs as a console with no
  pad plugged in, the headless default.
- The pad powers up in digital mode and answers the game's queries so that
  `controler_stable_check` walks it into analog mode (locked), one step per
  [Main tick](ARCHITECTURE.md#terms); the first read is on tick 7 (id 0x73) and compares against
  a never-filled buffer, so a script's first press belongs on tick 8 or later.
- `scePadInfoPressMode` answers 0: the game never reads the pressure bytes, so the pad is not
  walked into pressure mode; `scePadEnterPressMode` still works (id 0x79 and 12 pressure bytes).

`scePadRead` fills 32 bytes in Sony's libpad layout (`port/input/pad_host.c` (`scePadRead`)):

| byte | content |
| --- | --- |
| 0 | status, 0 = ok (0xFF when disconnected) |
| 1 | terminal id: 0x41 digital, 0x73 analog, 0x79 analog with pressure |
| 2, 3 | the buttons, active low: byte 2 the logical word's high byte, byte 3 the low byte |
| 4-7 | right x, right y, left x, left y (analog ids; centred in digital mode) |
| 8-19 | pressure, id 0x79 only: 0 or 255 per button |
| 20, 21 | the menus' word, active low, high byte first: the port's own bytes; equal to 2, 3 for a script |

The game reads bytes 20 and 21 through `ico_pad_menu_word` where it uses the default button table:
`iosPadRead` takes the menus' word when its configuration is `iosPadConfDefault`, so menus and
the readers of `pad[0]` with the default table see the gamepad's face buttons by position
(`ico2/fumi/ios/pad.c` (`iosPadRead`); `port/input/input.h` (`ico_pad_menu_word`)). Each read is
also sampled for the pad recording (`ico_input_record_sample`).

## Pad scripts and recordings

### Pad scripts

A pad script drives the pad instead of a person (`port/input/pad_script.h`, header comment). One
entry per line:

    <tick> <buttons-hex> [lx ly rx ry]

- `#` starts a comment; blank lines are ignored.
- `<tick>` is a decimal Main tick, counted from 0; from that tick on the
  pad returns the line's values until the next line's tick. Ticks increase strictly.
- `<buttons-hex>` is the game's logical word, active high, 0 to ffff, with or without `0x`:
  L2 0001, R2 0002, L1 0004, R1 0008, Triangle 0010, Circle 0020, Cross 0040, Square 0080, Select
  0100, L3 0200, R3 0400, Start 0800, Up 1000, Right 2000, Down 4000, Left 8000 (`ICO_PAD_*`).
  This is Sony libpad's order (byte 2 high), not ps2sdk's.
- `lx ly rx ry` are 0 to 255 each, decimal or `0x` hex, 128 the centre; all four or none.
- Before the first line's tick the pad is connected, released, sticks centred.

The tick is the one the [trace](ARCHITECTURE.md#terms) and `--ticks` count: the host counts a tick
when Main reports it done (`ico_host_main_tick`, which sets `ico_pad_script_set_tick`), so the pad
read of tick t sees the line for tick t. Ticks are not vsyncs: a movie or a stage load may take
many vsyncs and no tick (`port/input/pad_script.h`, Tick; `port/platform/trace_host.c`).

A script is loaded from `--pad-script FILE` or the ini's `pad_script=` (`[dev] pad_script`); the
[headless build](ARCHITECTURE.md#terms) also takes `pad-script.txt` beside the executable when it
exists; a window build takes a script only when one is named, so a stray file never replaces the
live controller (`port/platform/main_host.c` (`setup_pad`)). A bad script stops the run with the
file and line (`pad-script: <file>:<line>: ...`). The Windows package removes `pad-script.txt`
(`tools/package_win.sh`).

`port/input/pad-boot.txt` plays from power-on through the boot signs and the title to New Game,
repeating a cycle of 3-tick presses that each advance the screen that is up or do nothing there,
since load and memory card latency move the screens' ticks; its comments walk every screen
(`port/input/pad-boot.txt`, header comment). The headless UI checks use its presses
(`port/ui/test/headless_common.py`).

### Recordings

The replay capsule ([REPLAY_CAPSULE.md](REPLAY_CAPSULE.md)) writes the same lines from its
anchor's tick on into a file of its own (`ico_input_record_anchor_begin`), with the recording
on or off, and the second port's as `p1 <tick> <buttons-hex> lx ly rx ry` or `p1 <tick> off`
(`ico_input_record_sample_port1`). A pad script with `p1` lines plays port 1 from them,
connected exactly where they say (`pad_script.h` `ico_pad_script_port1_at`); a script without
them leaves port 1 to the live input.

The pad recording writes what the game read from the pad as a pad script, so the headless build
replays a session with `pad_script=<the file>` (`port/input/input_record.h`, header comment). The
sample is taken in `scePadRead`, keyed by the Main tick the read belongs to, which is the script's
own key. The play word is recorded; the menus' word is not (it equals the play word in a script).

The file is a header of `#` lines, then one line per tick whose value differs from the one before:

    <tick> <buttons-hex> lx ly rx ry

with the buttons as four hex digits and the sticks in decimal, and a closing comment `# end at
tick T: N lines, C ticks read twice with different values` (C is 0 unless something other than
Main reads the pad). Lines are written after the vsync step that read them
(`ico_input_record_poll`) and flushed every 60 vsyncs (`FLUSH_POLLS`); F12 flushes them at once
(`ico_input_record_flush`, called from `port/platform/window_host.c`).

`port/platform/main_host.c` (`record_open`, `record_header`) opens it: on by default in the window
build as `logs/input-<time>.txt`, off headless; the ini's `input_record=` (`[dev] input_record`)
takes `false`, `true` or a path. The header (`# ico-pc input recording`) carries the build, the
config values the simulation depends on (`ICO_SIM_KEYS`, `port/platform/sim_keys.c`, which includes `gameplay.hold_type`, `gameplay.hold_type_chosen`, `gameplay.zoom_type`, `gameplay.camera_reset`, `gameplay.yorda_look`, `gameplay.zoom_keep_on_cut` and `developer.keep_stage_settings`), the effective fixed clock and stick fix,
and the [native frame](ARCHITECTURE.md#terms)'s width and aspect; a width change adds
`# tick N gs_width W`. Loading a recording as the pad script compares each header value with the
run's and logs each difference (`record_check`), since the replay may then not follow the session.

## The mouse camera and the pointer

### Capture

`port/input/mouse_look.h` decides what the mouse does. The window fills `IcoCaptureState` from the
game's state once a vsync and passes `ico_mouse_capture_rule`'s answer to
`ico_input_sdl_set_capture` (`port/platform/window_host.c`):

- `ICO_CAPTURE_STICK` in play (the boy in a stage past the title, on the play or scene layout,
  nothing paused or loading, no movie, model viewer or credits): the pointer is hidden and held
  (relative mode), its motion is the right stick.
- `ICO_CAPTURE_DELTA` in photo mode: hidden and held, its motion goes to an accumulator photo
  mode's screen takes once a Main tick (`ico_mouse_look_take`, `port/ui/photo_ui.c`).
- `ICO_CAPTURE_OFF` otherwise, and always without the focus or with the mouse camera off: the
  pointer is free.

Any change of mode starts the look from centre (`port/input/input_sdl.c`
(`ico_input_sdl_set_capture`)).

### The mouse's stick

In play the captured motion moves a held look offset: 400 counts cross the whole offset at
sensitivity 1. After `mouse_hold` seconds without motion the offset relaxes to centre with a 0.25 s
time constant, so the camera swings back behind Ico; with `mouse_return` off it stays. The game's
camera is position control with a dead zone of 48, so the stick is the offset's direction at
48.5/127.5 (just past the dead zone) plus its length up to 120/127.5 (`port/input/bindings.c`
(`mouse_look`); `port/input/input.h` (`IcoBindings.mouse_camera`)); the relax runs on the
snapshot's real time step.

`IcoBindings.mouse_drives` is set while the mouse's stick won the merge with the keys, the gamepad
and the touch look pad (`ico_bindings_mouse_merged`). Only then do `mouse_camera_speed` and
`mouse_full_range` apply: the game's hand camera (`ico2/omori/src/hand-camera.c`) asks
`ico_mouse_camera_speed` (exactly 1 otherwise) and `ico_mouse_camera_full_range`, and steps with
`ico_mouse_camera_step`, which is the game's own step at speed 1 (`port/input/mouse_camera.h`).

### Escape and Back

Escape and Android's Back never reach the bindings. They press Start in play (the pause menu)
and in the Extras credits (which Start leaves),
nothing on the game's Button configuration screen (where any button is assigned to the highlighted
action), and Triangle everywhere else (Cross on the Japanese and Korean discs, whose menus cancel
with Cross, except in the touch layout editor, where Cross is Opacity + and Back presses Triangle:
`ico_input_escape`); never a quit (`port/input/mouse_look.h`
(`ico_escape_target`); `port/platform/window_host.c` (`escape_event`)). The button is chosen at the
press and held until the release, and a press lasts at least two steps
(`ICO_ESCAPE_TAP_STEPS`), since the game reads the pad every second vsync (`ico_escape_latch`,
`ico_escape_take`).

The two page shortcuts ([The shortcuts](#the-shortcuts)) use the same latch for their Start in
play: a press and a release at once, so Start stays on the pad for those two
steps. It asks first `ico_start_opens_pause`: play as for Escape's Start and the play layout itself,
not a scene's layout, where Start would skip the scene (`port/input/mouse_look.c`).

### The pointer

`port/input/pointer.h` is the mouse in the menus. While the capture mode is off, the device layer
feeds it the pointer's place (0..1 across and down the window), left-button clicks, the wheel
(whole notches, up positive, SDL's flipped direction undone) and leaving the window; the menus'
glue takes what happened once a Main tick (`port/ui/ui_mouse.c` (`ui_mouse_tick`)) and says whether
a menu is up (`ico_pointer_set_menu`). Motion in the first 100 ms after the pointer is freed is
ignored, since SDL moves it back to where it was held (`port/input/input_sdl.c`
(`POINTER_SETTLE_NS`)). The menus' side is [UI.md](UI.md)'s.

## Touch

`port/input/touch.h` maps fingers on a direct touch screen to a virtual pad, merged with the
bindings' like any other source before the stick fix, the mirror and the quantisation
(`port/input/touch.h`, header comment):

- **Layout**: every control is a fixed multiple of one unit q (output pixels per layout
  millimetre) from an edge of the safe area, in a PlayStation pad's arrangement, the often used
  controls at the lower corners; q follows the screen's density and the size setting, clamped so
  the layout fits, and a fold splits or moves the layout (`port/input/touch.c`, layout comment).
- **Left stick**: the first finger down in its area is the stick's centre while it stays down; its
  offset is the deflection, with a small dead zone for jitter and no rescaling, so the game's own
  reading decides walk and run as with a real stick.
- **Look pad**: a finger's offset from where it went down is the right stick; after it lifts the
  stick decays by `mouse_decay` per vsync.
- **Buttons**: a finger holds the button it is on, sliding moves the hold, a tap between two steps
  is held for one step; up to 10 fingers at once.
- **L3 and R3**: two round buttons (`ICO_TOUCH_B_L3` / `_R3`, controls `ICO_TOUCH_CTL_L3` / `_R3`,
  config names `l3` / `r3`, the words of `UI_STR_PAD_L3` / `_R3` drawn on them), L3 in the stick
  area's lower left corner (centre L+8.5, B-10.5 in q, radius 5.5) and R3 above Square on the look
  pad (centre faceX-9.5, faceY-23.5, R1's mirror). They exist only while the setting that reads
  them is on: `ico_touch_gate_absent` (`port/input/touch_gate.c`, the one place that decides)
  leaves L3 out while `[gameplay] yorda_look` is Off and R3 while `camera_reset` is Off, both the
  default, from the two values `input_sdl.c` pushes with `ico_touch_gate_set` before each layout
  build and once a vsync (the touch code reads no options, so the plain-C touch tests link nothing
  more and set the values themselves). A left-out button keeps its default rect with alpha and active 0 and its bit in
  `IcoTouchLayout.absent`: never drawn, never pressed, outside the flat-crease rule, the Frame rate
  counter's gap, the logs' lists and the editor, its edit kept in the edits but not applied; every
  other control is where it was, to the byte, so a default install's layout and picture are the
  ones before the two buttons. `touch_step` builds the layout again when the mask changes, and
  `touch_rebuild` logs `touch: L3 button shown (Look at Yorda is on), R3 button left out (Camera
  reset is off)` once per change (nothing while both stay out). A tap of any button may be held for one
  vsync only, and the game's next read may be two away, so `touch_step` hands the touch screen's own pad
  bits (`ico_touch_pressed_pad`) to `ico_input_tap_hold(0, bits, 0xFFFF, now)`
  (`port/input/pad_host.c`): a press stays on port 0's live frame, and in the menus' word, until
  the game's next `scePadRead` of that port has handed it out, exactly one read for a one-vsync
  tap at any game rate and display rate; a press held past that read is the live pad's; a direction of the d-pad
  lets go of the opposite one kept (a finger sliding across). Logged,
  the first 8 then every 100th, when the hold alone carried a press to a read: `input: short press
  0x200 kept for the game's next read (N so far)`. A kept press that no read takes within
  `ICO_INPUT_TAP_MAX_CALLS` (30) vsyncs, or 0.5 s and two vsyncs, the game having stopped reading the pad (a long disc read,
  the app in the background), is dropped as a real controller's press would be lost: `input:
  short press 0x200 dropped: no read of port 0 in time (N so far)`, the first 8 then every
  100th. While a pad script drives the port (`[dev] pad_script`) nothing is kept and the hold is
  cleared, so no old tap reaches the first live read after the script. The Escape latch (`ico_escape_take`, a fixed
  count of vsync steps) does not fit: its count does not follow the game's reads.
- **Visibility**: `touch_mode` Off never maps or draws; Auto hides the overlay while a gamepad is
  connected (and drops the touches) and 5 s after the last finger event, with 300 ms fades; Always
  draws at full opacity and maps with a gamepad too; `always_scenes` is Always, and while the scene
  flag is set (`ico_input_sdl_set_touch_scene`: `current_layout_id` is the region's `layout_scene`,
  or `mpegPlay`; `window_host.c` sets it once a pump) every control whose `pad` lacks `ICO_PAD_START`
  (selected by the bit, so a remapped Start follows) fades to alpha 0 over 300 ms on the overlay's
  copy of the layout only (`ico_touch_scene_alpha`; the mapper, the Hidden rule and the menu-tap
  failsafe read the unfaded layout, and the Frame rate counter re-places itself through the
  alpha > 0 rule). Logged: `touch: scene begins/ends` and `touch: Start-only fade out/in`, the
  first 8 then every 100th (`ico_log_limited`, so the end-of-run summary counts them; `ico_input`
  links `ico_platform` for it in the window build). `touch_opacity` scales the drawing.

`input_sdl.c` wires it: the finger events, cancel on focus loss and backgrounding, the step once a
vsync (`ico_touch_update`), the layout from the output's size, safe area, density and fold that
the window hands over (`ico_input_sdl_set_touch_layout`, `ico_input_sdl_set_touch_env`; `window_host.c` logs
`touch: window WxH px, safe area x,y wxh (insets l t r b)` once per change of the insets, or `no safe area
reported`, and on a change of the size alone the first 3 and every 100th, with ` (the size alone
changed, N times: the first 3 and every 100th logged)`: SDL gives one combined inset for the bars, the gestures and the camera hole, and
Android reports the hole whether or not the OEM's display override is on, so the port cannot tell
them apart), and a
copy for drawing taken at the step (`ico_input_sdl_touch_overlay`). The Settings rows for touch
appear once a touch screen is known (`ico_input_sdl_touch_present`; `input: touch screen (...)`).
The overlay's drawing is `port/ui/touch_ui.c` ([UI.md](UI.md)). Its buttons, their pictures and
their words are drawn in the hit test's order reversed (`ico_touch_draw_zone`, `touch.h`): a touch
where two zones overlap presses the lowest zone (`hit`), so that zone is drawn last, on top. That
covers an edited layout's overlap and L3 or R3 brought back by their setting onto a control the
player moved to their default place (the gate does no overlap check); zones that do not overlap
give the same picture as before (`touch` test `test_draw_order`).

### Layout edits

A player's arrangement is an `IcoTouchEdits` (`port/input/touch_edit.h`): per posture
(`ICO_TOUCH_RULE_FULL`, `SPLIT`, `TABLETOP`, `ICO_TOUCH_POSTURES`) and per editable control
(`ICO_TOUCH_CTL_*`: the D-pad as one control, the four faces, R1, L1, L2, R2, Select, Start, L3,
R3, the stick and the look pad) an `IcoTouchCtlEdit`, plus `snap`, `grid` and a generation `gen` that
every change bumps.

- **Storage**: an anchor edge on each axis (`ax` left or right, `ay` top or bottom) and an offset
  in q from it, the unit the defaults are written in (`port/input/touch.c`, layout comment), so a
  control keeps its real distance from its corner on every screen, in either orientation, outside
  the safe area, and it scales with the Touch size setting like the defaults. An offset may be
  negative (`l-3`, to `-ICO_TOUCH_EDIT_OFFSET_MAX`): the control then lies past the safe area, under
  a camera hole (the default layout never does). The offset is the
  control's centre; for the look pad, a rectangle, it is the distance of its two edges on the
  anchor sides, with its width and height `w` and `h` in q. `scale` multiplies the default size
  (`ICO_TOUCH_EDIT_SCALE_MIN` 0.7 to `MAX` 3.0, which a 12.4-inch tablet needs; a face at 0.7 is
  7.7 mm, Android's 48 dp), `alpha` multiplies the Touch opacity row's value, 0 is not drawn, and
  `active` says whether the control takes touches: shown (`alpha` above 0, `active` always 1),
  Hidden (`alpha` 0, `active` 1: not drawn, still working) or Off (`alpha` 0, `active` 0: neither).
  `active` sits beside the anchors so the record has no padding (the edits are compared with
  `memcmp`). `set` 0 is the default place.
- **Applied inside the layout builder**: `ico_touch_layout_edits` (`ico_touch_layout_env` is the
  same with no edits) places the defaults, then `apply_edits` (`port/input/touch.c`) lays each
  set control of the layout's posture over them: the centre from its anchors, the size from the
  default dimension times `scale`, and the box clamped by the edit's offsets
  (`ico_touch_edit_outside`, `ico_touch_edit_clamp_ctl`): a control with an offset below 0 inside
  `IcoTouchLayout.bounds` (the whole window, or the part below a TABLETOP band; `region` stays the
  safe area that anchors, defaults, `fit()` and the toolbar and hint use) and out of the hinge band
  carried along the hinge to the bounds (`ico_touch_clamp_band`); every other control (offsets at
  or inside the safe area, the only forms files without negative offsets hold: the editor that
  wrote them snapped the region-clamped offset, so a face flush with the safe edge was `r4`)
  inside the region and out of its own band, the clamp every edit had before the bounds, so such
  a file renders as it did (`ico_touch_edit_clamp`, the bounds' form,
  is the editor's drag preview); the nearer side of the band that holds it; shrunk toward the
  largest scale whose box fits when it does not fit, as a 300 % D-pad or stick taller than a
  phone's region: first the region, or with a band crossing it the side its anchored centre is on
  (`cut_to_side`'s rule; a SPLIT fold's sides differ with a camera hole's inset on one edge, and a
  box fitted to the wider side would be drawn across the fold), then the widest side
  (`look_shrink`), then the minimum scale when even that fails; never dropped. A control drawn
  smaller than its size sets its bit in the layout's `fitted` mask. The editor's drop (`set_place`) keeps offsets
  past the safe area and takes the others again from the region's clamp, so the file holds where
  the control shows; a D-pad nudge held at the safe edge with room past it goes a grid step past
  it. The start line `touch: layout edits: N controls in <postures> (K past the safe area, the
  rest kept inside it)` counts them. The rects written as `place()` writes them, `alpha`
  into the button's `alpha`, `stickAlpha` and `lookAlpha`, `active` into the button's `active`,
  `stickActive` and `lookActive` (`set_state`), and `editGen` from `gen`. The device layer logs
  the Hidden and Off controls of the layout in play by name each time that list changes
  (`touch: hidden: start, dpad; off: select, l2`; `touch: every control shown again` when it is
  empty again; `port/input/input_sdl.c` (`touch_states_log`)), and the controls drawn smaller
  than set (`fitted`) the same way (`touch: drawn smaller than set to fit the screen: dpad,
  stick`; `touch: every control drawn at its set size again`; `touch_fitted_log`). A moved
  stick's area is a square of 4.4 R around its home cut to its side of the band (a stick still at
  `place()`'s home, with only another size or opacity, keeps `place()`'s wide area); a moved look
  pad has its own rect; the look sensitivity radius stays the default. The flat-crease check that
  sends a layout to `TABLETOP` sees the edited positions. The same runs on every rebuild (another
  phone, a rotation, a fold, a safe-area change), so a stored edit can never leave the screen. An
  unedited layout is the default to the byte (`touch_edit` `test_defaults`).
- **Hidden and Off**: the drawing goes by `alpha` (nothing at 0), the touches by `active`: the hit
  test skips an Off button, the step an Off stick's or look pad's area (`ico_touch_step`, `hit`);
  a Hidden control is only not drawn. The flat-crease check and the editor's overlap and refuse
  rules count Hidden controls (a finger there would press them unseen) and leave Off ones out
  (`controls_touch`; `touch_edit.c` (`ctl_off`)). `ico_touch_ctl_state` reports SHOWN, HIDDEN or
  OFF for a control of a layout, `ico_touch_takes` whether a finger down at a point would be taken
  by a working control (the menus' tap click asks `ico_touch_blocks_menu_tap`, below).
- **The menus with every control Off**: Back (Escape) presses Start in play, so the pause menu
  opens without the overlay, but the menus are worked with the D-pad and Cross (Circle on the
  Japanese and Korean discs), and on a phone the system makes no mouse events from touches
  (`SDL_HINT_TOUCH_MOUSE_EVENTS` 0, `port/platform/android/main_android.c`) while the desktop's are
  dropped while the overlay is on (`touch_synth_mouse`). So while the D-pad, Cross or Circle is Off
  (`ico_touch_menu_taps`), a finger that goes down over a menu (`ico_pointer_menu`) where no
  control blocks it is the mouse's click there (`ico_pointer_move` and `ico_pointer_button`;
  `port/input/input_sdl.c` (`touch_menu_tap`)): the click the menus already take from a mouse
  ([UI.md](UI.md#the-mouse-in-menus)), so Options > Controls > Touch screen > Reset stays reachable.
  `ico_touch_menu_tap_cover(l, x, y, confirmCtl, &ctl)` tells a control that is drawn
  (`ICO_TOUCH_COVER_SHOWN`, alpha above 0) from one that is only Hidden (`ICO_TOUCH_COVER_HIDDEN`):
  a drawn control wins over a menu row under the finger and the finger is the control's; a Hidden
  one gives way when a row is under the finger (`ico_pointer_row_at`, the probe `ui_mouse.c`
  registers with `ico_pointer_set_row_probe`: the same hit test as the mouse), and then the finger
  is the row's alone: `touch_finger` never hands it to `ico_touch_event`, down to its lift, so the
  A Hidden Start over the pause menu's Options row cannot close the menu. A Hidden control with
  no row under the finger keeps the finger. The gate stays `ico_touch_menu_taps` (D-pad, Cross or
  Circle Off): with all three working there are no row taps. Logged, the first 8 then every 100th:
  `touch: tap at X,Y on menu row R (layout L) over hidden|shown <control>: the row|control (N)`.
  After the start-up `touch: layout edits` line the log has one line per edited control of the
  layout in play, `touch: <control>: hidden|shown|off at x,y w x h px (size S)`, in window pixels
  after the safe-area placement, repeated only when they change (`touch_boxes_log`).
  `ico_touch_blocks_menu_tap(l, x, y, confirmCtl)` is the older yes/no (any working control,
  Hidden too): a button that is not Off (Hidden too), and the stick's area only while the stick and the disc's confirm control
  (`confirmCtl`: Cross, Circle on the Japanese and Korean discs, from `port/core/region.h`
  `pad_confirm`) are not Off. The look pad's area never blocks (it does nothing in a menu), nor does
  the stick's once the confirm is Off (it only moves the cursor there), so a row under either can
  still be tapped. One finger at a time: the click is let go on the finger's lift or a cancel, when
  focus is lost (`touch_cancel`) and when the editor opens or closes (its fingers go to the
  editor), and a finger that goes down while a click is still held lets that click go first and
  takes its own, so a lift that never came cannot keep the click held. The first such tap of a run
  logs `touch: the d-pad, cross or circle is off: a tap on a menu row clicks it`; a click let go by
  a new finger logs `touch: a menu tap's lift was lost: released it for the next tap (N)`, the
  first three times.
- **The rails**: every control may be Hidden or Off (`ico_touch_ctl_hideable` is true for all,
  with no opacity floor), `alpha` is 0 to 1, `active` is 1 whenever `alpha` is above 0, and `scale` is always in range.
  `ico_touch_edit_sanitize` enforces them on every editor change and on every parsed config line.
- **Config text**: `ico_touch_edit_text` and `ico_touch_edit_parse`, one control as
  whitespace-separated tokens `l<n>` or `r<n>`, `t<n>` or `b<n>`, optional `s<scale>` and
  `o<percent>`, and for the look pad `w<n> h<n>`; numbers are plain decimals, locale-free, offsets
  and sizes with two decimals and trailing zeros dropped, the scale always with two, the opacity a
  whole percent (`r20 b10.5 s1.00 o100`, `l50 t0 w60 h30 o100`). `default` is an unset control.
  At opacity 0 the word `hidden` (Hidden) or `off` (Off) takes the place of `o`: alone at the
  default place (`ICO_TOUCH_ANCHOR_DEFAULT` anchors), or after a moved control's position and
  size (`l4 t6 s1.00 hidden`, `l8.4 b8.4 s0.70 off`) so it keeps its place when shown again; `o0`
  is never written. A line with a token it does not know, a value out of range (offsets -500 to
  500, `s` 0.7 to 3.0, `o` 0 to 100, `w` and `h` 20 to 500), a token twice, two words, a word with
  an `o`, `default` with anything else, or a missing anchor is rejected and the control stays at
  its default. `ico_touch_edit_parse_format` takes the file's format: from
  `ICO_TOUCH_EDIT_FORMAT` (2) `hidden` and `o0` are Hidden; under it (a file with no `format` key,
  written before the key existed) `hidden` and `o0` read as Off, which is what they meant in such
  a file (the control neither drawn nor working). `ico_touch_edit_parse` is the current format's.
- **Config**: `[touch]` holds `format`, `snap`, `grid` (2, 4 or 8) and one table per posture
  (`full`, `split`, `tabletop`) of `<control> = "<text>"` ([CONFIG.md](CONFIG.md#touch)).
  `ico_input_apply_touch_toml` reads it at start (the lines in the file's `format`, 1 without the
  key; `touch: [touch] without format 2: "hidden" and o0 read as off (N controls)` when an older
  file had any, N counting only the lines format 2 would read as Hidden, not an `off`; a `format`
  that is not a number is logged and read as 1),
  `ico_input_write_touch_edits` writes the live edits (`format = 2` whenever any `[touch]` line is
  written or already there, set after every line succeeded, so a save after a failed line never
  leaves format 2 over an older file's `hidden`; an older file is rewritten with `off` on the
  editor's next save and never on load; a key only when it differs from the default or is already in the file;
  a reset control whose key is in the file becomes `default`; an untouched config gains nothing),
  `ico_input_reload_touch_edits` reads the saved file back, and `ico_input_live_touch_edits` is the
  one live table, as `ico_input_live_bindings` is for the bindings (`port/input/input_config.c`).
  A bad line is logged once (`touch: ignoring full.l2 = "..." (why)`, the why naming the likely
  mistake: two words or `default` with others, a word with an `o`, the size outside 0.7 to 3.0,
  else `not a valid layout`) and ignored.

### The layout editor

`IcoTouchEditor` (`port/input/touch_edit.h`) is a state machine over a working copy of the live
edits for the posture the phone is in (`ico_touch_edit_begin`). The finger events arrive through
`ico_touch_edit_event` and are queued; `ico_touch_edit_tick` (once a Main tick, with the preview
layout built from the working copy and the gamepad's `ICO_PAD_*` word) drains them and returns
`ICO_TOUCH_ED_LEAVE` once Done was taken; `ico_touch_edit_end(ed, 1)` copies the work to the live
edits (the generation moves past any preview built during the session); `ico_touch_edit_view`
fills the `IcoTouchEditView` the drawing reads.

- **Gestures**: a finger down on a control selects it at once (on empty space, deselects); a
  move of more than `ICO_TOUCH_EDIT_DRAG_MM` (2) drags; on release the anchors become the nearer
  edge on each axis and, with `snap`, the offsets round to multiples of `grid`; a second finger
  down anywhere while the first is still on the control pinches it (no tap needed first), scale
  times the ratio of the fingers' distances, rounded to 0.05 on release. A cancel (focus loss) or
  a posture change drops the gesture and puts the control back; earlier edits stay.
- **Refusing**: a drop that covers another control's middle springs back and shows the refused
  note for `ICO_TOUCH_EDIT_REFUSED` ticks; a change that would put a control on a flat crease and
  fold the layout to `TABLETOP` is undone and refused. The overlap mask uses the controls' real
  shapes (discs for the round buttons, the D-pad as two bars); the look pad is on neither side of
  either rule because it lies under R1, R2 and Start by design.
- **Toolbar**: one strip of ten cells of equal width along the region's top edge, y T+0.5 to
  T+5.5 and x L+3 to Rt-3 in q (`ICO_TOUCH_ED_TB_*`, left to right: Done, Undo, Reset, Snap,
  Grid, All, the size readout, Opacity -, the opacity readout, Opacity +; the two readouts,
  `ICO_TOUCH_ED_TB_SIZE_VAL` and `_OP_VAL`, are display only). It covers the default top row (L2,
  the D-pad's Up key, Select, Start, R2, all at y T+3 to T+11) by 2.5 q and leaves each 5.5 q to
  grab below it; nothing else of the default layout is above T+11. SPLIT cuts the strip at the
  band, 3 q clear of it: Done to All on the left side, the other four on the right side, in two
  rows (T+0.5 to T+5.5 and T+6 to T+11) only when one row's cells would be under
  `ICO_TOUCH_ED_CELL_MIN` (8 q), which the smallest SPLIT region (58 q left, 40 q right: cells of
  8.67 q and 8.5 q) never needs. The derivation is the header comment of
  `port/input/touch_edit.c`, and `ico_touch_edit_toolbar` returns the boxes. The toolbar, a
  readout included, wins the hit test over any control under it. Reset turns Done to All into the
  confirm strip (`ICO_TOUCH_ED_CF_*`: this screen, all screens, cancel; three equal cells). The
  hint line and the refused and overlap notes sit at the bottom, y B-4 to B-1 (below every
  control): x L+35 to Rt-35 in FULL and TABLETOP, between the stick's ring and Square, at least
  44 q; in SPLIT on the wider side of the band (`ico_touch_edit_hint_rect`,
  `IcoTouchEditView.hint`). Opacity - steps 100 % down to 10 % by 10 (a value between the steps to
  the next one down), then Hidden, then Off, where it stays; Opacity + goes back the same way, a
  Hidden control returning at 10 % (the file keeps no opacity for a control at 0) (`alpha_step`).
  The gamepad's size steps are 0.1 within `ICO_TOUCH_EDIT_SCALE_MIN` to `MAX`. Both act on the
  selected control or on every control with All; the strip has no size keys (a pinch resizes, up
  to 3.0). A Hidden or Off control keeps its box in the view, drawn dashed, so a tap on it or the
  L1/R1 cycle selects it to bring it back; `IcoTouchEditView.hidden` and `.off` mark them and
  `selActive` tells the opacity readout Hidden from Off. A control the layout leaves out (L3 or
  R3 with its setting Off, `IcoTouchLayout.absent`) is not in the editor at all: no box to pick,
  no state in the view, passed over by L1/R1, All's steps and the nudge, a selection on it
  dropped when its setting goes Off, and its edit kept as it was; Reset clears it as every other.
  Undo is `ICO_TOUCH_EDIT_UNDO` (8) deep.
- **Gamepad**: L1 and R1 cycle the selection, the D-pad nudges one grid step (the first press at
  once, then after `ICO_TOUCH_EDIT_REPEAT_DELAY` ticks held every `ICO_TOUCH_EDIT_REPEAT`
  ticks), L2 and R2 change the size, Square and Cross the opacity (Cross with nothing selected
  toggles All), Select undoes, Start opens the Reset strip (left and right move, Cross picks,
  Circle, Triangle or Start cancels), Triangle and Circle are Done. A nudge obeys the same
  refusals as a drop.

The editor is driven by the Edit layout page (`port/ui/touch_edit_ui.c` (`ui_touch_edit_proc`),
[UI.md](UI.md#the-touch-layout-editor)); `input_sdl.c` wires it:

- `touch_rebuild` builds the layout with `ico_touch_layout_edits`, from the editor's working copy
  while it is active and from `ico_input_live_touch_edits` otherwise; `ico_input_sdl_init` applies
  the file's edits after the bindings so the first layout carries them.
- `touch_finger` hands the finger events to `ico_touch_edit_event` while the editor is active and
  to the mapper otherwise; `touch_cancel` also sends the editor a cancel.
- `touch_step` rebuilds the layout when the size, `editGen` or the left-out mask changed; while editing it steps the
  mapper with the mode Off (so a drag never presses a button, and nothing merges), draws at opacity
  1 whatever the Touch opacity row says, clears the debug info and fills the snapshot's `edit`
  view. `touch_synth_mouse` is unchanged: the menus on a phone are the overlay's own D-pad and
  faces, which is why the rails keep them.
- The window host gives the page its hooks (`ico_input_sdl_touch_editor`,
  `ico_input_sdl_touch_edit_begin`, `ico_input_sdl_touch_edit_end`, `ico_input_sdl_touch_rule`,
  `ico_input_sdl_touch_layout`; `port/platform/window_host.c` (`ui_settings_set_touch_edit_host`));
  begin cancels the mapper's fingers first. A fold, density or safe-area change rebuilds the layout
  with the edits, and the editor follows a posture change.

## Tests

| test | checks |
| --- | --- |
| `input` (`input_test.c`) | binding resolution from config text, the keyboard for player 2 (`test_kb2`: switch off, both pads as before the switch to the byte; on, Yorda's keys and walk key on port 1 only through libpad and let go for Ico; the presence rule, on with none bound not connected; one key, one row; a key released from her rows for Ico; `[input.kb2]` lines read for her rows and the d-pad only (`kb2.start`, `l2`, `hint`, `rstick_up` ignored); `[input.kb2]` and `keyboard_p2` read, written only once bound, a config without them saved back byte for byte), the `[touch]` tables onto the layout edits and back (a config nobody edited gains nothing, a reset control is rewritten as `default`, a bad grid or line is rejected, `format = 2` written with any line, a file without the key reading `hidden` and `o0` as Off and written back as `off`, a format-2 file's `hidden` and `o0` read as Hidden), the dead zone and quantisation, the stick fix, merging, the libpad buffer against a hand-written DualShock 2 frame, rumble, Escape's button, a target's first gamepad source (`ico_bindings_pad_first_source`: the first set place, none for an empty row or a target out of range), the touchpad (`test_touchpad`: its name, Select's second default source beside Back and its default target, a file without a Select row getting both and one with it keeping its own) |
| `input_record` (`input_record_test.c`) | the recording's line format, the round trip through the script reader over a long session, the "only when it changes" rule, a second read in a tick, the poll's timing, a scripted session recorded through libpad and loaded back |
| `touch` (`touch_test.c`) | the mapper's layouts over phones, a notch, foldables, a tablet and monitors at every size, the hinge rule, the floating stick, the d-pad and face buttons, sliding, cancel, the look pad's decay, hiding and fades, the merged pad with the stick fix off and on |
| `touch_edit` (`touch_edit_test.c`) | an unedited layout equal to the default field by field and byte for byte over the screen table, the anchor arithmetic on four screens with and without insets, the clamp into the bounds and out of the band, a camera hole on the left and an inset on the right (`test_cutout`: negative offsets kept, saved and parsed, clamped to the window, `l0` flush with the safe edge, a drop with its centre inside kept inside, a gamepad nudge past the safe edge, the band carried to the window's top, TABLETOP's bounds), the region-clamped forms on four inset screens (`test_v084_forms`: the region's formulas, the stick's area and the look pad in it, SPLIT beside the region's band, `ico_touch_edit_outside`), Hidden and Off controls and the rails (no floor, every control), the stick's and the look pad's areas, the flat crease seeing the edits, the config text round trip with bad and out-of-range lines (`hidden` and `off` alone and after a place), the format-1 reading of `hidden` and `o0` as Off (`test_format_migration`), the opacity steps through Hidden and Off on the gamepad with Undo and the overlap and refuse rules counting Hidden and skipping Off (`test_hidden_off_editor`), sizes to 300 % on screen in the three postures on a phone and a 3000 x 2000 tablet (`test_size_300`), the editor fed synthetic fingers and gamepad words (tap, drag and snap, the refused drop, overlap, cancel, pinch, a pinch from a fresh two-finger touch, the steppers, All, the posture switch, Undo, Reset, Done, a readout tap doing nothing), and the toolbar strip and the hint on the screen table and the smallest region of each posture (the strip inside the region, over the top row by 2.5 q at most with 5.5 q left, clear of every other control; SPLIT's second row on a hand-built narrow side) |
| `key_hold` (`key_hold_test.c`) | a key pressed and let go in one pump kept down until a read came after its press, then let go; a pump without a read keeps it; a key held past a read let go at once; a release with no press, a repeat, a new press of a kept key; the bound; the focus lost |
| `pad_hold` (`pad_hold_test.c`) | the same for a controller, through the binding step and `scePadRead`: ten taps read as ten presses with none lost in the presses' line; a held button one press; press, release, press and a double tap in order; pumps with no read; mashing left out past the bound; triggers at half and through their stages; a bound stick direction with the stick's own value the latest; a shortcut; the drops; on a clock, a tap no read took, mashing at 100 to 500 ms a read and a button held through it; a progress screen; the recording of kept presses and its replay |
| `pad_tap_sdl` (`pad_tap_sdl_test.c`) | the window build only: the same through SDL's virtual controllers and `input_sdl.c`, for both players' ports, a controller taken away with a press waiting, and controller and keyboard presses under a progress screen, before a state's load and as the focus goes, with the places that call for it |
| `pad_kind` (`pad_kind_test.c`) | every SDL gamepad type's kind and name (PS4 and PS5 the PlayStation 4 / 5 kind), the id table (Stadia, Luna over USB and Bluetooth, the three NVIDIA SHIELD ids, before the type; ids it has no row for left to the type), values out of range, the kind the reported presses leave (a keyboard, mouse or touch press PlayStation) and the changes counted once each, and whether the last press came from a pad (`ico_input_last_press_from_pad`) |
| `trigger_stages` (`trigger_stages_test.c`) | the four thresholds on a sweep up and down with their hysteresis, a jump to either end, NaN, the reset; the option off frame for frame the same as absent over a 0..1..0 sweep of both triggers with the full pulls bound; on, the plain names at the half stage and the full ones at the full stage, the menus' word through the same stages, a button trigger giving both at half, an unsampled snapshot at half; each pad's own state and the merge rule, player 2's pad; both players' paths with two and three pads, option on and off (another slot's pull, light or full, never reaches player 1; slot 1's reaches player 2 alone; slot 0's reaches player 1 alone; a lone pad in slot 1); the extra buttons bound to nothing reaching the remap capture only (not photo mode's prompts or the controller kind), bound ones counting as presses; the capture on release; the names (`misc1` .. `misc6`, the full pulls), the seam, the log text, the key's parse and write |
| `trigger_feel` (`trigger_feel_test.c`) | the resistance step through a fake sender: the packet byte for byte (each trigger's step and clear, both in one, a step and a clear in one, nothing to send), the gate (a Steam Input stand-in, another maker's PS5 pad, a DualShock 4, an Xbox pad), nothing with the option off, one packet per change and none while it stays, the clear when the binding or the option goes, at close and at quit, a slot reopened, a refusal stopping the slot until it reconnects, the rumble's re-send at once after a packet with a changed low bit (twice in a row, the high motor alone, a value of 1, none with no rumble, none after a refusal), the log text |
| `pad_caps` (`pad_caps_test.c`) | what each controller can do: set, get and clear per slot, the queries (a light, an axis trigger on either side, the PS5 slots from the real type), the properties read again after the open (a light appearing, the connection, trigger rumble; types and triggers kept), the log's text form (a short buffer, values out of range), a slot reused by another pad, slots out of range and a NULL record, and the `ICO_PAD_FAKE` fake from the environment (read before a first set, replaced by an opened pad) and from text (each case alone, empty pads, an unknown word, at most a pad a slot); the start summary's controller field with four fake pads with long names (whole records or none in every room from the least to 448 bytes, the ones left out counted, the summary's later fields never cut whatever the other fields take) |
| `pad_light` (`pad_light_test.c`) | the light bar: a colour at a level, the first step and an inactive one, each state's colour, the carried-off pulse's bounds, the cross-fade's ends, the hit's flash, the save's swell, the idol doors' flicker and its end, the game over's fade to off and its end at a stage entry, the game over with the game-over screen paused (the fade still reaches off; Continue, Quit to the title and New Game), a real pause holding the flash, the swell and the pulse, an exact load's rebase (from the game-over screen into play, mid-fade, during the flicker, counters that jumped, onto the game-over screen, before any colour), the events' order, the colour a function of the struct alone (a straight run, one with other machines and the program's copy stepped between its ticks, a copy made mid-way), the program's copy; the sender over a fake (a change only, the 100 ms limit, a new pad's first send, a failed send stopping the slot and its log rule, Off, the release constant) and the light's re-reads after a connect (none and no line while Light bar is off, the count going on once it is on) |
| `pad_invert` (`pad_invert_test.c`) | Invert camera X and Y: the keys (off by default, read, written only when changed or named, read back), the superseded `mouse_invert_y` read as `camera_invert_y` without one, never written, and a change of the row from it kept; no source's step turning its stick (controller, touch, mouse, keys, player 2's controller); through `scePadRead`, for the controller, touch's look pad, the mouse and the keys, the four Mirror x Invert X cells of the frame and the turn on screen and Invert Y under both mirrors; the camera's bytes negated with their length kept, the menus' bytes (buttons, left stick through `ico_pad_menu_stick_x`, the word) unchanged, `ico_input_stick_as_pushed` giving the bytes as pushed with the stick fix and the mirror (the keys' stick too), and leaving other bytes and a read without a controller alone; y as pushed while Developer > Free movement is on; port 1 never turned; touch's buttons, overlay and layout editor the same with the rows on; a scan of `input_sdl.c`'s capture and editor step and `photo_ui.c`'s reads |
| `mouse_camera` (`mouse_camera_test.c`) | the camera step arithmetic, and the speed and range applied only while the mouse drives the camera |
| `pad_script` (`pad_script_test.c`) | the script reader and what libpad then shows the game's pad state machine, replayed from `pad.c`'s libpad calls in their order |
| `movie_pad` (`port/platform/test/movie_pad_test.c`) | the Start edge through the game's own pad code during a movie ([FMV.md](FMV.md)) |

The first fourteen are registered in `port/input/CMakeLists.txt` (`pad_hold` and `pad_tap_sdl` in its `pad_hold.cmake`), `pad_script` in
`port/null/CMakeLists.txt`, `movie_pad` in `port/platform/CMakeLists.txt`. Run them with
`ctest --preset linux-x64 -R '^(input|input_record|touch|touch_edit|key_hold|pad_hold|pad_kind|trigger_stages|trigger_feel|pad_caps|pad_light|pad_invert|mouse_camera|pad_script|movie_pad)$'`
([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).
