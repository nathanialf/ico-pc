/*
 * port/audio/test/sndn2_test.c
 *
 * The SNDN2DRV host (sndn2_host.c, stream.c) and the Sg sequencer on the
 * host (sce/libsndn2/sound.c), checked against what the IRX's code does:
 *
 *   - transport: the init call (0x65) and tick calls (0x64) through the
 *     host SIF, the two alternating reply pages, the transfer counter at
 *     +0x1C0 written into both by the DMA-done callback;
 *   - voice, key, reverb, output and core packets as SPU2 register effects;
 *   - sample upload (0x20) and read-back (0x21) through IOP RAM;
 *   - the pitch computation, its clamp, the disc's table (when the image is
 *     given and present) and the formula fallback;
 *   - an ADPCM stream of a synthetic stereo .int ring through the half-fill
 *     scheme: one transfer per tick, de-interleaving, loop-flag patching,
 *     key-on on the third tick, read offsets lagging by a tick, refills as
 *     NAX crosses into each half, stop;
 *   - the PCM mixer: L/R sides, 16-bit wrapping adds, stop offset, the
 *     sample-step shift, read offsets in the reply;
 *   - a sound effect played through SgVabOpenFakeBody / SgSePlay /
 *     SgCalledTickProc on a synthetic .hd, so the sequencer's pointer seams
 *     (head context, header records, sequence bodies) run on this host; its
 *     voice tagged effects, then voice once the vab is the voice bank (a
 *     faked voice bank test), scaled by Voice volume alone;
 *   - a sound keyed on while the SPU2's clock stands still keeps its slot (a
 *     sound keyed later takes another), with a slow attack too; an attack
 *     that never rises, or a key-off before the render, frees it; a slot
 *     keyed again before a render; a save state made in that time; a voice
 *     that sounds with no slot is logged once a stage;
 *   - the EE's full packet page (AU-7): a stream opened when the page
 *     already holds 255 packets still lands its open, volume, pitch and
 *     play, in the order sent, and the page is logged and counted;
 *   - the audio lock (audio_lock.h) with a counting fake installed: a tick
 *     and the init RPC take it once each and release it, also when the
 *     serve logs a line; a gain change takes it once; the reset takes it,
 *     the register around a nested reset; uninstalled, nothing is called.
 *
 * Usage: sndn2_test [disc image]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sifrpc.h>
#include <sound.h>

#include "adpcm.h"
#include "audio_lock.h"
#include "iop_ram.h"
#include "libsd_irx.h"
#include "mix_gain.h"
#include "sif_host.h"
#include "sndn2_host.h"
#include "spu2.h"
#include "spu2_sd.h"
#include "stream_watch.h"
#include "vfs.h"

#include "se_fixture.h"

static int failures;
static int checks;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        checks++;                                                                                  \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);               \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* --- a packet page and the tick ------------------------------------------- */

static uint8_t page[256 * 16];
static int npk;

static void pk(uint32_t cmd, uint32_t id, uint32_t w2, uint32_t w3)
{
    put32(page + npk * 16, cmd);
    put32(page + npk * 16 + 4, id);
    put32(page + npk * 16 + 8, w2);
    put32(page + npk * 16 + 12, w3);
    npk++;
}

static sceSifRpcClientData client;
static uint8_t reply[ICO_SNDN2_REPLY_SIZE];

/* Send the packets queued with pk() as one tick; the reply lands in reply[]. */
static void tick(void)
{
    memset(reply, 0xAA, sizeof(reply));
    CHECK(sceSifCallRpc(&client, ICO_SNDN2_RPC_TICK, 1, page, npk * 16, reply, ICO_SNDN2_REPLY_SIZE,
                        NULL, NULL) == 0);
    npk = 0;
}

static int16_t scratch[2 * 4096];

static void render(int frames)
{
    while (frames > 0) {
        int n = frames > 4096 ? 4096 : frames;

        spu2_render(scratch, n);
        frames -= n;
    }
}

/* One vsync of the game: the audio, then the sound thread's tick. */
static void vsync(void)
{
    render(960);
    tick();
}

static void start(void)
{
    ico_sif_host_reset();
    ico_sndn2_host_reset();
    ico_sndn2_host_register();
    memset(&client, 0, sizeof(client));
    CHECK(sceSifBindRpc(&client, ICO_SNDN2_SERVER_ID, 0) == 0 && client.serve != 0);
    npk = 0;
}

static uint16_t vsel(int slot, uint16_t param)
{
    return (uint16_t)(param | SPU2_SD_VOICE(slot / 24, slot % 24));
}

/* A looping ADPCM sample of `blocks` blocks at IOP address `iop`: every
   sample the constant `v` (shift 0, filter 0, nibble v >> 12... as data). */
static void make_loop(uint8_t *dst, int blocks, uint8_t nibbles)
{
    int b;

    for (b = 0; b < blocks; b++) {
        uint8_t *blk = dst + b * 16;

        memset(blk, nibbles, 16);
        blk[0] = 0x00;
        blk[1] = (uint8_t)((b == 0 ? ADPCM_FLAG_LOOP_START : 0) |
                           (b == blocks - 1 ? ADPCM_FLAG_LOOP_END | ADPCM_FLAG_LOOP_REPEAT : 0));
    }
}

/* --- transport, init, voices ---------------------------------------------- */

static void test_transport_and_voices(void)
{
    uint8_t init[0x40];
    uint8_t ret[0x40];
    const uint8_t *p1;
    const uint8_t *p2;
    uint32_t iop;
    uint8_t *ram;
    int i;

    start();
    /* RPC 0x65: {0x1E, hot}; the reply is the return word and zeros */
    memset(init, 0, sizeof(init));
    put32(init, 0x1E);
    memset(ret, 0xAA, sizeof(ret));
    CHECK(sceSifCallRpc(&client, ICO_SNDN2_RPC_INIT, 0, init, 0x40, ret, 0x40, NULL, NULL) == 0);
    for (i = 0; i < 0x40 && ret[i] == 0; i++) {}
    CHECK(i == 0x40);
    spu2_apply_pending();
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_VMIXEL | 0) == 0);
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_VMIXER | 1) == 0);
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_VMIXL | 0) == 0xFFFFFF);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_MMIX | 0) == 0xFF0);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_MMIX | 1) == 0xFFC);

    /* upload a looping sample: IOP block -> SPU 0x10000 (bytes 0x800-0x3FFF
       are the SPU2's output write-back area), counter 7 */
    iop = ico_iop_heap_alloc(0x100);
    CHECK(iop != 0);
    make_loop(ico_iop_ptr(iop), 16, 0x77);
    pk(0x20, 7u << 8 | (iop >> 16 & 0xFF), iop << 16 | (0x10000 >> 8 & 0xFFFF), 0x100);
    tick();
    p1 = ico_sndn2_host_last_reply();
    CHECK(rd32(reply + ICO_SNDN2_REPLY_XFER) == 0); /* not done before the render */
    render(2);
    ram = spu2_ram();
    CHECK(memcmp(ram + 0x10000, ico_iop_ptr(iop), 0x100) == 0);
    tick();
    p2 = ico_sndn2_host_last_reply();
    CHECK(p1 != p2); /* the two pages alternate */
    CHECK(rd32(reply + ICO_SNDN2_REPLY_XFER) == 7);
    CHECK(rd32(p1 + ICO_SNDN2_REPLY_XFER) == 7); /* written into both */
    tick();
    CHECK(ico_sndn2_host_last_reply() == p1);
    for (i = 0x1C4; i < 0x200 && reply[i] == 0; i++) {}
    CHECK(i == 0x200);

    /* read it back (0x21, counter 8) into another IOP block */
    {
        uint32_t back = ico_iop_heap_alloc(0x100);

        memset(ico_iop_ptr(back), 0, 0x100);
        pk(0x21, 8u << 8 | (back >> 16 & 0xFF), back << 16 | (0x10000 >> 8 & 0xFFFF), 0x100);
        tick();
        render(2);
        tick();
        CHECK(rd32(reply + ICO_SNDN2_REPLY_XFER) == 8);
        CHECK(memcmp(ico_iop_ptr(back), ico_iop_ptr(iop), 0x100) == 0);
    }

    /* voice 25 (core 1, voice 1): volume, ADSR, start address, pitch, key on */
    pk(0x01, 25, 0x1234, 0x2345);
    pk(0x02, 25, 0x00FF, 0x1FC0);
    pk(0x03, 25, 0x10000, 0);
    pk(0x04, 25, 60u << 24 | 60u << 16 | 0u << 8 | 64, 2u << 24 | 0x1000);
    pk(0x0A, 0, 0, 1u << 1);
    tick();
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(vsel(25, SPU2_SD_VPARAM_VOLL)) == 0x1234);
    CHECK(spu2_sd_get_param(vsel(25, SPU2_SD_VPARAM_VOLR)) == 0x2345);
    CHECK(spu2_sd_get_param(vsel(25, SPU2_SD_VPARAM_ADSR1)) == 0x00FF);
    CHECK(spu2_sd_get_param(vsel(25, SPU2_SD_VPARAM_ADSR2)) == 0x1FC0);
    CHECK(spu2_sd_get_addr(vsel(25, SPU2_SD_VADDR_SSA)) == 0x10000);
    CHECK(spu2_sd_get_param(vsel(25, SPU2_SD_VPARAM_PITCH)) == 4096 * 441 / 480);
    render(200);
    tick();
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX + 25 * 4) > 0x1000);
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX + 24 * 4) == 0);
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX + 25 * 4) <= 0x7FFF);
    /* key off (SgQuit's shape: id ignored, w2 core 0, w3 core 1) */
    pk(0x0B, 1, 0, 1u << 1);
    tick();
    render(48000);
    tick();
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX + 25 * 4) < 2);
}

/* --- core, reverb, output -------------------------------------------------------- */

static void test_core_packets(void)
{
    spu2_sd_effect_attr attr;

    start();
    pk(0x1E, 0, 0, 0);
    pk(0x14, 0, 0x1FFFFF, 0);
    pk(0x14, 1, 0x1DFFFF, 0);
    pk(0x15, 0, 4 | 0x100, 0); /* the clear bit is dropped */
    pk(0x16, 0, 0xCCC, 0xAAA);
    pk(0x15, 1, 4, 0);
    pk(0x28, 1, 0x3FFF, 0x2FFF);
    pk(0x0C, 0, 0x000003, 0x800000);
    pk(0x0D, 0, 0x000010, 0x000001);
    pk(0x32, 8, 30, 0x15);  /* noise clock: slot 30 is core 1 */
    pk(0x32, 10, 0x880, 0); /* S/PDIF: no effect */
    pk(0x4E, 8, 0, 0);
    tick();
    spu2_apply_pending();
    spu2_sd_get_effect_attr(0, &attr);
    CHECK(attr.mode == 4);
    CHECK(spu2_sd_get_core_attr(SPU2_SD_CORE_EFFECT_ENABLE | 0) == 1);
    CHECK(spu2_sd_get_core_attr(SPU2_SD_CORE_EFFECT_ENABLE | 1) == 1);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_EVOLL | 0) == 0xCCC);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_EVOLR | 0) == 0xAAA);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_EVOLL | 1) == 0); /* 0x15 sets depth 0 */
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_MVOLL | 1) == 0x3FFF);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_MVOLR | 1) == 0x2FFF);
    CHECK(spu2_sd_get_addr(SPU2_SD_ADDR_EEA | 1) == 0x1DFFFF);
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_VMIXEL | 0) == 3);
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_VMIXER | 0) == 3);
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_VMIXEL | 1) == 0x800000);
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_NON | 0) == 0x10);
    CHECK(spu2_sd_get_switch(SPU2_SD_SWITCH_NON | 1) == 1);
    CHECK(spu2_sd_get_core_attr(SPU2_SD_CORE_NOISE_CLK | 1) == 0x15);
    CHECK(spu2_sd_get_core_attr(SPU2_SD_CORE_NOISE_CLK | 0) == 0);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_MMIX | 0) == 0xFFC0);
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_MMIX | 1) == 0xFFCC);
    /* 0x1F drops the DMA callback: the counter stops updating */
    pk(0x1F, 0, 0, 0);
    pk(0x20, 3u << 8, 0x10000u << 16, 0x100);
    tick();
    render(4);
    tick();
    CHECK(rd32(reply + ICO_SNDN2_REPLY_XFER) == 0);
}

/* --- pitch -------------------------------------------------------------------- */

static uint32_t pw2(int base, int note, int fine, int bend)
{
    return (uint32_t)base << 24 | (uint32_t)note << 16 | (uint32_t)(fine & 0xFF) << 8 |
           (uint32_t)bend;
}

static void test_pitch(const char *iso)
{
    unsigned c0;
    IcoVfs *disc;

    start();
    ico_vfs_set_disc(NULL);
    CHECK(ico_sndn2_pitch_load() == ICO_SNDN2_PITCH_FORMULA);
    CHECK(ico_sndn2_pitch_table()[208] == 0x1000);
    CHECK(ico_sndn2_pitch_table()[400] == 0x2000);
    CHECK(ico_sndn2_pitch_table()[16] == 0x800);
    /* unity, an octave up, an octave down (T[400] >> 2), a fifth (T[208 +
       7 * 16]), fine, the 441/480 step and the scale */
    CHECK(ico_sndn2_pitch_compute(pw2(60, 60, 0, 64), 0x1000) == 4096 * 441 / 480);
    CHECK(ico_sndn2_pitch_compute(pw2(60, 72, 0, 64), 0x1000) == 8192 * 441 / 480);
    CHECK(ico_sndn2_pitch_compute(pw2(60, 48, 0, 64), 0x1000) == (8192 >> 2) * 441 / 480);
    CHECK(ico_sndn2_pitch_compute(pw2(60, 67, 0, 64), 0x1000) ==
          ico_sndn2_pitch_table()[208 + 112] * 441u / 480u);
    CHECK(ico_sndn2_pitch_compute(pw2(60, 60, -3, 64), 0x1000) ==
          ico_sndn2_pitch_table()[205] * 441u / 480u);
    CHECK(ico_sndn2_pitch_compute(pw2(60, 60, 0, 64), 0x2000) == 2 * (4096 * 441 / 480));
    /* bend 127, range 2: (63 * 2) >> 2 = 31 sixteenths up */
    CHECK(ico_sndn2_pitch_compute(pw2(60, 60, 0, 127), 2u << 24 | 0x1000) ==
          ico_sndn2_pitch_table()[239] * 441u / 480u);
    /* bend 0, range 255: far below the table: clamped and counted */
    c0 = ico_sndn2_pitch_clamps();
    CHECK(ico_sndn2_pitch_compute(pw2(60, 60, 0, 0), 255u << 24 | 0x1000) ==
          ico_sndn2_pitch_table()[0] * 441u / 480u);
    CHECK(ico_sndn2_pitch_clamps() == c0 + 1);

    /* the disc's table: 32 entries differ from the formula, 30 by one and
       two (64, 172) by 75 and 256: hand-made data */
    disc = iso != NULL ? ico_vfs_mount(&ico_vfs_iso9660, iso) : NULL;
    if (disc == NULL) {
        printf("sndn2_test: no disc image; the disc's pitch table is not checked\n");
        return;
    }
    ico_vfs_set_disc(disc);
    CHECK(ico_sndn2_pitch_load() == ICO_SNDN2_PITCH_IRX);
    {
        const uint16_t *t = ico_sndn2_pitch_table();
        int i;
        int differ = 0;
        int worst = 0;

        CHECK(t[208] == 0x1000);
        for (i = 0; i < ICO_SNDN2_PITCH_ENTRIES; i++) {
            int d = (int)t[i] - (int)ico_sndn2_pitch_formula(i);

            if (d != 0) {
                differ++;
            }
            if (d * d > worst * worst) {
                worst = d;
            }
        }
        printf("sndn2_test: disc pitch table: %d of 608 entries differ from the formula, by at "
               "most %d\n",
               differ, worst);
        CHECK(differ == 32);
        CHECK(t[64] == 2360 && t[172] == 3340);
    }
    /* the disc's libsd values: the presets and
       sizes are ps2sdk's; against the built-in psx-spx table they differ in
       modes 0 (off), 1 (room), 7 (echo) and 8 (delay) only, and the idle
       block is ps2sdk's */
    CHECK(ico_libsd_load() == ICO_LIBSD_DISC);
    {
        const spu2_reverb_preset *p = spu2_reverb_get_preset(SPU2_SD_EFFECT_MODE_STUDIO_3);
        int m;

        CHECK(p->size == 0x6FE0 && p->regs[0] == 0x00E3 && p->regs[31] == 0x8000);
        CHECK(memcmp(spu2_sd_idle_block(), "\a\a\a\a\a\a\a\a\a\a\a\a\a\a\a\a", 16) == 0);
        for (m = 0; m < SPU2_REVERB_MODES; m++) {
            static const uint32_t sizes[SPU2_REVERB_MODES] = {
                0x10, 0x26C0, 0x1F40, 0x4840, 0x6FE0, 0xADE0, 0xF6C0, 0x18040, 0x18040, 0x3C00,
            };

            CHECK(spu2_reverb_get_preset(m)->size == sizes[m]);
        }
        /* room's comb 3/4 and diffusion addresses: ps2sdk's, not psx-spx's */
        CHECK(spu2_reverb_get_preset(1)->regs[18] == 0x0335);
    }
    ico_libsd_apply(NULL);
    ico_vfs_set_disc(NULL);
    ico_vfs_unmount(disc);
}

/* --- ADPCM stream ---------------------------------------------------------------- */

#define RING 0x5C000u
#define SPU_RING 0x4000u

/* The stereo .int ring: each 0x800-byte sector is 0x400 bytes of the left
   channel's blocks then 0x400 of the right's.  Every block carries its
   sector, channel and block-in-chunk in its data bytes. */
static void make_int(uint8_t *ring)
{
    uint32_t sec;
    int ch;
    int b;

    for (sec = 0; sec < RING / 0x800; sec++) {
        for (ch = 0; ch < 2; ch++) {
            for (b = 0; b < 0x400 / 16; b++) {
                uint8_t *blk = ring + sec * 0x800 + (uint32_t)ch * 0x400 + (uint32_t)b * 16;

                memset(blk, 0x11, 16);
                blk[0] = 0x00;
                blk[1] = 0x00;
                blk[2] = (uint8_t)sec;
                blk[3] = (uint8_t)ch;
                blk[4] = (uint8_t)b;
            }
        }
    }
}

/* SPU RAM at `spu` holds the channel's `len` bytes from IOP ring offset
   `off`, with the first and last block flags given. */
static int spu_matches(uint32_t spu, uint32_t off, int ch, uint32_t len, int first, int last)
{
    const uint8_t *ram = spu2_ram();
    uint32_t i;

    for (i = 0; i < len; i += 16) {
        uint32_t sec = (off + (i / 0x400) * 0x800) / 0x800;
        const uint8_t *blk = ram + spu + i;
        int flags = i == 0 ? first : i == len - 16 ? last : 0;

        if (blk[1] != flags || blk[2] != (uint8_t)sec || blk[3] != ch ||
            blk[4] != (uint8_t)((i % 0x400) / 16)) {
            fprintf(stderr, "spu 0x%X + 0x%X: flags %d sec %d ch %d b %d\n", spu, i, blk[1], blk[2],
                    blk[3], blk[4]);
            return 0;
        }
    }
    return 1;
}

static uint32_t stream_off(int slot)
{
    return rd32(reply + ICO_SNDN2_REPLY_STREAM + 4 * slot);
}

static void test_adpcm_stream(void)
{
    uint32_t ring = ico_iop_heap_alloc(RING);
    uint32_t spu0 = 0x1E0000, spu1 = 0x1E4000;
    int slot;
    int t;
    int half2_seen = 0;

    start();
    pk(0x1E, 0, 0, 0);
    tick();
    CHECK(ring != 0);
    make_int(ico_iop_ptr(ring));
    /* adpcm_init.c's two requests, packed as SgStAdpcmOpen does:
       w1 = ch << 24 | attr & 0xFF0000 | spuSize & 0xFF00 | spuAddr >> 16 & 0xFF */
    pk(0x3C, 0, 0, 0);
    for (slot = 0; slot < 2; slot++) {
        uint32_t spu = slot == 0 ? spu0 : spu1;
        uint32_t iop = ring + 0x400u * (uint32_t)slot;

        pk(0x3E, (uint32_t)slot << 24 | 0x20000 | (SPU_RING & 0xFF00) | (spu >> 16 & 0xFF),
           spu << 16 | (RING >> 8 & 0xFFFF), RING << 24 | (iop & 0xFFFFFF));
    }
    pk(0x40, 1, 0, 0x3FFFu << 16 | 0);
    pk(0x40, 2, 0, 0u << 16 | 0x3FFF);
    pk(0x41, 3, 0, 48000);
    pk(0x42, 3, 0, 0);
    tick(); /* tick 1: FILL slot 0 */
    spu2_apply_pending();
    CHECK(spu2_sd_get_addr(vsel(0, SPU2_SD_VADDR_SSA)) == spu0);
    CHECK(spu2_sd_get_addr(vsel(1, SPU2_SD_VADDR_SSA)) == spu1);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_PITCH)) == 0x1000);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) == 0x3FFF);
    CHECK(spu2_sd_get_param(vsel(1, SPU2_SD_VPARAM_VOLR)) == 0x3FFF);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_ADSR1)) == 0x8080);
    CHECK(stream_off(0) == 0 && stream_off(1) == 0);
    vsync(); /* tick 2: slot 0's offset moves; FILL slot 1 */
    CHECK(spu_matches(spu0, 0, 0, SPU_RING / 2, 6, 2));
    CHECK(stream_off(0) == SPU_RING / 2 * 2 && stream_off(1) == 0);
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX) == 0); /* not keyed on yet */
    vsync();                                        /* tick 3: slot 1's offset; KEYON */
    CHECK(spu_matches(spu1, 0, 1, SPU_RING / 2, 6, 2));
    CHECK(stream_off(1) == SPU_RING);
    vsync(); /* both voices play their first half; FILLs of the second halves */
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX) > 0);
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX + 4) > 0);
    vsync();
    CHECK(spu_matches(spu0 + SPU_RING / 2, SPU_RING, 0, SPU_RING / 2, 2, 3));
    vsync();
    CHECK(spu_matches(spu1 + SPU_RING / 2, SPU_RING, 1, SPU_RING / 2, 2, 3));
    CHECK(stream_off(0) == 2 * SPU_RING && stream_off(1) == 2 * SPU_RING);
    /* the first half (14336 samples at 48 kHz, 15 vsyncs) ends: the voice
       enters the second half and the first is refilled from 0x8000 */
    for (t = 0; t < 40; t++) {
        vsync();
        if (!half2_seen && stream_off(0) == 3 * SPU_RING) {
            half2_seen = 1;
            CHECK(spu_matches(spu0, 2 * SPU_RING, 0, SPU_RING / 2, 6, 2));
        }
    }
    CHECK(half2_seen);
    /* the voices loop over the ring and keep sounding */
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX) > 0x1000);
    CHECK(stream_off(0) == stream_off(1));
    /* stop: offsets cleared, voices released */
    pk(0x43, 3, 0, 0);
    tick();
    CHECK(stream_off(0) == 0 && stream_off(1) == 0);
    render(48000);
    tick();
    CHECK(rd32(reply + ICO_SNDN2_REPLY_ENVX) < 2);
    pk(0x3F, 0, 0, 0);
    pk(0x3F, 1, 0, 0);
    tick();
    ico_iop_heap_free(ring);
}

/* The wrap of the read offset in a 0x5C000 ring: a mono stream (one
   0x2000 refill per half) comes back to 0 after 46 refills. */
static void test_adpcm_wrap(void)
{
    uint32_t ring = ico_iop_heap_alloc(RING);
    int t;
    uint32_t prev = 0;
    int wrapped = 0;

    start();
    pk(0x1E, 0, 0, 0);
    pk(0x3C, 0, 0, 0);
    pk(0x3E, 2u << 24 | 0x10000 | (SPU_RING & 0xFF00) | 0x1E, 0x8000u << 16 | (RING >> 8),
       RING << 24 | (ring & 0xFFFFFF));
    pk(0x41, 4, 0, 192000); /* 4x: (192000 << 12) / 48000 = 0x4000 */
    pk(0x42, 4, 0, 0);
    tick();
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(vsel(2, SPU2_SD_VPARAM_PITCH)) == 0x4000);
    for (t = 0; t < 400; t++) {
        vsync();
        if (stream_off(2) < prev) {
            wrapped = 1;
            CHECK(prev == RING - SPU_RING / 2);
        }
        CHECK(stream_off(2) % (SPU_RING / 2) == 0 && stream_off(2) < RING);
        prev = stream_off(2);
    }
    CHECK(wrapped);
    ico_iop_heap_free(ring);
}

/* 0x248C, the stream cancel:
   a stop in the tick of its play takes the voice's bit out of the queued
   KEYON (for a core 0 voice the same-numbered core 1 voice's bit too), and
   a stop forgets the pending fill, so the read offset stays at 0. */
static void open_mono(uint32_t ring, int slot, uint32_t spu)
{
    pk(0x3E, (uint32_t)slot << 24 | 0x10000 | (SPU_RING & 0xFF00) | (spu >> 16 & 0xFF),
       spu << 16 | (RING >> 8), RING << 24 | (ring & 0xFFFFFF));
    pk(0x40, slot < 24 ? 1u << slot : 0, slot < 24 ? 0 : 1u << (slot - 24), 0x3FFFu << 16 | 0x3FFF);
    pk(0x41, slot < 24 ? 1u << slot : 0, slot < 24 ? 0 : 1u << (slot - 24), 48000);
}

static uint32_t envx(int slot)
{
    return rd32(reply + ICO_SNDN2_REPLY_ENVX + 4 * slot);
}

static void test_adpcm_cancel(void)
{
    uint32_t ring = ico_iop_heap_alloc(RING);
    int t;

    CHECK(ring != 0);
    make_int(ico_iop_ptr(ring));

    /* core 1 stop: core 0's voice 0 still keys on */
    start();
    pk(0x1E, 0, 0, 0);
    pk(0x3C, 0, 0, 0);
    open_mono(ring, 0, 0x1E0000);
    open_mono(ring, 24, 0x1E4000);
    pk(0x42, 1, 1, 0);
    pk(0x43, 0, 1, 0);
    tick();
    for (t = 0; t < 4; t++) {
        vsync();
    }
    CHECK(envx(0) > 0);
    CHECK(envx(24) == 0);

    /* core 0 stop: voice 0 of core 1, not stopped, loses its key-on too */
    start();
    pk(0x1E, 0, 0, 0);
    pk(0x3C, 0, 0, 0);
    open_mono(ring, 0, 0x1E0000);
    open_mono(ring, 24, 0x1E4000);
    pk(0x42, 1, 1, 0);
    pk(0x43, 1, 0, 0);
    tick();
    for (t = 0; t < 4; t++) {
        vsync();
    }
    CHECK(envx(0) == 0);
    CHECK(envx(24) == 0);
    /* its FILL ran: the offset moved once, then nothing (not active) */
    CHECK(stream_off(24) == SPU_RING / 2);

    /* a stop while the voice's fill is in flight: no advance afterwards */
    start();
    pk(0x1E, 0, 0, 0);
    pk(0x3C, 0, 0, 0);
    open_mono(ring, 2, 0x1E8000);
    pk(0x42, 4, 0, 0);
    tick(); /* the FILL starts; pending */
    render(960);
    pk(0x43, 4, 0, 0);
    tick();
    CHECK(stream_off(2) == 0);
    vsync();
    CHECK(stream_off(2) == 0);
    ico_iop_heap_free(ring);
}

/* --- PCM -------------------------------------------------------------------------- */

static int16_t s16_at(const uint8_t *p)
{
    return (int16_t)(p[0] | p[1] << 8);
}

static void test_pcm(void)
{
    uint32_t buf = ico_iop_heap_alloc(0x4000);
    uint8_t *b;
    const uint8_t *st;
    int i;

    start();
    pk(0x1E, 0, 0, 0);
    tick();
    CHECK(buf != 0);
    b = ico_iop_ptr(buf);
    /* the movie's layout: 0x200 bytes left, 0x200 right, repeated */
    for (i = 0; i < 0x4000 / 2; i++) {
        int right = (i / 0x100) & 1;
        int16_t v = right ? (int16_t)-1000 : (int16_t)0x7000;

        b[2 * i] = (uint8_t)v;
        b[2 * i + 1] = (uint8_t)((uint16_t)v >> 8);
    }
    pk(0x28, 1, 0x3FFF, 0x3FFF);
    pk(0x46, 0, 0, 0);
    pk(0x48, 0u << 24 | 0x10400, buf, 0x4000);
    pk(0x48, 1u << 24 | 0x10400, buf + 0x200, 0x4000);
    pk(0x48, 2u << 24 | 0x10400, buf, 0x4000); /* a second left: the wrap */
    pk(0x48, 3u << 24 | 0x20400, buf, 0x4000); /* shift 2: each sample twice */
    pk(0x4A, 1, 0x7FFF, 0);
    pk(0x4A, 2, 0, 0x7FFF);
    pk(0x4A, 4, 0x7FFF, 0);
    pk(0x4A, 8, 0, 0);
    pk(0x4D, 1, 0x400, 0); /* ch 1 starts a frame later */
    pk(0x4B, 0xF, 0, 0);
    tick();
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_BVOLL | 1) == 0x7FFF);
    render(256); /* the first half-done: half 0 is refilled */
    st = ico_sndn2_staging();
    /* left: 2 x (0x7FFF * 0x7000 >> 15) = 2 x 0x6FFF, wrapped */
    CHECK(s16_at(st + 0) == (int16_t)(uint16_t)(2 * 0x6FFF));
    CHECK(s16_at(st + 0x1FE) == (int16_t)(uint16_t)(2 * 0x6FFF));
    /* right: ch 1 at offset 0x400 + 0x200: -1000 * 0x7FFF >> 15 */
    CHECK(s16_at(st + 0x200) == (int16_t)((-1000 * 0x7FFF) >> 15));
    tick();
    CHECK(rd32(reply + ICO_SNDN2_REPLY_PCM + 0) == 0x400);
    CHECK(rd32(reply + ICO_SNDN2_REPLY_PCM + 4) == 0x800);
    CHECK(rd32(reply + ICO_SNDN2_REPLY_PCM + 12) == 0x400);
    /* stop ch 2 at its current offset (mode 1): its next pass is skipped */
    pk(0x4F, 4, 0x400, 1);
    pk(0x4C, 1, 0, 0); /* and stop ch 0 */
    tick();
    render(256); /* half 1 */
    CHECK(s16_at(st + 0x400) == 0);
    CHECK(s16_at(st + 0x600) == (int16_t)((-1000 * 0x7FFF) >> 15));
    tick();
    CHECK(rd32(reply + ICO_SNDN2_REPLY_PCM + 8) == 0x400);
    CHECK(rd32(reply + ICO_SNDN2_REPLY_PCM + 0) == 0x400);
    /* the input reaches the output through BVOL: audible on the right */
    render(512);
    {
        int any = 0;

        for (i = 0; i < 512; i++) {
            any |= scratch[2 * i + 1] != 0;
        }
        CHECK(any);
    }
    pk(0x47, 0, 0, 0);
    tick();
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(SPU2_SD_PARAM_BVOLL | 1) == 0);
    ico_iop_heap_free(buf);
}

/* --- the sequencer, end to end ----------------------------------------------------- */

/* the game build's voice bank test (port/game/voice_bank_live.c), faked:
   the vab test_sequencer opened is the voice bank */
static int voice_vab = -1;

static int fake_voice_vab(int vabid)
{
    return vabid == voice_vab;
}

static void test_sequencer(void)
{
    static uint8_t hd[SE_FX_HD_BYTES] __attribute__((aligned(16)));
    uint8_t before[0x400];
    int vab;
    int se;
    int ok = 1;
    int i;

    ico_sif_host_reset();
    ico_sndn2_host_reset();
    CHECK(SgSndn2RemoteInit() == 0);
    SgInit();
    se_fx_hd(hd);
    memcpy(before, hd, sizeof(hd));
    vab = SgVabOpenFakeBody((int *)hd, 0x10000);
    CHECK(vab == 1);
    /* the host keeps the relocated slots to itself */
    CHECK(memcmp(before, hd, sizeof(hd)) == 0);
    se = SgSePlay(vab, 0, 0);
    CHECK(se == 0);
    SgCalledTickProc();
    spu2_apply_pending();
    CHECK(SgGetSlotStatus(0, 0) == 2);
    CHECK(spu2_sd_get_addr(vsel(0, SPU2_SD_VADDR_SSA)) == (0x10000 / 16 + 0x10) * 16);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_PITCH)) == 4096 * 441 / 480);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_ADSR1)) == 0x80FF);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_ADSR2)) == 0x5FC0);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) != 0);
    /* the volume packet tagged the SE's voice effects (no voice test) */
    CHECK(ico_audio_slot_tag(0) == ICO_AUDIO_CAT_EFFECTS);
    render(960);
    SgCalledTickProc();
    CHECK(SgGetSlotStatus(0, 0) == 2); /* sounding: ENVX keeps the slot */
    for (i = 0; i < 0x400; i++) {
        if (i >= 0x30 && i < 0x48) {
            continue;
        }
        ok &= hd[i] == before[i] || (i == 0x21A); /* SeMain writes the channel's 0x1A */
    }
    CHECK(ok);
    SgSeStop(se | 0x8000);
    SgCalledTickProc();
    render(48000);
    SgCalledTickProc();
    SgCalledTickProc();
    SgCalledTickProc();
    CHECK(SgGetSlotStatus(0, 0) == 0); /* released and freed */
    /* the vab is the voice bank: the next SE's voice is tagged voice by its
       volume packet (the vab id SgSePlay keeps), and Voice volume scales it
       at once */
    {
        uint16_t raw;

        voice_vab = vab;
        ico_audio_set_voice_vab_test(fake_voice_vab);
        se = SgSePlay(vab, 0, 0);
        CHECK(se == 0);
        SgCalledTickProc();
        spu2_apply_pending();
        CHECK(SgGetSlotStatus(0, 0) == 2);
        CHECK(ico_audio_slot_tag(0) == ICO_AUDIO_CAT_VOICE);
        raw = spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL));
        CHECK(raw != 0);
        ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 0.0);
        spu2_apply_pending();
        CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) == raw);
        ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 0.5);
        spu2_apply_pending();
        CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) == ico_audio_gain_scale(raw, 2048));
        ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 1.0);
        ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 1.0);
        spu2_apply_pending();
        CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) == raw);
        ico_audio_set_voice_vab_test(NULL);
        voice_vab = -1;
        SgSeStop(se | 0x8000);
        SgCalledTickProc();
        render(48000);
        SgCalledTickProc();
        SgCalledTickProc();
        SgCalledTickProc();
        CHECK(SgGetSlotStatus(0, 0) == 0);
    }
    CHECK(SgVabClose(vab) == 0);
    /* the DMA status poll (mode 0) after an upload, without a fiber */
    SgDmaWrite(0x10000, 0x20000, 0x40);
    CHECK(SgGetDmaTransferStatus(0) == 0);
    SgCalledTickProc();
    render(2);
    SgCalledTickProc();
    CHECK(SgGetDmaTransferStatus(0) == 1);
}

/* A key-on the SPU2 has not rendered yet: its clock stands still (the output
   held back behind a stalled game) while the sound driver ticks on.  The
   voice of a sound keyed on once must keep its slot, as on a PS2, whose
   chip has always run two vsyncs by the tick that first looks. */
static int slot_env(int slot)
{
    return spu2_sd_get_param(vsel(slot, SPU2_SD_VPARAM_ENVX));
}

static int unrendered_open(uint8_t *hd, unsigned attack)
{
    int vab;

    ico_sif_host_reset();
    ico_sndn2_host_reset();
    CHECK(SgSndn2RemoteInit() == 0);
    SgInit();
    se_fx_hd(hd);
    se_fx_attack(hd, attack);
    se_fx_loop();
    vab = SgVabOpenFakeBody((int *)hd, SE_FX_BODY);
    CHECK(vab == 1);
    render(1600);
    return vab;
}

static void test_unrendered_key_on(void)
{
    static uint8_t hd[SE_FX_HD_BYTES] __attribute__((aligned(16)));
    int vab = unrendered_open(hd, 0);
    int i;

    CHECK(SgSePlay(vab, 0, 0) == 0);
    for (i = 0; i < 4; i++) {
        SgCalledTickProc();
    }
    CHECK(SgGetSlotStatus(0, 0) == 2); /* the slot is the voice's still */
    /* a sound keyed now takes another slot */
    CHECK(SgSePlay(vab, 0, 0) >= 0);
    SgCalledTickProc();
    CHECK(SgGetSlotStatus(0, 0) == 2 && SgGetSlotStatus(0, 1) == 2);
    /* the chip's clock back: both sound and stay */
    for (i = 0; i < 60; i++) {
        render(800);
        SgCalledTickProc();
    }
    CHECK(slot_env(0) > 0x7000 && slot_env(1) > 0x7000);
    CHECK(SgGetSlotStatus(0, 0) == 2 && SgGetSlotStatus(0, 1) == 2);
}

/* The voice in slot 0 of a sound keyed on with the attack `rate`, `frames`
   rendered after its tick, the envelope still under 2 there, then the clock
   standing still for ten ticks and going on: its slot's status after
   `ticks` more. */
static int slot_after(unsigned rate, int frames, int ticks)
{
    static uint8_t hd[SE_FX_HD_BYTES] __attribute__((aligned(16)));
    const int vab = unrendered_open(hd, rate);
    int i;

    CHECK(SgSePlay(vab, 0, 0) == 0);
    SgCalledTickProc();
    render(frames);
    CHECK(slot_env(0) < 2); /* else the slot is kept by the envelope alone */
    for (i = 0; i < 10; i++) {
        SgCalledTickProc();
    }
    CHECK(SgGetSlotStatus(0, 0) == 2);
    for (i = 0; i < ticks; i++) {
        render(800);
        SgCalledTickProc();
    }
    return SgGetSlotStatus(0, 0);
}

static void test_keyed_window(void)
{
    static uint8_t hd[SE_FX_HD_BYTES] __attribute__((aligned(16)));
    size_t n;
    void *s = spu2_state_block(&n);
    void *copy = malloc(n);
    int vab;
    int i;

    /* a slow attack (its first step at frame 128) with 8 frames rendered:
       the envelope is still under 2, and over it two vsyncs after the
       key-on */
    CHECK(slot_after(0x48, 8, 8) == 2);
    CHECK(slot_env(0) >= 2);
    /* an attack that never rises: the slot is freed once two vsyncs are
       rendered, as on a PS2 */
    CHECK(slot_after(0x7F, 8, 8) == 0);
    CHECK(slot_env(0) < 2);

    /* keyed off before it is rendered: silent, and the slot is free */
    vab = unrendered_open(hd, 0);
    i = SgSePlay(vab, 0, 0);
    SgCalledTickProc();
    SgSeStop(i | 0x8000);
    for (i = 0; i < 6; i++) {
        SgCalledTickProc();
    }
    CHECK(SgGetSlotStatus(0, 0) == 0);
    render(1600);
    CHECK(slot_env(0) < 2);

    /* a slot keyed again before it is rendered (a tone of a group: its next
       sound takes the group's sounding voice) */
    vab = unrendered_open(hd, 0);
    hd[SE_FX_TONE] = 5;
    CHECK(SgSePlay(vab, 0, 0) == 0);
    for (i = 0; i < 3; i++) {
        SgCalledTickProc();
    }
    CHECK(SgSePlay(vab, 0, 0) >= 0);
    for (i = 0; i < 6; i++) {
        SgCalledTickProc();
    }
    CHECK(SgGetSlotStatus(0, 0) == 2 && SgGetSlotStatus(0, 1) == 0);
    for (i = 0; i < 8; i++) {
        render(800);
        SgCalledTickProc();
    }
    CHECK(SgGetSlotStatus(0, 0) == 2 && slot_env(0) > 0x7000);

    /* a save state made while the key-on is queued, loaded in a run whose
       driver knows nothing of the key-on (another clock too) */
    vab = unrendered_open(hd, 0);
    CHECK(SgSePlay(vab, 0, 0) == 0);
    SgCalledTickProc();
    SgCalledTickProc();
    CHECK(copy != NULL);
    if (copy != NULL) {
        memcpy(copy, s, n);
        ico_sndn2_host_reset();
        render(5000);
        memcpy(s, copy, n);
        ico_sndn2_host_loaded();
        for (i = 0; i < 6; i++) {
            SgCalledTickProc();
        }
        CHECK(SgGetSlotStatus(0, 0) == 2);
        for (i = 0; i < 8; i++) {
            render(800);
            SgCalledTickProc();
        }
        CHECK(SgGetSlotStatus(0, 0) == 2 && slot_env(0) > 0x7000);
    }
    free(copy);
}

/* --- the full packet page (AU-7) --------------------------------------- */

static char caught[8][300];
static int ncaught;

static void catch_line(const char *line)
{
    if (ncaught < 8) {
        snprintf(caught[ncaught], sizeof caught[0], "%s", line);
    }
    ncaught++;
}

/* adpcmDataSet's packets for a stereo stream on voices 0 and 1
   (ico2/fumi/sound/adpcm_init.c): the two opens (AdpcmChReq: ch, attr,
   iopAddr, iopSize, spuAddr, the SPU ring's size), their volumes and
   pitches, then AdpcmPlay */
static void ee_stream_open(uint32_t iop, int vol)
{
    int ch;

    for (ch = 0; ch < 2; ch++) {
        int req[6] = {ch, 0x20002, (int)iop + 0x400 * ch, 0x5C000, 0x1E0000 + 0x4000 * ch, 0x4000};

        SgStAdpcmOpen(req);
        SgStAdpcmChannelVolume(1ull << ch, ch == 0 ? (unsigned)vol : 0, ch == 0 ? 0 : vol);
        SgStAdpcmChannelPitch(1ull << ch, 44100);
    }
    SgStAdpcmPlay(3);
}

static void test_full_page(void)
{
    uint32_t ring = ico_iop_heap_alloc(RING);
    IcoAudioStreamStats st;
    int i;

    ico_sif_host_reset();
    ico_sndn2_host_reset();
    ico_audio_stream_log_sink(catch_line);
    ncaught = 0;
    CHECK(SgSndn2RemoteInit() == 0);
    SgInit();
    /* AdpcmStreamInit: the four stream voices */
    for (i = 0; i < 4; i++) {
        CHECK(SgGetSpuSlotMalloc(1) == i);
    }
    SgStAdpcmInit();
    SgCalledTickProc();

    /* A: the page holds 255 packets (the per-tick volume updates of a busy
       scene, here on voice 10) before the stream opens.  On the PS2 the
       open's seven packets are dropped (_SgSetPkAdd returns -1 and the
       voices keep the volume the last stream left: a stream that plays in
       silence); the port carries them to the driver after the page. */
    for (i = 0; i < 255; i++) {
        CHECK(_SgSetPkAdd(1, 10, 0x0100, 0x0100) == i + 1);
    }
    CHECK(_SgSetPkAdd(1, 10, 0x0200, 0x0200) == -1); /* the EE still sees the drop */
    ee_stream_open(ring, 0x3FFF);
    SgCalledTickProc();
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(vsel(10, SPU2_SD_VPARAM_VOLL)) == 0x0200); /* the carried one, last */
    CHECK(spu2_sd_get_addr(vsel(0, SPU2_SD_VADDR_SSA)) == 0x1E0000);
    CHECK(spu2_sd_get_addr(vsel(1, SPU2_SD_VADDR_SSA)) == 0x1E4000);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) == 0x3FFF);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLR)) == 0);
    CHECK(spu2_sd_get_param(vsel(1, SPU2_SD_VPARAM_VOLR)) == 0x3FFF);
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_PITCH)) == (44100 << 12) / 48000);
    CHECK(spu2_sd_get_param(vsel(1, SPU2_SD_VPARAM_PITCH)) == (44100 << 12) / 48000);
    ico_audio_stream_stats(&st);
    CHECK(st.pages_full == 1 && st.carried == 8 && st.dropped == 0);
    /* the open's seven: two opens, volumes and pitches, the play */
    CHECK(st.stream_carried == 7);
    CHECK(ncaught == 3);
    CHECK(strcmp(caught[0],
                 "sndn2: packet page full (255 packets: 0x01 x255); the later packets of "
                 "this tick are carried to the driver (page 1)") == 0);
    /* once a run each: the first carry, the first stream packet's (issue 101) */
    CHECK(strcmp(caught[1], "sndn2: the first packet carried past the page's 255 (packet 0x01): "
                            "the PS2 would have lost it; the driver runs it after the page's "
                            "own") == 0);
    CHECK(strcmp(caught[2], "sndn2: the first stream packet carried past the page's 255 (0x3E, "
                            "a stream's open): without the carry the stream's volume would have "
                            "been lost") == 0);
    /* the KEYON follows the two FILLs: the voices sound */
    for (i = 0; i < 6; i++) {
        render(960);
        SgCalledTickProc();
    }
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_ENVX)) > 0x4000);

    /* B: two volumes past the full page: the later one wins, as sent */
    for (i = 0; i < 255; i++) {
        _SgSetPkAdd(1, 10, 0x0100, 0x0100);
    }
    SgStAdpcmChannelVolume(1, 0x1000, 0);
    SgStAdpcmChannelVolume(1, 0x2000, 0);
    SgCalledTickProc();
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) == 0x2000);

    /* C: a page at 250: five of the open's packets fit, the rest are
       carried; nothing is lost and the next page starts empty */
    SgStAdpcmStop(3);
    SgStAdpcmClose(0);
    SgStAdpcmClose(1);
    SgCalledTickProc();
    for (i = 0; i < 250; i++) {
        _SgSetPkAdd(1, 10, 0x0100, 0x0100);
    }
    ee_stream_open(ring, 0x3000);
    SgCalledTickProc();
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(vsel(0, SPU2_SD_VPARAM_VOLL)) == 0x3000);
    CHECK(spu2_sd_get_param(vsel(1, SPU2_SD_VPARAM_VOLR)) == 0x3000);
    ico_audio_stream_stats(&st);
    CHECK(st.pages_full == 3 && st.carried == 8 + 2 + 2 && st.dropped == 0);
    CHECK(st.stream_carried == 7 + 2 + 2);
    CHECK(ncaught == 5); /* the two later pages' full lines; no carry line again */
    SgCalledTickProc();
    ico_audio_stream_stats(&st);
    CHECK(st.pages_full == 3);
    ico_audio_stream_log_sink(NULL);
    ico_iop_heap_free(ring);
}

/* A voice that sounds with no slot of the sequencer's: one line a stage. */
static void test_unowned_voice(void)
{
    int i;

    start();
    ico_audio_stream_log_sink(catch_line);
    ncaught = 0;
    CHECK(SgSndn2RemoteInit() == 0);
    SgInit();
    se_fx_loop();
    ico_sndn2_host_set_stage(22);
    pk(0x03, 30, SE_FX_SAMPLE, 0);
    pk(0x02, 30, 0x00FF, 0x5FC0);
    pk(0x04, 30, 60u << 24 | 60u << 16 | 64, 2u << 24 | 0x1000);
    pk(0x0A, 0, 0, 1u << 6);
    for (i = 0; i < 100; i++) {
        vsync();
    }
    CHECK(ncaught == 0);
    for (i = 0; i < 200; i++) {
        vsync();
    }
    CHECK(ncaught == 1);
    CHECK(strstr(caught[0], "voice 30 sounds with no sound owning it (stage 22)") != NULL);
    ico_sndn2_host_set_stage(23);
    vsync();
    vsync();
    CHECK(ncaught == 2);
    ico_audio_stream_log_sink(NULL);
}

/* sw_log's bound (stream_watch.c LINE): the longest line any caller can
   build (229 characters, the page-full line with every field at its
   maximum) arrives whole; one past the bound is cut and ends in "..." */
static void test_longest_line(void)
{
    char mix[128] = "";
    char longer[400];
    size_t n = 0;
    int i;

    for (i = 0; i < 6; i++) {
        n += (size_t)snprintf(mix + n, sizeof mix - n, "%s0x%02X x%u", i ? ", " : "", 0xFFu,
                              4294967295u);
    }
    ncaught = 0;
    ico_audio_stream_log_sink(catch_line);
    sw_log("sndn2: packet page full (%d packets: %s); the later packets of this tick are "
           "carried to the driver (page %u)",
           -2147483647 - 1, mix, 4294967295u);
    CHECK(ncaught == 1);
    CHECK(strlen(caught[0]) == 229);
    CHECK(strcmp(caught[0] + 229 - 17, "(page 4294967295)") == 0); /* whole */
    memset(longer, 'x', sizeof longer - 1);
    longer[sizeof longer - 1] = '\0';
    ncaught = 0;
    sw_log("%s", longer);
    CHECK(ncaught == 1 && strlen(caught[0]) == 255);
    CHECK(strcmp(caught[0] + 252, "...") == 0);
    ico_audio_stream_log_sink(NULL);
}

/* --- the audio lock ---------------------------------------------------------- */

static int lock_depth, lock_depth_max, lock_takes, lock_unbalanced;

static void fake_lock(void *user)
{
    CHECK(user == &lock_takes);
    lock_takes++;
    if (++lock_depth > lock_depth_max) {
        lock_depth_max = lock_depth;
    }
}

static void fake_unlock(void *user)
{
    CHECK(user == &lock_takes);
    if (--lock_depth < 0) {
        lock_unbalanced++;
    }
}

ICO_AUDIO_LOCK_FOR(named_taker)

static void test_lock(void)
{
    uint8_t init[0x40];
    uint8_t ret[0x40];

    start();
    ico_audio_lock_install(fake_lock, fake_unlock, &lock_takes);

    /* a tick, with a command the IRX does not handle (logged once from
       inside the serve): one take around the whole serve, released */
    lock_takes = lock_depth_max = 0;
    pk(0x01, 3, 0x1000, 0x1000);
    pk(0x99, 0, 0, 0);
    tick();
    CHECK(lock_takes == 1 && lock_depth == 0 && lock_depth_max == 1);
    spu2_apply_pending();
    CHECK(spu2_sd_get_param(vsel(3, SPU2_SD_VPARAM_VOLL)) == 0x1000);

    /* the init RPC (0x65) */
    memset(init, 0, sizeof(init));
    put32(init, 0x1E);
    CHECK(sceSifCallRpc(&client, ICO_SNDN2_RPC_INIT, 0, init, 0x40, ret, 0x40, NULL, NULL) == 0);
    CHECK(lock_takes == 2 && lock_depth == 0);

    /* the gains: one take a change, the re-issued volumes inside it */
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 0.5);
    CHECK(lock_takes == 3 && lock_depth == 0 && lock_depth_max == 1);
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 1.0);
    CHECK(lock_takes == 4 && lock_depth == 0);

    /* a save state's load makes the driver's records again inside its own
       take, which stands until it gives it back (state_host.c) */
    ico_audio_lock();
    ico_sndn2_host_loaded();
    CHECK(lock_takes == 6 && lock_depth == 1 && lock_depth_max == 2);
    ico_audio_unlock();
    CHECK(lock_depth == 0);

    /* the reset; the register around the reset it runs again (the reset
       forgot the registration) */
    lock_takes = lock_depth_max = 0;
    ico_sndn2_host_reset();
    CHECK(lock_takes == 1 && lock_depth == 0 && lock_depth_max == 1);
    ico_sndn2_host_register();
    CHECK(lock_takes == 3 && lock_depth == 0 && lock_depth_max == 2);

    /* a take out of line is one take, held in the name it was made for */
    lock_for_named_taker();
    CHECK(lock_takes == 4 && lock_depth == 1);
    CHECK(ico_audio_lock_holder() != NULL && strcmp(ico_audio_lock_holder(), "named_taker") == 0);
    ico_audio_unlock();
    CHECK(lock_depth == 0 && ico_audio_lock_holder() == NULL);

    /* uninstalled: the calls do nothing */
    ico_audio_lock_install(NULL, NULL, NULL);
    ico_audio_lock();
    ico_audio_unlock();
    tick();
    CHECK(lock_takes == 4 && lock_depth == 0);
    CHECK(lock_unbalanced == 0);
}

int main(int argc, char **argv)
{
    const char *iso = argc > 1 ? argv[1] : NULL;
    FILE *f = iso != NULL ? fopen(iso, "rb") : NULL;

    if (f != NULL) {
        fclose(f);
    } else {
        iso = NULL;
    }
    test_transport_and_voices();
    test_core_packets();
    test_pitch(iso);
    test_adpcm_stream();
    test_adpcm_wrap();
    test_adpcm_cancel();
    test_pcm();
    test_sequencer();
    test_unrendered_key_on();
    test_keyed_window();
    test_unowned_voice();
    test_full_page();
    test_longest_line();
    test_lock();
    printf("sndn2_test: %d checks, %s\n", checks, failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
