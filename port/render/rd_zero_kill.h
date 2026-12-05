/* rd_zero_kill.h: the premultiplied sheets' fragments whose colour term is 0
 * discarded where the CPU proves the discard changes no byte that is read
 * (port/render/rd_zero_kill.c; docs/port/RENDER_PERF_3.md, "The zero-term
 * discard").
 *
 * Why.  On the Pixel 4 XL the boat's picture (stage 42) draws lists 4-6's
 * fog1 sheets as Cs FIX + Cd over a 64 x 64 texture: on lavapipe at the
 * phone's setting 26.3 M to 30.3 M fragments of the premultiplied entries a
 * picture, of which 10.0 M to 10.9 M have a colour term min((Cs F) >> 7, 255)
 * of 0 in R, G and B ("The boat's sheets, accounted").  Such a fragment adds
 * (or takes away) 0, but it still stores its As in SCENE's alpha.
 *
 * The rule (rd_zk_rule), per pass a premultiplied entry draws: the discard
 * entry is bound only where every condition holds:
 *   - the blend is one the term covers: Cs F + Cd (RD_BLEND_CS_FIX_ADD_CD,
 *     RD_BLEND_CS_AS_ADD_CD: ONE, ONE, ADD) or Cd - Cs F (RD_BLEND_CD_SUB_CS_FIX,
 *     RD_BLEND_CD_SUB_CS_AS: ONE, ONE, REVERSE_SUBTRACT); with the term 0
 *     the blender's result is Cd + 0 or Cd - 0 on the 8-bit target, Cd's own
 *     byte (no rounding: 0 is exact in every format), whatever COLCLAMP;
 *   - no PABE (vu_dual_out_f's unblended arm writes Cs), no DATE (a test of
 *     its own on the destination), no FBA (the entries' FIX forms have none);
 *   - no depth written (the Z write off): a discarded fragment writes no
 *     depth, the entry's would;
 *   - no stencil tested or written;
 *   - dual-source blending (the twin is that build alone);
 *   - no occlusion measurement armed (it counts samples);
 *   - the alpha it would store is unobservable: the pass's colour write mask
 *     leaves alpha out, or SCENE's alpha is written whole again before
 *     anything reads it (the store plan's scan, rd__zk_scan_*, over every
 *     command after the draw by rd_alpha_drop.h's rd_adrop_effect: a blend
 *     that reads Ad, DATE's top bit, SCENE as a texture or a post sprite's
 *     source, the fog's own draws, an unknown action on SCENE, a pass
 *     window and the replay's end (the present) before an overwrite refuse).
 *     The crack fill is not a command of the scan: it reads colour and depth
 *     and moves alpha with the colour (crack_straight.hlsl: the texel's own
 *     or its end's alpha), so a dead alpha stays dead through it.
 * Where it fails the pass keeps today's entry; the reason is counted.
 *
 * The entry.  vu_zk_pmfix_s_ps: vu_early_pmfix_s_ps (vu_np_ps's FIX form,
 * the side band's discard, early fragment tests) built with
 * ICO_VU_ZERO_KILL (vu_common.hlsli vu_dual_out_f: a discard where the
 * premultiplied term p = min(floor(Cs F / 128), 255) is 0 in R, G and B).
 * It takes the passes of vu_np_pmfix_nd_ps (the nd form: exact, so the side
 * band's discard keeps nothing back, as rd_vu_pm.c's nd-to-s fallback),
 * vu_np_pmfix_s_ps and vu_early_pmfix_s_ps.  The early tests are sound
 * there: no depth or stencil is written.  One fragment slot.
 *
 * Proven: on the device at the start (rd__zk_selftest, RD_CHECK_ZERO_KILL:
 * a frame of FIX ramps across each FIX's term 0 to term 1 boundary, the nd
 * and s forms, add and subtract, a reader of the alpha before the overwrite
 * for the refused half, drawn without, with and without the twin, every
 * byte compared; failure keeps today's entry and logs the first texel);
 * on the host by the rule's unit test against a pixel model
 * (rd_zero_kill_test) and on the committed fixtures (rd_zero_kill_ab).
 *
 * Default: on where its self-test passes (RD_ZERO_KILL_DEFAULT), off for a
 * start after a lost one (ICO_LOSS_ROW).  ICO_RD_ZERO_KILL=0|1|held|sabotage
 * (the tests' switch, no config key): 1 on without the self-test, sabotage
 * the rule does not look at the alpha (a pass whose alpha is read takes the
 * twin: the self-test's reader must see it and refuse).  The rc bench's
 * rows: on and off, each counting the passes it turned or kept
 * (RdPerfRecord rowReplaced). */
#ifndef PORT_RENDER_RD_ZERO_KILL_H
#define PORT_RENDER_RD_ZERO_KILL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_ZERO_KILL_DEFAULT
#define RD_ZERO_KILL_DEFAULT 1
#endif

#define RD_ZK_MAX 1024 /* candidates a replay's proof holds (more: unplanned, today's entry) */
#define RD_ZK_ENTRY_NAME "vu_zk_pmfix_s_ps"

/* a pass's verdict (rd_zk_rule): the twin, or why it keeps today's entry */
enum {
    RD_ZK_TAKE = 0,
    RD_ZK_BLEND,         /* not Cs F + Cd or Cd - Cs F */
    RD_ZK_PABE,          /* PABE: the unblended arm writes Cs */
    RD_ZK_DATE,          /* DATE on the draw */
    RD_ZK_FBA,           /* FBA */
    RD_ZK_ZWRITE,        /* the Z write on */
    RD_ZK_STENCIL,       /* a stencil test or write */
    RD_ZK_NODUAL,        /* a two-pass key (no twin of that build) */
    RD_ZK_OCCLUSION,     /* the occlusion measurement armed */
    RD_ZK_ALPHA_AD,      /* the stored alpha read by a blend with Ad */
    RD_ZK_ALPHA_TEX,     /* read as a texture or a post sprite's source */
    RD_ZK_ALPHA_FOG,     /* read by the fog before an overwrite */
    RD_ZK_ALPHA_BIT,     /* its top bit read by DATE */
    RD_ZK_ALPHA_UNKNOWN, /* an action on SCENE the scan does not model */
    RD_ZK_ALPHA_END,     /* the replay ended (the present) before an overwrite */
    RD_ZK_ALPHA_WINDOW,  /* a pass window reads the targets mid-frame */
    RD_ZK_UNPLANNED,     /* the scan did not name the command */
    RD_ZK_UNMADE,        /* its pipeline not made yet (asked for in the background) */
    RD_ZK_UNTESTED,      /* the self-test has not passed */
    RD_ZK_NOTWIN,        /* the rule holds, but its entry has no twin (the As forms, the levels,
                            the a and b forms): counted, never turned */
    RD_ZK_REASONS
};

const char *rd_zk_reason_name(int why);

/* a pass as the rule reads it */
typedef struct RdZkDraw {
    uint8_t blend; /* RdBlend (the key's canonical one is enough: the path) */
    bool pabe, date, fba;
    uint8_t zwrite;    /* RdZWrite */
    uint8_t stencil;   /* RdStencilMode */
    uint8_t nodual;    /* the key's two-pass bits */
    uint8_t colorMask; /* bit 3: alpha written */
    bool occlusion;
    int alphaWhy;  /* the scan's verdict for the command: RD_ADROP_WHY_NONE (dead) or why */
    bool sabotage; /* the tests': the alpha not looked at */
} RdZkDraw;

/* RD_ZK_TAKE or the first reason that applies, in the enum's order */
int rd_zk_rule(const RdZkDraw *d);

/* the proof over a replay's commands, pure (the scan's and the tests'):
 * open a candidate at ord; an event (rd_adrop_effect's RD_ADROP_E_*, why)
 * closes the open ones (an overwrite: proven; a read or the top bit: refused
 * with why); the end refuses what is still open; the verdict is
 * RD_ADROP_WHY_NONE, a why, or RD_ADROP_WHY_UNPLANNED (not opened) */
typedef struct RdZkProof {
    uint32_t n, open0;
    bool full;
    uint32_t ord[RD_ZK_MAX];
    uint8_t why[RD_ZK_MAX];
} RdZkProof;

void rd_zk_proof_reset(RdZkProof *p);
void rd_zk_proof_open(RdZkProof *p, uint32_t ord);
void rd_zk_proof_event(RdZkProof *p, int e, int why);
void rd_zk_proof_end(RdZkProof *p, int why);
int rd_zk_proof_verdict(const RdZkProof *p, uint32_t ord);
/* the alpha verdict's reason in the rule's words (RD_ZK_TAKE for none) */
int rd_zk_alpha_reason(int adropWhy);

/* the shader's discard test against the integers it stands for: the term
   min(floor(Cs F / 128), 255) in float is 0 exactly where (Cs F) >> 7 is 0 */
bool rd_zk_term_zero(uint32_t cs, uint32_t f);

/* ICO_RD_ZERO_KILL's words: -1 unset, 0, 1, 2 sabotage, 3 held (env NULL reads
   the environment) */
int rd_zk_env(const char *env);

/* ------------------------------------------------ the renderer's part */

struct IcoDrawCB; /* shader_consts.h */

void rd__zk_init(void);
void rd__zk_shutdown(void);
/* the store plan's scan (rd_store_plan.c, after rd__zc_scan_cmd) */
void rd__zk_scan_begin(const RdFrame *f);
void rd__zk_scan_cmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                     uint32_t ord, int l);
void rd__zk_scan_end(void);
/* rd_vu_pm.c rd__vpm_pass, after the early twins': a pass of entry e
   (rd_vu_pm.h) on key/pipe under the DrawCB's mode taken to the twin where
   the rule holds and its pipeline is made; ask: only ask for its pipeline */
void rd__zk_pass(RdPipeKeyInt *key, RhiPipeline *pipe, const struct IcoDrawCB *cb, int e,
                 bool vpmSelf);
void rd__zk_ask(const RdPipeKeyInt *key, const struct IcoDrawCB *cb, int e, bool vpmSelf);
bool rd__zk_key_is(uint8_t fs);
const char *rd__zk_fs_name(uint8_t fs);
void rd__zk_fault(const char *what);
bool rd__zk_selftest(void);
bool rd__zk_on(void);
int rd__zk_test_state(void); /* -1 not run, 0 failed, 1 passed (or forced) */
/* the rc bench's rows: 1 on, 0 off (each counting into rowReplaced), -1 back */
void rd__zk_force(int v);
/* f holds a premultiplied FIX pass the rule may take (the rows are offered) */
bool rd__zk_frame_has(const RdFrame *f);
void rd__zk_line(void);
int rd__zk_stats_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
