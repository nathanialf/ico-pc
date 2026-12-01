/* rd_alpha_drop.h: the shadow composites' alpha passes not drawn where SCENE's
 * alpha is written again before anything reads it (port/render/rd_alpha_drop.c;
 * docs/port/RENDER_PERF.md, "The composites' alpha passes not drawn").
 *
 * Without dual-source blending each shadow composite (list 3: SHADOW2, 1, 0
 * over SCENE, LERP As, ATST GREATER 0 with AFAIL KEEP, DATE) is two passes
 * (rd_replay.c expandPasses, rd__expand_no_dual): the colour pass (mask RGB)
 * and the alpha pass (mask A), each over the composite's box, which is the
 * whole picture in the reporter's first room (2.11 Mpx of pass 6's work at
 * 1x is these six draws).  The alpha pass stores As in SCENE's alpha.  When a
 * later command of the same replay writes SCENE's alpha at every texel
 * whatever it held (the aura's paste of list 8 in every room, the alpha
 * alone or whole; cleanUpFB's first sprite of list 7) and nothing between
 * reads it, the stored alpha is never read: the alpha pass is not drawn.
 *
 * The proof, per replay, in the store plan's scan (rd_store_plan.c, after
 * the shadow box's, whose roles name the composites) over every command
 * after each composite, the state as the walk will have it:
 *   a reader of all of SCENE's alpha refuses (counted by reason): a draw or
 *     post sprite on SCENE whose blend reads Ad (RD_BLEND_*_AD), SCENE as
 *     any command's texture or a post sprite's source (the feedback read,
 *     the reduction, the glow's mask), the fog (its own draw paths, its crack
 *     fill: not modelled here), a shadow resolve into SCENE, an action of a
 *     type the scan does not know, a replay whose targets are read mid-frame
 *     (a pass window), the replay's end before an overwrite;
 *   a reader of the alpha's top bit alone (DATE, on a draw, a post sprite, a
 *     DATE snapshot or set-up) is harmless where the composite itself has
 *     DATE with DATM 0, no FBA and As at most 127 (rd_shadow_box.c's bound):
 *     its fragments are drawn only where the bit is 0 and its As leaves it 0,
 *     so the bit is the same whether or not the alpha pass is drawn; else it
 *     refuses;
 *   the overwrite: a post sprite on SCENE (not the fog) with the colour
 *     mask's A, FBMSK's alpha bits 0, no DATE, no alpha test that can keep
 *     the destination (off, ALWAYS or AFAIL FB_ONLY), no Z test that can
 *     fail (no depth or ALWAYS), the scissor whole and its rect over every
 *     GS pixel of the frame (either half-line origin): the GS writes As
 *     there, which no exact path of the port changes.
 *
 * Where: every device without dual-source blending (with it a composite is
 * one draw writing both, nothing to drop), every backend, every scale.  The
 * one-pass blend (rd_onepass_comp.c) runs first: a composite it takes has no
 * alpha pass left (counted "already in one pass").  Off for a start after a
 * lost one (the loss ladder, ICO_LOSS_ROW).  No start-up self-test: the
 * change removes a draw and adds no GPU work, and what it relies on is the
 * CPU's proof over the replay's commands, the same on every device; a
 * device self-test cannot see that proof (the host A/B holds it).
 *
 * ICO_RD_ALPHA_DROP=0|1|sabotage (the tests' switch, no config key): 0 every
 * alpha pass drawn; =sabotage: every composite's alpha pass not drawn where
 * the proof refused it (one that IS read: a target must differ). */
#ifndef PORT_RENDER_RD_ALPHA_DROP_H
#define PORT_RENDER_RD_ALPHA_DROP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_ALPHA_DROP_DEFAULT
#define RD_ALPHA_DROP_DEFAULT 1
#endif

/* the composites a replay's proof holds */
#define RD_ADROP_MAX 16

/* a command's effect on SCENE's alpha (rd_adrop_effect) */
enum {
    RD_ADROP_E_NONE = 0, /* neither reads nor writes it whole */
    RD_ADROP_E_MSB,      /* reads its top bit alone (DATE) */
    RD_ADROP_E_READ,     /* reads it (why: RD_ADROP_WHY_*) */
    RD_ADROP_E_OVERWRITE /* writes every texel's alpha whatever it held */
};

/* why an alpha pass was drawn after all */
enum {
    RD_ADROP_WHY_NONE = 0,  /* not drawn: the proof held */
    RD_ADROP_WHY_OFF,       /* ICO_RD_ALPHA_DROP=0, the default 0, the bench's or the loss ladder */
    RD_ADROP_WHY_AD,        /* a blend that reads the destination's alpha */
    RD_ADROP_WHY_TEX,       /* SCENE read as a texture or a post sprite's source */
    RD_ADROP_WHY_FOG,       /* the fog before an overwrite */
    RD_ADROP_WHY_BIT,       /* DATE read the top bit the composite could change */
    RD_ADROP_WHY_UNKNOWN,   /* an action the scan does not model on SCENE */
    RD_ADROP_WHY_END,       /* the replay ended before an overwrite */
    RD_ADROP_WHY_WINDOW,    /* a pass window reads the targets mid-frame */
    RD_ADROP_WHY_UNPLANNED, /* the scan did not name this composite (a full table, no scan) */
    RD_ADROP_WHY_COUNT
};

const char *rd__adrop_why_text(int why);
/* the run's counts (rd_nodual_count.c): composites' pairs seen, their alpha
   passes not drawn, the drawn ones by why (RD_ADROP_WHY_COUNT entries) */
void rd__adrop_run_counts(uint64_t *pairs, uint64_t *dropped, uint64_t *why);

/* ICO_RD_ALPHA_DROP: -1 unset, 0, 1, 2 sabotage; env NULL reads it */
int rd__adrop_env(const char *env);

/* The effect on target T's alpha of action c under st, pure (st: the state
 * at c; p: c's post record or NULL; texTarget: the target st.tex views, 0
 * for an image or none; texDepth: that view is the depth); *why the reason
 * of RD_ADROP_E_READ */
int rd_adrop_effect(const RdCmd *c, const RdStateBlock *st, const RdPostRec *p, uint32_t T,
                    uint32_t texTarget, bool texDepth, int *why);

/* A composite's own form for the top-bit rule, pure: DATE with DATM 0, no
 * FBA, ATE with AFAIL KEEP */
bool rd_adrop_bit_safe(const RdStateBlock *st);

/* the proof's state machine, pure (the scan's and the tests'):
 *   rd_adrop_proof_reset   no composite open
 *   rd_adrop_proof_open    a composite at ord on T (bitSafe its form)
 *   rd_adrop_proof_event   an effect on T's alpha after it (e, why)
 *   rd_adrop_proof_end     the replay's end: the open ones refused
 *   rd_adrop_proof_verdict ord's: RD_ADROP_WHY_NONE (droppable) or a why;
 *                          RD_ADROP_WHY_UNPLANNED when ord was not opened;
 *                          *msb (may be NULL) whether the top-bit rule was
 *                          relied on (rd__adrop_take then needs As <= 127) */
typedef struct RdAdropProof {
    uint32_t n, target;

    struct {
        uint32_t ord;
        bool bitSafe, open, msb; /* msb: a top-bit reader came while it was open */
        uint8_t why;
    } c[RD_ADROP_MAX];
} RdAdropProof;

void rd_adrop_proof_reset(RdAdropProof *p);
void rd_adrop_proof_open(RdAdropProof *p, uint32_t ord, uint32_t target, bool bitSafe);
void rd_adrop_proof_event(RdAdropProof *p, int e, int why);
void rd_adrop_proof_end(RdAdropProof *p, int why);
int rd_adrop_proof_verdict(const RdAdropProof *p, uint32_t ord, bool *msb);

/* the scan (rd_store_plan.c, after rd__shadow_box_scan_cmd) */
void rd__adrop_scan_begin(const RdFrame *f);
void rd__adrop_scan_cmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                        uint32_t ord);
void rd__adrop_scan_end(void);

/* rd_replay.c doScreen's run branch, after rd__opc_take: a composite's pair
 * whose proof held drawn as its colour pass alone (*ne 2 to 1), counted */
void rd__adrop_take(RdDrawPass *ex, int *ne);

/* the bench's switch: 0 off, 1 on, -1 the environment's and the default */
void rd__adrop_force(int v);
bool rd__adrop_on(void);
/* rd_lamps.c rd__lamps_init: the run's state and its line */
void rd__adrop_init(void);
/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__adrop_line(void);
/* --stats: "alpha drop on|off: D of P composites' alpha passes not drawn
 * (O already in one pass; drawn: why n, ...)", the last replay's, then the
 * run's */
int rd__adrop_stats_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
