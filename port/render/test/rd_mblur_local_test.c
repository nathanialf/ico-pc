/* rd_mblur_local_test.c: the pure parts of the motion blur on the local read
 * by its own entry (port/render/rd_mblur_local.c, CPU only):
 *   rd__mblur_local_why: the motion blur's DrawCB on fx_local_ps's key
 *     taken; each flag the twin holds clear (above 1x, DATE, DATM, the fades
 *     fold) and each fixed one missing (textured, ABE, the destination read)
 *     refused; the run-time ones free; an alpha test refused; another key
 *     (fx_sprite_ps's, fx_frame_ps's) refused;
 *   the 10 s line's text. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mblur_local.h"
#include "rd_mblur_spec.h"
#include "shader_consts.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static IcoDrawCB blurCb(void)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    /* MotionBlur: MODULATE, TCC, LINEAR, CLAMP, ABE, the destination read */
    cb.mode[0] = RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
                 RD_FXF_ABE | RD_FXF_DST;
    cb.mode[1] = 1u << 8; /* PSMCT24 */
    cb.mode[2] = 6u;      /* an ATST word with ATE off */
    cb.blend[1] = 36;
    return cb;
}

int main(void)
{
    RdPipeKeyInt k = rd__mblur_spec_general_key();
    k.fs = RD_FS_FX_LOCAL;
    IcoDrawCB cb = blurCb();
    CHECK(rd__mblur_local_why(&cb, &k) == RD_ML_WHY_TAKEN);
    const uint32_t freeBits[] = {1u << RD_FXF_TFX_SHIFT, 3u << RD_FXF_TFX_SHIFT, RD_FXF_PABE,
                                 RD_FXF_FBA};
    for (size_t i = 0; i < sizeof(freeBits) / sizeof(freeBits[0]); i++) {
        IcoDrawCB c = blurCb();
        c.mode[0] |= freeBits[i];
        CHECK(rd__mblur_local_why(&c, &k) == RD_ML_WHY_TAKEN);
    }
    const uint32_t held[] = {RD_FXF_ABOVE1X, RD_FXF_DATE, RD_FXF_DATM, RD_FXF_FOLD};
    for (size_t i = 0; i < sizeof(held) / sizeof(held[0]); i++) {
        IcoDrawCB c = blurCb();
        c.mode[0] |= held[i];
        CHECK(rd__mblur_local_why(&c, &k) == RD_ML_WHY_FLAGS);
    }
    const uint32_t fixed[] = {RD_FXF_TEXTURED, RD_FXF_ABE, RD_FXF_DST};
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++) {
        IcoDrawCB c = blurCb();
        c.mode[0] &= ~fixed[i];
        CHECK(rd__mblur_local_why(&c, &k) == RD_ML_WHY_FLAGS);
    }
    IcoDrawCB at = blurCb();
    at.mode[2] |= 1u << 8; /* ATE on */
    CHECK(rd__mblur_local_why(&at, &k) == RD_ML_WHY_FLAGS);
    RdPipeKeyInt other = k;
    other.fs = RD_FS_FX_SPRITE;
    CHECK(rd__mblur_local_why(&cb, &other) == RD_ML_WHY_KEY);
    other.fs = RD_FS_FX_FRAME;
    CHECK(rd__mblur_local_why(&cb, &other) == RD_ML_WHY_KEY);

    /* the 10 s line */
    uint64_t why[RD_ML_WHY_COUNT] = {0};
    why[RD_ML_WHY_FLAGS] = 2;
    char line[768];
    (void)rd__mblur_local_line_text(line, sizeof(line), 598, why);
    printf("%s\n", line);
    CHECK(strstr(line, "window: mblur local: 598 motion blurs on the local read by "
                       "fx_local_mblur_ps of 600, 2 kept on fx_local_ps (2 a flag the entry holds "
                       "otherwise") != NULL);

    if (failures) {
        printf("rd_mblur_local_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_mblur_local_test: ok\n");
    return 0;
}
