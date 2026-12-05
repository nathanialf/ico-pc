/* rd_reduce_rows.c: the rc bench's reduction rows (rd_reduce_rows.h says
 * what each row draws and why). */
#include "rd_reduce_rows.h"

#include <string.h>

#include "rd_present_scene.h"   /* rd__reduce_nearest_window: the reduction's window */
#include "rd_sprite_straight.h" /* rd__sstr_case, the TEX and TEX_FADES cases */
#include "shader_consts.h"
#include "shaders_gen.h" /* ico_find_shader */

typedef struct RrRow {
    const char *name;
    bool exact;
    int fs;          /* the body's slot, -1 today's TEX entry (RD_RDR_NO_LOOP), -2 today's
                        entry under a one-pixel scissor (RD_RDR_SCISSOR) */
    const char *mod; /* its module */
} RrRow;

static const RrRow k_rows[RD_RDR_ROWS] = {
    [RD_RDR_COPY] = {("the reduction by the present's plain copy: one sample at the interpolated "
                      "uv, no tint, no fold, no blend (priced: the picture changes)"),
                     false, RD_FS_RDR_COPY, "reduce_row_copy_ps"},
    [RD_RDR_COPY_STATE] = {("the reduction by the plain copy in the reduction's pipeline state: "
                            "its blend, dual source and write mask (priced: the picture changes)"),
                           false, RD_FS_RDR_COPY_DUAL, "reduce_row_copy_dual_ps"},
    [RD_RDR_LOAD] = {("the reduction by the plain copy in its state, the texel by Load at the "
                      "pixel plus the offset (priced: the picture changes)"),
                     false, RD_FS_RDR_LOAD, "reduce_row_load_ps"},
    [RD_RDR_FLOAT] = {("the reduction's tint and fold in float, the texel by Load at the pixel "
                       "plus the offset (reduce_row_float_ps: the candidate, exact)"),
                      true, RD_FS_RDR_FLOAT, "reduce_row_float_ps"},
    [RD_RDR_NO_LOOP] = {("the reduction with the fades fold by sprite_straight_tex_ps: the "
                         "fold's steps left out, the tint alone in uint (priced: the picture "
                         "changes)"),
                        false, -1, "sprite_straight_tex_ps"},
    [RD_RDR_SCISSOR] = {("the reduction's draw under a one-pixel scissor: its pass, SCENE bound "
                         "and made readable as today (priced: the picture changes)"),
                        false, -2, "today's entry"},
    [RD_RDR_CONST_UV] = {("the reduction by the plain copy in its state, every pixel sampling "
                          "one constant SCENE texel (priced: the picture changes)"),
                         false, RD_FS_RDR_CONST_UV, "reduce_row_const_uv_ps"},
    [RD_RDR_CONST] = {("the reduction by a constant colour in its state, no texture read: the "
                       "fill and DISPLAY's store alone (priced: the picture changes)"),
                      false, RD_FS_RDR_CONST, "reduce_row_const_ps"},
};

#define RR_MODS 6
static const int k_fs[RR_MODS] = {RD_FS_RDR_COPY,  RD_FS_RDR_COPY_DUAL, RD_FS_RDR_LOAD,
                                  RD_FS_RDR_FLOAT, RD_FS_RDR_CONST_UV,  RD_FS_RDR_CONST};
static const char *const k_mod[RR_MODS] = {"reduce_row_copy_ps",     "reduce_row_copy_dual_ps",
                                           "reduce_row_load_ps",     "reduce_row_float_ps",
                                           "reduce_row_const_uv_ps", "reduce_row_const_ps"};

static struct {
    int force; /* the row in force, -1 none */
    /* the reduction's draw noted at its DrawCB, waiting for its bind */
    bool live;
    uint32_t replay;
    RdPipeKeyInt key;
    bool said[RD_RDR_ROWS]; /* each row's line once */
    bool scissorDue;        /* RD_RDR_SCISSOR took the bind: the scissor at its end */
    uint32_t taken[RD_RDR_ROWS];
} s_rr = {.force = -1};

const char *rd__reduce_rows_name(int k)
{
    return k >= 0 && k < RD_RDR_ROWS ? k_rows[k].name : "";
}

bool rd__reduce_rows_exact(int k)
{
    return k >= 0 && k < RD_RDR_ROWS && k_rows[k].exact;
}

bool rd__reduce_rows_offer(void)
{
    return g_rd.hasDevice && !g_rd.noDual && rd__sstr_test_state(RD_SSTR_T_SPRITE, NULL) == 1;
}

void rd__reduce_rows_force(int k)
{
    s_rr.force = k >= 0 && k < RD_RDR_ROWS ? k : -1;
    s_rr.live = false;
}

int rd__reduce_rows_forced(void)
{
    return s_rr.force;
}

/* the row's line, once a row: taken (module) or kept (why) */
static void say(int k, const char *why)
{
    if (s_rr.said[k]) {
        return;
    }
    s_rr.said[k] = true;
    if (why) {
        rd__log("reduction rows: %s: the reduction's draw kept today's entry: %s (replay %u; "
                "reported once a row)",
                k_rows[k].name, why, g_rd.replayCounter);
    } else {
        rd__log("reduction rows: %s: the reduction's draw by %s (replay %u; reported once a row)",
                k_rows[k].name, k_rows[k].mod, g_rd.replayCounter);
    }
}

void rd__reduce_rows_cb(const RdPipeKeyInt *key, IcoDrawCB *cb)
{
    int32_t dx = 0, dy = 0;
    if (s_rr.force < 0 || !key || !cb || key->fs != RD_FS_SPRITE ||
        !rd__reduce_nearest_window(&dx, &dy)) {
        return;
    }
    if (key->gs.nodual != 0u) {
        say(s_rr.force, "a key without dual-source blending");
        return;
    }
    const int c = rd__sstr_case(key->gs.nodual, cb);
    if (c != RD_SSTR_TEX && c != RD_SSTR_TEX_FADES) {
        say(s_rr.force, "its DrawCB neither the TEX nor the TEX_FADES case");
        return;
    }
    s_rr.live = true;
    s_rr.replay = g_rd.replayCounter;
    s_rr.key = *key;
    if (s_rr.force == RD_RDR_LOAD || s_rr.force == RD_RDR_FLOAT) {
        /* reduce_rows.hlsl's offset; no sprite entry reads param */
        cb->param[0] = (float)dx;
        cb->param[1] = (float)dy;
    }
}

RhiPipeline rd__reduce_rows_turn(RhiPipeline tp, const RdPipeKeyInt *k, const RdPipeKeyInt *t,
                                 int c)
{
    if (s_rr.force < 0 || !s_rr.live || s_rr.replay != g_rd.replayCounter || !k || !t ||
        memcmp(k, &s_rr.key, sizeof(*k)) != 0 || (c != RD_SSTR_TEX && c != RD_SSTR_TEX_FADES)) {
        return tp;
    }
    s_rr.live = false;
    const int row = s_rr.force;
    const RrRow *r = &k_rows[row];
    RdPipeKeyInt u = *t;
    if (r->fs == -2) {
        /* today's entry, its draw under a one-pixel scissor */
        s_rr.taken[row]++;
        g_rdPerf.rowReplaced++;
        s_rr.scissorDue = true;
        say(row, NULL);
        return tp;
    }
    if (r->fs < 0) {
        if (c != RD_SSTR_TEX_FADES) {
            say(row, "a draw without the fades fold (today's entry is the row's)");
            return tp;
        }
        if (!g_rd.fs[RD_FS_SSTR_TEX].id) {
            say(row, "sprite_straight_tex_ps not made");
            return tp;
        }
        u.fs = (uint8_t)RD_FS_SSTR_TEX;
    } else {
        RhiShader *slot = &g_rd.fs[r->fs];
        if (!slot->id && ico_find_shader(r->mod)) {
            *slot = rd__make_shader(r->mod); /* at the row's first draw */
        }
        if (!slot->id) {
            say(row, "its module not made");
            return tp;
        }
        u.fs = (uint8_t)r->fs;
        if (row == RD_RDR_COPY) {
            /* the present's state: no blend, every channel written */
            u.gs.blend = (uint8_t)RD_BLEND_COUNT;
            u.gs.colorMask = 0xFu;
        }
    }
    const RhiPipeline p = rd__get_pipeline(&u);
    if (!p.id) {
        say(row, "its pipeline not made");
        return tp;
    }
    s_rr.taken[row]++;
    g_rdPerf.rowReplaced++; /* the bench's count of the draws the row replaced */
    say(row, NULL);
    return p;
}

void rd__reduce_rows_bound(RhiCommandList cl)
{
    if (!s_rr.scissorDue) {
        return;
    }
    s_rr.scissorDue = false;
    const RhiRect one = {0, 0, 1, 1};
    rhi_cmd_set_scissor(cl, &one);
}

const char *rd__reduce_rows_fs_name(int fs)
{
    for (int i = 0; i < RR_MODS; i++) {
        if (fs == k_fs[i]) {
            return k_mod[i];
        }
    }
    return NULL;
}

void rd__reduce_rows_shutdown(void)
{
    for (int i = 0; i < RR_MODS; i++) {
        if (g_rd.fs[k_fs[i]].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[k_fs[i]]);
        }
        g_rd.fs[k_fs[i]] = (RhiShader){0};
    }
}
