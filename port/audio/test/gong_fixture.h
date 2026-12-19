/*
 * port/audio/test/gong_fixture.h
 *
 * A small sound bank made in memory for the tests of the start-up screen's
 * finish sound (start_music.h start_gong_parse): a header with one program
 * and one effect, and a body of samples whose value is known.  No byte of
 * it comes from a disc.
 *
 * The effect keys `notes` notes at its start (note GONG_FX_BASE + i,
 * velocity GONG_FX_VELOCITY, each on its own sample, all at the tone's
 * centre so each plays at 44098 Hz, panned to the left, the right, then
 * the middle), then, with `later`, one more after a wait.  Sample i is
 * `blocks` blocks of the one value GONG_FX_VALUE (a nibble of 7 at shift
 * 0, no filter), its last block flagged as the end; with `looping` the
 * first sample's end block repeats.
 */
#ifndef ICO_AUDIO_TEST_GONG_FIXTURE_H
#define ICO_AUDIO_TEST_GONG_FIXTURE_H

#include <stdint.h>
#include <string.h>

#define GONG_FX_HD_BYTES 0x140
#define GONG_FX_BASE 60
#define GONG_FX_VELOCITY 127
#define GONG_FX_VALUE (7 << 12)
#define GONG_FX_NOTES_MAX 3
#define GONG_FX_RATE 44098 /* a note at its centre (start_gong_pitch) */

static inline void gong_fx_le16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static inline void gong_fx_le32(uint8_t *p, uint32_t v)
{
    gong_fx_le16(p, v & 0xFFFFu);
    gong_fx_le16(p + 2, v >> 16);
}

/* the body's bytes for `notes` samples of `blocks` blocks */
static inline size_t gong_fx_bd_bytes(int notes, int blocks)
{
    return (size_t)notes * (size_t)blocks * 16u;
}

/* hd: GONG_FX_HD_BYTES; bd: gong_fx_bd_bytes(notes, blocks).  The effect
   is tone 0 of program 0 */
static inline void gong_fx_make(uint8_t *hd, uint8_t *bd, int notes, int blocks, int later,
                                int looping)
{
    static const uint8_t k_pan[GONG_FX_NOTES_MAX] = {0, 127, 64};
    const uint32_t seTbl = 0x80, toneTbl = 0xC0, rec0 = 8;
    uint8_t *e;
    int i, b;

    memset(hd, 0, GONG_FX_HD_BYTES);
    gong_fx_le32(hd + 0x0C, 0x64685353u);
    gong_fx_le32(hd + 0x1C, seTbl);
    gong_fx_le32(hd + 0x24, toneTbl);
    gong_fx_le32(hd + 0x7C, 0xFFFFFFFFu); /* a sample's word counts 8 bytes */
    gong_fx_le16(hd + seTbl, 0);          /* one program */
    gong_fx_le16(hd + seTbl + 2, 4);      /* program 0's tones at seTbl + 4 */
    gong_fx_le16(hd + seTbl + 4, 0);      /* one tone */
    gong_fx_le16(hd + seTbl + 6, 8);      /* tone 0's events at seTbl + 8 */
    e = hd + seTbl + 8;
    for (i = 0; i < notes; i++) {
        *e++ = 0xA0;
        *e++ = (uint8_t)(GONG_FX_BASE + i);
        *e++ = GONG_FX_VELOCITY;
        *e++ = 0;                                    /* tone record 0 */
        *e++ = (later && i == notes - 1) ? 0x30 : 0; /* the wait to the next event */
    }
    if (later) {
        *e++ = 0xA0;
        *e++ = GONG_FX_BASE;
        *e++ = GONG_FX_VELOCITY;
        *e++ = 0;
        *e++ = 0;
    }
    *e++ = 0xFF;
    *e++ = 0x2F;
    *e++ = 0;
    /* tone record 0: its first note GONG_FX_BASE, a 16-byte entry a note */
    gong_fx_le16(hd + toneTbl + 2, rec0);
    hd[toneTbl + rec0 + 6] = GONG_FX_BASE;
    for (i = 0; i < GONG_FX_NOTES_MAX; i++) {
        uint8_t *k = hd + toneTbl + rec0 + 8 + 16 * i;

        k[2] = (uint8_t)(GONG_FX_BASE + i); /* the centre: the note itself */
        k[3] = 0;
        gong_fx_le16(k + 4, (unsigned)(i * blocks * 16) >> 3);
        k[11] = 127;
        k[12] = k_pan[i];
    }
    for (i = 0; i < notes; i++) {
        for (b = 0; b < blocks; b++) {
            uint8_t *blk = bd + ((size_t)i * (size_t)blocks + (size_t)b) * 16u;

            blk[0] = 0x00;
            blk[1] = b == blocks - 1 ? (uint8_t)(0x01 | (looping && i == 0 ? 0x02 : 0)) : 0;
            memset(blk + 2, 0x77, 14);
        }
    }
}

#endif
