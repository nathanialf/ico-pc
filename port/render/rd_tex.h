/* rd_tex.h: the texture cache.
 *
 * The game keeps its TIM2 files in memory as Texture.c loaded them: per
 * mipmap level a copy of the image, one copy of the CLUT.  rd_tex decodes
 * those bytes into an RGBA8 rd texture the first time a texture is needed
 * and keeps it until the content changes:
 *
 *   key       (texture id, content generation, TEXA mode).  The id is the
 *             caller's (Texture.c's table index), the generation the
 *             caller's content counter (it bumps it when a CLUT scroll or a
 *             level change alters the texels), the TEXA mode either one of
 *             the three RdTexA values (the texels' alpha baked under it) or
 *             RDTEX_TEXA_REPLAY (the texture keeps the source format's alpha
 *             and the shader applies the TEXA in force at replay).
 *   decode    PSMCT32, PSMCT24, PSMCT16, PSMCT16S, PSMT8, PSMT4, PSMT8H,
 *             PSMT4HL, PSMT4HH and the PSMZ formats (read as the colour
 *             format of the same size), from host-memory (TIM2, linear)
 *             order.  CLUT entries are PSMCT32, PSMCT16/16S or (TIM2 only)
 *             24-bit, in GS CSM1 memory order or in index order.  Output
 *             RGBA8 whose alpha byte is the raw GS alpha (0x80 = 1.0) for
 *             32-bit texels, the A bit (0/1) for 16-bit ones and 0 for
 *             24-bit ones (RdTexSrc, rd.h), so TEXA can still be applied.
 *   size      the image, padded with zero texels to the size the GS
 *             addresses (2^TW x 2^TH), so STQ coordinates and REPEAT wrap
 *             at the same place as on the GS.
 *   update    a new generation for an id whose entry has the same size and
 *             source format re-expands into the same RdTex (rd_update_texture:
 *             every draw of the frame being recorded sees the new texels,
 *             which is also what the PS2 shows, since its DMA chain reads the
 *             CLUT at kick time); otherwise the old RdTex is retired and
 *             destroyed two rdtex_frame_tick calls later, after any frame
 *             that may reference it has been replayed.  An id that gets a
 *             different picture (Texture.c's slot loaded with the next
 *             stage's texture) is dropped first by the caller
 *             (rdtex_drop), so a frame recorded before keeps the old
 *             texels: the in-place update is for the same picture's new
 *             content (a CLUT scroll, a recolour) alone.
 *
 * Mips: an entry holds the one level the caller decodes (TexExt.level).
 * The replay builds and uploads the further levels the texture filter
 * samples (rd_upload.c uploadMips, rdtex_build_mip_chain).
 *
 * Decoding off the game thread: a store makes the entry and its rd texture
 * at once and its decode runs on the decode pool's worker threads from a
 * copy of the image's bytes (rd_tex_decode.h); the pixels go into the
 * texture at rdtex_settle, which the replay, the frame dump and
 * rd_shutdown call before they read any.  The result is the synchronous
 * store's byte for byte, in the same order; [dev] texture_decode_threads =
 * 0 decodes on the game thread as before (docs/port/TEXTURES.md).
 *
 * All calls from the game fiber, like the rest of rd.
 */
#ifndef PORT_RENDER_RD_TEX_H
#define PORT_RENDER_RD_TEX_H

#include <stddef.h>
#include <stdint.h>
#include "rd.h"

#ifdef __cplusplus
extern "C" {
#endif

/* GS pixel storage modes (TEX0.PSM / BITBLTBUF.DPSM) */
enum {
    RDTEX_PSMCT32 = 0,
    RDTEX_PSMCT24 = 1,
    RDTEX_PSMCT16 = 2,
    RDTEX_PSMCT16S = 10,
    RDTEX_PSMT8 = 19,
    RDTEX_PSMT4 = 20,
    RDTEX_PSMT8H = 27,
    RDTEX_PSMT4HL = 36,
    RDTEX_PSMT4HH = 44,
    RDTEX_PSMZ32 = 48,
    RDTEX_PSMZ24 = 49,
    RDTEX_PSMZ16 = 50,
    RDTEX_PSMZ16S = 58
};

/* The texels' alpha left in the source format, TEXA applied at replay. */
#define RDTEX_TEXA_REPLAY 0xFF

/* One image as it sits in host memory. */
typedef struct RdTexImage {
    uint32_t w, h;       /* texels */
    uint32_t padW, padH; /* the texture's size (>= w, h); 0 = w, h */
    uint32_t psm;        /* RDTEX_PSM* of the texels */
    uint32_t cpsm;       /* CLUT entries: RDTEX_PSMCT32, RDTEX_PSMCT16(S), or RDTEX_PSMCT24
                            (3-byte entries; TIM2 allows them, the GS does not) */
    uint32_t clutColors; /* 16 or 256 for the indexed formats */
    int clutLinear;      /* 1: entries in index order; 0: GS CSM1 memory order */
    const void *pixels;  /* rows of w texels, no padding */
    const void *clut;
} RdTexImage;

/* Per-texture sampler state the caller derives from its TEX1/CLAMP words
 * (RdFilter, RdWrap), and TEX1's mipmap fields packed by rd_tex1_lod
 * (rd_state.h; 0: none).  Kept with the entry for reference: the draws take
 * TEX1 from the GS state (rd_sampler_tex1). */
typedef struct RdTexSampler {
    uint8_t mag, min, wrapS, wrapT;
    uint32_t tex1Lod;
} RdTexSampler;

typedef struct RdTexCacheStats {
    uint32_t entries;   /* live entries */
    uint32_t decodes;   /* images decoded (at their store) */
    uint32_t creates;   /* rd textures created */
    uint32_t updates;   /* re-expansions into an existing rd texture */
    uint32_t hits;      /* rdtex_find hits */
    uint32_t misses;    /* rdtex_find misses */
    uint32_t retired;   /* rd textures queued for destruction */
    uint32_t failures;  /* images that could not be decoded */
    uint32_t replaced;  /* texture packs: entries given a replacement (rdtex_replace) */
    uint32_t pooled;    /* decodes queued to the decode pool's threads */
    uint32_t late;      /* updates kept back and decoded when a draw named their texture */
    uint32_t fallbacks; /* decodes the game thread ran with the pool on (its queue full) */
} RdTexCacheStats;

/* ------------------------------------------------------------ decoding */

/* The position of CLUT index i in GS CSM1 memory order (a 256-entry CLUT
 * swaps the middle two 8-entry runs of every 32; a 16-entry CLUT is held
 * straight). */
static inline uint32_t rdtex_csm1_index(uint32_t i, uint32_t colors)
{
    if (colors != 256) {
        return i;
    }
    switch (i & 0x18) {
    case 0x08:
        return i + 8;
    case 0x10:
        return i - 8;
    default:
        return i;
    }
}

/* Rearrange a CLUT held in index order into CSM1 memory order, in place
 * (Texture.c tex_convertClutCSM2ToCSM1, for any entry size; a 16-entry CLUT
 * is unchanged). */
void rdtex_clut_to_csm1(void *clut, uint32_t colors, uint32_t entryBytes);

/* Bytes of one image of w x h texels in psm (0 for an unknown psm). */
size_t rdtex_image_bytes(uint32_t psm, uint32_t w, uint32_t h);

/* Decode im into out (padW x padH RGBA8, zero outside w x h).  *src gets
 * the source format the alpha byte holds.  Returns 0, or -1 for a format
 * it does not know. */
int rdtex_decode(const RdTexImage *im, uint8_t *out, RdTexSrc *src);

/* The GS TEXA expansion on the CPU: rewrites the alpha byte of n texels of
 * source format src under mode (gs_texa_alpha in gs_math.hlsli).  RGBA32
 * texels are left alone. */
void rdtex_apply_texa(uint8_t *rgba, size_t n, RdTexSrc src, RdTexA mode);

/* A mip chain: successive 2x2 box levels of a w x h RGBA8 image
 * (both powers of two) written one after the other to out, which holds
 * rdtex_mip_chain_bytes(w, h) bytes.  Returns the number of levels written
 * after the base.  alphaWeighted (for textures whose alpha
 * byte is the alpha the draws see, RD_TEXSRC_RGBA32): RGB is the
 * alpha-weighted average (premultiplied, divided back by the summed
 * alpha; the plain average where all four alphas are 0), so transparent
 * texels do not darken their neighbours; alpha is the plain average. */
uint32_t rdtex_build_mip_chain(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *out,
                               int alphaWeighted);
/* The bytes rdtex_build_mip_chain writes for a w x h base: the sum of
 * max(w>>k,1) * max(h>>k,1) * 4 over the levels k >= 1.  w*h*4/3 is only
 * right for square images: a 128x4 chain is 764 bytes (its 1-high levels
 * keep a full row each), 512x2 is 2044. */
size_t rdtex_mip_chain_bytes(uint32_t w, uint32_t h);
/* Alpha-coverage preservation for the mips the texture filter samples.
 * base is level 0 (w x h), chain the levels rdtex_build_mip_chain wrote
 * (levels of them); each level whose share of texels with alpha > ref fell
 * below level 0's has its alpha scaled up (at most 4x, never past level 0's
 * largest alpha) until it is back, so alpha-tested foliage and fences do
 * not thin out in the distance.  Textures without such texels or without
 * any are left alone. */
void rdtex_keep_alpha_coverage(const uint8_t *base, uint32_t w, uint32_t h, uint8_t *chain,
                               uint32_t levels, uint8_t ref);

/* ------------------------------------------------------- alpha range
 * What a texture's texels can give a draw's alpha, for the alpha/blend
 * planner (rd_alpha_plan.c).  rd_upload.c scans every texel of every level
 * it copies to the graphics card (the base with its zero padding, the box
 * chain after rdtex_keep_alpha_coverage, the GS levels, a pack
 * replacement's RGBA8 levels) and keeps the scan with the texture until
 * the texture changes (rd__tex_alpha_scan). */
typedef struct RdTexAlphaScan {
    uint8_t any;           /* 1: texels were scanned */
    uint8_t aLo, aHi;      /* the alpha byte's least and largest value */
    uint8_t rLo, gLo, bLo; /* each colour channel's least value */
} RdTexAlphaScan;

/* An empty scan, and n RGBA8 texels added to it. */
void rdtex_alpha_scan_begin(RdTexAlphaScan *a);
void rdtex_alpha_scan(RdTexAlphaScan *a, const uint8_t *rgba, size_t n);
/* The alpha a draw's texture lookup gives, before the texture function,
 * for a texture whose alpha byte holds source format src (rd.h RdTexSrc)
 * under TEXA mode texa (the shaders' gs_texa_expand: gs_texa_alpha in
 * gs_math.hlsli for the 24- and 16-bit sources, the byte itself for
 * RGBA32), lo..hi: every filter the draws have (the sampler's bilinear,
 * trilinear and anisotropic, the GS's 4-bit steps, the GS levels blended
 * in 256ths) weights texels by non-negative weights, so its result lies
 * between the least and the largest texel, and a filtered RGB is black
 * only where each channel's least is 0.  1, or 0 when nothing was scanned
 * or texa is no RdTexA mode. */
int rdtex_alpha_range(const RdTexAlphaScan *a, RdTexSrc src, int texa, uint8_t *lo, uint8_t *hi);
/* The scan of the texels rd texture id holds on the graphics card
 * (rd_upload.c), into *out: true only for a live image texture whose
 * uploads are all done (not dirty) and whose every level was scanned when
 * it was last uploaded, in the state a draw binds it in (resolveTexture
 * binds the texture itself then, never the white placeholder). */
bool rd__tex_alpha_scan(uint32_t id, RdTexAlphaScan *out);

/* --------------------------------------------------------------- cache */

/* The entry for (id, gen, texa), or {0}. */
RdTex rdtex_find(uint32_t id, uint32_t gen, int texa);
/* Decode im for (id, gen, texa) and return its texture (see "update"
 * above).  smp may be null.  {0} when rd is not initialised or the format
 * is unknown.  The texels reach the texture at the next rdtex_settle (at
 * once with the pool off); im's bytes may change after the call. */
RdTex rdtex_store(uint32_t id, uint32_t gen, int texa, const RdTexImage *im,
                  const RdTexSampler *smp, const char *debugName);
/* rdtex_store for a texture the GS samples mipmapped (TEX1's MMIN 2..5
 * with MXL above 0): ims[0] is the base, ims[1..n-1] the TIM2's further
 * levels as they sit in host memory, each half the size of the one before
 * (padW, padH halved too).  The levels are decoded as the base is.  When
 * they are authored, pictures of their own and not reductions of the base
 * (a level's brightness more than RDTEX_AUTHORED_RATIO from the level
 * above's: the fog puffs, the light shafts, the mists; rd_tex.c), they are
 * kept as the texture's GS levels (RdTexRec.gsLevels), which the replay
 * uploads as its mips and samples at the GS's level in every preset;
 * otherwise they are kept as the Original preset's levels
 * (RdTexRec.gsReduced), and the texture is what rdtex_store makes of ims[0]
 * in the others.  Each texture's decision is
 * logged once.  A level that fails to decode ends the chain there.  n 1 is
 * rdtex_store.
 * texa must be RDTEX_TEXA_REPLAY or a mode; the levels get the same.
 * Texture packs: a replacement for such a texture keeps the pack's own
 * levels and is sampled as every replacement is (trilinear, PCSX2's way),
 * not at the GS's level: the pack's pictures are not the TIM2's. */
RdTex rdtex_store_levels(uint32_t id, uint32_t gen, int texa, const RdTexImage *ims, uint32_t n,
                         const RdTexSampler *smp, const char *debugName);
/* Every decode the stores queued is finished (the queued ones no worker
 * took are decoded on this thread) and its pixels and levels put into its
 * texture, in the stores' order.  The frame dump,
 * rd_shutdown and rdtex_reset call it; a caller that reads a texture's CPU
 * texels (RdTexRec.pixels) right after a store does too.  The decodes kept
 * back while no draw names their texture (rd_tex_need.h) are run as well;
 * a replay leaves those (rd_tex_decode.h rdtex__settle_jobs).  Logs a wait over
 * 20 ms: "rd: waited N ms for texture decodes (...)". */
void rdtex_settle(void);
/* The decode pool's worker threads: n 0 (every decode on the game thread),
 * 1..4, or -1 automatic (2, 1 on a machine with 2 hardware threads or
 * fewer); over [dev] texture_decode_threads and the default for the rest
 * of the run (the tests).  Settles first when the count changes. */
void rdtex_set_decode_threads(int n);
/* The pool's worker threads in force (0: decodes on the game thread). */
int rdtex_decode_threads(void);
/* The sampler state stored with the entry for (id, texa), or null. */
const RdTexSampler *rdtex_sampler(uint32_t id, int texa);
/* The texture id is gone (tex_FreeTexture): retire its entries. */
void rdtex_drop(uint32_t id);
/* Once per game frame: destroys the textures retired two calls ago. */
void rdtex_frame_tick(void);
/* rd was shut down and started again: forget every entry without
 * destroying anything (rd_shutdown destroyed them).  The game never does
 * this (a lost device ends the run); the tests do, between renderers. */
void rdtex_reset(void);
/* ------------------------------------------------------- texture packs
 *
 * A pack replacement (texpack.h) takes the place of a cache entry's
 * texture: every later bind of (id, gen, texa) samples it.  It lasts as
 * long as the entry: a new generation (a CLUT scroll re-store), rdtex_drop
 * or rdtex_reset retire it with the entry.  A replacement the graphics
 * card refused when it was uploaded (rdtex_replacement_refused) is
 * forgotten by the next rdtex_find of its entry, which then misses, so the
 * game's own texture is decoded again. */

struct TexpackImage; /* texpack.h */

/* A replacement texture from a pack image: its levels (RGBA8 with raw GS
 * alpha, or BC blocks as the file holds them) move into the texture's
 * pending upload and *img is left empty; the next replay uploads every
 * level and frees them (rd_destroy_texture and rd_shutdown free them when
 * that never came).  uvW, uvH: the GS size of the texture it replaces
 * (2^TW x 2^TH, the original entry's padded size), which the draws' UVs
 * keep being normalised by.  The texture samples as RD_TEXSRC_RGBA32 (the
 * pack's alpha is raw GS alpha, no TEXA) and as mipmapped: min filter
 * linear, trilinear between its levels under the Original filter and
 * anisotropic when the option says so.  An RGBA8 image without its own
 * mips gets the box chain here (rdtex_replacement_mips, unless the caller
 * already did it); a BC image without mips stays one level (logged once).
 * {0} (img untouched) when rd is not initialised, the format is BC and
 * the device has no BC (RhiLimits.bcTextures), the image is larger than
 * the device takes, or it is empty. */
RdTex rdtex_create_replacement(struct TexpackImage *img, uint32_t uvW, uint32_t uvH,
                               const char *debugName);
/* The 2x2 box chain (rdtex_build_mip_chain, colour weighted by alpha; no
 * alpha coverage kept, as PCSX2 keeps none for a pack) appended to a
 * one-level RGBA8 image: img's blob
 * is replaced by one holding every level and img->levels set.  CPU only,
 * callable from any thread (the pack's loader thread may do it so the game
 * fiber does not).  0, or -1 (img unchanged: not a one-level RGBA8 image
 * with rows of w * 4 bytes, or no memory). */
int rdtex_replacement_mips(struct TexpackImage *img);
/* The same chain into a new image: *dst gets src's level 0 and the box
 * chain in a blob of its own (src unchanged, so a shared cached image can
 * be copied for the renderer with its levels in one pass).  0, or -1 with
 * *dst untouched. */
int rdtex_replacement_mips_from(const struct TexpackImage *src, struct TexpackImage *dst);
/* 1 when t is a pack replacement the graphics card refused to create. */
int rdtex_replacement_refused(RdTex t);
/* Install rep as the texture of the entry (id, gen, texa): the entry's
 * current texture is retired, rep takes its place and the entry is marked
 * replaced (a later store of that entry, a CLUT scroll's new generation,
 * makes a new texture of the game's own and retires rep).  0, or -1 when
 * there is no such entry (freed, or a newer generation stored since the
 * request) or rep is not a live texture: the caller keeps rep and
 * destroys it. */
int rdtex_replace(uint32_t id, uint32_t gen, int texa, RdTex rep);
/* The pack was switched off (rd_set_settings on a texturePack true -> false
 * edge): retire every replaced entry's texture and forget the entry, so
 * the next bind decodes the game's original again. */
void rdtex_revert_replacements(void);
/* Called with each replacement texture the cache gives up: the entry was
 * dropped (rdtex_drop), stored again (a new generation), reverted
 * (rdtex_revert_replacements), replaced once more, or forgotten
 * (rdtex_reset).  The texture itself is destroyed two frame ticks later
 * (or already was, after rd_shutdown); the hook only settles accounts.
 * texpack.c sets texpack_budget_release here at texpack_init and null at
 * texpack_shutdown; null (the default) calls nothing. */
typedef void (*RdTexReleaseFn)(RdTex t);
void rdtex_set_release_hook(RdTexReleaseFn fn);

const RdTexCacheStats *rdtex_stats(void);

/* A texture the text draws from (a coverage format: rd_create_texture_sheet's
 * menu text pages, rd_create_texture_r8's glyph pages) that was not made or
 * did not reach the graphics card (reason, e.g. the device refused it, the
 * upload ring had no room): one rd: log line for the session, so a menu
 * whose words are missing while its pictures draw is readable in a log.
 * 1 when this call wrote the line; 0 for any other format or once written. */
int rdtex_text_upload_failed(const char *name, uint32_t w, uint32_t h, uint8_t format,
                             const char *reason);

#ifdef __cplusplus
}
#endif
#endif /* PORT_RENDER_RD_TEX_H */
