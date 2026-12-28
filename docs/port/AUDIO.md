# Audio

How the game's sound reaches the speakers: the game's sequencer runs as compiled, its RPC to the
[IOP](ARCHITECTURE.md#terms) sound driver lands in a host server that does what SNDN2DRV.IRX did,
the driver's [libsd](ARCHITECTURE.md#terms) calls drive a software [SPU2](ARCHITECTURE.md#terms),
and the SPU2 is rendered on one of two clocks: the audio device's, by SDL's audio thread whenever
the device asks for sound (the window build's default), or the game's, once per
[vsync](ARCHITECTURE.md#terms) by the host loop into an SDL3 device, a WAV file, or nothing.
[ARCHITECTURE.md](ARCHITECTURE.md) places this layer among the others.

## Files

| path | what it holds |
| --- | --- |
| `sce/libsndn2/sound.c` | the Sg sequencer the game calls (Sony's `libsndn2.a(sound.o)`, reconstructed), with its host seams |
| `port/audio/spu2.h`, `spu2.c` | the software SPU2: voices, envelopes, interpolation, mixing, reverb, transfers, the AutoDMA input, IRQ |
| `port/audio/spu2_internal.h` | what `spu2.c`, `spu2_tables.c` and the tests share; the stage profile |
| `port/audio/spu2_tables.c` | the Gaussian interpolation table, the reverb resampling filter, the built-in reverb presets |
| `port/audio/adpcm.h`, `adpcm.c` | the SPU ADPCM block decoder |
| `port/audio/spu2_sd.h`, `spu2_sd.c` | the libsd front end: libsd's calls and encodings as SPU2 register writes |
| `port/audio/libsd_irx.h`, `libsd_irx.c` | the reverb presets and the idle voice block read from the disc's LIBSD.IRX |
| `port/audio/sndn2_host.h`, `sndn2_host.c` | SNDN2DRV.IRX as a host SIF server: the packet dispatcher, the reply page, the pitch table |
| `port/audio/sndn2_internal.h` | what the dispatcher and the stream engines share |
| `port/audio/stream.c` | the driver's ADPCM stream engine and PCM mixer |
| `port/audio/stream_follow.h`, `stream_follow.c` | how far each ADPCM stream is behind the game after the output device lost time, and how it makes that up |
| `port/audio/lead_follow.h`, `lead_follow.c` | how long the output device's period has to be for the lateness measured, and when it goes back |
| `port/audio/stream_watch.h`, `stream_watch.c` | the stream log lines, the heartbeat's stream part, the end-of-run stream counts and the stream playing in a slot (Game speed) |
| `port/audio/mix_gain.h`, `mix_gain.c` | the music, effects, voice and film gains on the voice volumes |
| `port/game/voice_bank.h`, `voice_bank_live.c` | the voice gain's test of a vab: the characters' voice bank (`com_v.hd`) found by name in the running disc's `seFile`; whether a disc stream plays to its end once (Game speed) |
| `port/audio/volume.c` | the output volume, the output's play ratio and the choice of its clock |
| `port/audio/audio_lock.h`, `audio_lock.c` | the one lock over the SPU2 and the driver; the driver's tick clock |
| `port/audio/audio_host.h`, `audio_host.c` | the output's clock: the per-vsync render and its sinks, the device's render and its watchdog; mirror mode's pan swap; the voices-cut line |
| `port/audio/out_sdl.c` | the SDL3 output (window build): the pull path and the push |
| `port/audio/wav.c` | the WAV writer behind the audio dump |
| `port/audio/start_music.h`, `start_music.c` | the start-up screen's music: the track from its `adpcmFile` record, the `.int` decoder with its loop, the level, the state (delay, fades, toggle) |
| `port/platform/start_music_host.h`, `start_music_host.c`, `start_music_wire.c` | the start-up screen's music in the program: its worker and SDL stream, the toggle's events, the release before the game's audio opens |
| `port/audio/CMakeLists.txt` | the `ico_audio` and `ico_sndn2` libraries and the audio tests |
| `port/audio/test/` | the audio unit tests and the render benchmark |

`ico_audio` (the SPU2, ADPCM, libsd front end, tables, volume, gains, the audio lock) is integer
code with no platform dependency; `ico_sndn2` adds the sequencer, the driver, the LIBSD.IRX reader, the
streams, the audio host and the WAV writer, and `out_sdl.c` when the build has a window and SDL3
(`port/audio/CMakeLists.txt`).

## The path of a sound

1. The game's sound thread calls the Sg sequencer (`SgSePlay`, `SgCalledTickProc`, the
   `SgStAdpcm*` and `SgStPcm*` stream calls). The sequencer fills a page of 16-byte packets and
   sends it to the IOP by [SIF](ARCHITECTURE.md#terms) RPC (`sce/libsndn2/sound.c`).
2. The [SIF](ARCHITECTURE.md#terms) layer runs the registered host server synchronously
   (`port/data/sif_host.c`; [DATA.md](DATA.md) "SIF and IOP RAM"). The server is
   `ico_sndn2_host_serve` (`port/audio/sndn2_host.c`).
3. Each packet becomes the libsd calls SNDN2DRV.IRX made, through the
   front end in `port/audio/spu2_sd.c`, which turns them into timed SPU2 register writes and
   transfers.
4. The 48 kHz frames are rendered with `spu2_render` on one of two clocks
   ([The output's clock](#the-outputs-clock)): on the device's, SDL's audio thread renders what the
   device asks for, and the driver's writes land at its next callback; on the game's, once per
   vsync the host loop calls `ico_audio_host_vsync` (`port/platform/host_loop.c`), which renders the
   vsync's frames and hands them to the sinks (`port/audio/audio_host.c`).

The server runs on the game's sound [fiber](ARCHITECTURE.md#terms), on the one simulation thread.
On the game's clock the render runs there too, in [host context](ARCHITECTURE.md#terms) at the
vsync, so the calls never overlap. On the device's clock the render runs on SDL's audio thread,
and one lock serializes it with everything on the simulation thread that reaches the SPU2 or the
driver's state ([The audio lock](#the-audio-lock)). The driver runs in every build, headless
included, because the game reads the envelopes and stream offsets the driver reports
(`port/audio/audio_host.h`, header comment).

### The audio lock

`port/audio/audio_lock.h` is one lock over the SPU2 and the driver's state
(`port/audio/audio_lock.h`, header comment). The SDL output installs it as an SDL mutex, which is
recursive, when it opens on the device's clock (`port/audio/out_sdl.c` (`lock_create`)); with
nothing installed (the headless build, the game's clock, every unit test that installs none)
`ico_audio_lock` and `ico_audio_unlock` do nothing. The taker's function name is kept while it
holds the lock (`ico_audio_lock_holder`), so the log can say who the audio thread waited for.
`movie_init` and the music gallery, whose code the save states of released versions name, take it
through a function out of line (`ICO_AUDIO_LOCK_FOR`), which keeps their code. It is taken by:

| site | why |
| --- | --- |
| `ico_sndn2_host_serve` (`port/audio/sndn2_host.c`), the whole body | every packet's register writes and transfers, the stream engines, the reply page; the tick's reply is copied out under the lock, since the host SIF copies it after the serve returns (`reply_out`) |
| `ico_sndn2_host_reset`, `ico_sndn2_host_register` | `spu2_reset` and the disc's tables |
| `ico_audio_set_gain`, `ico_audio_gain_reapply` (`port/audio/mix_gain.c`) | the Settings menu's gains re-issue the voice volumes |
| `audioFrame`, `voiceSounding`, `sampleBlocks`, `findEffectVoices`, `streamTick` (`port/ui/gallery_play.c`) | the music gallery's reads of the SPU2 |
| `iop_write` and the PCM buffer's clearing in `movie_init` (`port/fmv/movie.c`) | the PCM buffer the driver's mixer reads inside the render (`pcm_mix`) |
| `cut_line` (`port/audio/audio_host.c`) | the once-a-second look at the cut voices |
| a save state's copy and its load (`port/game/state_host.c`) | the AUDIO blocks of the save state registry (the SPU2, the libsd layer, the gain tags and cached volumes, the driver, the streams, the EE sequencer's .bss: `ico_audio_state_register`, `ico_sound_state_register`) are copied under it at a save; a load holds it for the whole restore, IOP RAM included, so the device's thread renders either the old state or the restored one ([PLATFORM.md](PLATFORM.md#saving-and-loading)) |

One movie write stays outside it: `close_all` (`port/fmv/movie.c`) frees the PCM buffer's IOP
memory before the `SgStPcmClose` and `SgStPcmQuit` packets it queues reach the driver at the next
tick, so for that tick `pcm_mix` can still read the freed (and possibly reused) range on the
device's thread. It is a race only formally: the end of a film's loop stops its channels at volume
0 first (`audio_reset`: `SgStPcmVolume(3, 0, 0)`, `SgStPcmStop(3)`), and a film without sound never
plays them, so nothing read there is heard.

After a load, outside the lock (SDL's stream lock is taken), `ico_audio_host_flush` drops what the
device has queued: `ico_audio_sdl_flush` pauses and resumes the stream as the Android lifecycle
does (`ico_audio_sdl_pause`), so the queue is emptied, the pull path's accounting is level with
the game again and the next sound ramps in from silence, logged as
`audio: the output's queue dropped after a save state's load`; nothing without the SDL output.
The cached voice volumes are then issued again under the gains now (`ico_audio_gain_reapply`):
the gains are the player's settings and are not in a state.

Nothing under the lock switches fibers (the host SIF runs the server synchronously,
`port/data/sif_host.c`) or calls SDL's stream functions; the audio thread takes it inside SDL's
stream lock, never the other way round, and tries it for at most a quarter of a device period
(`port/audio/out_sdl.c` (`pull_lock`)). The serve's log lines (`sw_log`, `sndn2_log_once`) are
written while the lock is held, so a slow write of the log (Android also mirrors each line to
logcat) lengthens that hold; they are rate-limited or once a run. The shutdown closes the SDL
output before it reads the SPU2's statistics (`ico_audio_host_shutdown`).

## The software SPU2

`port/audio/spu2.h` models the PS2's sound processor: two cores of 24 ADPCM voices over 2 MB of
sound RAM (`SPU2_RAM_SIZE`), a reverb unit per core, core 0's output mixed into core 1, rendered as
48 kHz interleaved stereo 16-bit (`SPU2_RATE`). It is clean-room: the voice, envelope,
interpolation and reverb units follow psx-spx (the SPU2 cores share them with the PS1 SPU), the
register map follows ps2sdk's `spu2_mmio_hwport.h` layout, and no emulator code is used
(`port/audio/spu2.h`, header comment). Every behaviour in `spu2.c` is from psx-spx's SPU
description unless a comment there names another source (`port/audio/spu2.c`, header comment).

### Units and registers

SPU addresses (SSA, LSAX, NAX, ESA, IRQA, TSA and the reverb offsets) count 16-bit halfwords and
are 20 bits wide (`SPU2_ADDR_MASK`); a byte address is twice the SPU address. Time is the output
frame counter, 0 at `spu2_reset` and read with `spu2_time` (`port/audio/spu2.h`, Units).

Registers are addressed by their offset within a core in ps2sdk's layout: a voice's parameters
at `SPU2_R_VP(v) + SPU2_VP_*`, its addresses at `SPU2_R_VA(v) + SPU2_VA_*`, the voice switches
(PMON, NON, VMIXL/R, VMIXEL/R, KON, KOFF, ENDX) as pairs of halfwords (voices 0-15, then 16-23),
and the 0x760 block (master, effect, external and AutoDMA input volumes, the reverb coefficients)
with core 0's offsets for both cores, the `core` argument choosing the bank (`port/audio/spu2.h`,
register offsets).

`spu2_write_reg` queues a write to take effect before the frame rendered at its time; writes with
equal times apply in call order, and a time already rendered means "before the next frame".
`spu2_read_reg` returns the state as of the last rendered frame; ENVX, VOLX, MVOLX, NAX, LSAX,
ENDX and STATX read live state (`port/audio/spu2.h` (`spu2_write_reg`, `spu2_read_reg`)). Writes
and transfers wait in a time-ordered event queue of 16384 entries; a full queue runs its oldest
event at once (`port/audio/spu2.c` (`ev_push`, `ev_run_due`)).

A write to NAX moves the voice to that block and reloads it; a write to the DATA port stores the
halfword at TSA and advances TSA (the manual transfer); KON and KOFF key the voices whose bits are
set (`port/audio/spu2.c` (`reg_apply`)).

### One frame

The reference renderer, `frame`, renders one output frame (`port/audio/spu2.c`, header comment):

1. apply the queued register writes and transfers due at this frame;
2. for core 0, then core 1 (`core_frame`): run the 24 voices, each one interpolated (or the noise
   generator's level for a voice in NON), enveloped and scaled by its volume, summed into the dry
   and wet buses by VMIXL/VMIXR/VMIXEL/VMIXER; then `core_finish` adds the external input (core
   1: core 0's output through AVOL) and the AutoDMA input (through BVOL) as MMIX selects, runs the
   reverb, adds its output through EVOL and applies the master volume;
3. store the write-back areas and output core 1's result.

The write-back areas follow the PCSX2 wiki's description: each core writes its voice 1 and voice
3 outputs (core 0 at halfword 0x400 and 0x600, core 1 at 0xC00 and 0xE00), core 0 its output
(0x800, 0xA00), and each core its four voice buses (core 0 from 0x1000, core 1 from 0x1800), every
area a ring of 0x200 samples indexed by the frame count (`port/audio/spu2.c` (`core_finish`)).

### Voices

`key_on` latches SSA as the voice's address, clears the decoder history and the interpolator,
starts the attack phase from level 0, clears the voice's ENDX bit and loads the first block
(`port/audio/spu2.c` (`key_on`)). `key_off` moves a sounding voice to release.

A voice decodes one 16-byte ADPCM block at a time (`voice_load_block`). A block with the loop
start flag sets LSAX to its own address. At the end of a block with the loop end flag the voice
sets its ENDX bit and jumps to LSAX; without the repeat flag as well, it is the "end + mute" code
and the envelope drops to 0 in release (`voice_fetch`). A block may start in the last 16 bytes of
sound RAM and then wraps to address 0, as every access does (`ram_block`).

NAX reads as the halfword the next sample comes from: the block's address plus 1 (the header
halfword) plus the sample position over 4 (`port/audio/spu2.c` (`voice_nax`)). The driver's
stream scheduler reads it to tell which half of a ring a voice is playing (below).

The pitch counter follows psx-spx's "Pitch Counter": the PITCH register is added each frame (capped
at 0x4000, four times the output rate), whole samples are shifted into the interpolator, and a
voice in PMON has its step scaled by the previous voice's output of the same frame
(`port/audio/spu2.c` (`voice_frame`)). Interpolation is the 4-point Gaussian of `spu2_gauss`
indexed by the counter's fraction (`interpolate`). The noise generator steps by each core's ATTR
noise clock (`noise_tick`).

### Envelopes and volumes

`env_tick` is one step of the SPU envelope generator for ADSR phases and volume sweeps: a 7-bit
rate (shift and step), linear or exponential, increasing or decreasing, with psx-spx's special
cases (an exponential increase above 0x6000 slows, an exponential decrease scales the step by the
level) and the "all rate bits set" case that neither steps nor saturates. `spu2_env_tick` exposes
it to the tests (`port/audio/spu2_internal.h` (`spu2_env_tick`); `port/audio/spu2.c`
(`env_tick`)).

`adsr_tick` runs a voice's ADSR from ADSR1 and ADSR2: attack until the level reaches 0x7FFF,
decay (exponential) while the level is above the sustain level (SL + 1) x 0x800, sustain at its
own rate and direction, release until the level reaches 0 and the voice goes off
(`port/audio/spu2.c` (`adsr_run`, `adsr_tick`)).

A voice or master volume register with bit 15 clear is a fixed level (bits 0-14, the volume over
2); with bit 15 set it sweeps from the current level through `env_tick` (bit 14 exponential, 13
decrease, 12 negative phase, bits 0-6 the rate) (`port/audio/spu2.c` (`vol_write`, `vol_tick`)).

### Reverb

`reverb_step` is one 24 kHz step of psx-spx's "Reverb Formula" over the core's work area, from
ESA to the end address (EEA << 16 | 0xFFFF); `rv_plan_build` reduces every address offset modulo
the area's size once per chunk, so a step needs no division (`port/audio/spu2.c` (`reverb_step`,
`rv_plan_build`)). The work area is written only with ATTR's effect bit set
(`SPU2_ATTR_EFFECT`).

`reverb_frame` runs the reverb every second frame: the wet input goes through the 39-tap
resampling filter `spu2_reverb_fir` down to 24 kHz, and the output through the same filter back
up to 48 kHz (zero-stuffed, gain 2). The filter is half-band and symmetric, so only its non-zero
taps are summed, in pairs, with the same integer result (`port/audio/spu2.c` (`fir_even`,
`reverb_frame`)).

The ten reverb presets are libsd's effect modes (off, room, studio small, medium and large, hall,
space echo, echo, delay, pipe): a work area size in bytes and the 32 register values in psx-spx's
PS1 order (`port/audio/spu2.h` (`spu2_reverb_preset`)). `spu2_reverb_apply_preset` writes one as
libsd's `sceSdSetEffectAttr` does: the work area is the last size/2 halfwords below the core's end
address, the address registers take the preset's 8-byte units times 4, the coefficients go in
unchanged (`port/audio/spu2.h` (`spu2_reverb_apply_preset`)).

### Transfers, the AutoDMA input and IRQ

`spu2_dma_write` and `spu2_dma_read` copy at once. `spu2_voice_trans` is a timed transfer on DMA
channel 0 or 1 (libsd's channel is the core): the data is copied at its time, the channel stays busy
for the transfer's duration, then the channel's callback runs; a call on a busy channel returns -1,
libsd's busy check (`port/audio/spu2.h` (`spu2_voice_trans`)). The duration is the length over the
rate set by `spu2_set_dma_rate`, rounded up; at rate 0, the default, a transfer completes one frame
after it starts (`port/audio/spu2.c` (`dma_duration`)). Nothing outside `port/audio/spu2.c` and the
tests calls `spu2_set_dma_rate`, so every transfer takes one frame. `spu2_voice_trans_wait` finishes
a transfer at once (libsd's blocking status wait, which cannot advance render time).

The AutoDMA input reads a host ring of 0x800 bytes as libsd's looping block transfer lays it out:
two halves of 0x400 bytes, each 256 left samples then 256 right. One stereo sample is consumed per
frame, and each finished half calls the callback, which refills that half in place
(`port/audio/spu2.h` (`spu2_memin_start`); `port/audio/spu2.c` (`memin_sample`, `memin_advance`)).

A core with ATTR's IRQ bit set raises its IRQ when a voice reads the ADPCM block holding IRQA, a
transfer or a DATA-port write stores to it, or a write-back stores to it; the flag stays set until
`spu2_irq_clear` (`port/audio/spu2.c` (`irq_check`); `port/audio/spu2.h`, Interrupts). The driver
sets no IRQ callback.

### Chunked rendering

`spu2_render` gets the reference renderer's bits faster by rendering up to 256 frames voice by
voice (`render_chunk`), over a stretch where nothing outside the SPU2 can look or change anything:
no queued write or transfer falls due, no transfer finishes, the AutoDMA callback comes only after
the last frame, and no IRQ can be raised (each core's IRQ disabled or already pending)
(`port/audio/spu2.c`, "Chunked rendering", `chunk_frames`, `chunk_allowed`). Inside such a stretch
the registers are constant and voices of one core interact only through PMON. A voice that loads a
block from sound RAM the chunk's frames write (a write-back or reverb work area) flags a hazard;
the voices are put back and the stretch renders frame by frame. `spu2_get_stats` counts the
chunks, the chunked and exact frames and the hazards; `ico_audio_host_shutdown` logs them
(`audio: SPU2 rendered ...`). `spu2_set_exact(1)` forces the reference renderer, for the tests
that compare the two (`port/audio/spu2_internal.h` (`spu2_set_exact`)).

### Voices cut short

A key-off of a sounding voice (envelope above 0) whose ADSR2 release rate (bits 0-4) is 0 is the
fastest release: a linear one steps -0x4000 a frame, from full level to 0 in two frames, a step
the size of the voice's amplitude, which is heard as a click. `key_off` counts these in
`spu2_stats` (`cuts`), with the loudest one's `|out * volume >> 15|` (the last rendered frame's
enveloped sample times the louder volume level), its envelope level and ADSR2; `spu2_take_cuts`
returns the same for the cuts since its last call (`port/audio/spu2.c` (`cut_note`, `key_off`);
`port/audio/spu2.h` (`spu2_stats`)). None of it changes the output. The game cuts its sounds this
way at a stage change: the stage manager's `sndBgmReadyNextStage` stops every sound of play mode 1
(`soundSePlayModeStop`) through `_soundSeDefStop(id, 1)`, whose `SgSeStop(h | 0x8000)` writes
ADSR1 = ADSR2 = 0 through command 0x02 and sets the key-off bit that the same tick's page carries
(`ico2/common/src/StageManager.c`; `ico2/fumi/sound/soundManager.c` (`sndBgmReadyNextStage`);
`ico2/fumi/sound/s_init.c` (`soundSePlayModeStop`, `_soundSeDefStop`); `sce/libsndn2/sound.c`
(`SgSeStop`)), so the PS2 clicks there too. At most
once a second `ico_audio_host_vsync` logs the cuts since the last look through the shared limiter,
with the vsync, the stage the host loop names (`ico_audio_host_set_stage`), the loudest one's
release length and level, and its peak as a fraction of full scale (`port/audio/audio_host.c`
(`cut_line`)):

    audio: 6 voices cut short at vsync 12345 (stage 3): a 2-sample release from level 7fff; loudest 0.18 of full scale (-15 dB)

and the shutdown the run's count: `audio: N voices cut short over the run (a release at rate 0);
loudest ...`.

### Determinism

The SPU2 uses integer arithmetic only (right shifts of negative values are arithmetic on every
supported compiler), so the same writes at the same times render the same bits on every host
(`port/audio/spu2.h`, Determinism). `spu2_render_crc` holds the renderer to golden CRCs (Tests).

### Tables

`port/audio/spu2_tables.c` holds three tables transcribed by script from psx-spx's "Sound
Processing Unit (SPU)" page, unedited (`port/audio/spu2_tables.c`, header comment):

| table | what it is |
| --- | --- |
| `spu2_gauss` | the 512-entry "4-Point Gaussian Interpolation" table; each set of four taps sums to 0x7F7F..0x7F81 (`spu2_test` checks it) |
| `spu2_reverb_fir` | the 39-tap "Reverb Buffer Resampling" filter |
| `spu2_reverb_presets` | "SPU Reverb Examples" in libsd's effect mode order, with psx-spx's work area sizes in bytes; the built-in values the disc's LIBSD.IRX replaces |

### ADPCM

`port/audio/adpcm.h` decodes the SPU ("VAG") ADPCM block: 16 bytes to 28 signed samples. Byte 0
holds the shift (bits 0-3) and filter (bits 4-6), byte 1 the flags (bit 0 loop end, bit 1 loop
repeat, bit 2 loop start), bytes 2-15 the 28 nibbles, low nibble first. A sample is
`clamp16((nibble << 12 >> shift) + ((old*f0 + older*f1 + 32) >> 6))` with one of the five filter
pairs (0,0) (60,0) (115,-52) (98,-55) (122,-60) (`port/audio/adpcm.h`, header comment). Written
from psx-spx's description, integer only (`port/audio/adpcm.c`, header comment). The game's
`.int` streams are decoded here too, as SPU2 voices.

### Where the model is approximate

What the sources state as unknown or approximate:

- Filters 5-7 are not documented and decode as filter 0 (`port/audio/adpcm.h` (`adpcm_filter`));
  shifts 13-15 are reserved and act as 9 (`port/audio/adpcm.c` (`adpcm_decode_block`)).
- `spu2_sd_set_effect_attr` ignores the delay and feedback fields (`port/audio/spu2_sd.h`
  (`spu2_sd_set_effect_attr`)), and the S/PDIF mode does nothing (`port/audio/spu2_sd.c`
  (`spu2_sd_set_core_attr`)).
- Transfer durations are one frame (above): the real DMA rate is not modelled.
- Without the disc's tables the reverb presets are psx-spx's and the pitch table is a formula that
  is 1 off in 32 entries (below).
- Whether the game ever indexes the pitch table outside its 608 entries is not known
  (`port/audio/sndn2_host.c` (`ico_sndn2_pitch_compute`)).

## The libsd front end

`port/audio/spu2_sd.h` gives the SPU2 the calls SNDN2DRV.IRX makes, with libsd's argument
encodings (`SD_VPARAM_*`, `SD_PARAM_*`, `SD_SWITCH_*`, `SD_ADDR_*`, `SD_CORE_*`, the effect modes)
restated as `SPU2_SD_*` so the port does not depend on ps2sdk's headers. Behaviour follows the
disc's LIBSD.IRX where its code was read and ps2sdk's clean-room libsd (`freesd.c`, `effect.c`,
`voice.c`; read for behaviour, no code taken) elsewhere (`port/audio/spu2_sd.h`, `spu2_sd.c`,
header comments).

Every write is stamped with the time set by `spu2_sd_set_time` (never behind `spu2_time`). The
driver stamps each RPC with the current SPU2 time, so its writes take effect at the start of the
next rendered block: on the device's clock the next callback, at most one device period (10 ms)
later; on the game's clock the next vsync's block (`port/audio/sndn2_host.c`
(`serve_locked`)).

The calls:

- `spu2_sd_set_param` / `get_param` (voice VOLL, VOLR, PITCH, ADSR1, ADSR2, ENVX, VOLX; MMIX and
  the core volumes), `set_switch` / `get_switch` (PMON, NON, KON, KOFF, ENDX, the VMIX masks),
  `set_addr` / `get_addr` (ESA, EEA, TSA, IRQA, a voice's SSA, LSAX, NAX; byte addresses), and
  `set_core_attr` / `get_core_attr` (effect enable, IRQ enable, mute, noise clock, S/PDIF), each
  mapped onto the register its libsd entry names.
- `spu2_sd_init` is LIBSD.IRX's `sceSdInit`, read off its code: on a cold init every voice keyed
  off, PMON and NON cleared on core 1 only (the IRX's loop over the cores never steps the register
  base), the mode-0 effect area placed below each core's end address; then the idle block written
  at byte 0x5000 with the 16 bytes that follow it (zero), every voice's volumes zeroed, pitch
  0x3FFF and SSA at the idle block, all voices keyed on and off, ENDX of core 0 cleared, and the
  core volumes set as `InitCoreVolume` does (`port/audio/spu2_sd.c` (`spu2_sd_init`)).
- `spu2_sd_set_effect_attr` loads the mode's preset, sets EVOL to the depths and ESA from the
  core's EEA, and with `SPU2_SD_EFFECT_MODE_CLEAR` zeroes the work area; a mode above 9 returns
  -1.
- `spu2_sd_voice_trans` is `sceSdVoiceTrans` (returns the size, or -1 while the channel is busy);
  `spu2_sd_voice_trans_status` polls (flag 0) or finishes the transfer at once (flag 1).

## Values read from the disc

No byte of Sony's modules is in the repository; the two tables the SPU2 needs from them are read
from the player's disc at start-up (`port/audio/libsd_irx.h`, `port/audio/sndn2_host.h`).
Both modules are byte-identical on the European disc (SCES-50760), the Japanese disc
(SCPS-11003) and the Korean disc (SCPS-56001) (the Korean disc's seven IOP files, six IRX and
IOPRP224.IMG, were compared with the other two discs' byte for byte), so one
size and one set of addresses serve all three:

| file | bytes | SHA-1 (all three discs) |
| --- | --- | --- |
| `LIBSD.IRX` | 26,285 | `49bbaf50d622b04c02dd645fde1b33972b16567f` |
| `SNDN2DRV.IRX` | 20,941 | `a8b01a0e88a05b96133bc358f4cb722dd9d5ff58` |

### LIBSD.IRX

`ico_libsd_load` opens `LIBSD.IRX` on the mounted disc, checks its size against the disc's
(`ICO_LIBSD_IRX_SIZE`, 26285 bytes), finds the `.data` section by name and reads three tables at
the module addresses found through the code that reads them: the ten work area sizes at 0x41C8,
the ten 0x44-byte presets at 0x41F0 (both read by `sceSdSetEffectAttr`), and the 16-byte idle
voice block at 0x4A60 (written by `InitVoices`) (`port/audio/libsd_irx.h` (`ICO_LIBSD_*`)).
`ico_libsd_parse` refuses a table that fails its structural checks (every preset's flags word 0,
its address registers inside its work area, the input volumes of modes 1-9 0x8000, the idle
block's loop flags).

On success the values are installed (`spu2_reverb_set_preset`, `spu2_sd_set_idle_block`) and one
line names any mode that differs from the built-in values:

    libsd: reverb presets, work area sizes and idle block from the disc's LIBSD.IRX

On any failure the built-in values stay and one line says why:

    libsd: <reason>; using the built-in reverb presets (psx-spx) and idle block (ps2sdk)

The built-in idle block is ps2sdk's `VoiceDataInit`, sixteen 0x07 bytes, the same as the disc's
(`port/audio/spu2_sd.c` (`idle_block`)).

### SNDN2DRV.IRX's pitch table

The driver turns a note into a PITCH value through a table of 608 u16 entries in 1/16-semitone
steps, entry 208 = 0x1000. `ico_sndn2_pitch_load` reads it from `SNDN2DRV.IRX` on the disc (file
offset 0x3900, 0x4C0 bytes) after checking the file's size against the disc's (20941 bytes, the same on all three discs);
a table without 0x1000 at entry 208 is refused. The table is not checked for order: the disc's has
two entries below their predecessors (64 and 172) (`port/audio/sndn2_host.c`
(`ico_sndn2_pitch_load`)). The log line on success:

    sndn2: pitch table: 608 entries from the disc's SNDN2DRV.IRX

Without the file the driver uses `floor(4096 * 2^((i - 208) / 192))`
(`ico_sndn2_pitch_formula`), 1 low or high in 32 entries of the disc's table, and says:

    sndn2: pitch table: <reason>; using the formula floor(4096 * 2^((i - 208) / 192))

`ico_sndn2_pitch_compute` is command 0x04's arithmetic, the IRX's 32-bit unsigned arithmetic: the
table index from the note's distance to the base note within the octave, the pitch bend times its
range and the fine tune, the entry shifted by whole octaves, then scaled by 441/480 and by the
packet's 24-bit scale in 1/4096 units. The IRX does not check the index; the port clamps it,
counts it (`ico_sndn2_pitch_clamps`) and logs the first one:

    sndn2: pitch index <i> outside the table (base ... note ... fine ... bend ... range ...): clamped

## The sound driver: SNDN2DRV.IRX as a host server

`ico_sndn2_host_register` is called by the sequencer's `SgSndn2RemoteInit` before it binds. The
first call powers the SPU2 on (`spu2_reset`), loads the pitch table and LIBSD.IRX's values, and
registers `ico_sndn2_host_serve` under the IRX's server id `ICO_SNDN2_SERVER_ID` ("sndn"); later
calls register again only (`port/audio/sndn2_host.c` (`ico_sndn2_host_register`)). Every command
and its libsd calls are as read off the code of the player's SNDN2DRV.IRX (PAL disc); the comments
name the IRX's handler addresses (`port/audio/sndn2_host.c`, header comment).

`ico_sndn2_host_serve` takes two RPC numbers (`port/audio/sndn2_host.h`):

- `ICO_SNDN2_RPC_TICK` (0x64): a page of 16-byte packets, each dispatched in order, then the ADPCM
  stream scheduler and its queue (`st_adpcm_tick`), then the 0x200-byte reply page.
- any other number (the [EE](ARCHITECTURE.md#terms) sends only `ICO_SNDN2_RPC_INIT`, 0x65): one
  packet, and a zeroed return page.

### The packets

A packet is four little-endian words: the command, an id (a voice slot, core * 24 + voice, or a
mask), and two arguments (`port/audio/sndn2_host.c` (`dispatch`)):

| command | effect |
| --- | --- |
| 0x01 | a voice's VOLL and VOLR, through the music and effects gains (`ico_audio_gain_voice`) |
| 0x02 | a voice's ADSR1 and ADSR2 |
| 0x03 | a voice's SSA |
| 0x04 | a voice's PITCH from `ico_sndn2_pitch_compute` |
| 0x0A, 0x0B | KON, KOFF for the two cores' masks (0x0B's id is ignored) |
| 0x0C | the effect send masks VMIXEL and VMIXER, per core |
| 0x0D | NON masks |
| 0x14 | a core's EEA |
| 0x15 | a core's effect mode (depths 0) and its effect enable |
| 0x16 | a core's EVOL left and right |
| 0x17, 0x18 | the last effect attributes with a new delay or feedback, re-applied (0x17 is never sent by the game) |
| 0x1E | `sceSdInit` (hot when the id's bit 0 is set), the cached voice volumes forgotten, the effect sends cleared, channel 0's DMA-done callback installed |
| 0x1F | channel 0's callback removed |
| 0x20, 0x21 | a transfer to or from sound RAM on channel 0, from IOP RAM; a range outside IOP RAM is dropped and logged once |
| 0x22 | the channel 0 status into the return word (never sent by the EE) |
| 0x28 | a core's master volume |
| 0x32 | sub-command 8: a core's noise clock; 10: the S/PDIF mode (nothing on the host); others logged once |
| 0x3C-0x43 | the ADPCM streams: 0x3C init, 0x3D nothing, 0x3E open, 0x3F close, 0x40 volume, 0x41 pitch, 0x42 play, 0x43 stop |
| 0x46-0x4F | the PCM channels: init, quit, open, close, volume, play, stop, seek, effect, buffer mode |

Any other command is logged once (`sndn2: command 0x.. ignored (not one the IRX handles)`) and does
nothing, as the IRX's jump table does. The driver's `sndn2:` diagnostics go through
`sndn2_log_once`: one line per kind of anomaly, then silence (`port/audio/sndn2_internal.h`); the
two below are counted instead.

### The EE's packet page

The sequencer queues every command in a page of at most 255 packets, which the sound thread's tick
sends (`_SgCalledTickProc`). On the PS2 a packet that finds the page full is dropped:
`_SgSetPkAdd` returns -1 and no caller checks (`sce/libsndn2/sound.c` (`_SgSetPkAdd`)). A stream
open that lands on a full page would lose its volume (0x40) or its key-on (0x42), which the game
sends once, and the piece would play silently or not at all for its whole length. The port hands
such a packet to the driver instead (`ico_sndn2_pk_full`, `port/audio/sndn2_host.h`): up to 4096
are kept and run right after the page's own packets in the same tick, in the order sent; the EE
still sees -1 and an unchanged page. This is [DIVERGENCES.md](DIVERGENCES.md) AU-7. The first full
page and every 100th after the first 8 are logged with the page's commonest commands, and every
full page is counted:

```
sndn2: packet page full (255 packets: 0x01 x255); the later packets of this tick are carried to the driver (page 1)
sndn2: the first packet carried past the page's 255 (packet 0x01): the PS2 would have lost it; the driver runs it after the page's own
sndn2: the first stream packet carried past the page's 255 (0x3E, a stream's open): without the carry the stream's volume would have been lost
```

The two carry lines come once a run each, the second for the first stream packet (0x3E open, 0x40
volume, 0x41 pitch, 0x42 play, 0x43 stop) the carry saved: the line that proves issue 101's
mechanism happened in a player's run (`port/audio/stream_watch.c` (`sw_carried`)).

A key-off from the sequencer that lands on one of the four stream voices (slot state 3, taken by
`SgGetSpuSlotMalloc(1)` in `AdpcmStreamInit`) is logged for the first 8 and counted, naming the
function that set the key-off bit: `sndn2: key-off from the sequencer (_SgContDump) on stream voice 2
(stream 43)`. Of the six sites (`_SgSeKeyOff`, `_SgSeqKeyOff`, `_SgContDump`, `SgVabClose`,
`SgBgmStop`, `SgSeStop`), only `_SgContDump` (the damper pedal's release) tests no slot state
(`sce/libsndn2/sound.c` (`sgHostKeyOffCheck`)).

### The reply page

Each tick fills one of two alternating 0x200-byte pages (`port/audio/sndn2_host.c` (`fill_page`);
offsets in `port/audio/sndn2_host.h`):

| offset | content |
| --- | --- |
| 0x000 | 48 words: each slot's ENVX & 0x7FFF |
| 0x0C0 | 48 words: each ADPCM stream's IOP read offset |
| 0x180 | 16 words: each PCM channel's read offset |
| 0x1C0 | the transfer counter of the last 0x20/0x21, written into both pages by the DMA-done callback (`dma0_done`) |

The game reads the envelopes and the offsets from this page, which is why the driver runs even
without an audio device (`port/audio/audio_host.h`, header comment).

**A key-on not rendered yet.** The sequencer frees a voice's slot at the first tick that reads an
envelope under 2 once two ticks have passed since the key-on (`sce/libsndn2/sound.c`
(`_SgSeqSeRrEnd`)); on a PS2 the chip has run two vsyncs by then. In the port the ticks can run on
while the SPU2's clock stands still: after a stall the output is held back until the game has caught
up (about six vsyncs after a stall of 110 ms or more), and the ticks of a lag being caught up can
fall between two of the device's callbacks. The envelope reads 0 all that time. A sound keyed on
once with the loop in its sample, as a room's wind and water are (`soundSeEnvPlay`,
`ico2/fumi/sound/s_init.c`), then lost its slot, played on with nothing owning it, and went silent
for good when the next sound took the voice. So the driver keeps the SPU2's time of each sequencer
key-on (`port/audio/sndn2_host.c` (`keyed_note`, `keyed_env`)) and reports an envelope of at least 2
until the SPU2 has rendered 1600 frames (two 60 Hz vsyncs) past it or a key-off is sent; from there
the page carries the envelope read. The record is not in a save state: after a load it is made again
from the restored SPU2's queued key-ons and running attacks (`ico_sndn2_host_loaded`), as the
streams' stop places, their time against the game and their watches are. The load does this before it
gives the audio lock back (`port/game/state_host.c` (`perform_load`)), so the device renders nothing
of the restored SPU2 by the records of the game before. Two limits are accepted:

- a state saved by a version without this, in the moment between a key-on and its render, can still
  lose that voice at the first tick after the load: the reply page it carries holds the 0, and the
  sequencer reads it before the driver fills a new one;
- a load starts the 1600 frames again for every voice whose attack is running, so a voice that never
  rises keeps its slot up to two vsyncs longer than without the load.

A voice that sounds for 120 ticks while its slot is free is logged once a stage; none is expected:

```
sndn2: voice 30 sounds with no sound owning it (stage 22): sample at 0x010100, envelope 7fff, for 120 ticks; it plays until another sound takes the voice
```

## Streams

`port/audio/stream.c` holds the IRX's two stream engines. Both read their data where the game put
it, in the IOP RAM stand-in (`port/data/iop_ram.h`) (`port/audio/stream.c`, header comment).

### ADPCM streams

The game's background reader fills each stream's IOP ring from the `.int` files with
`sceCdReadIOPm` (`ico2/fumi/sound/adpcm_init.c`, `ico2/fumi/ios/cdvd.c`). The IOP ring holds the
file's interleave: n = 1, 2 or 4 channels, 0x800 / n bytes of each per 0x800-byte sector. Each
stream voice plays an SPU ring (16 KB in the game) as one loop in two halves
(`port/audio/stream.c`, header comment):

- Every tick, `schedule` reads each active voice's NAX; when the voice has moved into the other
  half, it queues a FILL of the half it left.
- `run_queue` does at most one transfer per tick:
  `run_fill` de-interleaves the voice's channel into the IRX's 0x2000-byte staging buffer,
  patches the loop flags of the first and last block (so the ring loops and LSAX re-latches at its
  start), and sends it on channel 1. A queued KEYON keys its voices on and starts their
  scheduling.
- The IOP read offset the EE polls moves on by half the SPU ring times n at the next tick, when the
  transfer is over.

On the PS2 the SPU2 runs between any two ticks. Here it renders when the output device asks, so
several ticks can fall between two renders: with a period longer than a vsync, or when the game
catches up several vsyncs at once. Three rules in `port/audio/stream.c` keep the engine right then:

- **A voice whose key-on is not rendered yet has not started** (`unstarted`,
  `spu2_voices_unstarted`). Its registers still hold the place where the sound before it stopped.
  Read as the new sound's place, a stop in the second half made `schedule` overwrite the first half
  just before it played: the first 0.325 s of the stream was skipped and the next 0.325 s came
  twice. `schedule` and `follow_room` leave such a voice alone, and the readers outside the driver
  ask the same (`ico_sndn2_stream_started` for the music gallery's position, `voice_note.c` for a
  sample's).
- **A transfer is over by the next tick**, as on the PS2, whether the device rendered in between or
  not. The refills then follow the game's ticks, one each, not the device's renders. One
  refill a render, as before, was too few from about 80 ms on with two streams: four voices, each
  with a half of 0.325 s. With a render between two ticks the rule changes nothing.
- **A half is never played again before its refill** (`stops`, `spu2_voice_stop_at`). When more than
  a half of the ring plays between two ticks (a period of about 170 ms with pictures as slow, or a
  game that stands still while the device renders on), no refill can be there in time. The voice
  then plays silence in place, whole blocks of it, and goes on where it was, all channels of the
  stream together: no block is lost or comes twice, and old sound is never heard. The stream is that
  much later than the game from there on: cutting it on to make that up would take the filled part
  of the ring the next refill needs time for, and it would wait again (at 3 pictures a second on a
  170 ms device 6 s of 40 were cut out in a trial, against 0.3 s of waiting in all). Where a voice
  waits follows from the driver's records at every tick, so no save state holds it. A refill
  that is in time changes no sample.

The queue holds 128 events; a full queue drops the new event (`sndn2: ADPCM stream event queue
full: the new event is dropped`), as the IRX does. Closing a stream forgets its pending fill,
zeroes its queued FILLs and removes its bit from a queued KEYON; for a core 0 voice the IRX clears
the same bit in both cores' masks, and so does the port (`port/audio/stream.c` (`cancel`)). A fill
that reads outside IOP RAM writes zeros and is logged once.

A stream stays with the game when the output device loses time (`port/audio/stream_follow.h`).
Each keeps the game's frames and the SPU2's at its key-on; before every render on the device's
clock (`port/audio/audio_host.c` (`device_render`)) `st_adpcm_follow` compares them. A stream's debt
is what it is behind, by the mean of the last 16 callbacks, but never more than the sound was kept
back beside late callbacks:

| debt | what is done | why |
| --- | --- | --- |
| under 40 ms (`ICO_FOLLOW_ON_FRAMES`) | nothing: no sample changes | late callbacks now and then on a machine that keeps up are not heard as a delay |
| from 40 ms until 10 ms are left (`ICO_FOLLOW_OFF_FRAMES`) | the stream plays 0.25 % faster (`ICO_FOLLOW_FASTER`; `spu2_voice_faster` adds it to the voices' pitch, the registers stay) | 4 cents, the size of `ICO_AUDIO_TRIM`; makes up 2.5 ms a second |
| from 80 ms (`ICO_FOLLOW_CUT_FRAMES`) | all of it is cut over at once with a cross-fade of 480 frames (10 ms, `spu2_voice_skip`) | with the 25 to 30 ms the output takes, more would near the 125 ms at which late sound is noticed (ITU-R BT.1359), and playing faster would need over half a minute for it while new holes add more |

A single hole counts at once, so one of 80 ms or more is cut over right after it. All channels of a
stream move together, and only as far as the half of the SPU ring already filled leaves the driver
the time to refill the other (`follow_room`; in parts of 60 ms or more when the ring holds less).
Effects are never moved. With no late callback nothing is, and the output is the same bit for bit.
A save state's load starts the comparison again. On the PS2 both sides run from
the same steady hardware, so nothing there compares them.

### What the log says about streams

A stream that is keyed on at zero volume, or keyed off while it plays, still consumes its ring at
the real rate (the SPU2 runs every voice whatever its envelope, `port/audio/spu2.c`), closes on
time and leaves the open and close lines as a stream that was heard. So the log also writes down
the levels the voices play at (`port/audio/stream_watch.h`, header comment):

| line | written by | when |
| --- | --- | --- |
| `adpcm: open 43 slot 0 voices 0,1` | the game (`adpcmDataSet`) | the open: stream number, the game's stream slot (0 or 1), the SPU2 voices |
| `adpcm: 43 voices 0,1 vol 3fff/3fff env 7fff/7fff (opened on a page of 37 packets; started by driver tick 1 after its key-on, the device's period 10 ms)` | the driver (`stream_watch.c`) | two driver ticks after the stream's start; the end says how full the packet page its open ran on was, or `opened on a full page: carried past its 255`, then which tick after the key-on was the first to follow its render (1 as on the PS2; more is time spent waiting for the device) and the device's period (left out when the game's clock renders). Every stream line goes through `sw_log`, whose buffer is 256 characters (the longest line that can be built is the page-full line, 229 with every field at its maximum; the arithmetic is in `stream_watch.c`); a line that would not fit is cut and ends in `...` |
| `adpcm: 43 at half: voices 0,1 vol ... env ...` | the driver | once the driver has fed half the file's bytes to the voices |
| `adpcm: 43 at close: voices 0,1 vol ... env ...` | the driver | the stop (0x43) reaching the driver, before its key-off |
| `adpcm: close 43 (now)` or `(fade)` | the game (`AdpcmClose`) | the close; "fade" when a fade ran out |

`vol` is, per voice, the louder side of its VOLL/VOLR registers as the SPU2 holds them, so it
includes the Music volume setting (Voice volume for a hint voice; `mix_gain.h`); a stereo
stream's voices are left-only and right-only, so both read the level. `env` is each voice's ENVX. A healthy stream reads `vol
3fff/3fff` at 100 % music and a nonzero `env`; a fade's close reads a small `vol`. At most three
driver lines per stream. Examples from `adpcm_stream_test`:

```
adpcm: open 43 slot 0 voices 0,1
adpcm: 43 voices 0,1 vol 3fff/3fff env 7fff/7fff (opened on a page of N packets; started by driver tick 1 after its key-on)
adpcm: 43 at half: voices 0,1 vol 3fff/3fff env 7fff/7fff
adpcm: 43 at close: voices 0,1 vol 3fff/3fff env 7fff/7fff
adpcm: close 43 (now)
```

The watches behind these lines are in no save state. A load makes them again from the streams the
restored game has open (`ico_voice_streams_open`, `port/game/voice_bank_live.c`), with a new open's
number, so Game speed ([DISPLAY.md](DISPLAY.md#game-speed)) sees a voice that plays again. Such a
stream has its close line only, and a place of its own after the two slots in the heartbeat
(`adpcm: -, -, 36@0 vol ...`).

The heartbeat (`ico_host_status`, `port/platform/trace_host.c`) ends with the two stream slots as
the driver plays them, `stream@first voice` or `-` for an empty slot (`43@0 opening` between the
open and the key-on):

```
... | adpcm: -, 44@2 vol 3fff/3fff env 7fff/7fff
```

The sound's 10 s line ends, in a block where a stream started or a refill ran short, with
`; streamed sounds: N started, H of them held for the device's render (T driver ticks at most); a
refill ran short S times, W ms of silence for it`. H counts the starts that several ticks met before a
render. S counts how often a stream waited for a refill (once for each tick that found it so), W the
silence it played meanwhile; a healthy run has 0 of both.

The end of the run adds `audio: streams: N opened, F of them on a full packet page; M key-offs from
the sequencer on stream voices; P packet pages full (Q packets carried, S of them a stream's, R
dropped); N started, H of them held for the device's render; a refill ran short S times, W ms of silence for it`: F counts the game's streams whose open packet ran on a page of 255 or was carried past
it, so a run whose music played well still says whether issue 101's case came up. The game's background disc reader logs a read
it is about to retry, the first 8 and then every 100th (`port/data/cdvd_host.c`
(`ico_cdvd_host_bg_retry`)): `cdvd: background read of <file> at lsn N retried (the drive was not
ready; retry 1)`, or `(read error E; retry 1)`.

### PCM channels

The movie player's PCM reaches the driver through 16 PCM channels whose buffers the game fills by
SIF DMA ([FMV.md](FMV.md)). Core 1's AutoDMA input reads the staging buffer as a 2 x 0x400 ring;
at each half-done interrupt the finished half is zeroed and the 16 channels are mixed into it with
16-bit wrapping adds, each channel's volume scaled by the film gain (`port/audio/stream.c`
(`pcm_half_done`, `pcm_mix`)). A channel's control word holds the bytes per callback and the
sample-step shift; a stop offset (buffer mode 1) ends it. `st_pcm_effect` sets MMIX on both cores
for the two effect ids the IRX knows (4 and 8).

## The start-up screen's music

While the start-up screen shows ([PLATFORM.md](PLATFORM.md#the-start-up-screen)), the music of the
save couch plays from the disc: the stream the game opens with `openLayoutVoice(0x16)` in
`ico2/common/src/layout_action.c` (`la_mc_confirm_save_file`), row 22 of `adpcmFile` on the
European, Japanese, Korean and Chinese discs, 21 on the North American disc and the August 2001
preview, 24 on the June 2001 demo (`IcoRegionInfo.save_music`, `port/core/region.h`). The game's
sound path does not run yet, so the screen's music is a player of its own
(`port/audio/start_music.h`, `port/platform/start_music_host.h`). The same player plays over
"Changing the graphics" (below).

- **One music.** Heal, the save couch's music above, is the only start-up music; there is no
  choice of another sound. (The title screen has none the start-up screen could play: the title's
  stage and the stage after it have no environment sound rows on any of the seven discs, and the
  title's own sound is a stream its script opens, `ico2/script/src/op.c` `titleAdpcm`.) A
  config.toml that still holds `[audio] start_sound`, a key of test builds only, is left as it is:
  nothing reads the key and no file is rewritten for it (`port/config/config.c` keeps a key it does
  not know).
- **When.** From `START_MUSIC_DELAY_MS` (1 s) after the screen's first draw in the start's form
  (a change's screen only inside a change session, below), once the disc is known (`port/data/early_disc.h`: on Android named
  before the window when its game data is there, on every system once the game data is mounted)
  and with the setting on and sound on (`[audio] enabled`). It fades in over 1 s and loops at the
  stream's own loop start (`adpcmFile`'s loop sector) as the game's stream reader does
  (`adpcm_init.c` `adpcmTickProc`); a sector with a loop-end block ends a pass early (a blank tail).
- **The track.** The music reads through the mount the start-up screen's readers share
  (`ico_early_disc_acquire`, [PLATFORM.md](PLATFORM.md#the-start-up-screen), "The disc before the
  game's mount"): the game's own mount when it is of the same archive or image (desktop, Android's
  first start, `use_iso`), so a disc image is not opened, checked or logged a second time; else
  (Android's start, the archive named before the window) the early mount the title letters made,
  never a mount of its own. It is taken on the main thread before the first worker starts and
  given back at the release (not between a toggle off and on), since mounting is not
  thread-safe; its reads take that mount's lock. A worker thread, once the music is wanted
  (nothing is read while the setting stays Off), reads the region's row of
  `adpcmFile` from the boot ELF (`ico_tables_ee_record_vfs`, checked against the manifest's CRC,
  `port/data/tables.h`) and opens the named file in DATA.DF's directory (`ico_df_loose_open`,
  `port/data/df_pack.h`). It reads 16 sectors at a time and decodes a sector at a time (each
  channel's 2048 / channels bytes of 16-byte blocks, `adpcm_decode_block`) into stereo.
- **Output.** Its own SDL stream (`SDL_OpenAudioDeviceStream` at the stream's rate, S16 stereo, on
  `[audio] device`'s device or the default), opened when the fade in starts and closed once the
  fade out has played, about 60 ms queued ahead (`START_MUSIC_QUEUE_MS`), the gain applied as each
  chunk is queued for the time it will play. The level is the game's own (`START_MUSIC_LEVEL`:
  the file's samples as decoded) times Master volume times Music volume: the music has no volume
  of its own, it follows the game's (below). When the last sound is put (a fade's end, a cut), the
  stream is flushed (`SDL_FlushAudioStream`) and closed once its queue is empty or
  `START_MUSIC_DRAIN_SLACK_MS` (30 ms) after the queue's length has played: a stream resampling to
  the device's rate (the disc's 44042 Hz to a phone's 48 kHz) holds its last few frames back and
  never empties on its own (SDL 3's dummy driver here: 28 bytes stay queued for good). The worker
  runs at normal priority and stays for the whole screen, also while the music is off. Nothing
  that can wait (SDL's audio start, the device's open, a stream's close, a disc read) runs under a
  lock a draw or the event filter takes, and a draw reads only atomics (the symbol, the setting,
  the toggle's time): a device whose open takes seconds or never returns (WASAPI did not return
  for 30 s on a reporter's machine, `port/audio/out_sdl.c`) leaves the screen drawing and the
  toggle working. After its open the worker looks at its stop again and closes a stream opened
  too late, unused. SDL's audio start and the first open are made under the game's own device
  hints (`port/audio/audio_sdl_hints.h`: the 480-frame period), since SDL keeps a physical
  device's period from its first open and the game's stream shares it.
- **The toggle.** The symbol at the screen's top right: a tap or click inside its hit rectangle,
  any gamepad button or the M key turns the music off (a 300 ms fade out, then the stream closed)
  or on again (a fade in, no second delay). Nothing of it waits for the main thread, which spends
  seconds at a time in the start's own work: the event filter runs on the thread that adds the
  event (SDL 3's `SDL_PushEvent` calls it before queueing; on Android a tap, a key and a pad button
  are added on the UI thread, `SDL_android.c` `onNativeTouch`, `onNativeKeyDown`,
  `onNativePadDown`), flips the setting the symbol shows (an atomic), wakes the worker, which
  starts the fade within its queue's 60 ms (or opens the stream, when the music was off), and asks
  the drawers for a picture (`start_screen_request_redraw`). `[audio] start_music` is written on
  the main thread at its next step of the start's work (`START_EVENT_PROGRESS`: a segment's begin,
  progress, data phase or end), the game's start next, the release or the window's close, once,
  with the last value: the config is not thread-safe and a write may wait for the storage. A disc
  named and the worker's start are taken in at those steps too, never in a draw. A start killed before any of those keeps the old value.
  On desktop SDL makes the events on the main thread, so there they wait for it
  (Options > Audio > Music while the game prepares changes the same key). The events go through an
  SDL event filter from the screen's first draw to the release, which takes exactly these while
  the symbol shows (a mouse press inside not made from a touch and its release; a touch inside not
  made from the mouse, that finger's moves and its lift; a gamepad button and its release; M with
  no modifier, not a repeat, and its release) and leaves every other event in SDL's queue
  in its order. Gamepads: before the port's pad layer opens them (after the pipeline set) the music opens
  each connected one for its buttons alone and drops the other events of those pads, which SDL
  makes only because of that open; they are closed right before the pad layer's open
  (`start_music_host_pads_to_game`).
- **The volume.** There is one volume, the game's: Master volume, `[audio] volume`, the row
  Volume at the top of Options > Audio, and under it Music volume, `[audio] music` (both 0 to 1
  in the file, shown in per cent, a tenth a press). The start-up music has no volume of its own
  and the start-up screen has no volume control: the speaker (the toggle above) is its only
  control, and the music plays as loud as the game plays the same file on its save screen at the
  same two settings (issue 252: a quarter of that is too quiet with the computer at full
  volume).
  - *The game's level.* On the save screen the game opens Heal as a stereo stream
    (`ico2/common/src/layout_action.c` `openLayoutVoice`, `soundDataOpen` mode 2). Its two SPU2
    voices are set to VOLL/VOLR `0x3FFF`, the left channel's voice left only and the right's
    right only (`ico2/fumi/sound/adpcm_init.c` `adpcmDataSet`: `p->volL[j] = 0x3FFF`,
    `SgStAdpcmChannelVolume`), which is the top of the SPU2's fixed volume: the level is the word
    times two, `0x7FFE` of `0x8000` (`port/audio/spu2.c` `vol_write`). The voices' envelope holds
    `0x7FFF` (`port/audio/stream.c` `st_adpcm_open`: ADSR1 `0x8080`, ADSR2 `0x808A`), the master
    volume is `0x3FFF` on both cores (`ico2/fumi/sound/s_init.c` `SgSetMasterVol`), and each
    stage is a multiply and a shift by 15 (`spu2.c`: `(s * v->env) >> 15`,
    `(s * v->vol[0].level) >> 15`, `mul15(o, c->mvol[ch].level)`). The Music volume scales the
    voices' volume words (`ico_audio_gain_voice`, `port/audio/mix_gain.h`) and the Master volume
    the mixed block (`ico_audio_scale`, `port/audio/out_sdl.c`). So the game's mix gives the
    file's decoded samples times 0.9999 times Music times Master, less what the SPU2's
    interpolation from 44.1 to 48 kHz takes.
  - *The mapping.* The music plays at `START_MUSIC_LEVEL` (1.0: the decoded samples as they are)
    times Master times Music (`start_music_level`, `port/audio/start_music.h`): full scale at
    100 % and 100 %, half at Master 50 %, silent at 0 of either. The finish sound is mixed at the
    same level (below). `adpcm_stream_test`'s fourth case holds the two paths together: one file
    (a sine at 87.5 % of full scale) through the game's own `adpcm_init.c`, the driver and the
    SPU2 with the two volumes applied as the game applies them, and through the start-up
    screen's decoder at `start_music_level`; over one second the game's mix reads 0.993 of the
    start-up player's RMS and 0.996 of its peak at 100 % and 100 % (0.993 and 0.996 at 50 % and
    60 %, 0.996 and 0.999 at 30 % and 100 %), the test's bound is 1 % each way, and neither path
    clips.
  - *When it is read.* On the main thread at each session's begin (the screen's first draw, a
    change session's begin), through the wiring (`port/platform/start_music_wire.c` `master`,
    `music`: `ico_config_get_float`, 100 % for a missing key) and held to 0..1; the worker plays
    the whole session under them. Nothing on the start-up screen writes either key.
  - *A change of graphics.* A change session shows no symbol and takes no input (the game owns
    the events and the gamepads then). It reads `[audio] volume` and `[audio] music` from the
    config at its begin, so it plays under the volumes Options has set since the start, and the
    game's sound, paused for the change, resumes at the volume it had.
  - *No key of its own.* `[audio] start_music_volume`, which some test builds wrote for a volume
    of the music's own, is read by nothing: a file that has it keeps it untouched, as any key
    the game does not know, and no key replaces it.
- **The finish sound.** When the bar finishes (`START_EVENT_GAME_NEXT`, the event that starts the
  fade out below: at the end of the start-up screen, of an Android restart's screen and of
  "Changing the graphics"), the menus' "decide" effect plays once over the fade out: the low gong
  the save screen plays when a choice is confirmed (`ico2/common/src/layout_action.c`
  `POSITIVE_SE`, `soundSeDefPlay(412)` on the European disc and its family, `400` on the North
  American disc and the two 2001 builds; `la_mc_save_file_select` and the overwrite question play
  it, `la_save_processing` and `la_save_confirm_complete` play no sound of their own). Its place
  is read from the disc's own tables in the boot ELF (`start_music_wire.c` `disc_gong`): the
  region's `seDef` row (`IcoRegionInfo.menu_decide_se`, which must be named `decide`) gives the
  effect's kind, the `seList` row of that kind in a common bank (banks 1 to 6, the last that lists
  it) gives the bank, program and tone, and the `seFile` row gives the bank's header and body,
  members of a pack read through an index of the reader's own (`ico_df_index_open`). On the seven
  discs that is bank 4, `sound/ICO_SE/com_sys.hd` and `.bd` in `COMMON.DF`, program 0, tone 2.
  `start_gong_parse` (`port/audio/start_music.h`) reads the effect's events from the header (the
  key-ons at its start: note, velocity, tone record; a key-on after a wait is counted and left
  out), each note's tone entry (centre note, fine tune, sample word, volume, pan) and checks the
  samples against the body; `start_gong_render` decodes each sample (`adpcm.h`), plays it at its
  own pitch (`ico_sndn2_pitch_compute`'s rule, `port/audio/sndn2_host.c`: a note at its centre
  plays at 44100 Hz) resampled to the music stream's rate with its velocity, volume and pan
  (`sce/libsndn2/sound.c` `panTable`), sums the notes and scales the sum so its peak is half of
  full scale (`START_GONG_PEAK`). The European, Japanese, Korean, Chinese and North American
  discs hold the same bank: three notes at once (two samples, one of them at two pitches), 1.0 s;
  the August 2001 preview four notes, 1.34 s; the June 2001 demo one, 0.4 s. Not applied: the
  SPU2's envelope (the samples decay on their own) and its reverb. A sound longer than
  `START_GONG_MAX_MS` (3 s) or one whose sample loops is ended there with a 50 ms fade.
  - *The mix.* On the music's own stream: from the chunk after the event the music, already
    fading, is brought to half its level over `START_GONG_DUCK_MS` (10 ms), then the gong is added
    at the same level (the music's, under Master and Music), its own peak half of it. Half
    and half of one level cannot pass that level: with Master and Music at 100 % the music's
    samples are at most full scale, so the two sum to at most full scale, the gong's peak half of
    it, and nothing can clip at any setting (`start_music` mixes the gong over a full-scale
    stream of either sign at level 1 and counts no held sample). The worker counts any sample it would have to hold
    (`gongClipped`, 0 by this rule) and says so in its line. With the stream not open yet (the bar
    finished before the music's delay had passed) it is opened for the finish sound alone, over
    silence.
  - *Its end.* The release does not cut it and does not wait for it: with the finish sound due or
    playing, `start_music_release_for_game`, the screen's hidden event and a change's end leave
    the worker to play it and the fade out to their end (the release's line says `the finish sound
    still playing`); the worker then closes its stream and ends, and is joined at the next call
    that looks (the hidden event, a later change, the window's close), its mount held until then.
    So the game opens its own device, or a change resumes the game's output, while the gong's
    last second still plays on the music's stream (SDL 3 opens each stream as a logical device of
    its own). The window's close cuts it over 5 ms as it cuts the music. It is bounded: the sound
    is at most 3 s and the worker begins it only within `START_GONG_LATE_MS` (250 ms) of the
    event, else it is left out with a line (a worker still inside the disc or the device's open).
  - *None.* `[audio] start_music` Off silences it with the music (the bank is not read at all), as
    does a screen with no music worker (the game's start next before the first draw or before the
    disc is named, no sound output, a read error). A disc where the sound cannot be found (a row
    with another name, no common bank that lists it, a missing or unreadable bank, an effect the
    reader does not know) plays none and logs one line with the reason. There is no config key
    for it. A mute pressed after the bar has finished does not stop a finish sound already
    playing.
- **The end, in two steps,** so the game's start never waits on a fade:
  - *The fade out* begins when the start-up screen's own state says the game's start is next
    (`START_EVENT_GAME_NEXT`, `port/platform/start_screen.h`: every planned segment before the
    game's is over). On desktop that is the checks' end after the rate card (the fog self-test's
    checks and the rate card, after the pipeline set); the disc was mounted before the window, and the tables, the game's
    set-up and its boot follow, so the music fades out over 300 ms while they run. On Android the
    screen goes on after the pipelines with the disc and the game's data ("data", the first start's
    copy included) and only then "Starting the game" (the tables, the game's set-up, its boot and
    its first frame), so the music plays through the data segment and the fade out begins when
    "Starting the game" begins. The symbol goes and the toggle's events are left alone from then;
    the worker closes its stream once the fade has played (`faded out: the game's start is next`)
    and ends on its own.
  - *The release*, `start_music_release_for_game` (`port/platform/host_loop.c`, right before the
    game's `ico_audio_host_init`), waits for nothing: it removes the filter, closes the pads and
    writes the setting; a worker that has ended is joined there, its mount given back
    (`ico_early_disc_release`) and SDL's audio subsystem quit. When the game's audio is reached
    with the music still sounding, the worker cuts it: the stream's queue is dropped
    (`SDL_ClearAudioStream`) and its first `START_MUSIC_CUT_MS` (5 ms) put back ramped to silence,
    so the sound goes on from where the device is and stops within those milliseconds; the worker
    then closes its stream and ends on its own while the game opens its device (SDL 3 opens each
    stream as a logical device of its own). A worker that has ended by the screen's hidden event
    (the game's first frame) is joined there without a wait; one still running is joined at the
    window's close. SDL's audio is never quit under a stream. With the music's open still in
    flight the game's start does not wait for it: SDL's audio is already up (the game's start adds
    a reference) and the game's own open runs on its thread with its 2 s limit, after which the
    game plays on its clock with the sound discarded and adopts the device when it opens
    (`out_sdl.c`), as without the music.
  - Before the screen's first draw the event leaves the screen silent, and once it has come nothing
    starts the music any more (a disc named or a first draw only after it: no worker, no filter, no
    pads, SDL's audio not brought up). A start fast enough to end before the music's 1 s delay
    plays nothing.
  - *A start stopped* during the screen (Back, a close): the window's close
    (`start_music_host_end`, before SDL quits) releases the music as for the game, with the stop
    line `the start was stopped`, and joins the worker there, needed since SDL quits right after:
    at most `START_MUSIC_CLOSE_WAIT_MS` (2 s, as the game's own open at the exit). A worker still
    inside its device's open or a read after that is left running with its mount, and SDL's audio
    is left to the process's end (`start_music_host_left`, the window's exit, as for the game's
    own open left behind), logged: `audio: start-up music: at the exit its reader had not ended
    after 2000 ms (...); it is left running (SDL's audio stays up)`. How long the steps between the event and the
    game's audio take is not measured here; the release's line gives it on each start.
- **Changing the graphics.** A Graphics API or card applied from Options on desktop, the switch
  back after one that did not start, and the renderer made again in place all run through
  `ico_window_switch_backend` (`port/platform/window_switch.c`), which opens a change session
  around the whole switch (`start_music_host_change_begin`, `_end`). The begin pauses the game's
  own output with the call the Android lifecycle uses (`ico_audio_sdl_pause(1)`,
  `port/audio/out_sdl.c`: the game's stream's device paused, so SDL's audio thread asks for no
  more and the SPU2, rendered in that pull, stands still: its looping voices and its ADPCM streams
  hold their place, and the game thread does not step during the switch either). The session then
  plays the start-up music as the start does, under the Master and Music volumes the config has
  at its begin, with the finish
  sound at its bar's finish, silent when `[audio] start_music` is Off: its delay counts from the first draw of the
  change's screen ("Changing the graphics", `START_MODE_CHANGE`), its fade out begins at that
  screen's `START_EVENT_GAME_NEXT` (the pipeline set's last step), and a second change screen in the
  same session (the switch back) goes on with it. It uses the game's mount
  (`ico_early_disc_acquire` gives it), plays on SDL's audio as the game keeps it up (the session
  never brings SDL's audio subsystem up or down), and has no symbol, no event filter and no
  gamepads. The end, after the last window is made again and before a box the switch shows,
  releases it as the game's start does (the finish sound left to play out, a fade still sounding
  without one cut over 5 ms by its worker, nothing waited for; the worker joined at the next
  session or the window's close) and then resumes the
  game's output (the queue dropped and the sound ramped in from where the
  SPU2 stood, at most one period of lead lost). The change and the Android lifecycle each hold
  the pause under a bit of their own (`port/audio/pause_hold.h`, `ico_audio_sdl_pause_for`:
  `ICO_AUDIO_PAUSE_CHANGE` here, `ICO_AUDIO_PAUSE_APP` for `ico_audio_sdl_pause`), and the
  device resumes only when the last hold is given back: the app back from the background inside
  a change does not start the game's sound under the change's screen, and a change that ends in
  the background leaves it paused until the return (`audio: the output stays paused: <who> gave
  its hold back, <who> still holds it`); a save state's load while held leaves the queue to that
  resume. A change shorter than the delay plays nothing, the
  game's sound paused all the same. "Changing the display" (`window_host.c` `display_progress`)
  opens no session: its screen's events are ignored and the game's sound is left alone. On Android
  a switch between Vulkan and OpenGL ES restarts the app, so its next screen is a start, which
  reads `[audio] start_music` and the volumes again.

Lines: `audio: start-up music for the start: Heal and the finish sound at <p> % of full scale
(the game's own level under Master volume <m> % and Music volume <m> %)` at the screen's first
draw and `audio: start-up music for
the change of graphics: ...` at each change, with `, silent ([audio] start_music is Off)` or `,
silent (no sound output)` when it will not sound; `audio: the game's sound paused for the
change of graphics` and `audio: the game's sound resumed after the change of graphics (paused <t>
s)` around each change; `audio: start-up finish sound: seDef row <row> "decide" of <disc id>: bank <n>
<header>, program <p> tone <t> (seList row <r>): <n> notes, <t> s at <rate> Hz, its peak 50 % of
the music's level` when the track is opened, or `audio: start-up finish sound: none (<where>:
<why>)`; `audio: start-up finish sound: played <t> s of <t> s, begun <ms> ms after the bar
finished` when it has been queued to its end (`(cut)` when the window's close stopped it), or
`audio: start-up finish sound: left out (its reader was ready <ms> ms after the bar finished, past
the 250 ms allowed)`; 
`audio: start-up music: Heal: <path> (adpcmFile row <row> of <disc id>), <rate> Hz, <n> channels,
looping from <t0> s to <t1> s (sectors <s0> to <s1>), level 100.0 % of full scale (the game's own
level at Master 100 % and Music 100 %)` when its stream opens, with `; opened for the finish
sound alone` when no music will play on it (every value from the disc's own record, so the
file's name is the disc's); `audio: start-up music turned off (the M key); kept in config.toml` (or
`on`, by a click, a tap or a gamepad button) at each toggle; `audio: start-up music stopped
(<why>); played <t> s` once at its end, the reason `faded out: the game's start is next`,
`faded out: the change of graphics is ending`, `the change of graphics ended` (cut by a change's
end), `the screen ended: the game's sound starts` (cut by the release), `the start was stopped`,
`turned off`, `no disc: none was
known before the game started`, `read error: ...` (the disc's mount, the record, the file or a
read) or `no audio device`; and `audio: start-up music: released in <ms> ms (<how>)` from every
release, how being `silent already, its reader joined`, `the finish sound still playing: its
reader plays it out, closes its stream and is joined later`, `the music still sounding: cut over
5 ms by its reader, ...` or `silent, its reader ...; joined at the first frame` (`at the next change or
the exit` after a change); and `audio: start-up
music: fading out over 300 ms (the game's start is next)` at that event when it sounds. A read error is not tried again in that start
(nor after a toggle): one stop line, silence, and at most the data layer's own line for the read
that failed (for example the image reader's `iso9660: the CHD's block <n> cannot be read`).
Tests: `start_music` (synthetic streams: the record, the decode, the loop seam, a blank tail, a read
error, the level under Master and Music and the Master volume's steps, the state, the ending
and the cut; the release's place in
`host_loop.c`; the finish sound from a bank made in memory, `port/audio/test/gong_fixture.h`:
the pitch words, the effect read with its samples and the bad ones refused, the render's peak and
pans, the mix over full-scale music at level 1 with no sample held, at each Master step within
the music's level, nothing added at level 0;
`window_switch.c`'s change session around the switch and its switch
back, none in `window_host.c`) and
`start_music_host` (the program's side over SDL's events with a fake output, on the test's own
clock: `StartMusicWiring.ticks_ns` and `wait` give the music its time and its waits, the clock
stands still until the test moves it and moves only between two whole looks of the worker, so
every time below is that clock's and none is read from the machine's: the stream opened at the
delay's end, the fades, the events taken and left, the release while it plays (back with the
stream still open and its worker left to it, the cut played by the worker: dropped once, 240 frames
at 48 kHz from the playing level to near 0, the stream closed 5 ms of the clock later, SDL's audio
down only once the worker is joined), the game's start next (the stream closed after the fade and
what was queued, the release after it joining the ended worker), all with a fake that holds the
last 7 frames back until a flush as SDL's resampling stream does; the toggle with no main thread
call at all (off: half the level within the queue and the fade, the stream closed; on: the stream
open again in the worker's same look, no time passed; the setting written once, at the next main
thread call, with the last value), on from Off with no main thread, nothing started after that
event, the window closing while it plays (the worker joined once its cut has played), one mount for
the screen, no disc, a read error and a read failing while it plays (the source opened once, one
stop line), the setting off (the track not opened), the device period hint set before SDL's audio
start and the open, an open that blocks (a draw, a step, the toggle, the release and the first
frame each return with the worker still inside it; the stream opened late closed unused, the close
joining) and an open that never returns (the release and the first frame return, SDL's audio left
up, the close giving up after exactly 2000 ms of the clock and leaving the worker, the program
exiting with it still inside the open), "Changing the display" (a change's screen with no session: nothing opened,
the game's output untouched) and "Changing the graphics" after the start's release (the game's
output paused before the session's stream opens, no symbol and the M key left alone, the stream
opened 1 s of the clock after the change screen's first draw, SDL's audio neither brought up nor
down, the fade out at its pipeline set's end, a switch back's second screen going on, the game's
output resumed after the stream closed; a change shorter than the delay and one with the setting Off
opening nothing, paused and resumed all the same), the finish sound (begun in the puts within a
chunk of the bar's finish, above the music's level and under the mix's bound; the release and the
first frame cutting and waiting for nothing; played out and the stream closed, every frame mixed;
alone before the delay; none with the setting Off, after a mute, or on a disc without it; cut by
the window's close; at a change's end with the game's output resumed before the stream closes)
and the volume (the track's own samples at Master and Music 100 %, three tenths of them at 60 %
and 50 %, the level in the start line; no volume control: the arrow keys, a click, a held move
and a touch left of the symbol left alone, the D-pad's Left and Right toggling as any button,
the volumes never written; the finish sound under a Master volume of 50 %; a change of graphics
under the Master and Music volumes the config has then, with no key taken); `start_music_host_slow` is the same run with the
fake device slow by the machine's clock, the same outcomes).

## Mixing and volume

### Music, effects, voice and film gains

The SPU2 renders one stereo mix, so the music, effects and voice volumes scale each voice's own
volume registers by the category of what the voice plays (`port/audio/mix_gain.h`, header
comment):

- Each of the 48 slots carries a category tag, set where the game decides what plays on it: the
  sequencer's volume packet (`_SgSeqSeVolume`, `sce/libsndn2/sound.c`) tags a BGM sequence's
  voice as music and an SE sequence's as effects, or as voice when the SE plays from the
  characters' voice bank (below); an ADPCM stream's open (`adpcmDataSet`,
  `ico2/fumi/sound/adpcm_init.c`, through `ico_audio_tag_stream`) tags its voices as music, or as
  voice for Yorda's hint voice (streams 101 to 104, the region tables' `stream_voice_first` to
  `stream_voice_last` on the discs that have them; the North American disc and the 2001
  previews have none).
- The voice bank is the effect bank whose header file is `com_v.hd` (`sound/ICO_SE/com_v.hd`, a
  common bank of `COMMON.DF`, the music gallery's Voice group). On every disc it holds Ico's
  `bvo_` rows (breaths, falls, damage, effort, sword swings, and his calls to Yorda,
  `bvo_call_far1-8` and `bvo_call_nea1-8`) and Yorda's `gvo_` rows (breaths, gasps, cries when
  she is held or falls, damage, effort) and nothing else. No row on any disc is a call or an
  answer of Yorda's; her only speech in play is the hint voice. `port/game/voice_bank_live.c`
  finds every `seFile` row naming that file in the running disc's table (no row number in the
  code), and a vab is the bank's when one of those rows' effect bank entries in the sound data
  area (`soundDataAreaSearch`, bank 11) is open with that vab id. `_SgSeqSeVolume` passes the vab
  id `SgSePlay` keeps in the sequence (+0x18) to `ico_audio_se_category`, which asks the test
  `host_loop.c` installs (`ico_voice_bank_install`); with none installed (the tests that run the
  sequencer alone) every SE is effects. No game function changes.
- The driver's voice volume writes (packet 0x01 and the stream volume 0x40) go through
  `ico_audio_gain_voice`, which caches the raw VOLL/VOLR and writes them scaled by the slot's
  gain. At 100 % the written word is the raw word, bit for bit. Untagged slots are unscaled.
- A volume word in sweep mode (bit 15) is written unscaled (logged once while a gain is below
  100 %); the game's voice volumes are all fixed levels.
- The film category scales the PCM mixer's channel volumes (`ico_audio_gain_pcm`). Nothing sets
  it: the Settings menu and the `[audio]` keys set music, effects and voice only
  (`port/ui/settings.c`, `settings_audio.c`; `port/audio/audio_host.c` (`ico_audio_host_init`)).
  A film's sound is one stereo PCM track (the PSS files' one audio sub-stream,
  [FMV.md](FMV.md#the-pss-demuxer)), so any speech in it cannot be told from its music.
- What the voice gain does not reach:
  - A cutscene's speech. A scene's sound is an ADPCM stream, a two-channel (stereo) file on
    every disc (every `adpcmFile` row with a file is `channels = 2`), opened as music (streams
    other than 101 to 104), and its subtitles are timed text that plays no sound. The speech is
    mixed into that stereo track on the disc, so it follows Music volume and no gain can take it
    apart from the music.
  - The other characters' cries, which sit in a stage's own effect bank beside that stage's
    other effects: the Queen's `qv_attack1-5` and `qv_damage1-6` (`st25a_b-g.hd`, with her
    sword and barrier sounds) and `boss_damage_voice1-12` (`st13b_obj.hd`, with 14 other
    effects of that room). They follow Effects volume. The voice test is by bank (the vab id is
    all `_SgSeqSeVolume` has), so tagging them would move their banks' other effects too.
- A gain change re-issues the cached volumes of the slots it covers, so it is heard at once
  (`ico_audio_set_gain`).

Gains are 0.0 to 1.0, clamped (NaN as 0), stored in 1/4096 steps (`ICO_AUDIO_GAIN_ONE`); the
scaling rounds the signed 15-bit level (`port/audio/mix_gain.c` (`ico_audio_gain_scale`)). The
driver's init (0x1E) and reset forget the cache (`ico_audio_gain_forget`).

Save states carry the tags (`mix_gain.tag`), the cache (`mix_gain.cache`) and whether the tags are
set up (`mix_gain.ready`), at the sizes a build with three gains (music, effects, film) has:

- A voice slot's tag is stored as effects, the category a three-gain build gives those sounds,
  so every stored tag is none, music, effects or film. A three-gain build that loads the state
  indexes its gains in range (the voices play at its Effects volume).
- The voice mark is bit 1 of the slot's cache flag word, set only while the slot is cached (bit
  0); a three-gain build reads that word only as zero or not zero.
- After a load `ico_audio_gain_loaded` (`port/game/state_host.c`) marks the voice slots again
  from that bit, makes a stored tag outside the categories (a later build's) effects, and
  re-issues the cached volumes. A state from a three-gain build has no marks: its voices play at
  the Effects volume until the game next sets their volume (their next key-on or re-level).
- A tag outside the categories reads as effects everywhere (`slot_cat`), so it never indexes past
  the gains.

The voice bank's log lines, once per disc and once per run:

```
audio: the characters' voice bank is sound/ICO_SE/com_v.hd (seFile row 5, 1 row(s)): set by Voice volume
audio: no sound bank named com_v.hd on this disc: Voice volume sets Yorda's hint voice only
audio: the first sound from the voice bank (vab 3): set by Voice volume
```

### Output volume

`[audio] volume` (0.0 to 1.0) is stored by `ico_audio_set_volume` as a 0..256 gain in 1/256
steps and applied by `ico_audio_scale` with integer rounding and clamping to the SDL device's
blocks only; a WAV dump stays unscaled (`port/audio/volume.c`; `port/audio/audio_host.h`
(`ico_audio_set_volume`)). The value is read where each block is queued: on the device's clock in
each callback, so a change from the Settings menu is heard after the lead (about 10 ms); on the
game's clock at every push, after the cushion and a vsync (`port/audio/out_sdl.c` (`pull_cb`,
`ico_audio_sdl_push`)).

### Mirror mode

While the mirror option is on (`ico_opt_mirror`, `port/game/options.h`), left and right are
swapped in each rendered block, by `ico_audio_host_vsync` on the game's clock and by the device's
render on the device's clock, so the device and the WAV dump hear the mirrored pan; the SPU2 and
the driver are untouched (`port/audio/audio_host.c` (`ico_audio_pan_mirror`, `device_render`)).
The device's render reads an atomic copy of the option (`mirror_now`) that the main thread sets in
`ico_audio_host_init` before the device opens and at every vsync: the option's first read looks
it up in the config, which the device's thread must not do while the main thread may write the
config.

## The audio host

`ico_audio_host_init` reads the environment `port/platform/host_config.c` sets from the ini and
config, powers the driver on and opens the sinks (`port/audio/audio_host.h`
(`ico_audio_host_init`)):

| variable | from | effect |
| --- | --- | --- |
| `ICO_AUDIO_DUMP` | ini `audio_dump=` (a path; `1` is `logs/audio.wav`) | write the mixed output to that WAV |
| `ICO_AUDIO` | ini `audio=` | `0`: no audio device in the window build |
| `ICO_AUDIO_VOLUME`, `ICO_AUDIO_MUSIC`, `ICO_AUDIO_EFFECTS`, `ICO_AUDIO_VOICE` | `[audio] volume`, `music`, `effects`, `voice` | the output volume and the three gains (a missing key leaves its gain at 100 %) |
| `ICO_AUDIO_DEVICE` | `[audio] device` | the SDL output device by name |
| `ICO_AUDIO_SYNC` | `[dev] audio_sync` | `1`: the audio on the game's clock |

Its log lines: `audio: writing the mixed output to <path> (48 kHz stereo)` and `audio: the dump
renders on the game's clock`, `audio: audio=0: no audio device (the driver still runs)` in the
[window build](ARCHITECTURE.md#terms), and in the [headless build](ARCHITECTURE.md#terms)
`audio: headless build: the driver runs, the output is only dumped` (or `discarded`). Shutdown runs
at exit on the desktop and through `ico_host_at_shutdown` on Android and iOS; it closes the SDL
output first, then logs the chunk statistics, the voices cut short and the dump's length, peak and
first sound (`ico_audio_host_shutdown`).

On the game's clock `ico_audio_host_vsync(hz)` renders `ico_audio_host_frames(hz, n)` frames: 960
every vsync at 50 Hz; at 59.94 Hz 800.8 on average, spread exactly over every five vsyncs as 800
801 801 801 801 (48000 x 1001 / 60000 per vsync, rounded by the running total)
(`port/audio/audio_host.c` (`ico_audio_host_frames`)). The count depends on the rate and the vsync
count alone. On both clocks `ico_audio_host_vsync` first hands that count to the output
(`ico_audio_sdl_game_step`): the game's frames, which the device's render may lead by its bound at
most ([The pull path](#the-pull-path)).

A faster game ([DISPLAY.md](DISPLAY.md#game-speed)) runs several steps a period;
`ico_audio_host_skip_vsync` leaves out the vsyncs of all but one of them, so either clock sees one a
period.

### The output's clock

`ico_audio_host_init` chooses once (`port/audio/audio_host.h`, the mode; `port/audio/volume.c`
(`ico_audio_pick_mode`)):

| mode | when | who renders |
| --- | --- | --- |
| the device's clock (`ICO_AUDIO_MODE_PULL`) | the window build with an audio device, by default | SDL's audio thread, when the device asks (`port/audio/out_sdl.c` (`pull_cb`)); `ico_audio_host_vsync` renders nothing |
| the game's clock (`ICO_AUDIO_MODE_SYNC`) | the headless build; `audio=0`; a WAV dump (the WAV is a function of the driver's writes and their times only on the game's step); a run meant to repeat, with the fixed clock on (`ICO_FIXED_CLOCK=1`: a trace to a path, `headless=1`, `[dev] fixed_clock`), since the envelopes and stream offsets the game reads follow the render's clock; `[dev] audio_sync`; no device opens; until a device slow to open is open ([The open](#the-open)) | `ico_audio_host_vsync`, once per vsync |

On the device's clock `ico_audio_host_vsync` watches the device instead: when the device has not
asked for sound for 300 ms (2 s before its first request after an open or a resume, for a device
slow to start) while the game stepped as long, or the stream is
gone, it reopens the stream without the callback and the game's clock renders for the rest of the
run (`port/audio/audio_host.c` (`pull_watch`, `pull_fall_back`)). Without it the SPU2's time would
stand still while the game serves on: its streams would never reach their ends and the event queue
would fill (`port/audio/spu2.c` (`ev_push`)). The line:

    audio: the output device stopped asking for sound for 412 ms; rendering on the game's clock from here

followed by what SDL says (`ico_audio_sdl_fall_back`): the last error SDL set on the main thread (the
device's own thread keeps its own, so it may be older or unrelated) and whether the stream's device
is still among the playback devices:

    audio: at the fall-back SDL's last error on this thread is "(none)"; the stream's device "Speakers" is still listed (2 playback devices listed)

A paused device (the Android lifecycle) and a process stopped as a whole (no steps) never trigger
it. The start's summary line names the clock (`port/platform/window_host.c` (`log_summary`);
`port/audio/audio_host.h` (`ico_audio_mode_text`)): `audio on the device's clock`, `audio on the
game's clock (audio_dump)`, `audio on the game's clock (fixed clock)`, `audio on the game's clock
([dev] audio_sync)` or `audio off (audio=0)`; it is written before the audio starts, so it says the clock the configuration asks
for.

## The output

`port/audio/out_sdl.c` plays the SPU2's frames on an SDL3 device in the window build, fed one of
two ways, the pull path on the device's clock and the push on the game's
([The output's clock](#the-outputs-clock); `port/audio/out_sdl.c`, header comment). Shared by both:

- One `SDL_AudioStream` at the SPU2's own format, 48 kHz stereo S16, so SDL converts only if the
  device needs it, with a device period of 480 frames asked for (10 ms,
  `SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES`; the backends take it as a request).
- Under the window's [vsync lock](ARCHITECTURE.md#terms) the display is the simulation's clock, so
  the simulation runs a little off 59.94 Hz. The window measures that rate every 10 s and hands the
  ratio to `ico_audio_set_rate_ratio` (`port/platform/window_host.c` (`window_pace_log`); the nominal
  ratio at lock start in `pace_locked`), and the stream plays at it
  (`SDL_SetAudioStreamFrequencyRatio`); ratios outside 0.5..2 are taken as 1. On the pull path the
  SPU2's time then advances with the game's, so sequenced music keeps its tempo against the game
  and a film's sound its picture (`port/audio/audio_host.h` (`ico_audio_set_rate_ratio`)).
- The Linux build of SDL3 carries the PipeWire, PulseAudio and ALSA backends, each loaded by soname
  at run time (`tools/fetch_deps.sh`, stamp `+audio3`; `tools/package_linux.sh` refuses a
  `libSDL3.so.0` without the three names); SDL prefers the sound server when its daemon runs.
  `ico_audio_sdl_open_begin` logs once a run, as soon as the audio subsystem starts and before the device
  is opened (so a failed open still names the driver), `audio: SDL audio drivers built in: <names>;
  using <driver>` (`port/audio/out_sdl.c` (`log_drivers`)) and, on Linux when the driver is `alsa`,
  `audio: no sound server found (PipeWire or PulseAudio); playing through ALSA's default device`,
  or `audio: ALSA was chosen (SDL_AUDIO_DRIVER=<value>); playing through ALSA's default device`
  when the `SDL_AUDIO_DRIVER` hint is set.
- The device is the one `[audio] device` names, or SDL's default (which follows the system's)
  when the name is empty or no device has it (`audio: no output device called "..."; using the
  default`). A name cut to the Settings list's buffer matches a device whose name starts with it
  (`find_device`). `ico_audio_sdl_reopen` moves the stream to another device for the Settings
  menu; when the chosen device is removed (`SDL_EVENT_AUDIO_DEVICE_REMOVED`, delivered by
  `port/platform/window_host.c`) the stream moves to the default and the setting stays
  (`ico_audio_sdl_device_removed`).
- `ico_audio_sdl_pause` stops the device while the app is in the background (Android) and clears
  the queue on resume, so no stale audio plays (`port/platform/window_lifecycle.c`; the loop is
  paused by the same lifecycle steps, so the driver stops too).
- The window's late-present skip does not read the audio: it judges the loop's own lateness and
  the presents' cost, not the queue, with or without a stream ([DISPLAY.md](DISPLAY.md#pacing);
  `port/platform/pace_policy.h` (`pace_late_skip`)). `ico_audio_sdl_queued_ms` and
  `ico_audio_sdl_cushion_ms` report the queue and the cushion (the pull path: its lead and 0).

### The open

A device can take long to open or not return at all: on a reporter's Windows machine (a DualSense on
USB) WASAPI's open of the default device took more than 30 s, twice, so the game never reached its
first tick and the boot watchdog ended the run (issue 203; in the report attached there the return address
in `ico_audio_sdl_open` is the call of `open_stream`, and the one in `open_stream` the call of
`SDL_OpenAudioDeviceStream` for the default device; the previous log's start line follows the
watchdog's report, so that open returned after about 33 s). The start's open is therefore three steps
(`port/audio/out_sdl.c`, header comment and `ico_audio_sdl_open_begin`, `ico_audio_sdl_open_wait_ms`,
`ico_audio_sdl_open_adopt`; `port/audio/audio_host.c` (`ico_audio_host_init`, `open_adopt`,
`open_step`)):

1. On the main thread: SDL's audio subsystem (`SDL_InitSubSystem(SDL_INIT_AUDIO)`, timed), the
   drivers line, the audio lock for the pull path, then a thread of its own (`open_thread`) opens
   the stream on the device `[audio] device` names or the default, without the callback; SDL leaves
   a stream it opens paused. `SDL_OpenAudioDeviceStream`, `SDL_GetAudioPlaybackDevices` and
   `SDL_GetAudioDeviceName` are safe from any thread (SDL3's `SDL_audio.h`); the thread touches no
   state of the output's but the result it publishes under the job's mutex.
2. `ico_audio_host_init` waits at most 2 s for it. In the common case the device is open by then
   and is adopted at once, so the log reads as before.
3. Past the wait the game starts on the game's clock with the output discarded (mode
   `ICO_AUDIO_MODE_SYNC`, why `the device is opening`; there is no stream, so nothing is pushed), and
   each vsync first tries the adoption, one atomic load while the thread runs. Once the open is
   done the adoption, on the main thread before the vsync renders, sets the get-callback on the
   paused stream (pull path), primes the accounting or the cushion as a run-time open does, resumes
   the device and takes the mode the init picked; on the pull path that vsync renders nothing,
   and the watchdog's clock starts there. No callback exists before the adoption, so the SPU2 is
   never rendered twice.

While the open runs, `ico_audio_sdl_reopen` (the Settings menu's move) is refused and the device
list is empty, so the main thread makes no SDL device call beside the open. At the shutdown the
open is waited for at most 2 s; a thread that has not returned is left behind (it closes what it
opens and frees its job itself) and SDL's audio subsystem is left up under it. The boot watchdog
needs nothing: its first limit counts the game's Main ticks
(`port/platform/diag_host.c`, `no Main tick %u s after boot started`), which now start after the
2 s wait at most.

The lines, in order:

    audio: SDL audio subsystem up in 3.2 ms
    audio: SDL audio drivers built in: wasapi directsound disk dummy; using wasapi
    audio: opening the output device (SDL wasapi)...
    audio: SDL driver wasapi, 48 kHz stereo, played on the device's clock: 480 frames a callback (10.0 ms at the device's 48000 Hz), 10.0 ms kept ahead
    audio: the device opened after 41 ms

and for a slow device, after `opening`:

    audio: the output device has not opened in 2000 ms; the game starts with the sound on the game's clock and no output until it does
    audio: still waiting for the device, 10 s: playing on the game's clock with no output

(every 10 s of vsyncs), then the start line and `audio: the device opened after 31250 ms` when it
opens; `audio: the output device did not open (T ms)` after SDL's `audio: no audio device (...); no
sound` when it fails; `audio: the output device is still opening; try again when it has` for a
refused move; `audio: at the exit the output device had not opened after T ms; its open is left
running (SDL's audio stays up)` or `audio: the output device opened after T ms, at the exit; closed
unused` at the shutdown. In the first case the thread may still be inside
`SDL_OpenAudioDeviceStream`, and `SDL_Quit` destroys every audio device and the state that call
returns into, so the window's exit quits every other SDL subsystem and leaves the audio to the
process's end (`ico_audio_sdl_open_left`; `port/platform/window_host.c` (`ico_window_close`):
`window: SDL's audio left to the process's end`).

### The pull path

The stream is opened with a get-callback, `pull_cb`, which SDL's audio thread runs inside SDL's
stream lock when the device wants sound: a thread of SDL's, not the backend's real-time callback,
time-critical on every backend but PipeWire, where it runs at the program's own priority
(`port/audio/out_sdl.c`, header comment). It renders
what SDL is about to take plus a lead of one device period (at least 480 frames), so the lead
stays queued after each take, through `spu2_render` and the mirror swap
(`port/audio/audio_host.c` (`device_render`)), under the audio lock:

- The lock is tried every 50 us for at most a quarter of the device period (2.5 ms at 480 frames),
  and once more after a pause that overran it (`pull_lock`). When the game's side holds it longer,
  nothing is rendered and the SPU2's time stands still, so nothing is lost: the queued lead plays,
  and when the lead does not cover the request the shortfall (at least 96 frames) is silence ramped
  down from the last frame over 96 frames (2 ms, `buffer_ramp_down`); the next sound ramps in over
  96 frames (`ramp_up`).
- The open, a move to another device and a resume prime nothing; the first sound ramps in. The
  start reads the device's period back (`SDL_GetAudioDeviceFormat`, `pull_start`):

      audio: SDL driver wasapi, 48 kHz stereo, played on the device's clock: 480 frames a callback (10.0 ms at the device's 48000 Hz), 10.0 ms kept ahead

- A driver write lands at the next callback (at most a period) and plays after the lead and the
  device's own buffer: at 10 ms periods about 25 to 30 ms from the game's write to the speaker, the
  same in every scene.
- The SPU2 never runs more than 120 ms (`LEAD_MAX_FRAMES`) past the game's own frames: the frames of
  the vsyncs the game stepped, which `ico_audio_host_vsync` hands over on both clocks
  (`ico_audio_sdl_game_step`). The callback keeps how far its render is ahead of them, taking off
  the game's frames since its last call and never going below 0 (a game ahead of the device, or a
  device clock slower than the system's, counts as level), and renders at most up to the bound
  (`pull_allow`). What the bound cuts from SDL's request is silence ramped like a miss's; the hold
  is latched by the callback that rendered up to the bound (or had nothing left to render), never
  by one that missed the lock, and once held back the callback renders nothing, and takes no lock,
  until the lead is back to the steady lead the callbacks run at, two device periods (one period
  queued after a take and that period's render ahead of the game's frames; at most a period under
  the bound: `pull_release`), so the hold is one gap, not a gap at every callback, and after it the
  sound is as far ahead of the game as before. 120 ms is the pacer's 100 ms of lag before it drops
  time (`port/platform/window_host.c` (`RESYNC_NS`)) and about a period and a lead. While a film's
  PCM channels are open the bound is 60 ms (`LEAD_FILM_FRAMES`; `ico_audio_sdl_film`, called by
  `port/audio/stream.c` (`st_pcm_init`, `st_pcm_quit`) under the audio lock, read by the callback
  before it takes the lock). Either bound is at least the steady lead and 20 ms (`pull_bound`), so
  a device with long periods is not held back at every callback. The slack before a hold is the
  bound less the steady lead, so it depends on the device's period:

  | device period | steady lead | late before a hold | with a film's PCM open |
  | --- | --- | --- | --- |
  | 10 ms | 20 ms | about 100 ms | about 40 ms |
  | 21 ms | 42 ms | about 78 ms | 20 ms (the bound 62 ms) |
  | 40 ms | 80 ms | about 40 ms | 20 ms (the bound 100 ms) |

  So a short stall of the game (a stage load's slow step, a first-use pipeline under the slack) is
  not a stall of the sound, which plays on from the SPU2's state; a longer one, or time the pacer
  drops, is a gap of the same length less the slack, as on the game's clock, ended when the game
  has caught up to the steady lead.
- A game that steps slower than real time for long (frame rate Original on a renderer that cannot
  keep up, or a step bound by the CPU; elsewhere the window's late-present skip usually keeps it at
  speed, [DISPLAY.md](DISPLAY.md#pacing)) cannot be followed without silence: the SPU2 renders only
  the game's frames, so a share of the time equal to one less the game's rate is silent, and the
  bound decides how it is cut up. At 45.3 Hz simulated on a 10 ms device the game adds 36,276
  frames a second and the device takes 48,000, so the lead grows by about 117 frames a callback,
  from the steady 960 frames to the bound's 5,760: about 410 ms of sound, then a hold until the
  game has added 4,800 frames, about 132 ms of ramped silence; about 1.8 gaps a second, a quarter
  of the time silent. With a film's 60 ms bound, about 164 ms of sound and 53 ms gaps. A rate
  ratio that played slower instead (a pitch drop in place of gaps) is not done. Presents of a frame
  already shown never hold the game below real time: the window's present allowance drops them
  before a step runs half a period late ([DISPLAY_ALLOWANCE.md](DISPLAY_ALLOWANCE.md#the-rule)). A stream voice's 16 KB SPU ring, whose other half the driver refills as
  its read position crosses the middle (`port/audio/stream.c` (`schedule`)), holds about 300 ms
  before stale data would play, so a stream never reaches it.
- A device clock faster than the system's would creep up to the bound (at 50 ppm, 3 ms a minute)
  and then hold back a gap every few minutes; past 64 ms ahead of the game (`TRIM_ON_FRAMES`) the
  stream plays `ICO_AUDIO_TRIM` (0.25 %) slower on top of the rate ratio until the lead is under
  32 ms (`TRIM_OFF_FRAMES`) (`ico_audio_sdl_game_step`). A hold ends at the steady lead, so after a
  stall the lead is down already; a lead raised by a stall the bound did not reach (a run-on under
  the slack) the trim brings back.
- A film's PCM ring is 24,576 bytes, read 0x400 bytes for every 256 output frames (the two
  channels' 512-byte blocks): 128 ms. The movie player refills it once a vsync to 1 KB behind the
  read address the tick reported (`port/fmv/movie.c` (`audio_send`)), so after a refill it is
  122.7 ms ahead of that address, less what the device rendered between the tick and the refill
  (a callback at most, about 10 to 20 ms; up to 50 ms at the longest period a film allows), and a vsync (16.7 ms) less again by the next refill:
  when the game stops, the reader has about 86 to 123 ms of fresh data ahead of it. The reader can
  run on past the game's last step by the bound less the lead the SPU2 already had (the steady
  lead, two device periods, in a steady run). With a longer period (50 ms at most in a film) the bound
  is 100 ms and no more than that is read between two refills. With the film's 60 ms bound that is at most about
  40 ms at 10 ms periods (20 ms at 21 and 40 ms periods, where the bound is the floor), under the
  86 ms of fresh data in every phase, so the reader never passes the writer; the film's sound
  leads its picture by the run-on during the stall, and the hold that follows ends at the steady
  lead, so after the stall it is as far ahead of the picture as before the stall. On the game's clock
  both sides stop with the game.
- The callback counts and never logs: callbacks, frames rendered, the longest lock wait, the misses,
  the callbacks that came more than two periods after the one before (SDL's own thread ran late, so
  the device may have run dry), the silence, the part of it the bound held back, and the most it
  was ahead of the game. After the window's 10 s line (`ico_audio_sdl_log_summary`, called by
  `window_pace_log`), with the time the trim played slower and the driver's ticks and the longest gap
  between two of them (`port/audio/audio_lock.h` (`ico_audio_tick_note`), noted by the serve):

      audio: 1000 callbacks, 480000 frames; waited 0.21 ms at most for the driver (0 gave up), 0 callbacks late, 0 ms of silence (0 ms held back behind the game); ahead of the game by 28 ms at most, slowed for 0.0 s; the driver ticked 599 times, longest gap 17 ms (0 over 200 ms)

  and at the close: `audio: SDL output closed (on the device's clock: N callbacks, N frames, N
  callbacks late; the lock waited N ms at most and gave up N times, N ms of silence, N ms of it
  held back behind the game; slowed for N s)`. "held back" over 0 says the game stopped or dropped
  time for longer than the bound; an "ahead" that climbs block after block with no resyncs says
  the device's clock is faster than the system's.
- A device that is served late plays nothing meanwhile, and the SPU2's time stands still, so the
  sound after the hole comes that much later. The callback keeps the time lost this way
  (`device_time`): the wall time past what its calls served, counted from a late callback until a
  second has passed without one, less what quicker calls after it make up; with no late callback it
  stays 0. The ADPCM streams are moved on by it ([ADPCM streams](#adpcm-streams)). A 10 s block that
  lost any, or in which a stream made some up, writes a line after the one above (`lost_text`):

      audio: the device went without sound for 472 ms in this block (14 callbacks late, the longest 46.2 ms after the one before): 12 began late, 2 followed a callback that ran past a period; the longest callback 31.40 ms (0.61 ms of processor time), its longest wait for the lock 0.12 ms (held by ico_sndn2_host_serve); its thread (nice 0) stood ready 390 ms with no processor free; the streamed sound 38 ms behind the game, moved on by 410 ms in 5 cuts and by 12 ms playing 0.25 % faster for 4.8 s

  The processor time, the nice value and the time ready are Linux's (Android included;
  `/proc/self/task/N/schedstat`). A time ready near the time lost says the machine's other
  threads kept the audio thread from a processor. A short one says it was not even woken (the
  sound system), or, with a callback far longer than its processor time, that something outside
  the system the game runs in (a virtual machine's host) took the processor away. A long lock wait
  names its holder.
- When the thread keeps coming late and sound is lost by it, the device is opened again with a longer
  period. Where the device holds one callback's sound while it waits for the next, a callback later
  than a period is a hole however much the stream holds: the late thread is the one that carries the
  stream's queue to the device. `port/audio/lead_follow.c` (`ico_lead_look`) decides from what the
  callback counts:

  | | when | to |
  | --- | --- | --- |
  | longer | two bad windows of 10 s, the second's end no more than two minutes after the first's; a bad one had at least 4 callbacks later than the period, some in either half of it, and at least 60 ms of sound lost for good | the shortest of 20, 30, 50, 70 and 100 ms that covers all but one of the two windows' late callbacks, in one step |
  | shorter | none later than the shorter size for two minutes, and no film's PCM open; the wait doubles, up to 16 minutes, when it had to go up again | the shortest size that holds, the device's own at best |
  | 50 ms at most | a film's PCM is open; after it, what it was before | |
  | its own, for good | the device does not grant a longer one, an open failed, or the row below a second time | until another device is chosen |
  | its own | at 100 ms two bad windows in a row each lose three quarters of what the worse of the two windows behind the last request lost (from the third in a row on: of what the lesser one lost) | the first time the rule begins again from there |

  Late callbacks alone prove nothing: a device that asks in bursts (a mixer working in blocks of
  1,024 frames) or holds several periods has them and plays on. Lost for good is `device_time`'s
  count, the least shortfall of the second after the last late callback, so what quicker calls made
  up is not in it. One bad stretch of up to 10 s (a load, a shader) makes one bad window at most,
  wherever it falls, and one alone changes nothing. The two need not follow each other: a machine
  short of processors has bad windows singly, with better ones between them. Four sessions on a
  machine with two cores had 59 blocks of 10 s that lost that much with that many late callbacks: the
  next one followed at once 17 times, within two minutes 25 times and later 13 times. A phone lost
  21 ms at most in any of 1,578 blocks.

  A window in which the program itself did what takes the processors for a while on any machine is
  not held against the period, however much it lost: such a moment passes, and the added delay would
  stay for minutes. It is no bad window, and it neither ends a request nor the two minutes a bad one
  before it counts for:

  | in the window | from |
  | --- | --- |
  | the start, until the first stage (the title) is up | `stage_no`, `systemStatus[6]` (`port/platform/busy_note.h`) |
  | a stage's load | the same: from the stage left to the next one up |
  | graphics pipelines made (the start-up set finished in the background, or on first use) | the renderer's count (`ico_diag_pipelines_made`) |
  | the output back from a pause: the app from the background, a change of graphics | `ico_audio_sdl_pause_for`; the window starts at the return |
  | a save state's load | `ico_audio_sdl_flush` |
  | the output on another device | `ico_audio_sdl_reopen`, `lead_device` |

  A lost graphics device, a hung present included, ends in a new start of the program and so in the
  first row. The time at the title counts: a machine short of processors crackles there as well. What
  the port has no mark for still counts as a bad window: the window dragged or resized by its frame,
  another program's burst of work, a heavy scene without a load. Two of those within two minutes on a
  machine that is otherwise fine give it the longer period until it has been punctual for two minutes
  and a quiet moment came.

  A longer period once asked for stays asked for, whatever the windows after it find, which
  can only make it longer: until the device has it, or until no callback has come later than the
  period in use for two minutes (only where the wait below does not end by itself: a film's limit).
  A pause of the output keeps it, for however long, as the time paused is neither late nor punctual.
  A film that opens meanwhile gets its 50 ms and the rest is opened after it.

  A thread that is late in spells makes the period go up and down. Each way down needs two punctual
  minutes, doubled up to 16 after each return, so a swing between two sizes opens the device at most
  11 times in the first hour and 6 to 8 times an hour after that; one made to climb and descend
  through every size, 35 times and then 18 to 24.

  The windows compared at 100 ms are not of the same load, so another program's heavy stretch can look
  like a period that is no help. That is why the first time only takes the device back to its own
  period, and two more bad windows ask for a longer one as before. Against giving up at once it is two
  opens more, one up and one back, or six when it climbs through every size on the way. They come once
  for as long as the device is in use, not every hour, and after them no more. A thread that no period
  helps (400 ms late every second, sound playing) has four opens and then none.

  What that comes to for a thread kept from the processor for 60 ms five times in a bad window, with
  sound playing (`audio_follow`, from 10 ms):

  | bad windows | opened again | after it |
  | --- | --- | --- |
  | two in a row, then fewer late callbacks | 10 s after the second | none lost, sound about 90 ms later |
  | one every 80 or 110 s | 10 s after the second | the same |
  | one alone, or one every 140 s | never | no delay added; 250 ms lost in each such window |

  WASAPI is left alone: SDL opens it in shared mode, where the engine's own period is the longest
  there is (SDL clamps to `GetSharedModeEnginePeriod`'s maximum, 10 ms with the usual drivers), SDL
  has no way to ask for that without an open, and its open is the one known not to return for half a
  minute ([The open](#the-open)).

  The change (`port/audio/out_sdl.c` (`lead_step`)) holds up no picture. It waits for 100 ms of
  silence on top of a period (a load, a pause, a fade between rooms), 10 s at most on the way up, 5
  minutes on the way down (then it goes ahead with the sound playing), and not at all when a film opens, whose sound ring is shorter than the
  bound at 100 ms. Then the callback fades out over 2 ms, a thread closes the stream and
  opens the next with `SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES` at the new size (SDL keeps a device's
  period until its last stream closes), each vsync meanwhile renders the game's frames and drops
  them, so the SPU2 stays with the game, and the new stream ramps in. The gap is three of the old
  periods, for the fade to be played, less what the device still holds, and the time of the open:
  about 30 ms and the open from 10 ms, 300 ms and the open from 100 ms. An open that fails, or has not
  returned in 2 s, is followed by one with the device's own period, that by more every second, five
  in all; then the output falls back to the game's clock as when a device stops asking. While an open
  left behind that way has not returned, a move from Settings is refused and the fall-back opens
  nothing (`lead_stray`): SDL holds the device's lock through an open, so another on the main thread
  could stop the game.

  What is kept queued in the stream stays one period of the device's own; both bounds, the release
  and the trim's limits rise by what the period grew. The render goes in parts of 480 frames with the
  lock given back between them; all its waits for the lock together are a quarter period at most, and
  what is not rendered by then is silence, as after any miss.

  Every sound, effects and speech alike, then comes later, on average, by about one and a half times what the
  period grew: half a period more until the callback that takes the write, and one more while that
  period waits its turn. From 10 to 50 ms that is about 60 ms, to 100 ms about 135 ms, which can be
  seen on lips; the holes it replaces were heard several times a second. Nothing in the port shifts
  the picture for the output's delay (at 10 ms periods 25 to 30 ms), and nothing does for this. The
  streams' debt is not touched by it. A device that loses no sound keeps its period, its delay and
  every sample. The lines:

      audio: the device's thread keeps coming late (up to 93 ms; its period is 10 ms) and sound is lost: the output opens again with 100 ms a callback; every sound comes about 135 ms later (with sound playing, as no quiet moment came after 10.0 s)
      audio: 100 ms a callback is asked for, at a quiet moment or in 10 s
      audio: the output opened again in 34 ms (SDL pipewire): 4800 frames a callback (100.0 ms at the device's 48000 Hz), 10.0 ms kept ahead
      audio: the device's thread has long been punctual: the output opens again with 10 ms a callback; every sound comes about 135 ms sooner (in a quiet moment after 41.3 s)
      audio: the film is over: the output opens again with 100 ms a callback, as before it; every sound comes about 75 ms later (in a quiet moment after 0.2 s)
      audio: the longer period did not help, one more try if sound goes on being lost: the output opens again with 10 ms a callback; every sound comes about 135 ms sooner (in a quiet moment after 12.0 s)
      audio: 70 ms a callback is not needed now: no callback came more than a period late for 120 s
      audio: the device keeps its own period; it stays at this one
      audio: the output has not opened again in 2000 ms with 50 ms a callback; trying the device's own period
      audio: the output did not open again (12 ms, try 2)

  and with the 10 s line, for a window with 4 late callbacks or more (`lead_text`), why it was or was
  not done, once for as long as the reason stays the same:

      audio: the device's period: 10.0 ms (480 frames at 48000 Hz, SDL pipewire; its own 10.0 ms); in the last 10 s window 14 callbacks came more than a period late (in 2 of 2 halves) and 472 ms of sound were lost for good (4 callbacks and 60 ms count): a longer period needs a second such window within two minutes

  For a window that is not counted the reason names what was in it, once for each kind in a run ("a
  stage was loaded in it, so it does not count").

  The first 10 s line ends with how the windows went since the device was opened with this period,
  the sound lost in that time, in a block without a lost line the thread's nice value and time ready
  (Linux and Android), and what is pending: a period asked for with its wait so far and how long ago
  sound was last heard, or the time since the last bad window:

      ...; windows of 10 s at this period: 1 bad, 0 not counted, 0 late in one half only, 2 late with little lost, 9 clean; 310 ms lost since it began; its thread (nice 0) stood ready 171 ms with no processor free; the last bad one ended 52 s ago
      ...; 1310 ms lost since it began; 70 ms a callback has waited 4.2 s for a quiet moment (10 s at most; the last sound 3 ms ago)
- SDL moves a stream on the default device to the new default itself (headphones plugged in), and
  posts nothing when only the period differs. When 50 callbacks in a row ask for a size far from the
  period, it is read again (`lead_device`), the lead follows it and the measuring starts again:
  `audio: the output moved to a device with another period: 1024 frames a callback (21.3 ms at its
  48000 Hz) in place of 10.0 ms, 21.3 ms kept ahead`.
- The thread's priority. On every backend but PipeWire SDL asks for its most urgent one
  (`SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_TIME_CRITICAL)`; on Linux nice -20 through
  `setpriority`, then through the desktop's RealtimeKit service over D-Bus). On PipeWire it does not:
  SDL loads PipeWire's realtime module but opens the stream without the flag that runs the callback
  on PipeWire's realtime thread, so it runs on a plain thread at the program's own priority. The port
  does not raise it itself: a system that refuses the render thread's raise refuses this one by the
  same calls, and the D-Bus one can block the audio thread. The line of lost time gives the nice
  value the thread has.
- What the game was doing while the sound was held back: the held-back total since the open
  (`ico_audio_sdl_held_ms`) is read by the window after every step, and a step that ended more
  than 100 ms past its period while the total rose writes (the first 8 such steps, then every
  100th; `port/platform/window_lines.c` (`window_hold_line`), from the step's profile,
  `port/platform/host_loop.h` (`IcoStepProfile`)):

      window: the game step was late by 123 ms (loading: 1 disc reads of 64 sectors, 1 texture decodes, 0 pipelines, achievements 0.1 ms): the sound was held back for 98 ms (1 such steps)

  A block of 10 s that held more than 200 ms of sound back while no step was over 100 ms late (a
  steady shortfall: the steps longer than their period on average, as at Frame rate Original
  before its late skip, [DISPLAY.md](DISPLAY.md#pacing)) writes once at the block's end (the
  first 8 such blocks, then every 30th; `window_hold_block_line`), with the steps' average, the
  period, the frame rate and the replay's average (a whole frame's at Original):

      window: the game step was late (steady: steps average 31.2 ms against a period of 20.0 ms at Original (the picture takes 29.8 ms on this GPU)): the sound was held back for 640 ms in this block (1 such blocks)

  Disc reads with many sectors point at a slow drive (the summary line's `drives: data ...` says
  what kind the game data sits on), texture decodes at the decode pool's wait (its own `rd: waited N ms for texture
  decodes` line, [TEXTURES.md](TEXTURES.md#log-lines)), pipelines at a key the start-up set
  missed, achievements at the stats file's write. The 120 ms bound stays: a longer lead would
  put the sound further ahead of the picture after every stall.

### The push

On the game's clock the simulation thread pushes one vsync of frames per vsync; nothing else is
shared with SDL's audio thread (`ico_audio_sdl_push`). The start line says why this clock:
`audio: SDL driver <name>, 48 kHz stereo, 33 ms buffered (up to 120 ms after a dry queue); on the
game's clock (<reason>)`.

- The stream keeps a cushion of queued audio. It starts at two vsyncs (two pushed blocks: 33 ms
  at 59.94 Hz, 40 ms at 50 Hz), and the open and every resume prime the stream with the current
  cushion of silence (`cushion_frames`, `open_stream`, `ico_audio_sdl_pause`). When the queue is
  below a quarter of a vsync before a push (a stall: the simulation fell behind real time by more
  than the cushion) the cushion doubles, up to 120 ms (`CUSHION_MAX_FRAMES`), and silence fills
  the queue to it ahead of the block: ramped down from the last pushed frame over 96 frames while
  frames are still queued, plain when the queue ran empty (the device already played its own
  silence, and a ramp from a frame played long before would be a step out of it); the
  first eight such refills each log `audio: low queue <n> frames, <ms> ms between pushes; refilled
  to a <ms> ms cushion`. After 20 s of pushed audio without a dry queue (`CUSHION_QUIET_FRAMES`)
  the cushion halves, down to two vsyncs again, and the trim below plays the surplus out. With more
  than the cushion plus four vsyncs queued (the simulation ran ahead; never more than 250 ms,
  `QUEUE_CEILING_FRAMES`) the block is dropped (`queue_limit_frames`). The close logs the cushion
  and the counters: `audio: SDL output closed (cushion <ms> ms, largest <ms> ms; <n> refills after
  a dry queue, <n> blocks dropped)` (`ico_audio_sdl_push`, `ico_audio_sdl_close`).
- While more than the cushion waits before a push, the stream plays `ICO_AUDIO_TRIM` (0.25 %)
  faster on top of the rate ratio, which drains latency the 10 s measurement left behind without
  an audible pitch change (`port/audio/volume.c` (`ico_audio_play_ratio`);
  `port/audio/audio_host.h` (`ICO_AUDIO_TRIM`)).
- Event to ear: the cushion (33 ms, 40 at 50 Hz, up to 120 after stalls), up to a vsync of block
  granularity and of waiting for the block, and the device's buffer: about 50 to 70 ms, up to about
  160 ms after a stall.

Without SDL output (the headless build) the device functions are stubs: no devices, reopen fails,
no stream (`ico_audio_sdl_active` 0, `ico_audio_sdl_queued_ms` -1) (`port/audio/audio_host.c`).

## The WAV dump

`port/audio/wav.c` writes 16-bit stereo RIFF/WAVE at 48 kHz. The header's sizes are patched every
second of audio and at the close, so a run that is killed still leaves a playable file
(`port/audio/wav.c`, header comment). The dump takes the blocks after the mirror swap and before
the output volume (`port/audio/audio_host.c` (`ico_audio_host_vsync`)).

## The sequencer

`sce/libsndn2/sound.c` is the EE side: the `_Sg` family and the `Sg` entry points of Sony's
`libsndn2.a(sound.o)`, reconstructed in this repository's `sce/` tree and compiled as game code (the
game's warning set and `ICO_HOST`) inside `ico_sndn2` (`port/audio/CMakeLists.txt`). Its host seams,
under `ICO_HOST`, are listed in its head comment (`sce/libsndn2/sound.c`, "Host seams for the PC
port"):

- The EE kept addresses in 32-bit words of its context blocks and of the loaded `.hd` header. On
  the host the head context (the five pointers the event decoder shares) is an array of pointers;
  the vab context's header word and the sequence context's body word hold a nonzero token, with
  the address in `sgVabHd` / `sgSeqBody` at the same index, so a `memset` of a context still reads
  as NULL where the EE saw 0; the five header slots `SgVabOpenFakeBody` relocates are kept in
  `sgHdRel`, a record per open vab, and never written into the header.
- The IOP-to-EE page is read through `ICO_UNCACHED`, the identity on the host.
- The DMA-status wait yields the fiber a vsync at a time; the reply that ends it arrives with the
  sound thread's next tick.
- `SgSndn2RemoteInit` registers the host server before binding to it.
- `_SgSeqSeVolume` tags the voice as music, effects or voice for the gains; the packets are the
  EE's.

## Tests

| test | checks |
| --- | --- |
| `adpcm` (`adpcm_test.c`) | ADPCM block decoding against vectors worked by hand from the format's formula |
| `spu2` (`spu2_test.c`) | the SPU2 and the libsd front end: the Gaussian table, ADSR lengths against psx-spx's closed forms, a sine at several pitches, loop flags and ENDX, the voices cut short (a key-off at release rate 0 counted with the peak of the frame before, chunked and frame by frame; the envelope at 0 two frames on; another rate not counted), mixing, sweeps, core 0 into core 1, the AutoDMA input, noise, timed writes, transfers and IRQ, the reverb impulse, a determinism checksum |
| `spu2_render_crc` (`spu2_bench --check`) | five 10 s scenes against golden CRCs of everything observable from the frame-by-frame renderer, and 24 random 2 s scenes rendered both chunked and frame by frame |
| `volume` (`volume_test.c`) | the output volume's mapping, clamp and integer scaling; the trim's play ratio against a target |
| `audio_open` (`audio_open_test.c`, window build) | the start's open ([The open](#the-open)) with the device open replaced by a fake on its thread and the waits shortened: adopted in the init on the device's clock (the next vsync renders nothing, a device's take renders); adopted by the first vsync after a late open (the game's clock rendering each vsync until then, the move refused, the watchdog's vsync reset, nothing rendered on that vsync); opened again with a longer period on SDL's dummy driver, the SPU2 kept with the game meanwhile, and its own period again after a move; that open failing twice, at a film's start (the long period not tried after it), and hanging (a move from Settings refused until it returns, no open by the fall-back), ending with the device's own period and its callbacks; a stream's faster pitch ended by the fall-back; failing at once and late (the game's clock, `no device`); never returning (the 10 s line twice in 20 s of vsyncs, the shutdown back within its bound, the thread left behind) |
| `audio_queue` (`audio_queue_test.c`, window build) | `out_sdl.c`'s push on a real SDL stream without a device: the first cushion of two vsyncs, the refill and doubling after a dry queue up to 120 ms with its ramp down from the last pushed frame after the frames still queued, plain silence after a queue run empty, the resume's prime, the halving after 20 s, the trim and drop limit following the cushion, the queued-ms query |
| `audio_pull` (`audio_pull_test.c`, window build) | `out_sdl.c`'s pull path on a real SDL stream without a device over the real SPU2: a writer thread under the audio lock and a pulling thread, fenced so no write lands late, render the frames one thread renders; 10 s free-running with the writes stamped as the serve stamps them: every pull full, the frames rendered and the silence equal to the frames taken plus the lead left, no miss (the lock's wait bound at 500 ms there, so scheduler delays cannot make one); with the lock held elsewhere the lead, then a 96-frame ramp to 0, then silence, two misses, and the ramp in after; the lead as the queue and a cushion of 0; the 10 s line's numbers and the mode choice; with the game's frames frozen, exactly the bound's 120 ms rendered, then the ramp and silence held back and counted, the hold kept until 40 ms under the bound, the sound ramping in after, and the trim on over 64 ms ahead and off under 32 (every other part steps the game by the frames each pull takes); a looping sound keyed on once by the real sequencer and driver after a stall of 0 to 330 ms, in simulated time, keeps its slot and sounds. The program to run under ThreadSanitizer ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md#portaudiotest)) |
| `audio_follow` (`audio_follow_test.c`, window build) | the ADPCM streams kept with the game on a device served late, in simulated time: 80 s with 6 s of holes at 15 pictures a second and a stall of the game, the stream never over 150 ms from the game (180 ms in the second after the stall, at ten moments of it; two streams at once: 200 ms), its blocks in order, both channels on the same block, an effect beside it not moved; a punctual device's frames, and those of one 5 to 20 ms late once a second, by their checksums from before streams followed the game, taken from the first frame that sounds; 20 ms late every 6 s made up by playing 0.25 % faster alone; a 170 ms device at 3 pictures a second, whose stream waits for its refills under a second in 40, in order and with no cut; the device's period on a device with one buffer whose thread is kept away for 20 to 100 ms three times a second: no hole once it is longer, its own again after two punctual minutes, one try only on a device that keeps its own; a request kept through a third window with shorter gaps, 130 s in the background and a film; one open after a film for a size in use before it and a longer one asked for; the longest size given up when it is no use, the first time with a second try and then for good, a freak window behind or before the request or not, and kept when it helps; a bad window with each kind of the program's own work in it not counted, and those after it counted; bad windows 80 and 110 s apart, a request followed by better windows and one with a pause in its wait, each opened again once within 10 s of the second bad window and nothing lost after; one bad window in 10 minutes and one every 140 s left alone; no open for an hour of bursts with nothing lost, after a move to a device of 1,024 frames, for a bad stretch of 1, 5 and 9.8 s at 40 phases of the windows, or on WASAPI, whose reason is logged once; at once in silence; no step down from 100 ms while sound plays; 50 ms in a film from its start and less read between two refills than its ring holds; the lock lost between two parts of a render waited for a quarter period at most; the 10 s line's reason; no step at a cut's join; the 10 s line of lost device time with the late part and the lock's holder |
| `mix_gain` (`mix_gain_test.c`) | the gains: identity at 100 % (a voice slot too), scaling, sweep words, the stream categories (the hint voice as voice), the SE category with and without a voice bank test, the cache and its re-issue (a voice gain change re-issues the voice slots only) |
| `voice_bank` (`port/game/test/voice_bank_test.c`) | the voice bank's file told by its name (any folder or case, nothing else); the rows of a synthetic `seFile` naming it (one, two, none, read again for another disc only); a vab is the bank's only while a voice row's effect bank entry is open with that id; the installed test through the real gains; every disc's hint voice streams against its region row; which disc streams play to their end once; the disc streams open now, on every disc, handed to the stream watches |
| `adpcm_slots` (`adpcm_slots_test.c`) | the game's `adpcm_init.c` with the driver stubbed: a stream already fading out gives its slot up at once when both stream slots are taken; the ending's six streams opened one over the other alternate the two slots and the two voice pairs, each open's line names its voices and hands the log watch its length |
| `adpcm_stream` (`adpcm_stream_test.c`) | the game's `adpcm_init.c` on the real sequencer, driver and SPU2 with synthesized streams: a stream reopened on the voices a fade closed lands VOL 0x3FFF and is heard at its level; the ending's six-stream shape, each stream's level alone against its amplitude; stream 43's length (57.8 s) at 1x with 7 IOP ring wraps, no 10 ms of silence and the close at the file's length (about 2,900 vsyncs, about 2 s); the stream log lines; the save screen's music against the start-up screen's player: one sine file through the game's mix under the Music and Master volumes and through `start_music.h`'s decoder at `start_music_level`, RMS and peak within 1 % of each other at three settings, neither clipping (issue 252); a start and the refills on devices of 10 to 170 ms a call and with two to six vsyncs stepped at once (also 30 steps a second in uneven bursts, as slow pictures make them), one stream or two, on voices left anywhere in their ring: every numbered block of the file once and in order, sample for sample as with a tick to a render, the close at the file's length, a save state made at each tick of a start, the log's words and counts; more than a half of the ring between two ticks (a 170 ms device, a game that catches up 16 to 30 vsyncs at once or stands still): every block once and in order with silence between, as long as the log says, also from a state saved in the wait and in the reference renderer; the watches after a load: a stream that had ended plays and is watched again under a new open, one saved before its key-on once it is keyed on, none without the game's list |
| `sndn2` (`sndn2_test.c`) | the driver and the sequencer against the IRX's code: transport and reply pages, packets as register effects, transfers, the pitch arithmetic and table (the disc's when `ICO_DISC_IMAGE` is there), an ADPCM stream through the half-fill scheme, the PCM mixer, a sound effect through the sequencer's pointer seams (its voice tagged effects, then voice once its vab is the voice bank under a faked test, scaled by the voice gain alone), a sound keyed on while the SPU2 does not render: its slot kept (a slow attack and a second key-on too), freed after an attack that never rises or a key-off, kept across a save state made in that time; the line on a voice that sounds with no slot, once a stage; a stream opened on a full packet page (AU-7); the audio lock with a counting fake: the serve takes it once (also when it logs), a gain change once, the reset and the register around a nested reset |
| `libsd_irx` (`libsd_irx_test.c`) | the LIBSD.IRX reader on a synthetic module, the structural checks, the fallback without a disc |
| `audio_pan` (`pan_test.c`) | mirror mode's swap and the per-vsync frame counts at 50 and 59.94 Hz |

`spu2_bench` without arguments times `spu2_render` per vsync for an idle SPU2 and 24 and 48
voices with reverb; `--print` and `--trace-crc` print CRCs to compare builds. `spu2_prof` is the
same harness over an SPU2 built with `SPU2_PROFILE`, printing per-stage times
(`port/audio/test/spu2_bench.c`, header comment). All are registered in
`port/audio/CMakeLists.txt`.

A deliberate change to what the SPU2 renders changes the golden CRCs: `spu2_bench --print` prints
the named scenes' frame-by-frame CRCs, which replace the golden table `scene_golden` in
`port/audio/test/spu2_bench.c` (`port/audio/test/spu2_bench.c`, header comment).

Run the set with
`ctest --preset linux-x64 -R '^(adpcm|spu2|spu2_render_crc|volume|mix_gain|voice_bank|adpcm_slots|adpcm_stream|sndn2|libsd_irx|audio_pan)$'`;
the window build adds `audio_queue`, `audio_pull`, `audio_follow` and `audio_open` ([TESTING.md](TESTING.md) has the presets and
labels).
