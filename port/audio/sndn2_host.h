/*
 * port/audio/sndn2_host.h
 *
 * The host replacement for SNDN2DRV.IRX, the IOP sound driver behind the
 * Sg sequencer's RPC.  It is a host SIF server (port/data/sif_host.h)
 * under the IRX's server id: RPC 0x65 runs one packet (the init), RPC 0x64
 * runs a tick (a page of 16-byte packets, then the ADPCM stream scheduler
 * and event queue, then the 0x200-byte reply page).  Every packet becomes
 * the libsd calls the IRX makes, on the software SPU2 (spu2_sd.h).
 *
 * Threading: the server runs on the game's sound fiber.  On the game's
 * clock the SPU2 renders on the host context at each vsync, the same
 * simulation thread; on the audio device's clock SDL's audio thread
 * renders it (audio_host.h), and the serve, the reset and the register
 * take the audio lock (audio_lock.h) around everything they do.
 */
#ifndef ICO_PORT_AUDIO_SNDN2_HOST_H
#define ICO_PORT_AUDIO_SNDN2_HOST_H

#include <stdint.h>

#define ICO_SNDN2_SERVER_ID 0x736E646Eu /* "sndn" */
#define ICO_SNDN2_RPC_TICK 0x64
#define ICO_SNDN2_RPC_INIT 0x65
#define ICO_SNDN2_REPLY_SIZE 0x200

/* The reply page. */
#define ICO_SNDN2_REPLY_ENVX 0x000   /* 48 words: ENVX & 0x7FFF, slot = core * 24 + voice */
#define ICO_SNDN2_REPLY_STREAM 0x0C0 /* 48 words: ADPCM stream IOP read offsets */
#define ICO_SNDN2_REPLY_PCM 0x180    /* 16 words: PCM channel read offsets */
#define ICO_SNDN2_REPLY_XFER 0x1C0   /* the transfer counter of the last 0x20/0x21 */

#define ICO_SNDN2_PITCH_ENTRIES 608

/* First call: power the SPU2 on (spu2_reset), load the pitch table (below)
   and register the server with the host SIF.  Later calls re-register only.
   SgSndn2RemoteInit calls it before binding. */
void ico_sndn2_host_register(void);

/* Return the SPU2 and the driver to power-on and forget the pitch table
   (tests). */
void ico_sndn2_host_reset(void);

/* The server function itself (ico_sif_register_server's IcoSifServerFn). */
void *ico_sndn2_host_serve(unsigned int rpc_number, void *send, int ssize, int rsize);

/* After a save state's blocks are put back: the sequencer's voices still
   starting in the restored SPU2 count as just keyed on (sndn2_host.c,
   Keyed voices), and the streams' places to stop at, their time against the
   game and their watches (stream_watch.h) are made again.  Takes the audio
   lock; the load calls it before it gives its own back, so no render goes by
   the places of the game before the load. */
void ico_sndn2_host_loaded(void);

/* 1 while the stream voice `slot` (0..47) plays: keyed on, and the key-on
   rendered.  Before that its place (NAX) is the sound's before it.  Under
   the audio lock. */
int ico_sndn2_stream_started(int slot);

/* The stage being played (audio_host.c ico_audio_host_set_stage): a new one
   lets the line on a voice no sound owns be written once more. */
void ico_sndn2_host_set_stage(int stage);

/* The page the last tick returned (tests). */
const uint8_t *ico_sndn2_host_last_reply(void);

/* --- The pitch table ---------------------------------------------------------
   608 u16 in 1/16-semitone steps, T[208] = 0x1000.  It is data in the
   user's SNDN2DRV.IRX (file offset 0x3900, 0x4C0 bytes) and is read from
   the disc at registration; without it the driver uses floor(4096 *
   2^((i - 208) / 192)), which is 1 low or high in 32 entries of the disc's
   table. */
#define ICO_SNDN2_PITCH_IRX 1
#define ICO_SNDN2_PITCH_FORMULA 2

/* Load from the mounted disc (port/data/vfs.h); falls back to the formula
   and says so once on stderr.  Returns the source. */
int ico_sndn2_pitch_load(void);
/* Use `table` (608 entries), or the formula when NULL (tests). */
void ico_sndn2_pitch_set(const uint16_t *table);
const uint16_t *ico_sndn2_pitch_table(void);
/* The formula's entry i. */
uint16_t ico_sndn2_pitch_formula(int i);
/* Command 0x04's PITCH word from its packet words. */
uint16_t ico_sndn2_pitch_compute(uint32_t w2, uint32_t w3);
/* How many 0x04 packets indexed outside the table (clamped). */
unsigned ico_sndn2_pitch_clamps(void);

/* The IRX's 0x2000-byte staging buffer (ADPCM fills and the PCM AutoDMA
   ring share it, as in the IRX), for tests. */
const uint8_t *ico_sndn2_staging(void);

/* --- The EE's side (sce/libsndn2/sound.c host lines) ------------------------

   The EE's packet page holds 255 packets; _SgSetPkAdd drops every later
   one until the tick sends the page (on the PS2 as written).  The port
   keeps them instead (docs/port/DIVERGENCES.md, AU-7): _SgSetPkAdd hands
   each packet past the 255th to ico_sndn2_pk_full, which keeps up to
   ICO_SNDN2_CARRY_MAX of them and runs them right after the page's own
   packets in the next tick.  `page` is the full page (`count` packets of
   four words), read for the log's command mix: `sndn2: packet page full`
   is printed for the first 8 full pages and then every 100th; every one
   is counted (stream_watch.h). */
#define ICO_SNDN2_CARRY_MAX 4096
void ico_sndn2_pk_full(const int *page, int count, int cmd, int id, int w2, int w3);

/* A sequencer key-off (`path`, the function that set the key-off bit)
   landed on `voice`, one of the stream voices (slot state 3): logged for
   the first 8 and counted (stream_watch.c). */
void ico_sndn2_stream_keyoff(int voice, const char *path);

#endif
