/* rd_replay_fold.inc: the replay's own arithmetic for the present fold's
 * self-test (rd_present_fold_test.c), included at rd_replay.c's end (that
 * file is at its size cap).  The test draws the reduction's sprites as the
 * replay draws them, so these are the replay's statements, not copies. */
#include "rd_present_fold.h"

/* the exact viewport of target tc and its FrameCB with XYOFFSET (ox, oy),
 * as a list's pass on tc gets them (setViewport, frameGroupOf), in cl */
void rd__replay_fold_frame(RhiCommandList cl, const RdTargetRec *tc, float ox, float oy)
{
    const RhiCommandList prev = s_cl;
    const bool exact = s_vpExact;
    s_cl = cl;
    s_vpExact = true;
    setViewport(tc->tw, tc->th);
    rd__bind_uniform(cl, 0, frameGroupOf(tc, ox, oy, rd__target_z_scale(0u)));
    s_cl = prev;
    s_vpExact = exact;
}

/* a hardware sprite's pair v (uvFixed, no UV offset) as doScreen expands
 * it on a target of scale (sx, sy): its six vertices (convVtx, the corners
 * snapped and the sample shift, spriteUvShift) */
uint32_t rd__replay_fold_sprite(const RdScreenVtx v[2], float sx, float sy, IcoSpriteVertex *o)
{
    const float sxPrev = s_uvShiftX, syPrev = s_uvShiftY;
    const float off[2] = {0.0f, 0.0f};
    uint8_t topo = 0;
    setUvShift(sx, sy);
    const uint32_t n = expand(v, 2u, RD_PRIM_SPRITES, 1, 1.0f, 1.0f, off, o, &topo, 0);
    s_uvShiftX = sxPrev;
    s_uvShiftY = syPrev;
    return n;
}
