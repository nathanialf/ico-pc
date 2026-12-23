/*
 * port/audio/test/se_fixture.h
 *
 * A sound bank with one sound effect, made in memory for the tests that play
 * the Sg sequencer (sce/libsndn2/sound.c) over the driver and the SPU2: the
 * .hd, and the looping sample its one voice plays, as the game's room
 * ambience does (keyed on once, the loop in the sample's flags).  No byte of
 * it comes from a disc.
 */
#ifndef ICO_AUDIO_TEST_SE_FIXTURE_H
#define ICO_AUDIO_TEST_SE_FIXTURE_H

#include <stdint.h>
#include <string.h>

#include "adpcm.h"
#include "spu2.h"

#define SE_FX_HD_BYTES 0x400
/* the bank's body in sound RAM (SgVabOpenFakeBody) and the sample in it */
#define SE_FX_BODY 0x10000
#define SE_FX_SAMPLE (SE_FX_BODY + 0x100)
#define SE_FX_TONE 0x318 /* program 0's tone 0 in the .hd: ADSR1 at + 6 */

static inline void se_fx_put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* A minimal .hd with one SE (program 0, tone 0): a key-on event, a zero
   delta and the end of track (offsets: sound.c's SgSePlay and
   _SgTableEnvAdd / _SgSeMain). */
static inline void se_fx_hd(uint8_t *hd)
{
    uint8_t *se = hd + 0x180;  /* the SE table (slot 0x3C) */
    uint8_t *ch = hd + 0x200;  /* the channel table (slot 0x40) */
    uint8_t *tb = hd + 0x300;  /* the program table (slot 0x44) */
    uint8_t *prog = tb + 0x10; /* program 0 */
    uint8_t *tone = prog + 8;
    static const uint8_t body[] = {0xA0, 60, 100, 0, 0x00, 0xFF, 0x2F, 0, 0};

    memset(hd, 0, SE_FX_HD_BYTES);
    se_fx_put32(hd + 0x0C, 0x64685353);
    se_fx_put32(hd + 0x10, 0x100);
    se_fx_put32(hd + 0x18, 0x140);
    se_fx_put32(hd + 0x1C, 0x180);
    se_fx_put32(hd + 0x20, 0x200);
    se_fx_put32(hd + 0x24, 0x300);
    /* SE table: tbl[0] last program, tbl[1] its tone list (byte offset),
       tbl[2] last tone, tbl[3] tone 0's body (byte offset) */
    se[0] = 0;
    se[2] = 4;
    se[4] = 0;
    se[6] = 0x20;
    memcpy(se + 0x20, body, sizeof(body));
    ch[0] = 0x7F;    /* the slot's 0x1E level */
    ch[0x13] = 0x7F; /* channel volume */
    ch[0x1E] = 0x7F;
    tb[2] = 0x10; /* program 0's block at tb + 0x10 */
    prog[1] = 0x7F;
    prog[6] = 60;   /* first note */
    tone[1] = 0x40; /* priority */
    tone[2] = 60;   /* base note */
    tone[4] = 0x10; /* VAG offset (x 16 bytes) */
    tone[6] = 0xFF; /* ADSR1 0x80FF */
    tone[7] = 0x80;
    tone[8] = 0xC0; /* ADSR2 0x5FC0 */
    tone[9] = 0x5F;
    tone[0xB] = 0x7F;
    tone[0xC] = 0x40;
    tone[0xD] = 2;
}

/* The tone's attack rate (0 the fastest, 0x7F never rises). */
static inline void se_fx_attack(uint8_t *hd, unsigned rate)
{
    const unsigned adsr1 = 0x80FFu | (rate & 0x7Fu) << 8;

    hd[SE_FX_TONE + 6] = (uint8_t)adsr1;
    hd[SE_FX_TONE + 7] = (uint8_t)(adsr1 >> 8);
}

/* The sample: one block of a constant level that loops on itself. */
static inline void se_fx_loop(void)
{
    uint8_t b[16];

    memset(b, 0x77, sizeof b);
    b[0] = 0x00;
    b[1] = ADPCM_FLAG_LOOP_START | ADPCM_FLAG_LOOP_END | ADPCM_FLAG_LOOP_REPEAT;
    spu2_dma_write(SE_FX_SAMPLE, b, sizeof b);
}

#endif
