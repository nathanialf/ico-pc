/* rd_crack_nofog.c: which pictures without fog take the crack fill
 * (rd_crack_fill.c; docs/port/RENDER_POST.md, "Without fog").
 *
 * The fill closes the hairline gaps between two parts of a room that share
 * no corner.  It reads SCENE's colour and depth after lists 4-6 and nothing
 * of the fog's, but the fog's draw (rd_replay.c doFog) is what arms it: a
 * room without fog, or Options > Effects > Fog off (ico2/seki/src/ZFog.c
 * fog_DrawFog records nothing then), kept its gaps at every scale.
 *
 * So a replay whose lists hold no fog is armed here instead, from its
 * recorded commands: those the plan and the walk both read, whatever a fold
 * leaves out of the walk.  A picture with a fog command keeps the fog's own
 * arming, whatever that decides; so does a bench row that takes the fog out
 * of its copy of the frame (rd__crack_nofog_bench: the row prices the fog
 * with the fill it arms).
 *
 * The gaps come from the VU's 1/16 pixel truncation and lie between two
 * pieces of a room, so only a picture that draws two of them by the VU into
 * SCENE with its depth takes the fill (roomPiece): the films, the menus, the
 * loading screens and a paused picture's lists 11 and 12 have none, and get
 * no pass.  Nor does the ending: its room is one black box of a single part,
 * and its sign and the sign's backing are locked to the camera.
 *
 * Two pieces are two parts by their draws' keys (samePiece), never two
 * meshes: how many meshes or packets a part's faces are drawn as must not
 * change the picture, so it must not change this either.  Nor must what the
 * visibility test and the batch cull leave out (rd_vis.h, rd_batch_cull.h):
 * the pieces are read from the frame as recorded (rd__vis_source), so a part
 * that lies outside the picture counts whether it is drawn or not.
 *
 * Nor does the model viewer's (RdFrame.filtered, the draw filter on): one
 * object over a plain background, no room whose pieces could part, for a pass
 * over the whole screen.  A gap inside a model stays there, as it always did.
 *
 * And only the game's pictures (gamePicture): the port's own frames, the
 * start-up checks', the probes' and the rate card's, draw VU meshes into
 * SCENE too, are read back or timed for what they draw, and have no fog. */
#include "rd_crack_nofog.h"

#include "rd_mesh.h" /* RD_VU_VIEW_LOCKED */
#include "rd_replay.h"
#include "rd_start_checks.h"
#include "rd_vis.h"

static struct {
    uint32_t replay;
    bool wanted;
    bool benchFog; /* rd__crack_nofog_bench */
} s_nf;

void rd__crack_nofog_bench(bool fog)
{
    s_nf.benchFog = fog;
}

/* a piece of a room: a mesh with its light in its colours, placed in the
 * world.  Every room with play of the European disc has many of those (its
 * models' packet kind, modelData's pktKind, is 0); the boy, Yorda, the shadows, the cloth and the
 * lit things of a room are other programs' or grids, and what is locked to the
 * camera (a sign, a backing) is no room */
static bool roomPiece(const RdCmd *c, const RdStateBlock *st)
{
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    return c->type == RDC_MESH && c->b[0] == RD_PROG_PRELIT && c->b[4] != RD_VU_VIEW_LOCKED &&
           st->color == scene && st->depth == scene && st->ds.zwrite == RD_ZWRITE_ON;
}

/* the piece a draw belongs to is its key's object and part (rd.h RD_KEY);
 * the last byte is the place of the draw among the part's own (the game: the
 * packet in the part's chain and its pass, RegistPacket.c), so the same
 * faces are one piece as one mesh or as several.  Draws without a key have
 * no part to tell them apart by and are one piece together */
static bool samePiece(const RdCmd *a, const RdCmd *b)
{
    return a->keyHi == b->keyHi && ((a->keyLo ^ b->keyLo) & ~0xFFu) == 0u;
}

static bool scan(const RdFrame *f, int first)
{
    /* the fog first: it is in list 4, and most rooms have one */
    static const int kOrder[RD_CRACK_LATE_LIST] = {4, 5, 6, 0, 1, 2, 3};
    for (int k = 0; k < RD_CRACK_LATE_LIST; k++) {
        const RdCmdList *list = &f->lists[kOrder[k]];
        for (uint32_t i = 0; kOrder[k] >= first && i < list->count; i++) {
            if (list->cmds[i].type == RDC_POST_STUB && list->cmds[i].b[0] == RD_POST_FOG) {
                return false;
            }
        }
    }
    RdStateBlock st = f->startState;
    const RdCmd *one = NULL; /* the first piece: a gap needs another */
    for (int l = first; l < RD_CRACK_LATE_LIST; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c) || !roomPiece(c, &st)) {
                continue;
            }
            if (one != NULL && !samePiece(c, one)) {
                return true;
            }
            one = one != NULL ? one : c;
        }
    }
    return false;
}

/* f is a picture of the game's, not of one object alone: its number is given
 * where the game records (rd_begin_frame, 1 and up; a dump, a bench row or a
 * live check carries it), so a frame the port builds itself has 0; a check may
 * number its frames or replay a copy of the game's, so none while one runs */
static bool gamePicture(const RdFrame *f)
{
    return f->number != 0u && !f->filtered && rd__check_running() < 0;
}

void rd__crack_nofog_scan(const RdFrame *f, int keep)
{
    f = rd__vis_source(f); /* what the culler leaves out must not decide it */
    RdStateBlock st = f->startState;
    st.color = RD_TARGET_SCENE + 1u;
    s_nf.replay = g_rd.replayCounter;
    s_nf.wanted = gamePicture(f) && !s_nf.benchFog && rd__crack_fill_may(&st) &&
                  scan(f, rd__first_list(keep));
}

bool rd__crack_nofog_wanted(void)
{
    return s_nf.wanted && s_nf.replay == g_rd.replayCounter;
}
