/* rd_glow_source.c: with the glow switched off (Options > Effects > Glow),
 * what a room marks as a light source keeps its own light
 * (docs/port/RENDER_POST.md, "The light sources with the glow off").
 *
 * The disc marks a surface as a light source by its texture (the TIM2 user
 * header's SHINE 1, ico2/seki/include/Texture.h Tim2Ext.shine):
 * RegistPacket.c regGetShinePri sends its mesh to list 7, where the glow
 * (staticBlur.c makeFullScreenFlareBefore) has bound WORK2.  Such a mesh is
 * never drawn into the picture: only its light is, WORK2 blurred and added.
 * Without the glow nothing binds a buffer, so the mesh itself, a dark flat
 * sheet, was drawn over the picture (issue 243's grey sky).
 *
 * So with the glow off staticBlur.c opens a buffer of the frame's size for
 * list 7 (AURA_WORK with SCENE's depth: the aura clears it again in list 8;
 * WORK2 may be smaller than SCENE, rd_lamps.h) and adds it to the picture
 * once, texel for texel, with the weight the glow's chain gives a flat
 * source.  This file keeps the record's side: the opening commands' place in
 * the list, and whether a draw reached the buffer.  In a frame where none
 * did the opening commands are made RDC_NOP: the frame is the one without
 * them, no pass and no state more. */
#include "rd_internal.h"

static struct {
    bool open;
    uint32_t frame; /* the frame being recorded */
    int list;
    uint32_t from, to; /* the opening commands, [from, to) in the list */
} s_gs;

static RdCmdList *openList(void)
{
    RdFrame *f = g_rd.recIndex >= 0 ? &g_rd.frames[g_rd.recIndex] : NULL;
    return f && s_gs.open && f->number == s_gs.frame && s_gs.to <= f->lists[s_gs.list].count
               ? &f->lists[s_gs.list]
               : NULL;
}

void rd_glow_source_begin(void)
{
    const RdFrame *f = g_rd.recIndex >= 0 ? &g_rd.frames[g_rd.recIndex] : NULL;

    s_gs.open = false;
    if (f) {
        s_gs.frame = f->number;
        s_gs.list = rd_current_list();
        s_gs.from = s_gs.to = f->lists[s_gs.list].count;
        s_gs.open = true;
    }
}

void rd_glow_source_ready(void)
{
    if (openList()) {
        s_gs.to = openList()->count;
    }
}

bool rd_glow_source_end(void)
{
    RdCmdList *cl = openList();
    const uint32_t buffer = rd_target(RD_TARGET_AURA_WORK).id;
    RdStateBlock st;
    bool lit = false;

    s_gs.open = false;
    if (!cl) {
        return false;
    }
    memset(&st, 0, sizeof(st));
    for (uint32_t i = s_gs.from; i < cl->count && !lit; i++) {
        const RdCmd *c = &cl->cmds[i];
        /* the opening's own clear is no light */
        lit = !rd__apply_state(&st, c) && c->type != RDC_NOP && c->type != RDC_CLEAR &&
              st.color == buffer;
    }
    if (!lit) {
        for (uint32_t i = s_gs.from; i < s_gs.to; i++) {
            memset(&cl->cmds[i], 0, sizeof(cl->cmds[i]));
            cl->cmds[i].type = RDC_NOP;
        }
        return false;
    }
    static bool said;
    if (!said) {
        said = true;
        rd__log("glow off: this room marks surfaces as light sources: their own light is added "
                "to the picture without the glow around them (frame %u; reported once)",
                (unsigned)s_gs.frame);
    }
    return true;
}
