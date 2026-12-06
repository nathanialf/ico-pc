/* rd_menu_lean.h: the pause menu's textured screen draws by straight-line
 * entries of their own (port/render/rd_menu_lean.c; port/shaders/menu_lean.hlsl;
 * docs/port/RENDER_PERF_2.md, "The pause menu's draws by their own entries").
 *
 * Why.  On the Pixel 4 XL's rc47 bench the paused picture (pause.rddump,
 * frame 12681) is 58.2 ms with every list drawn and 35.5 ms with lists 11 and
 * 12's actions but the reduction passed over (rd_floor.c's "floor A with lists
 * 3-10"): 22.7 ms for the pause menu's draws, where the play picture's same
 * step is 1.4 ms.  The phone's log calls the whole of it the softening's pass
 * on SCENE ("softening SCENE 3042x1440 0.8 passes 6 draws 21.25 ms"): list 11
 * draws into the pass the softening's composites left open, and with list 11
 * drawing on SCENE after them the softening is not folded into the reduction
 * ("21 SCENE or an AA target touched between the composites and the
 * reduction").  List 11 of the paused frame, read from the dump:
 *   the dim       816 x 452 GS, black at As 76, LERP As: 4.38 Mpx of SCENE,
 *                 sprite_straight_flat_ps (rd_flat_hw.c, rd_sprite_straight.c)
 *   two bands     815 x 68 and 815 x 58 GS of a 512 x 256 RGBA8 image (one
 *                 texel, UV fixed), LERP As: 1.13 Mpx, sprite_ps
 *   the words     17 sprites of two sheet textures (3072 x 1536, the strips'
 *                 scale 3), LERP As: 0.86 Mpx, font_sheet_ps
 *   the box       261 x 152 GS, black at As 61: 0.48 Mpx, flat
 *   the fade      the whole frame white at As 7 (also in play): flat
 * The two general modules: sprite_ps 11,558 SPIR-V words, 461 blocks, 4 loops;
 * font_sheet_ps 17,783 words (the 1x sheet's 14 x 10 coverage grid, 140
 * registers' worth of array, beside the scaled strip's path, a per-pixel
 * choice by a DrawCB word).  The rc48 bench prices one full-target draw by
 * fx_frame_ps (18,110 words) at +51 ms and by a minimal straight-line entry
 * at 0 to 1.4 ms in the same pass and blend: the module is the cost.
 *
 * What.  Each of those draws by an entry of its own, chosen by the pipeline
 * key's fragment slot, one basic block (menu_lean.hlsl):
 *   RD_MLEAN_TEX     menu_tex_ps (447 words): sprite_ps's textured path for
 *                    an image of RGBA32 texels, MODULATE with TCC
 *   RD_MLEAN_SHEET2..4  menu_sheet2_ps .. menu_sheet4_ps (3,357 words):
 *                    font_sheet_ps's scaled strip at scale 2, 3 or 4 (its
 *                    divisions by the constant scale)
 * and their _nodual builds (the two-pass blend's pass bits from the DrawCB).
 *
 * Exact.  The gate (rd__mlean_case, pure) takes a key of rd_soft_hw.h's form
 * (the plain build or its _nodual pass, any fixed-function blend, no depth or
 * Z ALWAYS without a write, the mask whole or the two-pass pair, RGBA8,
 * single-sampled triangles of a screen program, no DATE, stencil or AFAIL
 * split) whose fragment slot is sprite_ps's (RD_FS_SPRITE) or font_sheet_ps's
 * (RD_FS_FONT_SHEET), and a DrawCB whose flags of the ones sprite_ps reads are
 * TEXTURED and TCC alone (MODULATE, no DECAL, DATE, FBA, PABE, FIX factor,
 * premultiplied or Cd*FIX output, no GS levels, nearest, above-1x kernel,
 * planes, AA1 or fades fold; the _nodual pass bits on a _nodual key), no
 * alpha test; for sprite_ps an image texture (never a target: those are the
 * reduction's, the softening's and the shadows' lean units') of RGBA32 texels
 * (TEXA leaves them); for font_sheet_ps a sheet of scale 2 or more (the 1x
 * sheet is font_sheet_baked_ps's).  For such a draw each value the entry
 * computes is the general entry's, statement for statement.  A start-up
 * self-test (RD_CHECK_MENU_LEAN, after the aura's rows; its modules made
 * there) draws every entry against its general module over a random
 * destination at the Pixel 4 XL's 3040 x 1440 and at 2x through the screen
 * planner's passes and compares every byte; any difference keeps the general
 * modules.  A note waits for its bind keyed by the command and its key
 * (rd_flat_hw.c's way); the bind takes the twin's pipeline made in the
 * background (rd__pipeline_twin: the general module draws until it is made).
 *
 * Default: on in a release and a release candidate (RD_MENU_LEAN_DEFAULT)
 * behind its self-test; off for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_MENU_LEAN=0|1|sabotage (the tests' switch, no config key): sabotage
 * gives the self-test's entry arm another vertex colour in its first band, so
 * it must refuse. */
#ifndef PORT_RENDER_RD_MENU_LEAN_H
#define PORT_RENDER_RD_MENU_LEAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#define RD_MENU_LEAN_DEFAULT 1 /* on in a release too (behind its start-up self-test) */

enum { RD_MLEAN_TEX = 0, RD_MLEAN_SHEET2, RD_MLEAN_SHEET3, RD_MLEAN_SHEET4, RD_MLEAN_COUNT };

/* why a draw of the two general modules kept it (the 10 s line, --stats) */
enum {
    RD_MLEAN_WHY_NONE = 0, /* drawn by its own entry */
    RD_MLEAN_WHY_OFF,      /* ICO_RD_MENU_LEAN=0, the default 0, the bench's variant, the ladder */
    RD_MLEAN_WHY_TEST,     /* its self-test has not passed, or its module is not in the table */
    RD_MLEAN_WHY_KEY,      /* not a key of the form */
    RD_MLEAN_WHY_FLAGS,    /* a DrawCB flag or an alpha test the entries leave out */
    RD_MLEAN_WHY_TEXTURE,  /* a target, not RGBA32 texels, or a 1x sheet */
    RD_MLEAN_WHY_PIPE,     /* its pipeline being made in the background */
    RD_MLEAN_WHY_DRAW,     /* noted, but its bind never came */
    RD_MLEAN_WHY_COUNT
};

const char *rd__mlean_why_text(int why);
/* the entry's module ("menu_tex_ps"; the _nodual twin adds "_nodual") */
const char *rd__mlean_name(int c);
int rd__mlean_fs(int c);
/* the entry name of a slot of this unit, else NULL (rd_pipeline.c keyFsName) */
const char *rd__mlean_fs_name(uint32_t fs);

/* the texture a draw samples, as the gate needs it */
typedef struct RdMleanTex {
    bool image;     /* RD_TEXKIND_IMAGE (else a target's view, or none) */
    uint8_t format; /* RD_TEXEL_* */
    uint8_t scale;  /* a sheet's strip scale (RdTexRec.sheetScale), 1 for none */
    uint8_t texFmt; /* the DrawCB's TEXA texel format (ICO_TEXFMT_*): mode[1] >> 8 */
} RdMleanTex;

/* The gate, pure: the entry for key, DrawCB cb and texture t, or -1 with
 * *why (may be NULL) the reason */
int rd__mlean_case(const RdPipeKeyInt *key, const struct IcoDrawCB *cb, const RdMleanTex *t,
                   int *why);
/* the twin: fs the case's slot, every other field the same */
RdPipeKeyInt rd__mlean_twin(const RdPipeKeyInt *general, int c);

/* the start-up set: the twins of every key in out[0, n0) of the form (and of
 * the passes the two-pass blend makes of each), once the self-test passed */
uint32_t rd__mlean_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* ICO_RD_MENU_LEAN: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__mlean_env(const char *env);
/* asked (or the bench's variant), the modules made and the self-test passed */
bool rd__mlean_on(void);
/* the bench: 0 off, 1 on (behind the self-test), -1 back */
void rd__mlean_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason */
int rd__mlean_test_state(const char **words);

/* rd_pixel_plan.c rd__fill_draw_cb_extra: a draw of sprite_ps or
 * font_sheet_ps counted, and noted where the gate takes it (tex the bound
 * texture's record, NULL untextured) */
void rd__mlean_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb, const RdTexRec *tex);
/* rd_pipeline.c rd__set_pipeline: a noted key's bind turned to its entry,
 * where no lean unit turned it */
RhiPipeline rd__mlean_turn(RhiPipeline p, const RdPipeKeyInt *k);

void rd__mlean_init(void);
void rd__mlean_shutdown(void);
/* rd_start_checks.c RD_CHECK_MENU_LEAN: its modules made and drawn there */
bool rd__mlean_selftest(void);

void rd__mlean_line(void);
/* --stats (rd_replay_tool.c): "menu lean on|off (self-test WORDS): T of S drawn by
 * their own entries (a by menu_tex_ps, b by menu_sheet2_ps, ...)" */
void rd__mlean_text(char *out, size_t size);
/* the run's counts: taken[c] each entry's draws, seen the draws counted */
void rd__mlean_counts(uint64_t taken[RD_MLEAN_COUNT], uint64_t *seen);

struct IcoSpriteVertex;
/* the self-test's bands for another unit's check (rd_tail_depth.c: list
   11's own pass with and without SCENE's depth): their count, each band's
   passes planned with this depth format (the general modules: sprite_ps,
   font_sheet_ps), its DrawCB words, whether it reads the sheet, its corners
   over a w x h target of a gsW x gsH frame, the sources' sizes and bytes
   (img RGBA8, sheet R8; seed apart per case) */
uint32_t rd__mlean_band_count(void);
int rd__mlean_band_passes(uint32_t b, RhiFormat depth, RdDrawPass out[4]);
void rd__mlean_band_cb(struct IcoDrawCB *cb, uint32_t b, const RdDrawPass *dp);
bool rd__mlean_band_sheet(uint32_t b);
void rd__mlean_band_verts(uint32_t w, uint32_t h, uint32_t gsW, uint32_t gsH, uint32_t b,
                          struct IcoSpriteVertex *v);
void rd__mlean_band_sources(uint32_t *imgW, uint32_t *imgH, uint32_t *sheetW, uint32_t *sheetH);
void rd__mlean_band_fill(uint8_t *img, uint32_t iPitch, uint8_t *sheet, uint32_t sPitch,
                         uint32_t seed);

#ifdef __cplusplus
}
#endif

#endif
