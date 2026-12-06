/* rd_reduce_rows.c: the rc bench's reduction rows (rd_reduce_rows.h says
 * what each row draws and why). */
#include "rd_reduce_rows.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "rd_present_scene.h"   /* rd__reduce_nearest_window: the reduction's window */
#include "rd_reduce_float.h"    /* rd__reduce_float_fs_name */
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
    int8_t c;  /* its rd__sstr_case */
    bool near; /* read by nearest at its DrawCB (rd_present_scene.c's window) */
    uint32_t replay;
    RdPipeKeyInt key;
    bool said[RD_RDR_ROWS];      /* each row's line why it kept today's entry, once */
    bool saidTaken[RD_RDR_ROWS]; /* and its line that it took the draw, once */
    bool scissorDue;             /* RD_RDR_SCISSOR took the bind: the scissor at its end */
    uint32_t taken[RD_RDR_ROWS];
    /* the reduction's sprite under way (rd_present_scene.c's window opened
       for it, its nearest read on or off), and the DrawCBs filled in it */
    bool win;
    uint32_t winCbs;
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
    s_rr.scissorDue = false;
}

int rd__reduce_rows_forced(void)
{
    return s_rr.force;
}

static const char *const k_today[RD_RDR_T_COUNT] = {
    [RD_RDR_T_OWN] = "sprite_ps (the key's own module)",
    [RD_RDR_T_COMP] = "sprite_comp_ps",
    [RD_RDR_T_REDUCE] = "sprite_reduce_ps (the reduction's own entry)",
    [RD_RDR_T_SOFT] = "the softening's composite entry",
    [RD_RDR_T_FLAT] = "sprite_flat_ps",
    [RD_RDR_T_A1X] = "sprite_a1x_ps",
    [RD_RDR_T_MENU] = "a menu lean entry",
    [RD_RDR_T_STRAIGHT] = "a straight-line entry",
};

/* the row's line that it took the draw (module; the entry today's bind
   was, the read at the DrawCB), once a row */
static void sayTaken(int k, int today)
{
    if (s_rr.saidTaken[k]) {
        return;
    }
    s_rr.saidTaken[k] = true;
    rd__log("reduction rows: %s: the reduction's draw by %s in place of %s (case %d, read by "
            "%s; replay %u; reported once a row)",
            k_rows[k].name, k_rows[k].mod,
            k_today[today >= 0 && today < RD_RDR_T_COUNT ? today : 0], (int)s_rr.c,
            s_rr.near ? "nearest" : "linear", g_rd.replayCounter);
}

/* the row's line why the reduction's draw kept today's entry, once a row
   (the first reason; every return that leaves a forced row without the
   draw says one) */
static void sayKept(int k, const char *fmt, ...)
{
    if (k < 0 || k >= RD_RDR_ROWS || s_rr.said[k]) {
        return;
    }
    s_rr.said[k] = true;
    char why[256];
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(why, sizeof(why), fmt, ap);
    va_end(ap);
    rd__log("reduction rows: %s: the reduction's draw kept today's entry: %s (replay %u; "
            "reported once a row)",
            k_rows[k].name, why, g_rd.replayCounter);
}

void rd__reduce_rows_window(void)
{
    if (s_rr.force >= 0 && s_rr.live) {
        /* the last reduction's draw noted and never bound with its key */
        sayKept(s_rr.force,
                "its draw noted at its DrawCB (replay %u) was never bound with its key "
                "(rd_pipeline.c rd__set_pipeline)",
                s_rr.replay);
    }
    s_rr.live = false;
    s_rr.win = true;
    s_rr.winCbs = 0;
}

void rd__reduce_rows_window_end(void)
{
    if (s_rr.win && s_rr.force >= 0 && s_rr.winCbs == 0) {
        sayKept(s_rr.force, "no screen draw filled its DrawCB inside the reduction's sprite "
                            "(rd_replay.c doBlurSpriteDraw drew it another way)");
    }
    s_rr.win = false;
}

void rd__reduce_rows_elsewhere(const char *how)
{
    if (s_rr.force >= 0) {
        sayKept(s_rr.force, "%s", how ? how : "drawn another way");
    }
}

void rd__reduce_rows_cb(const RdPipeKeyInt *key, IcoDrawCB *cb)
{
    if (s_rr.force < 0 || !s_rr.win || !key || !cb) {
        return; /* no row in force, or not the reduction's sprite */
    }
    s_rr.winCbs++;
    const int row = s_rr.force;
    if (key->fs != RD_FS_SPRITE) {
        sayKept(row, "its key's fragment slot %u, not sprite_ps's", (unsigned)key->fs);
        return;
    }
    if (key->gs.nodual != 0u) {
        sayKept(row, "a key without dual-source blending (nodual %u)", (unsigned)key->gs.nodual);
        return;
    }
    int32_t dx = 0, dy = 0;
    const bool near = rd__reduce_nearest_window(&dx, &dy);
    if ((row == RD_RDR_LOAD || row == RD_RDR_FLOAT) && !near) {
        sayKept(row, "the reduction read by linear (not one SCENE texel a pixel at a whole "
                     "offset): the row's Load needs the nearest window");
        return;
    }
    const int c = rd__sstr_case(key->gs.nodual, cb);
    if (c != RD_SSTR_TEX && c != RD_SSTR_TEX_FADES) {
        sayKept(row, "its DrawCB neither the TEX nor the TEX_FADES case (case %d, mode 0x%x)", c,
                (unsigned)cb->mode[0]);
        return;
    }
    s_rr.live = true;
    s_rr.c = (int8_t)c;
    s_rr.near = near;
    s_rr.replay = g_rd.replayCounter;
    s_rr.key = *key;
    if (row == RD_RDR_LOAD || row == RD_RDR_FLOAT) {
        /* reduce_rows.hlsl's offset; no sprite entry reads param */
        cb->param[0] = (float)dx;
        cb->param[1] = (float)dy;
    }
}

/* the entry the bind is (rd_reduce_rows.h at[]) */
static int todayOf(RhiPipeline p, const RhiPipeline at[7])
{
    if (p.id != at[6].id) {
        return RD_RDR_T_STRAIGHT;
    }
    for (int i = 1; i < 6; i++) {
        if (at[i].id != at[0].id) {
            return i; /* RD_RDR_T_COMP .. RD_RDR_T_A1X, in rd__set_pipeline's order */
        }
    }
    return at[6].id != at[0].id ? RD_RDR_T_MENU : RD_RDR_T_OWN;
}

RhiPipeline rd__reduce_rows_turn(RhiPipeline p, const RdPipeKeyInt *k, const RhiPipeline at[7])
{
    if (s_rr.force < 0 || !s_rr.live || !k || memcmp(k, &s_rr.key, sizeof(*k)) != 0) {
        return p; /* not the noted reduction's bind */
    }
    s_rr.live = false;
    const int row = s_rr.force;
    const int today = at ? todayOf(p, at) : RD_RDR_T_OWN;
    if (s_rr.replay != g_rd.replayCounter) {
        sayKept(row, "its draw noted in replay %u, bound in replay %u", s_rr.replay,
                g_rd.replayCounter);
        return p;
    }
    if (!p.id) {
        sayKept(row, "today's pipeline not made");
        return p;
    }
    const RrRow *r = &k_rows[row];
    RdPipeKeyInt u = *k;
    if (r->fs == -2) {
        /* today's entry, its draw under a one-pixel scissor */
        s_rr.taken[row]++;
        g_rdPerf.rowReplaced++;
        s_rr.scissorDue = true;
        sayTaken(row, today);
        return p;
    }
    if (r->fs < 0) {
        if (s_rr.c != RD_SSTR_TEX_FADES) {
            sayKept(row, "a draw without the fades fold (today's entry is the row's)");
            return p;
        }
        if (!g_rd.fs[RD_FS_SSTR_TEX].id) {
            sayKept(row, "sprite_straight_tex_ps not made");
            return p;
        }
        u.fs = (uint8_t)RD_FS_SSTR_TEX;
    } else {
        RhiShader *slot = &g_rd.fs[r->fs];
        if (!slot->id && ico_find_shader(r->mod)) {
            *slot = rd__make_shader(r->mod); /* at the row's first draw */
        }
        if (!slot->id) {
            sayKept(row, "its module not made");
            return p;
        }
        u.fs = (uint8_t)r->fs;
        if (row == RD_RDR_COPY) {
            /* the present's state: no blend, every channel written */
            u.gs.blend = (uint8_t)RD_BLEND_COUNT;
            u.gs.colorMask = 0xFu;
        }
    }
    const RhiPipeline rp = rd__get_pipeline(&u);
    if (!rp.id) {
        sayKept(row, "its pipeline not made");
        return p;
    }
    s_rr.taken[row]++;
    g_rdPerf.rowReplaced++; /* the bench's count of the draws the row replaced */
    sayTaken(row, today);
    return rp;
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
    if (rd__reduce_float_fs_name(fs)) {
        return rd__reduce_float_fs_name(fs); /* rd_reduce_float.c's, named here for the pipelines */
    }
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
