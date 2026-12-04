/* rd_comp_spec.h: the shadow composites and levels drawn by their own entry,
 * sprite_comp_ps (port/render/rd_comp_spec.c; docs/port/RENDER_POST.md, "The
 * shadow composites by their own entry").
 *
 * The shadow chain's screen sprites (shadow.c through the replay's doScreen:
 * the three levels SHADOW0, 1 and 2, each a sprite over its whole level, and
 * the three composites into SCENE, each a sprite over the frame under ATST
 * GREATER 0 and the LERP (Cs - Cd) As + Cd) are drawn by sprite_ps, the
 * screen prims' general entry (9942 SPIR-V words, three loops: the above-1x
 * kernels, the fades fold, the GS levels, DATE by the snapshot), of which
 * they take one path: the vertex colour, the sampler's texel, MODULATE with
 * TCC, the alpha test, the two outputs.  sprite_comp_ps (sprite.hlsl, built
 * with ICO_SPRITE_COMP=1: 1014 words, no loop, no DATE code; its DATE form
 * sprite_comp_date_ps 1198 words, a module of its own) is that path alone, the same
 * statements in the same order.
 *
 * Exact: a draw goes through sprite_comp_ps only when its key is of the
 * composite's or the level's form (rd_comp_spec_key_form) of the plain
 * build (no destination read, single-sampled), and its DrawCB holds, of the
 * flags sprite_ps reads, exactly RD_COMP_SPEC_FIXED, with or without
 * RD_COMP_SPEC_DATE (rd_comp_spec_flags_why), and an RGBA32 texel.  DATE
 * by the snapshot (DF_DATE in the DrawCB: a device without the local read,
 * the Adreno and Mali classes, where DATE is not the stencil bit's test) is
 * sprite_ps's first statement, the snapshot's load at the pixel and the
 * discard, and sprite_comp_ps's first statement under the same run-time
 * flag (DF_DATM read inside gs_date_discard as there): the shadow
 * composites there take the entry as the levels do.
 *
 * Without dual-source blending (g_rd.noDual) a composite is two passes
 * (rd_pipeline.c rd__expand_no_dual: the colour pass under mask RGB with
 * DF_NODUAL_FACTOR, the alpha pass under mask A, blending off, with
 * DF_NODUAL_ALPHA_PASS) drawn by sprite_ps_nodual, and a level one pass by
 * it.  There the twin is sprite_comp_ps_nodual (ICO_NO_DUAL: c0 alone,
 * gs_dual_out given the DrawCB's two pass bits as sprite_ps_nodual's is):
 * each pass's key of the forms (the colour pass's, the alpha pass's, the
 * level's, each with gs.nodual exactly 1: the discard-free and the fast
 * builds' bits select other modules, rd_pipeline.c pipelineDesc, and keep
 * their builds; and the one-pass blend's colour pass of a composite, 1 with
 * RD_NODUAL_ONEPASS under mask RGBA, the same module with the alpha's
 * factor the blend constant, rd_pipeline.c blendState, rd_onepass_comp.c)
 * takes it alone, each pass's pipeline the general one's with the fragment entry
 * changed.  Only on a class whose device-table row sets
 * RdProfile.compTwoPass (ICO_RD_COMP_SPEC=1 on any class, the tests'),
 * behind the same self-test drawn through the two-pass blend against
 * sprite_ps_nodual; the module is made on such a class alone.  The pipeline is the
 * general key's with the fragment entry alone changed, so every fixed-function
 * state (the blend, the depth and stencil tests, the mask) is the same; and
 * a start-up self-test draws the shadow chain's sprite forms both ways on
 * SCENE and compares every byte (rd__comp_spec_selftest), because the
 * driver compiles a second module and nothing promises it rounds the same
 * expressions the same way.
 *
 * Where: rd_pixel_plan.c rd__fill_draw_cb_extra (the DrawCB final, the key
 * the run draws with) notes a draw the gate takes (rd__comp_spec_note);
 * rd_pipeline.c rd__set_pipeline binds the twin's pipeline in its place when
 * the screen run that command opened is drawn (rd__comp_spec_turn: the
 * owner g_rdDrawOwner, the same key, the general pipeline).  The start-up set
 * holds every enumerated key of the two forms' twins (rd__comp_spec_keys).
 * rd_replay.c is not touched.  Vulkan alone (the module is made there; the
 * other backends keep sprite_ps, said once).
 *
 * The ways back on the two-pass blend's class (each logged, none written to
 * the settings): the start-up self-test (a byte differs: sprite_ps_nodual
 * for the run); the loss ladder (ICO_LOSS_ROW, port/rhi/rhi_tile_rule.h: a
 * start after a lost one draws every composite by sprite_ps, the module
 * not made, on every device); the install's mark (port/platform/comp_mark.h:
 * "trying" synced before the module is made, "counting" when the self-test
 * passed, "on" after RD_COMP_SPEC_PROBATION pictures with a pass by it,
 * "failed"; a record for the next start's log, never a gate).
 *
 * Switches (the tests only, no config key): ICO_RD_COMP_SPEC=0|1|sabotage;
 * the sabotage draws the self-test's second arm with one band's vertex alpha
 * one lower, so it must fail.  RD_COMP_SPEC_DEFAULT 1 (on wherever the module
 * and the self-test allow); -DRD_COMP_SPEC_DEFAULT=0 takes it out of a build. */
#ifndef PORT_RENDER_RD_COMP_SPEC_H
#define PORT_RENDER_RD_COMP_SPEC_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

/* shader_consts.h's DrawCB (port/shaders: not on every includer's path) */
struct IcoDrawCB;

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_COMP_SPEC_DEFAULT
#define RD_COMP_SPEC_DEFAULT 1
#endif

/* the module's name in the shader table (port/shaders/CMakeLists.txt) */
#define RD_COMP_SPEC_NAME "sprite_comp_ps"
/* its two-pass twin's (made in its place without dual-source blending) */
#define RD_COMP_SPEC_NAME_NODUAL "sprite_comp_ps_nodual"
/* the DATE form's (ICO_SPRITE_COMP_DATE: sprite_ps's DATE test by the
 * snapshot first, a module of its own so the levels' and the stencil-DATE
 * composites' module holds no DATE code: 1014 SPIR-V words against the
 * one module's 1216 with the test as a run-time arm), and its twin's */
#define RD_COMP_SPEC_NAME_DATE "sprite_comp_date_ps"
#define RD_COMP_SPEC_NAME_DATE_NODUAL "sprite_comp_date_ps_nodual"

/* the pictures with a pass by the two-pass entry after its self-test before
 * its mark (port/platform/comp_mark.h) says on */
#define RD_COMP_SPEC_PROBATION 250u

/* DrawCB.mode[0]'s bits sprite_ps reads in its dual-source plain build
 * (sprite.hlsl sprite_ps, common.hlsli): DATE (the snapshot's test), TEXTURED,
 * ABOVE1X (sprite_above1x), GS_LOD and NEAREST (gs_sample; GS_BILINEAR_GRID
 * under GS_LOD alone), FOLD, DECAL and TCC_RGBA (gs_texture_function), FIX_FACTOR,
 * PABE, FBA, PREMUL and C1_DST (gs_dual_out).  Every other bit is read by
 * another entry alone (the TEXA, AA1, VU, two-pass and destination-read
 * builds) or under one of these (DATM under DATE, the TEXA clamps under
 * ABOVE1X) */
#define RD_COMP_SPEC_READ                                                                          \
    (0x1u | 0x2u | 0x4u | 0x8u | 0x10u | 0x20u | 0x40u | 0x80u | 0x8000u | 0x40000u | 0x1000000u | \
     0x2000000u | 0x20000000u)
/* sprite.hlsl SPRITE_COMP_FLAGS: TEXTURED and TCC_RGBA (MODULATE) */
#define RD_COMP_SPEC_FIXED (0x1u | 0x4u)
/* DF_DATE: of RD_COMP_SPEC_READ, the one flag that picks the module: with
 * it sprite_comp_date_ps (DATE by the snapshot, sprite_ps's first statement),
 * without it sprite_comp_ps (no DATE code) */
#define RD_COMP_SPEC_DATE 0x80u

/* the key's form (rd_comp_spec_key_form) */
enum {
    RD_COMP_SPEC_FORM_NONE = 0,
    RD_COMP_SPEC_FORM_COMPOSITE, /* a LERP, Z write off, mask RGBA (the alpha test is DrawCB
                                    words); the two-pass blend's colour pass: mask RGB */
    RD_COMP_SPEC_FORM_LEVEL,     /* no blend, no alpha test, no depth, mask RGBA */
    RD_COMP_SPEC_FORM_ALPHA,     /* the two-pass blend's alpha pass of a composite: blending
                                    off, mask A, the composite's Z and stencil test */
};

/* why a draw of the forms kept sprite_ps (the 10 s line, --stats, the log once) */
enum {
    RD_COMP_SPEC_WHY_NONE = 0, /* drawn by sprite_comp_ps */
    RD_COMP_SPEC_WHY_OFF,      /* ICO_RD_COMP_SPEC=0, or the build's default 0 */
    RD_COMP_SPEC_WHY_MODULE,   /* no module: not Vulkan, or the table has none */
    RD_COMP_SPEC_WHY_TEST,     /* its self-test failed or has not run */
    RD_COMP_SPEC_WHY_DEVICE,   /* the two-pass blend on a class without its entry, the exact
                                  blend, a multisampled pass */
    RD_COMP_SPEC_WHY_FLAGS,    /* a flag sprite_comp_ps holds otherwise (untextured, DECAL,
                                  above 1x, GS levels, nearest, FIX, FBA, PABE, ...: split by
                                  RD_COMP_SPEC_FLAG_*) */
    RD_COMP_SPEC_WHY_TEXFMT,   /* the texel not RGBA32 (a TEXA expansion) */
    RD_COMP_SPEC_WHY_DRAW,     /* noted, but drawn outside a screen run of its own (the
                                  immediate path, or joined to another command's run, which
                                  draws with its owner's pipeline: none in the shadow chain,
                                  whose sprites read other textures or targets) */
    RD_COMP_SPEC_WHY_PIPE,     /* its pipeline not made */
    RD_COMP_SPEC_WHY_COUNT
};

const char *rd__comp_spec_why_text(int why);

/* of RD_COMP_SPEC_WHY_FLAGS, the flag that refused it (the first of these
 * in this order: rd_comp_spec_flag_of); the 10 s line and --stats count
 * each, so a device's log says which form the kept draws are */
enum {
    RD_COMP_SPEC_FLAG_UNTEXTURED = 0, /* no texture (TEXTURED off: a fade, a bar) */
    RD_COMP_SPEC_FLAG_RGB,            /* TCC RGB: the texture's alpha not taken */
    RD_COMP_SPEC_FLAG_DECAL,
    RD_COMP_SPEC_FLAG_ABOVE1X, /* the above-1x kernel (the softening's decimation) */
    RD_COMP_SPEC_FLAG_GS_LOD,  /* the GS's levels */
    RD_COMP_SPEC_FLAG_NEAREST,
    RD_COMP_SPEC_FLAG_FOLD, /* the fades fold (the reduction's sprite) */
    RD_COMP_SPEC_FLAG_FIX,  /* the FIX factor (LERP FIX: motion blur, softening, bars) */
    RD_COMP_SPEC_FLAG_FBA,
    RD_COMP_SPEC_FLAG_PABE,
    RD_COMP_SPEC_FLAG_PREMUL, /* a premultiplied or Cd*FIX output */
    RD_COMP_SPEC_FLAG_COUNT
};

/* the flag of a DrawCB word refused for its flags, pure (RD_COMP_SPEC_FLAG_*;
 * RD_COMP_SPEC_FLAG_COUNT for a word rd_comp_spec_flags_why takes) */
int rd_comp_spec_flag_of(uint32_t mode0);
const char *rd__comp_spec_flag_text(int flag);

/* ICO_RD_COMP_SPEC: -1 unset, 0, 1, 2 sabotage (the tests); env NULL reads
 * the environment */
int rd__comp_spec_env(const char *env);

/* The key's form, pure: RD_COMP_SPEC_FORM_* (NONE for any key that is not
 * sprite_ps's plain build, dual-source (gs.nodual 0) or the two-pass blend's
 * (gs.nodual exactly 1), of a triangle list into RGBA8 with one of the
 * forms' fixed-function states: with gs.nodual 0 the composite under mask
 * RGBA or the level; with 1 the composite's colour pass under mask RGB, its
 * alpha pass, or the level) */
int rd_comp_spec_key_form(const RdPipeKeyInt *k);
/* The DrawCB's words against sprite_comp_ps's constants, pure:
 * RD_COMP_SPEC_WHY_NONE, _FLAGS or _TEXFMT */
int rd_comp_spec_flags_why(uint32_t mode0, uint32_t mode1);
/* the key's twin: the fragment entry sprite_comp_ps, every other field the
 * same (gs.nodual kept: the pipeline takes sprite_comp_ps_nodual with it) */
RdPipeKeyInt rd__comp_spec_twin(const RdPipeKeyInt *general);
/* the twin for a DrawCB with DF_DATE (date): the entry sprite_comp_date_ps
 * (its _nodual build with gs.nodual), else rd__comp_spec_twin's */
RdPipeKeyInt rd__comp_spec_twin_date(const RdPipeKeyInt *general, bool date);

/* the start-up set (rd_pipeline.c enumerateAll, after every family): the
 * twin of each of out[0 .. n0 - 1] of the forms, where the module is made
 * and the switch wants it, without the exact blend; without dual-source
 * blending the twins of the passes rd__expand_no_dual makes of each (keys
 * with gs.nodual 1, which the set's own expansion keeps as they are) */
uint32_t rd__comp_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_pixel_plan.c rd__fill_draw_cb_extra: a draw pass's final DrawCB and
 * key; a draw the gate takes is noted for its run (counted where it is of
 * the forms) */
void rd__comp_spec_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb);
/* rd_pipeline.c rd__set_pipeline: the pipeline to bind for key k, p the
 * general one; the twin's where a noted draw's screen run is drawn now (and
 * with it the commands that joined that run) */
RhiPipeline rd__comp_spec_turn(RhiPipeline p, const RdPipeKeyInt *k);
/* rd_replay.c doScreen: the command just noted joined the open run, which
 * command ownerOrd opened (rd_replay.c joinsRun: the same key, DrawCB,
 * texture, sampler and state); its notes go with the owner's, drawn by the
 * owner's pipeline when the run is (counted with the owner's, never as a
 * draw outside a run) */
void rd__comp_spec_joined(uint32_t ownerOrd);
/* rd_comp_three.c: the composite at ordinal ord was drawn inside the one
 * draw of its shadow's composites: its notes dropped, counted neither as
 * taken nor as kept */
void rd__comp_spec_folded(uint32_t ord);

/* in force: the module, the switch, the device, the self-test passed */
bool rd__comp_spec_on(void);
/* inside the self-test's replays (rd_onepass_comp.c leaves their pairs in
 * two passes, as the self-test counts them) */
bool rd__comp_spec_testing(void);
/* the bench's switch (rd_bench.c): 0 off, 1 on (still behind the module and
 * the self-test), -1 the switch's own */
void rd__comp_spec_force(int v);

/* rd_lamps.c rd__lamps_init / rd__lamps_shutdown: the module made (Vulkan)
 * and the state cleared for this renderer; the module destroyed */
void rd__comp_spec_init(void);
void rd__comp_spec_shutdown(void);

/* rd_fog_path.c rd_fog_selftest's first run a renderer (and rd_replay_tool
 * where ICO_RD_COMP_SPEC is set): the frame both ways, compared byte for
 * byte; true when passed or not asked */
bool rd__comp_spec_selftest(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__comp_spec_test_state(const char **words);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__comp_spec_line(void);
/* the run's counts since rd_init (the tool's --stats; the self-test's
 * replays left out): draws by sprite_comp_ps, draws of the forms seen, the
 * last reason one kept sprite_ps */
void rd__comp_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
/* the last replay's (the A/B): draws by sprite_comp_ps, draws of the forms */
void rd__comp_spec_replay(uint32_t *taken, uint32_t *seen);
/* the last replay's split (--stats): of the draws by sprite_comp_ps those
 * under DATE by the snapshot and those drawn in another command's run; of
 * those kept for a flag, the count per RD_COMP_SPEC_FLAG_* (flag[] holds
 * RD_COMP_SPEC_FLAG_COUNT words) */
void rd__comp_spec_replay_split(uint32_t *date, uint32_t *joined, uint32_t *flag);

/* the tests: how often ICO_RD_NO_DUAL was read since rd__comp_spec_init
   (once: not at every composite draw, the third render review's L4) */
uint32_t rd__comp_spec_env_reads(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_COMP_SPEC_H */
