/* rd_l0_price.c: the rc bench's price of list 0's fragment work (rd_l0_price.h) */
#include <stdio.h>
#include <string.h>

#include "rd_l0_price.h"
#include "rd_vu_lean.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const k_names[RD_L0P_ROWS] = {
    [RD_L0P_CONTROL] = ("list 0's lean passes by the price entries as they are, the price rows' "
                        "control (priced)"),
    [RD_L0P_CONST] = ("list 0's lean passes writing a constant colour, the texel's alpha only "
                      "where tested (priced)"),
    [RD_L0P_TEXEL] = "list 0's lean passes with a constant texel, no texture read (priced)",
    [RD_L0P_TERMS] = ("list 0's lean passes without the side band's test and the integer "
                      "rounding (priced)"),
};

static const char *const k_entry[RD_L0P_E_COUNT] = {"vu_np_price_nd_ps", "vu_np_price_ps",
                                                    "vu_np_price_early_ps"};
static const int k_slot[RD_L0P_E_COUNT] = {RD_FS_L0P_ND, RD_FS_L0P_D, RD_FS_L0P_EARLY};

static struct {
    int force;                       /* the row in force, -1 none */
    uint32_t saidReplay;             /* the replay the row's line was said in (+1) */
    uint64_t turned[RD_L0P_E_COUNT]; /* passes turned, by entry, since the start */
    uint64_t twoPass;                /* two-pass passes left as they are */
    uint64_t unmade;                 /* passes left for want of a module or pipeline */
    bool saidNot;                    /* the rows' refusal said once */
} s_l0p = {.force = -1};

const char *rd__l0p_name(int k)
{
    return k >= 0 && k < RD_L0P_ROWS ? k_names[k] : "";
}

uint32_t rd__l0p_word(int k)
{
    return k >= 0 && k < RD_L0P_ROWS ? (uint32_t)k : 0u;
}

int rd__l0p_kind_of(int fs)
{
    if (fs == RD_FS_VU_LEAN_ND || fs == RD_FS_VU_LEAN_ND_FBA) {
        return RD_L0P_E_ND;
    }
    if (fs >= RD_FS_VU_LEAN_S && fs <= RD_FS_VU_LEAN_B_FBA) {
        return RD_L0P_E_D;
    }
    /* the lean entries' early twins: RD_FS_VU_EARLY + 18 .. + 23 (rd_internal.h) */
    if (fs >= RD_FS_VU_EARLY + 18 && fs <= RD_FS_VU_EARLY + 23) {
        return RD_L0P_E_EARLY;
    }
    return -1;
}

const char *rd__l0p_fs_name(int fs)
{
    for (int e = 0; e < RD_L0P_E_COUNT; e++) {
        if (fs == k_slot[e]) {
            return k_entry[e];
        }
    }
    return NULL;
}

bool rd__l0p_can(void)
{
    const char *why = !g_rd.hasDevice                  ? "no device"
                      : g_rd.noDual                    ? "no dual-source blending"
                      : !rhi_limits()->dualSourceBlend ? "no dual-source blending"
                      : !rd__vl_on()                   ? "the lean entries not on"
                      : !ico_find_shader(k_entry[0]) || !ico_find_shader(k_entry[1]) ||
                              !ico_find_shader(k_entry[2])
                          ? "a price entry not in the build"
                          : NULL;
    if (why && !s_l0p.saidNot) {
        s_l0p.saidNot = true;
        rd__log("l0 price: the rows not offered: %s", why);
    }
    return why == NULL;
}

void rd__l0p_force(int k)
{
    s_l0p.force = k >= 0 && k < RD_L0P_ROWS ? k : -1;
}

int rd__l0p_forced(void)
{
    return s_l0p.force;
}

static void said(void)
{
    if (s_l0p.saidReplay == g_rd.replayCounter + 1u) {
        return;
    }
    s_l0p.saidReplay = g_rd.replayCounter + 1u;
    rd__log("l0 price: %s: lists 0-2's lean passes by vu_np_price_nd_ps, vu_np_price_ps and "
            "vu_np_price_early_ps with the word %u (turned so far: %llu, %llu, %llu; two-pass "
            "passes left %llu, unmade %llu) (the rc bench's row; replay %u; reported once a "
            "frame)",
            k_names[s_l0p.force], rd__l0p_word(s_l0p.force),
            (unsigned long long)s_l0p.turned[RD_L0P_E_ND],
            (unsigned long long)s_l0p.turned[RD_L0P_E_D],
            (unsigned long long)s_l0p.turned[RD_L0P_E_EARLY], (unsigned long long)s_l0p.twoPass,
            (unsigned long long)s_l0p.unmade, g_rd.replayCounter);
}

void rd__l0p_pass(struct RdPipeKeyInt *key, RhiPipeline *pipe, struct IcoDrawCB *cb)
{
    if (s_l0p.force < 0 || !key || !pipe || !cb || !pipe->id) {
        return;
    }
    const int e = rd__l0p_kind_of(key->fs);
    if (e < 0) {
        return;
    }
    if (key->gs.nodual != 0u) {
        s_l0p.twoPass++; /* dual-source builds alone */
        return;
    }
    const int slot = k_slot[e];
    if (!g_rd.fs[slot].id) {
        g_rd.fs[slot] = ico_find_shader(k_entry[e]) ? rd__make_shader(k_entry[e]) : (RhiShader){0};
    }
    if (!g_rd.fs[slot].id) {
        s_l0p.unmade++;
        return;
    }
    RdPipeKeyInt t = *key;
    t.fs = (uint8_t)slot;
    const RhiPipeline tp = rd__get_pipeline(&t);
    if (!tp.id) {
        s_l0p.unmade++;
        return;
    }
    *key = t;
    *pipe = tp;
    cb->aux1[0] = rd__l0p_word(s_l0p.force);
    s_l0p.turned[e]++;
    g_rdPerf.rowReplaced++; /* the bench's count of the passes the row turned */
    said();
}

void rd__l0p_shutdown(void)
{
    for (int e = 0; e < RD_L0P_E_COUNT; e++) {
        if (g_rd.hasDevice && g_rd.fs[k_slot[e]].id) {
            rhi_destroy_shader(g_rd.fs[k_slot[e]]);
        }
        g_rd.fs[k_slot[e]] = (RhiShader){0};
    }
}

int rd__l0p_text(char *out, size_t cap)
{
    return snprintf(out, cap,
                    "l0 price: passes turned %llu nd, %llu d, %llu early; two-pass left %llu, "
                    "unmade %llu (the rc bench's rows alone)",
                    (unsigned long long)s_l0p.turned[RD_L0P_E_ND],
                    (unsigned long long)s_l0p.turned[RD_L0P_E_D],
                    (unsigned long long)s_l0p.turned[RD_L0P_E_EARLY],
                    (unsigned long long)s_l0p.twoPass, (unsigned long long)s_l0p.unmade);
}
