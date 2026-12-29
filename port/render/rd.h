/* rd.h: the native draw API the game's render layer (ico2/seki) calls.
 *
 * Model
 * -----
 * The PS2 game builds 13 priority-ordered DMA chain lists per frame
 * (seki/src/DisplayList.c) and kicks them in order 0..12 at dl_Swap.  The GS
 * is a single state machine, so register writes made by one list are still
 * in force when the next list starts.  Both facts are observable in the
 * original image, so rd keeps them: a frame is 13 ordered command lists
 * (RD_LIST_COUNT) recorded by the game thread and replayed in order against
 * one persistent RdDrawState (rd_state.h).  Within a list, submission order
 * is draw order; rd never sorts by material.
 *
 * Coordinates
 * -----------
 * Call sites keep passing what they passed to the GS: XYZ in 12.4 fixed
 * point relative to the 2048,2048 GS window centre (XYOFFSET), Z as the GS
 * 24-bit (PSMZ24 scale, 0xFFFFFF = far after the game's own projection) or
 * 32-bit value the call site computed, UVs in texels (12.4) or STQ.  rd_core
 * records them as they are.  The replay converts them (rd_replay.c convVtx and
 * expand, and the origin rd__frame_group_ex puts in FrameCB): it applies the GS
 * sampling rules (pixel centres at integer coordinates; the game's +8/-4
 * half-texel nudges stay in the data) and the resolution scale in force.
 *
 * Defaults and leakage
 * --------------------
 * gsb_SetGsDefault (GsBase.c) writes TEST/ZBUF/FBA/TEXA at the head of lists
 * 0, 1, 2, 4, 6, 7, 8, 9, 10, 11, 12 only.  Lists 3 and 5 inherit whatever
 * the previous list left.  rd_core reproduces this by applying the same
 * defaults at rd_begin_frame (through the normal rd_* state calls, recorded
 * into those lists) and nothing else.  The defaults, from GsBase.c's
 * gsb_setNormalReg, gsb_setSemitransReg, gsb_setSpecularReg and
 * gsb_setParticleReg:
 *   normal   (0, 7-12): TEST 0x50000  ZBUF write on  FBA 0 TEXA 80/80
 *   semitr   (1, 2):    TEST 0x5140D  ZBUF write on  FBA 0 TEXA 7F/81 AEM
 *   specular (4):       TEST 0x5C000  ZBUF write off FBA 0 TEXA 80/80
 *   particle (6):       TEST 0x50000  ZBUF write off FBA 0 TEXA 80/80
 *
 * Replay order and keep
 * ---------------------
 * rd_end_frame(0) replays lists 0..12.  rd_end_frame(1) ("fbKeep", pause and
 * memory card screens, DisplayList.c dl_Swap) replays lists 11 and 12 only, on
 * top of the retained DISPLAY target.
 *
 * Lists
 * -----
 *  0  opaque world and characters
 *  1  semitransparent skinned
 *  2  semitransparent static, points and lines
 *  3  shadow volumes into SHADOW0, then the shadow composite (inherits state)
 *  4  specular and reflection passes, puddle/pool reflection, fog
 *  5  dissolving objects (inherits state)
 *  6  particles
 *  7  shine level 1, then depth of field and motion blur
 *  8  shine level 2
 *  9  shine level 3
 * 10  anti-alias chain
 * 11  UI, subtitles, film noise, brightness, keep, fade, letterbox
 * 12  debug font
 *
 * Threads
 * -------
 * All rd_* calls are made from the game (simulation) fiber.  rd_end_frame
 * hands the finished RdFrame to the presenter, which renders it once, or
 * several times with interpolation on (rd_present).  The game's post passes
 * are appended from scheduler() on the PS2 (main.c, through
 * gsb_UpdateGSSystem); on the host
 * they are appended by the same code running inside ico_vsync before
 * rd_end_frame, so there is one well-defined hand-off point.
 *
 * Every function names the seki (or other) entry points that call it.
 */
#ifndef PORT_RENDER_RD_H
#define PORT_RENDER_RD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "rd_perf_sub.h"
#include "rd_state.h"

#ifdef __cplusplus

extern "C" {
#endif

#define RD_LIST_COUNT 13

/* ----------------------------------------------------------------- types */

/* An RdKey identifies the same logical draw across consecutive frames so
 * the presenter can interpolate between them.  Call sites build it from
 * the object pointer, the part/packet index and a per-object ordinal
 * (RD_KEY()).  Key 0 means "do not interpolate; snap". */
typedef uint64_t RdKey;
#define RD_KEY(objptr, part, ordinal)                                                              \
    ((((uint64_t)(uintptr_t)(objptr)) << 16) ^ (((uint64_t)(part) & 0xFF) << 8) ^                  \
     ((uint64_t)(ordinal) & 0xFF))

typedef struct {
    uint32_t id;
} RdMesh;

typedef struct {
    uint32_t id;
} RdTex;

typedef struct {
    uint32_t id;
} RdTarget;

/* The five VU1 microprograms collapse to these programs; clip/no-clip and
 * scissor entry points merge because the GPU clips.  Codes are the MSCALF
 * values mc_SetMicroCode (MicroCode.c) selects. */
typedef enum RdProg {
    RD_PROG_PRELIT = 0,    /* normal_c: codes 32, 34, 36 */
    RD_PROG_LIT,           /* normal_l: codes 32, 36 */
    RD_PROG_LIT_SPEC,      /* normal_l: code 34 */
    RD_PROG_REFLECT,       /* normal_l NORMAL_REF: code 38 */
    RD_PROG_SKIN,          /* cluster: code 20 */
    RD_PROG_SKIN_SPEC,     /* cluster: code 22 (24 is the debug variant) */
    RD_PROG_GRID,          /* mesh: unlit */
    RD_PROG_GRID_LIT,      /* mesh: lit, with the specular variant */
    RD_PROG_PARTICLE,      /* particle */
    RD_PROG_SCREEN,        /* 2D sprites, lines, points in GS window space (gif_* helpers) */
    RD_PROG_WORLD_PRIM,    /* CPU-projected prims with a matrix (darkVolume, lightning, sun) */
    RD_PROG_SHADOW_VOLUME, /* stencil-only strips */
    RD_PROG_POST,          /* fullscreen passes (RdPostKind picks the shader variant) */
    RD_PROG_COUNT
} RdProg;

/* Mode 3 (code 18) is particle's BEGIN_PARTICLE, RD_PROG_PARTICLE. */

typedef enum RdPrim {
    RD_PRIM_POINTS = 0,     /* GS PRIM 0 */
    RD_PRIM_LINES,          /* GS PRIM 1 */
    RD_PRIM_LINE_STRIP,     /* GS PRIM 2 */
    RD_PRIM_TRIANGLES,      /* GS PRIM 3 */
    RD_PRIM_TRIANGLE_STRIP, /* GS PRIM 4 */
    RD_PRIM_TRIANGLE_FAN,   /* GS PRIM 5 */
    RD_PRIM_SPRITES         /* GS PRIM 6: axis-aligned rectangle per two vertices */
} RdPrim;

/* 2D space tags; none transforms a position (the native frame: a GS X is
 * drawn where the game put it, at every aspect).  UI-tagged draws are
 * pre-flipped in mirror mode so they read correctly after the final present
 * flip; the 2D layer's 640 grid lands on the frame's 4:3 columns (2048 -+
 * 256).  WORLD-tagged screen prims came from a CPU projection of world
 * positions.  FULLFRAME marks the game's full-frame items (an identity tag,
 * decided by the game on its layout data: GifPacket.h's gif_FullFrameBegin
 * scope draws them at the frame's width; the posts' rects): Full pixel
 * extends the ones that end a pixel short of an edge. */
typedef enum RdSpace { RD_SPACE_WORLD = 0, RD_SPACE_UI = 1, RD_SPACE_FULLFRAME = 2 } RdSpace;

typedef enum RdStencilMode {
    RD_STENCIL_OFF = 0,
    RD_STENCIL_INCR,         /* shadow strip, sign > 0 */
    RD_STENCIL_DECR,         /* shadow strip, sign < 0 */
    RD_STENCIL_TEST_NONZERO, /* shadow resolve */
    /* the resolve's bit passes, RD_STENCIL_RESOLVE_BIT0 + k for count
     * bit k (0..5): stencil EQUAL with read mask 1 << k */
    RD_STENCIL_RESOLVE_BIT0,
    /* DATE through the stencil (rd_replay_tiler.c rd__replay_date_take; the count
     * leaves bit 6, RD_DATE_STENCIL_BIT, alone): CLEAR writes 0 into bit 6,
     * SET writes 1 where date_stencil_ps keeps the fragment (the
     * destination alpha's MSB), TEST0 and TEST1 pass where bit 6 is 0
     * (DATM 0) or 1 (DATM 1) and write nothing.  A PRIM.AA1 draw under
     * DATE draws each primitive as two draws (rd_replay_aa1.inc
     * aa1DateDraw): TEST0_SET is TEST0 writing 1 into bit 6 where the
     * fragment passes, TEST1_CLR is TEST1 writing 0 there */
    RD_STENCIL_DATE_CLEAR = RD_STENCIL_RESOLVE_BIT0 + 6,
    RD_STENCIL_DATE_SET,
    RD_STENCIL_DATE_TEST0,
    RD_STENCIL_DATE_TEST1,
    RD_STENCIL_DATE_TEST0_SET,
    RD_STENCIL_DATE_TEST1_CLR,
    /* the shadow resolve's A on a disc whose count steps by 8 (rd_shadow.c
     * "The step"): NOTEQUAL 0 under read mask 0x1F, the five bits 8 n mod
     * 256 keeps */
    RD_STENCIL_TEST_NONZERO5,
    /* the shadow tiles (rd_shadow_tile.c): a composite's DATE set-up over
     * the tile mask.  CLEAR2 writes 0 into bits 6 and 7 (the reference 0),
     * TILE_MARK writes 1 into bit 7 (the reference 0x80) where
     * shadow_tile_mark_ps keeps the fragment (a dead tile), SET_T is SET
     * where bit 7 is 0 (EQUAL under read mask 0x80, the reference 0x40),
     * TEST0_T and TEST1_T are TEST0 and TEST1 where bit 7 is 0 too (read
     * mask 0xC0, the reference 0x40: GREATER, 0x40 > s, passes on s = 0
     * alone; EQUAL on s = 0x40 alone); none reads or writes bits 0-5 */
    RD_STENCIL_DATE_CLEAR2,
    RD_STENCIL_TILE_MARK,
    RD_STENCIL_DATE_SET_T,
    RD_STENCIL_DATE_TEST0_T,
    RD_STENCIL_DATE_TEST1_T,
    /* the shadow tiles on DATE's snapshot path (rd_snap_tile.c), bit 7
     * alone, bits 0-6 neither read nor written: CLEAR7 writes 0 into it
     * (the reference 0) over the composites' pass; LIVE7 writes 1 (the
     * reference 0x80) under the live tiles' quads; TEST7 passes where it is
     * 1 (EQUAL under read mask 0x80) and writes nothing: the composite's
     * passes over the live tiles */
    RD_STENCIL_TILE_CLEAR7,
    RD_STENCIL_TILE_LIVE7,
    RD_STENCIL_TILE_TEST7,
    /* the shadow volumes' closed groups (rd_volume_bounds.c): INCR and DECR
     * under the depth bounds test, its range set before each group's draw */
    RD_STENCIL_INCR_DB,
    RD_STENCIL_DECR_DB
} RdStencilMode;

typedef enum RdTargetFormat {
    RD_TFMT_RGBA8 = 0,
    RD_TFMT_RGBA8_INT,
    RD_TFMT_R8,
    RD_TFMT_COUNT
} RdTargetFormat;

/* Named targets that stand in for fixed GS VRAM regions.  Sizes are in GS
 * pixels; the preset scales them. */
typedef enum RdTargetId {
    RD_TARGET_SCENE = 0, /* FBP 0x40 / TBP 0x800: 512 x 512 (PAL) or 512 x 448 (NTSC), with
              depth+stencil */
    RD_TARGET_DISPLAY,   /* FBP 0: 512 x H/2 reduced frame; the only displayed buffer;
                          retained across frames */
    /* the three blur levels of shadow_Draw.  The count itself (FBP 0x142,
     * scene-sized) is a per-frame target, rd_shadow_count_target. */
    RD_TARGET_SHADOW0, /* FBP 0x1C2 / TBP 0x3840: blur level 1, 256 x 256 */
    RD_TARGET_SHADOW1, /* FBP 0x1E2 / TBP 0x3C40: blur level 2, 128 x 128 */
    RD_TARGET_SHADOW2, /* FBP 0x1EA / TBP 0x3D40: blur level 3, 64 x 64 */
    /* staticBlur.c's work buffers after FullScreenEffectBefore (workBase
     * 0x2800, 0x2A00, 0x2E00, 0x3000).  GifPacket.c's decoder also maps
     * FBP 0x160 / TBP 0x2C00 to WORK1 and FBP 0x180 / TBP 0x3000 to WORK2;
     * staticBlur.c does not go through the decoder. */
    RD_TARGET_WORK0,         /* TBP 0x2800 TBW 4: 256 x 128 */
    RD_TARGET_WORK1,         /* TBP 0x2A00 TBW 4: 256 x 256 (256 x 128 is its top half) */
    RD_TARGET_WORK2,         /* TBP 0x2E00 TBW 8: scene-sized flare mask, drawn with SCENE's Z */
    RD_TARGET_WORK3,         /* TBP 0x3000 TBW 4: 256 x 128 eye blur / flare result */
    RD_TARGET_AA0,           /* 256 x 256 anti-alias downsample */
    RD_TARGET_AA1,           /* 128 x 128 */
    RD_TARGET_FEED128,       /* TBP 0x3F00: 128 x 128 aura feedback, persistent across frames */
    RD_TARGET_DATE_SNAPSHOT, /* R8 copy of SCENE alpha MSB, taken when a DATE consumer begins */
    /* appended, so the ids above keep their values in dumps */
    RD_TARGET_AURA_WORK, /* TBP 0x2A00 TBW 8: scene-sized aura buffer (list 8), SCENE's Z */
    RD_TARGET_AURA_TAP,  /* TBP 0x2800 TBW 2: 128 x 128 aura tap buffer */
    RD_TARGET_WORK2_PAD, /* TBP 0x2E00 + W H / 64: fillWork2's 256 x 64 band (never read) */
    /* host only, no GS address: FEED128 as a tick's first present found it,
     * put back at the head of the tick's later presents (rd_interp.c
     * feedback) */
    RD_TARGET_FEED_HELD,
    /* host only: DISPLAY as a tick's first present found
     * it, the previous tick's picture, put back at the head of the tick's
     * later presents when the frame reads DISPLAY (the motion blur; rd_interp.c
     * feedback); DISPLAY's size and scale */
    RD_TARGET_DISPLAY_HELD,
    /* host only: WORK3, the glow the tick's first present pasted, kept for
     * the tick's later presents, which paste it again instead of drawing
     * the glow's chain (rd_glow_hold.c); WORK3's size */
    RD_TARGET_WORK3_HELD,
    RD_TARGET_COUNT
} RdTargetId;

typedef enum RdTexView { RD_VIEW_RGBA = 0, RD_VIEW_RGB24_TA0 = 1, RD_VIEW_DEPTH = 2 } RdTexView;

/* Transform block a draw carries; copied into the frame, so callers may
 * reuse their storage.  Matrices are column-major float[4][4] exactly as the
 * game's VU0 code lays them out (sceVu0FMATRIX). */
typedef struct RdXform {
    float local[16];     /* model to world */
    float localView[16]; /* model to view, as reg_set*MatrixPacket built it; used verbatim */
    float localProj[16]; /* model to GS clip, 4:3; the renderer substitutes its own projection
                 in Enhanced */
} RdXform;

/* Per-material state that the mesh draw applies for each strip range.
 * Built from PObjMaterial.attr by Packet.c and passed at draw time because
 * the dissolve and shadow modes override it per frame. */
typedef struct RdMaterial {
    RdTex tex;     /* id 0 = untextured */
    uint8_t blend; /* RdBlend */
    uint8_t abe;
    uint8_t fba;
    uint8_t wrapS, wrapT; /* RdWrap */
    uint8_t texFn, tcc;
    uint8_t magFilter, minFilter;
    uint8_t mipLevel; /* fixed per texture from TexExt.level */
    uint8_t _pad[2];
    float uvOffset[2]; /* tex_TransTexture's uOfs/vOfs scroll */
} RdMaterial;

typedef struct RdScreenVtx {
    int32_t x, y;    /* GS 12.4 window coordinates */
    uint32_t z;      /* GS Z as the call site wrote it */
    float s, t, q;   /* STQ, or u/v in 12.4 when uvFixed is set on the batch */
    uint8_t rgba[4]; /* GS 0x80 = 1.0 */
} RdScreenVtx;

typedef struct RdWorldVtx {
    float pos[4];
    float st[2];
    uint8_t rgba[4];
} RdWorldVtx;

typedef enum RdPostKind {
    RD_POST_REDUCTION = 0, /* SCENE -> DISPLAY, bilinear, tint, border crop; gsb_Reduction */
    RD_POST_KEEP,          /* DISPLAY drawn back at colour 112; gsb_KeepFrameBuffer */
    RD_POST_FADE,          /* gsb_fade */
    RD_POST_LETTERBOX,     /* gsb_scissorOnDemo: 58-line bars */
    RD_POST_BRIGHTNESS,    /* gsb_controlBrightness */
    RD_POST_FILM_NOISE,    /* gsb_filmNoise */
    RD_POST_AA_DOWNSAMPLE, /* gsb_antiAlias chain step */
    RD_POST_AA_COMPOSITE,
    RD_POST_FOG,            /* fog_DrawFog: depth-indexed LUT (see rd_post) */
    RD_POST_SHADOW_RESOLVE, /* reserved (no caller; rd_post refuses it) */
    RD_POST_BLUR,           /* reserved (no caller; rd_post refuses it) */
    RD_POST_COMPOSITE_FIX,  /* textured quad with LERP_FIX blend (motion blur, DoF planes, flare) */
    RD_POST_COPY,           /* texture-to-texture copy standing in for gif_MoveImage / VRAM grabs */
    RD_POST_PRESENT_BLIT,   /* reserved (no caller; rd_post refuses it) */
    /* one GS sprite of staticBlur.c, drawn in the GS integer arithmetic
     * (see rd_post below); the kind names the effect it belongs to, all
     * six replay alike */
    RD_POST_MOTION_BLUR, /* MotionBlur: DISPLAY as RGB24, H/2 stretched to H, LERP FIX */
    RD_POST_DOF,         /* depthField: SCENE -> WORK1 -> WORK0, six blur passes, four planes */
    RD_POST_FLARE,       /* makeFullScreenFlare* / pasteFullScreenFlare, modes 0 and 1 */
    RD_POST_BLOOM,       /* the same in mode 2 (postEffect 4/5, GLOW: HIGHLIGHT adds Af) */
    RD_POST_AURA,        /* auraInspireBefore/After: AURA_WORK, AURA_TAP, FEED128 feedback */
    RD_POST_EYE_BLUR,    /* eyeBlur: WORK0 -> WORK3, the sun ghosts and tint */
    RD_POST_COUNT
} RdPostKind;

typedef struct RdPostParams {
    RdTarget src, dst;
    RdTexView srcView;
    uint8_t rgba[4]; /* tint / fade / FIX colour */
    uint8_t fix;     /* blend FIX */
    uint8_t blend;   /* RdBlend */
    uint8_t abe;
    uint8_t exactInt;   /* run the GS integer blend in the shader (feedback passes) */
    uint32_t z;         /* GS Z for depth-tested quads (DoF planes, fog far plane) */
    float rect[4];      /* destination rectangle in GS pixels of dst (x, y, w, h) */
    float uv[4];        /* source rectangle in texels of src */
    const uint8_t *lut; /* 256 x RGBA for RD_POST_FOG */
    float scalar[4];    /* kind-specific: fog strength, grain scale, blur offsets */
    uint32_t lines;     /* RD_POST_LETTERBOX bar height, GS lines */
} RdPostParams;

/* RdCamera.cut's value for rd_camera_cut_wall's cut */
#define RD_CAMERA_CUT_WALL 2

typedef struct RdCamera {
    float view[16];
    float proj[16];     /* the game's screen matrix +0xC0 (gsb_SetVSMatrix): the native
                         * projection, the same at every aspect */
    float zoom, aspect; /* vsParam[0]; the display aspect the frame was built for (GsBase.c
                         * gsFrame.aspect; 4/3 in version 9 and older dumps) */
    float nearZ, farZ;
    /* 1 on a camera cut this tick (rd_camera_cut), RD_CAMERA_CUT_WALL when the
     * eye's path from the tick before crossed the stage (rd_camera_cut_wall;
     * dumps from before it hold 0 or 1); either disables interpolation for
     * the frame */
    uint8_t cut;
    /* 1: the port's own free camera drew this tick (photo mode, rd_free_camera):
     * the VU draws keep the triangles with a vertex behind the eye, GPU-clipped
     * (vu_common.hlsli VU_F_BEHIND_EYE); 0 in the game's cameras and in older
     * dumps (the byte was padding, always zero) */
    uint8_t freeCamera;
    /* The camera's picture, the part of its view the frame shows at 4:3,
     * as half-width and half-height in GS pixels about (2048, 2048), for a
     * camera that is not the full screen's: the reflection cameras
     * rd_push_camera records (puddle.c 116, pool.c 128).  0: the full
     * screen's picture, 256 by half the native height (the frame's camera,
     * and every dump from before them: the bytes were padding).  The VU
     * draws recorded under the camera carry it (rd_mesh.c pushVu, RdCmd
     * b[3] and b[6]) into FrameCB (vu_common.hlsli vu_picture_half). */
    uint8_t pictureW, pictureH;
} RdCamera;

typedef enum RdPreset { RD_PRESET_ORIGINAL = 0, RD_PRESET_ENHANCED = 1 } RdPreset;

/* Every display field below applies whatever the preset.  preset is a flag
 * the host derives (RD_PRESET_ORIGINAL when the options are the PS2
 * picture); it decides only the deferred text (rd_present.c), the UI scale
 * (ui_scale_for) and the scene size for sceneScale 0 without a size (the
 * output's box with the Enhanced flag, else the GS size, so a zeroed
 * RdSettings is the PS2 picture). */
typedef struct RdSettings {
    RdPreset preset;
    uint32_t outputWidth, outputHeight; /* window/backbuffer */
    float aspect;                       /* 4/3 .. 20/3 (0, a zeroed RdSettings: 4/3) */
    uint8_t interpolate;                /* uncapped presentation (rd_present), any preset */
    uint8_t mirror;                     /* mirror mode: final blit flips x, UI pre-flipped */
    uint8_t filterUpgrade;   /* RdFilterUpgrade: trilinear/anisotropic with generated mips */
    uint8_t fullHeightScene; /* skip the vertical halving of the reduction pass */
    /* the reduction pass draws the whole frame, with no black border and no
     * wrap at the edge (rd_blur_border.c rd__blur_post_sprite); the picture's box, scale
     * and crop are the same with it off (rd_present.c outputBox,
     * rd__apply_display), which borderMask below masks */
    uint8_t fullPixel;
    uint8_t vsync;
    /* Texture packs ([video] texture_pack, dump_textures): replacements
     * from the pack drawn in place of the game's textures (a true -> false
     * edge set by rd_set_settings puts the originals back when the next
     * frame opens, rdtex_revert_replacements), and each texture the game
     * binds written as a PNG under its PCSX2 name.  Both 0 in a zeroed
     * RdSettings. */
    uint8_t texturePack;
    uint8_t dumpTextures;
    /* [video] effects_depth: the box blit also writes
     * an output-size D32F depth buffer (rd_present.c), the scene's depth at
     * the picture's pixels and 0.0 (far) in the bars, so an effects program
     * hooked into the API (ReShade) finds a depth buffer of the
     * backbuffer's size.  Near 1, far 0 (gs_z_to_depth: the depth grows
     * with GS Z): ReShade's RESHADE_DEPTH_INPUT_IS_REVERSED = 1.  Only
     * with an effects program loaded (rhi_injector_name), never on Android,
     * not under the CRT filter.  0 in a zeroed RdSettings: no depth
     * buffer is written. */
    uint8_t effectsDepth;
    /* Model packs ([video] model_pack, dump_models): replacement models
     * drawn in place of the game's, and each model part saved as glTF.
     * Both 0 in a zeroed RdSettings. */
    uint8_t modelPack;
    uint8_t dumpModels;
    /* The anti-aliasing (RdAntiAlias, [video] anti_aliasing): supersampling
     * multiplies the scene scale and the presenter box-reduces DISPLAY;
     * MSAA draws SCENE's first part of each frame multisampled and resolves
     * it (rd_replay.c, the MSAA epoch).  RD_AA_OFF (0, a zeroed
     * RdSettings) changes nothing anywhere; the host passes OFF under the
     * Original preset, and an MSAA value outside rd_aa_supported_mask()
     * draws as OFF. */
    uint8_t antiAlias;
    /* Downsampling ([video] downsample = "box", issue 149): the scene drawn
     * at the Resolution row's scale (and the supersampling's, measured
     * against the GS grid) is box-averaged to the game's own size, GS
     * pixels, before the presentation, which then draws it as it draws
     * Resolution 1x (rd_present.c rd__present_record).  In force only with
     * a scale or a fixed size above 1x, never with the CRT filter or the
     * "window" resolution (rd__apply_display: g_rd.downsample).  0 in a
     * zeroed RdSettings: off, nothing changes */
    uint8_t downsample;
    /* Upscaling (RdUpscale, [video] upscaling = "fsr1", issue 99): AMD
     * FidelityFX Super Resolution 1.0 at the present, EASU then RCAS
     * (rd_fsr1.c), where the picture has fewer texels than the presentation
     * box on both axes (1x, or after Downsampling), never under the CRT
     * filter or at the "window" resolution.  upscaleSharpness 0..100 (the
     * host's default 80): RCAS's stops 2 (1 - s / 100), half a stop softer
     * past 2x a side.  0 in a zeroed RdSettings: off, nothing changes */
    uint8_t upscale;
    uint8_t upscaleSharpness;
    /* The Upscaling quality row ([video] upscaling_quality, RdUpscaleQuality),
     * FSR 3.1's starting ratio 1.0 / 1.5 / 1.7 / 2.0 (rd_upscale_temporal.c).
     * FSR 3.1 (RD_UPSCALE_FSR3) is off under the CRT filter and while
     * downsample is on, MSAA and SSAA are off while it runs, and at the
     * Original preset's 1x only Native AA applies.  0 in a zeroed
     * RdSettings: Native AA */
    uint8_t upscaleQuality;
    /* A temporal upscaler (rd_upscale.h; FSR 3.1 by Upscaling, or [dev] upscale_test):
     * the Resolution row is the display's scale and the scene is drawn at it
     * over the upscaler's ratio.  Resolution "auto" keeps the display at the
     * window and steps this cap on the scene's vertical scale down instead
     * (the host, window_host.c video_settings).  0 in a zeroed RdSettings:
     * no cap */
    float upscaleRenderCap;
    /* Full pixel off in the game (the host sets it with fullPixel 0): the
     * picture is Full pixel on's, the reduction drawing the whole frame as
     * above (rd_replay.c), and the presenter draws the game's border over
     * it as a black mask at the picture's own scale (rd_present.c
     * rd__border_mask: 2 GS columns at the sides, the reduction's rows at
     * the top and bottom), as the PS2's reduction scissor hid the picture's
     * edge.  Only on a cropped frame (rd__frame_cropped: 16:9 and the
     * other aspects whose exact width is under gsW, where the crop cuts the
     * game's own border away); at 4:3 and wherever the frame is its exact
     * width (48:9) it changes nothing, the GS's own border shown as on the
     * PS2.  0 in a zeroed RdSettings: the reduction keeps its recorded
     * scissor, DISPLAY's border is the GS's own (the tests' PS2 models,
     * the replay tool without --border-mask); ignored with fullPixel. */
    uint8_t borderMask;
    /* Motion blur: Smooth ([video] effect_motion_blur_mode = "smooth" with
     * effect_motion_blur on).  The motion blur's sprite (staticBlur.c
     * MotionBlur) reads an accumulator of the scenes of every present
     * instead of the DISPLAY the tick started from, and its FIX is spread
     * over the tick's presents (rd_blur_smooth.c): the same length of
     * trail, moved on at every present.  0 in a zeroed RdSettings: the
     * game's own (Original), as before this option; the replay tool's
     * --motion-blur smooth sets it */
    uint8_t motionBlurSmooth;
    /* Options > Effects > Motion blur strength ([video]
     * effect_motion_blur_strength, 10..100 in tens).  The motion blur's
     * sprite is drawn with FIX x motionBlurStrength / 100 rounded in place of
     * the game's FIX, under Original and Smooth alike (Smooth spreads that
     * FIX over the tick's presents): the trail fades faster below 100
     * (rd_blur_smooth.c rd__blur_strength_fix, rd_blur_border.c
     * rd__blur_post_sprite).  0 in a zeroed RdSettings, and 100 or more: the
     * game's own FIX, as before this option */
    uint8_t motionBlurStrength;
    /* Glow between frames: Smooth ([video] effect_glow_mode = "smooth" with
     * effect_glow on).  Above Frame rate Original the glow's chain
     * (rd_glow_hold.c) is drawn again at every present instead of the
     * tick's first present's glow pasted.  0 in a zeroed RdSettings: the
     * glow held, as before this option.  An explicit ICO_RD_GLOW_REDRAW
     * ([dev] glow_redraw) wins over it. */
    uint8_t glowSmooth;
    /* Options > Picture: Gamma, Picture brightness, Contrast, Saturation
     * ([video] gamma, brightness, contrast, saturation; 1..100).  The
     * colour adjustment of PCSX2's shade boost (port/shaders/tone.hlsli),
     * each value / 50 its factor, applied to the finished picture in the
     * present's box blit, or to the CRT filter's source before the filter
     * (rd_present.c rd__tone_active, rd__tone_params).  50 is the game's
     * picture; 0 (a zeroed RdSettings) reads as 50, so the present is the
     * PS2 picture's byte for byte and its box blit keeps blit_ps while
     * every value is 0 or 50.  Not the movies (they draw their own box). */
    uint8_t toneGamma, toneBrightness, toneContrast, toneSaturation;
    /* The internal scene resolution, in texels: the scene's
     * texture is sceneWidth x sceneHeight (GS coordinates unchanged); 0 x 0
     * with sceneScale 0 = the presentation box in the window under the
     * Enhanced flag, else the GS size. */
    uint32_t sceneWidth, sceneHeight;
    /* > 0: the scene's texture is this factor of the GS size instead, both
     * ways (the GS size is the native frame's, as wide as the aspect asks),
     * e.g. 2 */
    float sceneScale;
    /* The CRT filter (rd_crt.c): a present-time pass in either preset that
     * replaces the box blit and never touches SCENE or DISPLAY.  crtMode
     * RD_CRT_OFF (0, a zeroed RdSettings) presents with the plain box blit;
     * crtStrength 0..1 lerps the filtered picture against the plain one (0
     * presents as off).  The five overrides are the config-only crt_* keys,
     * each < 0 for the mode's own value (rd_crt_settings sets them so). */
    uint8_t crtMode;
    uint8_t _crtPad[3];
    float crtStrength;
    float crtScanlines, crtMask, crtHalation, crtBloom, crtCurvature;
} RdSettings;

/* RdSettings.crtMode: what each imitates */
typedef enum RdCrtMode {
    RD_CRT_OFF = 0,
    RD_CRT_SCANLINES = 1, /* scanlines alone: no mask, no glow, flat */
    RD_CRT_CONSUMER = 2,  /* a consumer television: slot mask, glow, curved */
    RD_CRT_TRINITRON = 3, /* an aperture grille set: stripes, cylindrical */
    RD_CRT_PVM = 4,       /* a studio monitor: grille, dark gaps, sharp, flat */
    RD_CRT_SHADOW = 5,    /* a shadow-mask set: dot triads in a delta */
    RD_CRT_MODE_COUNT
} RdCrtMode;

/* Sets s's CRT fields: the mode, the strength (clamped to 0..1) and every
 * override to "the mode's own" (-1). */
void rd_crt_settings(RdSettings *s, RdCrtMode mode, float strength);

/* RdSettings.upscale.  RD_UPSCALE_FSR3 is FSR 3.1, the temporal upscaler: it
 * runs only where rd_upscale_temporal_supported(), else drawn as
 * RD_UPSCALE_OFF */
typedef enum RdUpscale {
    RD_UPSCALE_OFF = 0,
    RD_UPSCALE_FSR1 = 1, /* FSR 1.0: EASU + RCAS at the present (rd_fsr1.c) */
    RD_UPSCALE_FSR3 = 2,
    RD_UPSCALE_COUNT
} RdUpscale;

/* RdSettings.upscaleQuality: FSR 3.1's ratios 1.0 / 1.5 / 1.7 / 2.0 */
typedef enum RdUpscaleQuality {
    RD_UPSCALE_Q_NATIVE = 0,
    RD_UPSCALE_Q_QUALITY = 1,
    RD_UPSCALE_Q_BALANCED = 2,
    RD_UPSCALE_Q_PERFORMANCE = 3,
    RD_UPSCALE_Q_COUNT
} RdUpscaleQuality;

/* Whether the device can run FSR 3.1 (rd_fsr3.c): a build with the
 * FidelityFX SDK (ICO_FFX) on Vulkan 1.2 with the compute capabilities and
 * the FidelityFX extensions; false elsewhere, logging why once.  The Options
 * page offers the value only when this is true. */
bool rd_upscale_temporal_supported(void);
/* True when FSR 3.1 is in force, so MSAA and SSAA are drawn off (the
 * Anti-aliasing row says "(off: FSR 3.1)") */
bool rd_aa_off_for_temporal(void);

/* RdSettings.antiAlias */
typedef enum RdAntiAlias {
    RD_AA_OFF = 0,
    RD_AA_SSAA2 = 1, /* the scene at 2x the Resolution row's scale, box-reduced */
    RD_AA_SSAA4 = 2, /* 4x */
    RD_AA_MSAA2 = 3, /* SCENE multisampled, 2 samples */
    RD_AA_MSAA4 = 4,
    RD_AA_MSAA8 = 5,
    RD_AA_COUNT
} RdAntiAlias;

/* The RdAntiAlias values this device can draw, a bit (1u << value) each:
 * RD_AA_OFF and the supersampling values always; RD_AA_MSAAn when the RHI
 * reports n samples for every SCENE format (RhiLimits.msaaCounts) and can
 * sample depth (RhiLimits.depthSampled); MSAA8 never on a tile-based GPU.
 * The device's capability only: the fog's path never changes it (see
 * rd_aa_msaa_blocked).  Before rd_init (no device): OFF and the
 * supersampling values only. */
uint32_t rd_aa_supported_mask(void);
/* True when an MSAA value is asked for and can be drawn by the device, but
 * no way of reading the multisampled depth passed the fog's self-test on
 * the MSAA scene: the renderer draws without MSAA (rd__aa_mode). */
bool rd_aa_msaa_blocked(void);
/* The sample count of an RdAntiAlias value: 2, 4 or 8 for MSAA, else 1 */
uint32_t rd_aa_samples(int antiAlias);

/* RdSettings.filterUpgrade */
typedef enum RdFilterUpgrade {
    RD_FILTER_UPGRADE_OFF = 0, /* per texture as authored (Original) */
    RD_FILTER_UPGRADE_TRILINEAR = 1,
    RD_FILTER_UPGRADE_ANISOTROPIC = 2
} RdFilterUpgrade;

/* ------------------------------------------------------------ lifecycle */

/* gsb_InitGSSystem / gsb_Init: creates the named targets for the given GS
 * scene size (512x512 PAL, 512x448 NTSC) and loads the shaders.  Returns
 * false if the RHI lacks stencil wrap (a device without dual-source
 * blending is not refused: rd blends in two passes, rd_set_no_dual). */
bool rd_init(uint32_t gsWidth, uint32_t gsHeight, const RdSettings *settings, void *sdlWindow);
void rd_shutdown(void);
/* The renderer swapped in the process (port/platform/window_switch.c):
 * rd_suspend is rd_shutdown keeping what the game set up on the renderer
 * and does not set again (the scene size, the GS state between frames, the
 * frame numbers, the mirror mode, the VU lists' resident programs) and
 * forgetting the texture cache's entries; rd_resume is rd_init at the kept
 * scene size with that state put back (false: not started, the state kept
 * for another try).  The game's own textures and meshes are made again on
 * their next draw. */
void rd_suspend(void);
bool rd_resume(const RdSettings *settings, void *sdlWindow);
/* After rd_resume and what the caller runs on the new renderer before the
 * game goes on (the self-tests, the pipeline set): a frame the game had
 * open at rd_suspend is open again, so the rest of the game's tick records
 * into it (its temporary targets freed with it) instead of being dropped
 * outside a frame; its start went with the renderer before, so it is closed
 * without a picture (its rd_end_frame discards it).  Nothing when no frame
 * was open. */
void rd_resume_frame(void);
/* gsb_Init on a 50/60 Hz switch (kanbanBoot's gsResetFunc) recreates the
 * scene-sized targets. */
void rd_reset_scene(uint32_t gsWidth, uint32_t gsHeight);
/* Settings menu: applies at the next rd_begin_frame. */
void rd_set_settings(const RdSettings *settings);
/* The output size the scene is made for (Auto aspect's box, the "window"
 * resolution, supersampling): another one than the output's while a window
 * is being resized, whose picture is drawn at the size in use and scaled to
 * the output until it settles.  0: the output's.  Comes into force with the
 * settings given after it (rd_init, rd_set_settings).  Not in RdSettings,
 * whose size the save states' code tables hold
 * (port/state_legacy/README.md). */
void rd_set_layout_size(uint32_t width, uint32_t height);
/* Before rd_init: the fallback's program entries take the plain variants
 * (issue 107; docs/port/PIPELINES.md, "The fallback entries"), reason saying
 * why for the log; NULL clears it; ICO_RD_VU_EXTENDED=1 overrides it.  No
 * caller in the tree: the window's went with [dev] vu_plain_only, which is
 * read and ignored (port/platform/host_config.c retired_dev). */
void rd_set_vu_plain_only(const char *reason);
/* Whether the run draws every VU draw with the plain variants (after
 * rd_init), and why (NULL when it does not) */
const char *rd_vu_plain_only(void);
/* Before rd_init: the run draws without the VU vertex pre-pass
 * (docs/port/PIPELINES.md, "The vertex pre-pass"), reason saying why for the
 * log ("for this start: the last start ended while the graphics driver
 * compiled its pipelines"); NULL clears it.  The host calls it after a
 * start that ended inside the pre-pass's compile and in a restart whose
 * step draws without it (window_host.c, startup_retry.h). */
void rd_set_vu_prepass_off(const char *reason);
/* Before rd_init, or after it and before the start-up set (the host reads
 * the device's name and driver from the device rd_init made): the run
 * never makes the sprite planes builds (the
 * screen-prim triangles' exact planes, rd_screen_planes.c), reason saying
 * why for the log ("the driver hung creating them on 2026-10-30, compiler
 * E031.41.03.47"); NULL or "" clears it.  Those triangles draw through the
 * plain sprite builds (the GPU's interpolation of their corners:
 * byte-identical on the dumps measured, a level apart possible at a
 * fractional scale; docs/port/WORK_BUFFERS.md "Without the sprite
 * planes"), which the start-up set holds instead, and none of the
 * family is created on first use.  The host calls it from [dev]
 * pipeline_skip (issue 161, port/platform/pipeline_skip.h);
 * ICO_RD_NO_SPRITE_PLANES=1 does the same for the tests. */
void rd_set_sprite_planes_off(const char *reason);
/* Whether the run draws without the sprite planes builds (after rd_init) */
bool rd_sprite_planes_off(void);

/* How the start-up pipeline set is made (rd_precreate_pipelines;
 * docs/port/PIPELINES.md "The start-up set"): the batch size, the worker
 * threads (0: the backend's choice), the process-memory growth in MB past
 * which the set stops and the rest is made on first use (0: no bound), and
 * whether the pipeline cache is written after every batch.  Zero fields
 * are the defaults; the window sets it from the device profile before
 * rd_precreate_pipelines. */
typedef struct RdPipelineSetPolicy {
    uint32_t batch;
    uint32_t maxThreads;
    uint32_t memoryBudgetMB;
    bool cacheEachBatch;
} RdPipelineSetPolicy;

void rd_set_pipeline_policy(const RdPipelineSetPolicy *p);
const RdPipelineSetPolicy *rd_pipeline_policy(void);
/* the careful values (batch 8, one worker thread, a 128 MB budget, the cache
 * after each batch) for a device of RhiLimits.carefulPipelines */
const RdPipelineSetPolicy *rd_pipeline_policy_careful(void);
/* Whether the run draws with the VU vertex pre-pass now (after rd_init and
 * rd_vuprepass_selftest; false too while its timing in play has it off,
 * rd_pp_judge.h) */
bool rd_vu_prepass_on(void);
/* and whether a picture's replay was drawn with it */
struct RdPerfRecord;
bool rd_vu_prepass_of(const struct RdPerfRecord *r);
/* the way the 3D scenes are drawn where the game times the two in play, for the
 * pause menu's line (rd_pp_judge.h RdPpWay): 0 not timed on this device, 1
 * directly and not timed yet, 2 directly, the quicker, 3 in two steps, the
 * quicker, 4 directly, timed with no clear difference, 5 directly, with no
 * answer and nothing timed any more; any thread */
int rd_scene_way(void);
/* How the VU pre-pass writes its record this run (rd_vu_record.h):
 * "stores" (the vertex shaders store it), "compute" (compute dispatches
 * store it) or "targets" (render targets and copies) */
const char *rd_vu_record_mode(void);
/* The window's 10 s VU line's share of shared vertices (rd_vu_share.h):
 * "; shared vertices: T triangles, S vertex invocations saved (P % of the
 * draws')" a picture over the n pictures since the last call, whose counts
 * it takes back to zero; the length written */
size_t rd_vu_share_text(char *out, size_t cap, unsigned n);
/* The same line's clause of the zero-area cull (rd_vu_zero.h): "; zero-area
 * cull: D draws a picture culling, T triangles in culling draws (how many
 * it removed is not measured); refused a picture: ...;
 * checked P pictures: C of S triangle slots culled, M differ", or
 * "; zero-area cull held|off (why)"; the block's counts back to zero */
size_t rd_vu_zero_text(char *out, size_t cap, unsigned n);
/* The buffer that clause needs at most (the window's VU line): every
 * refusal reason, the shared lists and the self-test block's checked
 * pictures, with seven-digit counts (rd_vu_zero_test) */
#define RD_VU_ZERO_TEXT_MAX 480
/* And the discard-free twins' (rd_nodiscard.h): "; discard-free twins: D
 * draws a picture through them (R refused a picture: plane p, DATE d, band
 * b, alpha a, clipped c, not made yet u, timed without them t)", "" while
 * held or off from the start; the block's counts back to zero */
size_t rd_nd_text(char *out, size_t cap, unsigned n);
/* And the fast pixel build's (rd_fastps.h): "; fast pixel build: P passes a
 * picture through it, T triangles (R refused a picture: ...)" */
size_t rd_fps_text(char *out, size_t cap, unsigned n);
/* And the one-pass blend's (rd_onepass.h): "; one-pass blend (...): P pairs
 * a picture in one pass (Q of code 36), ... (R pairs kept two-pass a
 * picture: ...)" */
size_t rd_op_text(char *out, size_t cap, unsigned n);
/* The record written without render targets (stores or compute: a device
 * loss takes the restart's losstargets step first, startup_retry.h
 * StartupRetryRun.storesWereOn) */
bool rd_vu_record_buffered(void);
/* The frames whose pre-pass [dev] vu_prepass_min skipped since the last
 * call (the window's 10 s VU line), the threshold in *minSlots and the
 * most slots one of them had in *maxSlots (either may be NULL) */
uint32_t rd_vu_prepass_skips(uint32_t *minSlots, uint32_t *maxSlots);
const RdSettings *rd_get_settings(void);
/* The scene's scale in force (rd_present.c
 * rd__apply_display, from the settings applied at the last rd_begin_frame):
 * the scene-class targets' texels per GS pixel across and down, the same
 * at every aspect (the GS frame is as wide as the aspect asks) and both
 * ways but under the Window resolution; 1 x 1 before rd_init, at 1x and
 * under the CRT filter.  The menus' text strips are rasterised to it
 * (port/ui/menu_font.c). */
void rd_get_scene_scale(float *sx, float *sy);

/* The scene's vertical scale (a whole number, rounded down) when it is below
 * the scale the settings asked for, because the GPU's size limit held it
 * (rd_present.c rd__apply_display) or its memory could not hold the targets
 * and they were made smaller (rd_core.c createNamedTargets, and a later
 * allocation that failed); 0 when they are as asked.  The
 * Resolution row shows it after the asked scale, "16x (8x)". */
int rd_scene_scale_lowered(void);

/* A temporal upscaler's ratio, the display scale over the scene's (1..3),
 * while one is asked (rd_upscale.h: Upscaling = FSR 3.1 in force, or [dev]
 * upscale_test) and the CRT filter is off; 0 otherwise.  The host divides
 * Auto's window scale by it, so Auto's steps lower the scene below the
 * window (RdSettings.upscaleRenderCap). */
float rd_upscale_ratio(void);
/* The same for settings about to be sent (the host's Auto, before
 * rd_set_settings): FSR 3.1 in force for st (crt: the CRT filter on) at a
 * display scale of displayScale, or [dev] upscale_test's ratio; 0 when
 * neither */
float rd_upscale_ratio_of(const RdSettings *st, bool crt, float displayScale);

/* gsb_SetGsDefault / dl_Swap at the start of a tick: clears the 13 lists and
 * records the per-list defaults listed above. */
void rd_begin_frame(void);
/* dl_Swap: closes the frame.  keep != 0 replays lists 11..12 only (fbKeep).
 * Hands the RdFrame to the presenter; returns immediately. */
void rd_end_frame(int keep);
/* Frame rate Original with the render thread: the frame after the one
 * rd_end_frame closed is open and its head recorded; the closed frame's
 * picture, kept back until now, is handed over (rd_thread.h "the next
 * frame").  The game's scheduler calls it after each flip.  Without the call
 * the next pictures are handed over at the close; elsewhere it does nothing. */
void rd_frame_go(void);
/* Where the GPU work the game's calls cause runs (rd_end_frame's replay and
 * present with interpolation off, rd_begin_frame's target re-creation, the
 * FMV picture's present).  The game calls rd from a fiber with a 256 KB
 * stack; the driver (pipeline creation, present) may need far more.  The
 * window build sets
 * call to ico_sched_call_on_host, which runs fn(arg) on the host stack in
 * the host FP mode and returns; NULL (the default, tests and tools) calls
 * fn directly. */
typedef void (*RdHostCall)(void (*fn)(void *arg), void *arg);
/* The Vulkan pipeline cache file's name for this build's shaders,
 * "pipelines-<16 hex digits>.vkcache" (rd_cache_name.h: every module of
 * the embedded table by name, stage, length and XXH3-64, and
 * RD_PIPELINE_CACHE_FORMAT; not the build), into out (at least 35
 * bytes; 0, or -1 with out "" when it is shorter).  Needs no device: the
 * window names the file before rd_init.  The key is made once a run. */
int rd_pipeline_cache_file(char *out, size_t cap);
/* Creates every pipeline of the reachable set (rd__enumerate_reachable) now,
 * so the first frames that use them do not stall on the driver's pipeline
 * compile; logs the count, the time, the compiles and the threads.  The keys
 * go to rhi_create_pipelines in batches of up to 32 (the driver compiles a
 * batch on worker threads; a batch holds keys with a destination read or
 * keys without, never both).  The window calls it after rd_init; the tests
 * do not.  Returns the number created. */
uint32_t rd_precreate_pipelines(void);
/* Progress of rd_precreate_pipelines: fn(ctx, done, total) is called with
 * (0, total) before the first pipeline, while a batch compiles (about every
 * 50 ms, with the pipelines finished so far) and between two batches, with
 * done never going down and below total, and (total, total) once at the
 * end of a set that went to its end (a start-up set stopped early by its
 * budget or the memory size rule ends without it: the window closes it
 * with rd_precreate_pipelines' count, issue 215); on the calling thread.  fn may present a frame (the window draws its
 * start-up screen from it); that present asks the pipeline cache for its
 * own few pipelines, which are created at once and found again afterwards,
 * so the call is safe from inside the loop.  A nonzero return stops the set
 * after the batch in flight (the game is closing): the rest is created as
 * the frames need it, and the last call is not made.  NULL clears it.
 * Kept across calls until cleared. */
typedef int (*RdPipelineProgressFn)(void *ctx, uint32_t done, uint32_t total);
void rd_set_pipeline_progress(RdPipelineProgressFn fn, void *ctx);
/* The progress function of a display change (a preset, resolution or
 * aspect change while the game runs): rd_begin_frame makes the pipelines
 * the new state reaches and the start-up set did not hold (a fractional
 * scale's no-planes twins among them) before the frame replays, in batches
 * on the driver's threads, calling fn(ctx, done, total) as
 * rd_set_pipeline_progress's function is called, on the thread that
 * applies the settings (the game's step, on the host stack).  The window
 * shows its "Changing the display" screen from it and takes the window's
 * events.  The checks the new state asks for follow under the same count,
 * one step each, and its last call (done == total) comes after them.  NULL
 * (the default): the batches run without one.  Kept until cleared. */
void rd_set_display_progress(RdPipelineProgressFn fn, void *ctx);
/* Inside that function's first call (done == 0): true where the next step
 * may hold the whole device still for seconds (a virtual graphics device
 * compiling a program, RhiLimits.firstDrawCompiles), so a screen that waits
 * to see whether the change is quick has to be drawn at once. */
bool rd_display_progress_now(void);
/* Inside that function's first call: how long the change is expected to take,
 * in ms, from what is about to run and what each piece took when it last ran
 * here; 0 also where nothing was measured yet.  *known (may be NULL): this
 * renderer was at the new size under the new settings before, so its checks
 * and pipelines are kept and the change is quick (rd_change_plan.h). */
double rd_display_expected_ms(bool *known);
/* How long the last display change that made the targets again held the game,
 * in ms: from its settings to its last check, on this renderer; below 0 with
 * none yet.  The game's thread. */
double rd_display_change_ms(void);
/* The time every display change held the game since the last call, in ns.  The
 * game's thread: the window takes it out of its pace. */
uint64_t rd_display_change_take_ns(void);
/* The longest single compile of the start-up set so far, in ms, as the
 * worker measured it (updated after each batch; 0 before the first). */
float rd_precreate_longest_ms(void);
/* What the renderer is asking the graphics driver for, as one line, for
 * a crash report (the window passes diag_host.h's activity note): fn(note)
 * before each pipeline creation ("creating pipeline program 3 blend 0 vs 4
 * fs 5 fmt 1/8 msaa 0 dst 0"), for each batch of rd_precreate_pipelines
 * while it compiles ("creating pipelines 321-352 of 702: <first key> to
 * <last key>", the range counting the set's keys the batch went over),
 * between two batches ("creating the start-up pipelines (353 of 702)"),
 * fn(NULL) when the step is over.  NULL (the default): nothing. */
typedef void (*RdActivityFn)(const char *note);
void rd_set_activity_fn(RdActivityFn fn);
/* A start-up batch done (issue 107 for the VU batches, issues 93 and 107
 * for the 2D ones): fn(line) with its compile times, the process's memory
 * and the pipeline cache's size after it ("VU batch 329-360 of 702
 * (extended, compiler E031.41.03.47): 32 pipelines 0.41-2.10 s, mean 1.29
 * s, 12.3 s on 4 threads; memory 185 MB (most 194 MB), pipeline cache 3104
 * KB; vu_prelit_vs 50325 words 9801 instructions: 8 x 1.10-2.10 s mean
 * 1.62 s; ...", a 2D batch "2D batch 193-224 of 527 (compiler ...): ...;
 * slowest 0.21 s program ... (font_sheet_ps ...)"), and a lazy batch's
 * line the same way (rd_pipelines_lazy: "lazy batch 3, pipelines 41-57 of
 * this run ..."), the window passing it to the activity file (diag_host.h
 * ico_diag_startup_activity_batch); the log also gets the line, a set's
 * with each pipeline's time ("rd: pipelines: compiled ...; each (s): 1.10
 * 1.22 ...").  NULL (the default): the log line only. */
void rd_set_batch_fn(RdActivityFn fn);
/* The process's resident memory and its peak in KB for the batches' lines
 * (diag_host.h ico_diag_process_memory: 0 when known).  NULL (the
 * default): "memory unknown". */
typedef int (*RdMemoryFn)(long *rssKb, long *peakKb);
void rd_set_memory_fn(RdMemoryFn fn);
/* The system's memory for a start-up batch's log line (issue 215,
 * port/platform/mem_watch.h mem_watch_batch_clause): fn(first, last, total,
 * out, size) is asked after each batch and returns nonzero with "free 5059
 * MB (-2190 since the set began), file cache 2104, ..." in out when the
 * line carries it ("; system: ..." before the pipelines' times; not in the
 * activity file's copy).  NULL (the default): none. */
typedef int (*RdMemoryClauseFn)(uint32_t first, uint32_t last, uint32_t total, char *out,
                                size_t size);
void rd_set_memory_clause_fn(RdMemoryClauseFn fn);
/* Whether the system reported low memory (issue 128; diag_host.h
 * ico_diag_low_memory_stop: Android's onTrimMemory "running critical"):
 * fn(why, size) returns nonzero with the level's name in why.  The
 * start-up set (rd_precreate_pipelines, under any policy) asks it after
 * each batch and stops there on a yes, the pipeline cache written as after
 * any batch and the rest made on first use (rd_pipelines_lazy: "no
 * start-up set (memory budget: the system reported low memory (running
 * critical) after 147 of 568 keys; the rest is made as the game needs
 * it)"); a batch in flight is not cut (the careful policy's batches are 8
 * pipelines on one thread).  NULL (the default): never asked. */
typedef int (*RdLowMemoryFn)(char *why, size_t size);
void rd_set_low_memory_fn(RdLowMemoryFn fn);

/* The start-up set sized by the device's own memory fall (issue 215;
 * port/platform/set_size.h, docs/port/PIPELINES.md "Sized by the memory
 * fall").  rd_precreate_pipelines asks fn before each batch with the set's
 * counts by family ([0] 2D: every pipeline without a VU vertex shader; [1]
 * VU): the pipelines made so far, those not made yet from the next on, the
 * family of the next one not stopped (-1 none), play's known need not made
 * yet (rd_vu_rec_early.h rd_set_size_need) and the next pipeline's place.
 * fn returns the families stopped (bit 1 << family): their keys are left to
 * first use from then on, and when every family with keys left is stopped
 * the set stops there (the rest made on first use, rd_pipelines_lazy with
 * "the start-up set sized by the device's memory fall: <why>"); a set that
 * skipped keys of a stopped family stops the same way at its end.  The stop
 * is the set's own: no low-memory stop, so the window keeps no resume
 * record for it.  NULL (the default): never asked. */
typedef struct RdSetSizeAsk {
    uint32_t made[2], left[2];
    int next;
    bool begin; /* the set's first ask */
    uint64_t needRecordBytes, needArenaBytes;
    /* the same made already (out of the free memory before the set read it) */
    uint64_t madeRecordBytes, madeArenaBytes;
    uint32_t place, total;
} RdSetSizeAsk;

typedef unsigned (*RdSetSizeFn)(const RdSetSizeAsk *ask, char *why, size_t size);
void rd_set_set_size_fn(RdSetSizeFn fn);
/* The pipelines made on first use after the start-up set (rd__get_pipeline,
 * the lazy path's included; any thread): those since the last call and
 * the longest of them in ms (taken: the next call starts from 0), and the
 * run's count.  The window's 10 s memory line (window_lines.c). */
void rd_pipelines_first_use_take(uint32_t *block, float *longestMs, uint32_t *run);
/* The start-up set resumed where an earlier start's stopped for memory
 * (issue 123; port/platform/pipe_resume.h, docs/port/PIPELINES.md "Stop
 * and resume"): the window calls it before rd_precreate_pipelines.  at is
 * the first pipeline not made, in the set's order as rd_precreate_pipelines
 * makes it (the careful set's sprite planes builds last); a value at or past
 * the set's size starts from the first.  batch caps the set's batches (0:
 * half of the policy's batch, at least 4).  skipBefore: the pipelines before
 * at are left to first use (this shader set's pipeline cache file was
 * loaded: the driver answers them from it), the progress counting the rest
 * only; else they are made after the rest (the set from at to its end, then
 * from its first to at), the progress counting the whole set.  One call
 * covers the next rd_precreate_pipelines only; the line "pipelines: the
 * start-up set resumes at pipeline N of M ..." says what it did. */
void rd_set_pipeline_resume(uint32_t at, uint32_t batch, bool skipBefore);

/* Where the last rd_precreate_pipelines stopped when its policy's bound or
 * the low-memory function stopped it (the rest made on first use): true
 * with at the first pipeline not made in the set's order (the resume's
 * rotation undone), total the set's size, batch the batch it made them in,
 * why the stop's words (rd_pipelines_lazy's); false when it made the whole
 * set or was not run (out zeroed). */
typedef struct RdPipelineSetStop {
    uint32_t at, total, batch;
    char why[256];
} RdPipelineSetStop;

bool rd_pipeline_set_stop(RdPipelineSetStop *out);
/* No start-up set (issues 93 and 107; docs/port/PIPELINES.md, "The start-up
 * set"): the window calls it instead of rd_precreate_pipelines, why saying
 * why ("on this device (Adreno 740, issues 93 and 107)", "by the settings
 * ([dev] pipeline_set = \"lazy\")", ...), logged as "rd: pipelines: no
 * start-up set <why>: pipelines are made as the game needs them" with the
 * pipeline cache's size.  Each pipeline is then made when a frame first
 * needs it, and those creations are counted into batches that
 * rd_pipelines_lazy_tick closes: the pipeline cache written to its file
 * (rhi_pipeline_cache_save, its size logged), the batch's line to the log
 * and to rd_set_batch_fn. */
void rd_pipelines_lazy(const char *why);
/* Whether the run makes its pipelines on first use (rd_pipelines_lazy was
 * called: by the window, or by rd_precreate_pipelines when the careful
 * policy's budget stopped the set). */
bool rd_pipelines_lazy_on(void);
/* Once a frame (the window's pump), on the thread that draws: closes the
 * open lazy batch once no pipeline was made for 0.5 s or 2 s after its
 * first.  Nothing outside rd_pipelines_lazy's runs. */
void rd_pipelines_lazy_tick(void);
/* The background finisher (port/render/rd_pipe_finish.h; docs/port/
 * PIPELINES.md "The background finisher"): after rd_precreate_pipelines
 * stopped the set at the free-memory floor (the low-memory function said
 * yes for the floor, not for the system's signal), the window calls it so
 * the set's keys not made yet are compiled in the background instead of
 * on first use: one batch of RD_FINISH_BATCH at a time, on
 * RD_FINISH_THREADS pipeline threads at low priority
 * (rhi_create_pipelines_begin), begun and taken after a picture on the
 * thread that draws (the render thread), the memory function asked before
 * each batch (2: the system's signal, the finisher ends; 1: under the
 * floor, asked again RD_FINISH_FLOOR_MS later), no batch begun while a
 * late step or a slow picture holds it (rd_pipelines_background_hold).
 * A draw that needs a key the finisher has not made yet still makes it on
 * the spot.  Logs "pipelines: the stopped set resumes in the background (N
 * left: ...)", each batch as the set's ("compiled background VU batch
 * 290-321 of 1196 ..."), and its end.  Returns the keys left (0: nothing
 * to finish, or the backend has no background creation: then not started,
 * logged).  The game thread, before the render thread starts. */
typedef int (*RdBackgroundMemoryFn)(char *why, size_t size);
uint32_t rd_pipelines_background_start(RdBackgroundMemoryFn memory);
/* The skinned draws' bone-block check's own background compiles (its c2
 * variant's three pipelines and its box checks', rd_vu_skin_check.c; issue
 * 163) under issue 161's rule as the finisher above: memory asked before
 * each (2: none for the rest of the run; 1: not now), one at a time;
 * noBackground non-NULL (the start-up set stopped for memory on Qualcomm's
 * own driver: window_pipe_finish.c) carefully: each begun only above the
 * floor and 2 s after the last (issue 123, v0.11.3: before, none at all),
 * its words in the one line that says so.  Until a pipeline exists its part
 * of the check is not drawn.
 * The window, before the render thread starts; without a call (the tests,
 * the tool) every compile may begin. */
void rd_vu_skin_background(RdBackgroundMemoryFn memory, const char *noBackground);

/* Issue 217 (v0.11.10): on a tile-based phone GPU (the device table's
 * SKIN_AS_BEFORE) none of the check's own pipelines is compiled at all,
 * with or without noBackground, said in one line. */
/* The check's counts this run (any thread: relaxed atomics, kept across a
 * renderer's restart), for the last-run record and the report (port/platform
 * window_pipe_finish.c hands them to last_run.h): on (its start line said
 * on), phone (on, on a tile-based phone GPU), the checks drawn, the box
 * checks drawn, the twins drawn, and its own pipelines begun (background or
 * at once: c2's, column 3's, the box checks', twin C's) */
typedef struct RdSkinRunCounts {
    int on, phone;
    uint64_t checks, boxDrawn, twinsDrawn, pipesBegun;
} RdSkinRunCounts;

void rd_vu_skin_run_counts(RdSkinRunCounts *out);
/* A late game step or a slow picture: no background batch begins for
 * RD_FINISH_HOLD_MS (a batch in flight goes on).  Any thread. */
void rd_pipelines_background_hold(void);
/* Whether the finisher has keys left or a batch in flight */
bool rd_pipelines_background_on(void);
/* The pipelines made so far this run (the start-up set's and the frames'),
 * for the window's low-memory line. */
uint32_t rd_pipeline_count(void);
/* The VU draws' index spans (issue 95; rd_replay.c measures one replay in
 * 64): "VU index span: the widest 14314 (frame 812) over 40 measured
 * frames (one replay in 64), 0 indexed VU draws past 2^24 - 1 of 52000 in
 * 0 frames; the device takes values up to 16777215", for the line the
 * window writes at a device loss. */
void rd_index_span_text(char *out, size_t size);
/* The depth fog's self-test (rd_fog_path.c): a frame of its own (never
 * recorded, never presented, no frame number) draws a grid of cells at
 * known GS Z on SCENE at its real size and scale and fogs it with a known
 * LUT, through one way of reading the depth (inside the scene pass by
 * local read, in place, a copy, a buffer) after another in the platform's
 * order (local first on a tile-based GPU whose profile has it), stopping at
 * the first that
 * passes; the fogged pixels are read back and compared with the GS
 * arithmetic.  That first way is the one the fog takes from then on (an
 * ICO_RD_FOG_PATH or ICO_RD_DEPTH_COPY override is tried first and
 * stays); the ways after it are not tried, unless ICO_RD_FOG_PATH=test (a
 * developer switch) asks for every one.  One log line, "fog: depth path",
 * names it with every result ("not tried" for the rest).
 * The window calls it after rd_precreate_pipelines; after that it runs
 * again whenever SCENE is made at a new size.  Its first run runs
 * rd_date_selftest first, then rd__fx_local_selftest (the post sprites' local
 * read, rd_fx_plan.c).  Waits for the GPU.  Returns whether the path in
 * force passed. */
bool rd_fog_selftest(void);
/* The name of each self-test rd_fog_selftest's first run is about to run
 * ("DATE", "the shadow count", "the fog's depth path", ..., then "the
 * start after the self-tests" as it returns), to fn on the calling thread;
 * the window passes last_run.h last_run_selftest_name, so a run that ends
 * inside one names it in logs/last-run.txt (issue 215).  NULL (the
 * default): none.  Kept until cleared. */
void rd_set_selftest_fn(void (*fn)(const char *name));
/* The name of each check a display change runs, in play (rd_start_checks.h
 * rd__checks_display_run: the ones a start at 1x left for the first picture
 * above it, the ones a new size asks for again), to fn before it runs,
 * then NULL after the last; the window passes last_run.h
 * last_run_late_check.  NULL (the default): none.  Kept until cleared. */
void rd_set_late_check_fn(void (*fn)(const char *name));
/* The window's start-up screen drawn between two of the start's self-tests:
 * fn(next) on the calling thread before each step of rd_fog_selftest's first
 * run and of rd_vuprepass_selftest, with no check open (next the step about
 * to run, NULL: unnamed); fn may present (rd_present_blank) and take the
 * window's events.  NULL (the default): none.  Kept until cleared. */
void rd_set_start_pulse_fn(void (*fn)(const char *next));

/* The start-up checks' progress (rd_start_checks.c), to fn on the thread
 * that runs them: RD_CHECK_PROGRESS_BEGIN and RD_CHECK_PROGRESS_END at each
 * check's begin and end (every round's, nested ones and a SCENE-size
 * rerun's included), RD_CHECK_PROGRESS_PICTURE at each picture begun while
 * a check is open (rd__wait_frame); name the check's (the table's name,
 * the innermost open one's for a picture).  The window passes the switch's
 * watch (diag_host.h ico_diag_switch_check): a long run of checks on a
 * slow device is progress, a check that draws nothing for the watch's
 * limit is not.  Unlike the start pulse it also runs inside a check.  fn
 * makes no RHI or renderer call.  NULL (the default): none.  Kept until
 * cleared, across a renderer made again. */
enum { RD_CHECK_PROGRESS_BEGIN = 0, RD_CHECK_PROGRESS_END = 1, RD_CHECK_PROGRESS_PICTURE = 2 };

void rd_set_check_progress_fn(void (*fn)(int what, const char *name));
/* The start-up checks' count for the start-up screen's checks segment:
 * *begun the checks begun since the renderer was made (every round's,
 * rd_start_checks.h rd__checks_begun), *all the fixed order's length
 * (RD_CHECK_COUNT; a device runs fewer).  Main thread. */
void rd_start_checks_count(uint32_t *begun, uint32_t *all);
/* DATE's self-test (rd_date_selftest.c), where the profile asks for DATE
 * through the stencil bit (RdProfile.dateStencil): a frame of its own on
 * SCENE draws a cell of destination alpha 0x80 and one of 0x00, then a
 * DATE sprite with DATM 1 and one with DATM 0 over both, through the
 * stencil path and through the R8 snapshot; four samples each are read back
 * and compared with the GS's outcome.  The stencil path stays only when its
 * four are right ("DATE: stencil path (self-test: stencil ok 4, snapshot ok
 * 4)"); else the profile's flag goes off (self-test) and the snapshot draws
 * DATE ("DATE: snapshot path (self-test: stencil fail 2 at sample 1: ...)").
 * ICO_RD_DATE_PATH=stencil keeps the stencil whatever it finds.  Nothing to
 * do (true) where the profile has the snapshot.  Waits for the GPU. */
bool rd_date_selftest(void);
/* What the renderer decided at its start, for the window's summary line
 * (diag_host.h ico_diag_set_summary): "blend <mode> (self-test: ...);
 * profile <device class>: fog local, DATE stencil, ... (rd_profile.c, the
 * flags as in force); index values dense (marks in the stream); fog <path> (self-test: ...);
 * VU shaders plain only (issue 107)" or "VU shaders plain and extended" (the
 * policy rd_init chose, rd__vu_policy_init), and ", pass split every N" when
 * on, then "; VU pre-pass on (self-test: ok)" or "off (self-test: <reason>)"
 * or "off <why> (self-test not run)" (rd_vuprepass_selftest), then ";
 * pipelines the start-up set" or "; pipelines on first use (no start-up
 * set)" (rd_pipelines_lazy). */
void rd_summary_text(char *out, size_t size);
/* The blend's self-test (rd_blend_selftest.c): a frame of its own
 * (never recorded, never presented) draws on SCENE at its real size and
 * scale, without MSAA, what the blend must get right: the forest's tint
 * sprite over eight cells of known colours (PCSX2's pixels), a textured
 * LERP quad whose clear texels must leave the colour behind them, two
 * overlapping LERP draws (the second must read the first's result) and a
 * glyph through the text sheet's shader.  It runs on every device: the
 * fixed-function blend first (the reference and the default; within 2
 * levels of the GS arithmetic, the two-pass fallback tried and kept when
 * the dual-source blend is not), then, only when ICO_RD_BLEND ([dev]
 * blend) opted into an exact mode the device has, that mode (within 1
 * level of the GS arithmetic and of the reference's glyph), kept whatever
 * its result.  One log line, "blend: <mode> (self-test: ...)", names the
 * blend in force with every result, and a failing entry's worst sample
 * gets a line of its own.  ICO_RD_BLEND_SABOTAGE=attachment,storage,fixed,
 * twopass (tests) makes those entries' read-back white.  The window calls
 * it before rd_precreate_pipelines (the set made is the blend's in force);
 * after that it runs again whenever SCENE is made at a new size.  Waits
 * for the GPU.  Returns whether the blend in force passed. */
bool rd_blend_selftest(void);
/* The VU vertex pre-pass's self-test (rd_vuprepass_selftest.c), after the
 * skinned draws' bone-block check's start-up probe and start line, which
 * run first whatever the pre-pass (rd_vu_skin_check.h rd__vu_skin_selftest;
 * issue 163): a frame of its own (never recorded, never presented) draws three meshes made for it
 * (a prelit, a lit and a skinned strip) on SCENE at its real size and
 * scale, without MSAA, once through the programs' own vertex shaders and
 * once through the pre-pass, in the VU shader variant the settings draw
 * with, and compares the two pictures byte for byte.  A difference, a
 * pipeline the pre-pass could not make (its commands drawn the old way) or
 * a device error turns the pre-pass off for the run; one log line, "VU
 * pre-pass: on (self-test: ...)" or "VU pre-pass: off (self-test:
 * <reason>)", says which, and the summary line carries it.  Nothing runs
 * when the pre-pass is already off (the settings, the device, the host).
 * ICO_RD_VU_PREPASS_SABOTAGE=1 (tests) draws the pre-pass's first command's
 * records one texel off.  The window calls it after rd_blend_selftest and
 * before rd_precreate_pipelines (the set made is the pre-pass's or the
 * programs').  Waits for the GPU.  Returns false when it turned the
 * pre-pass off. */
bool rd_vuprepass_selftest(void);
/* Whether the skinned draws' bone-block check's start-up probe
 * (rd_vu_skin_check.h; issue 163), run first by rd_vuprepass_selftest,
 * found the device failing in it (lost, or its picture not read back); why
 * gets the words.  The check is then off for the run; the window writes
 * [dev] vu_skin_check = false before a loss's restart or box, so no later
 * start runs the probe again (window_host.c).  The probe's notes go to the
 * activity function (rd_set_activity_fn): "creating pipeline rd vu skin
 * probe (...)" while its pipelines compile, "the VU skin check's start-up
 * probe (rd vu skin probe): ..." while it draws and reads back
 * (startup_retry.h startup_retry_note_has_skin_probe), so a crash, a freeze
 * or the system's end there names it at the next start. */
bool rd_vu_skin_probe_failed(char *why, size_t size);
/* The skin check's capture on failure (issue 123; rd_vu_skin_check.h): the
 * folder its sidecar is written to (the window's logs folder; NULL or ""
 * none: no sidecar, the frame dump is still asked), kept until changed.
 * rd_vu_skin_capture_due: true once a run, when the check has seen its
 * first failure (twins whose counts differ, or a wrong check) and written
 * its sidecar; path gets the sidecar's path ("" when none was written).
 * The window then takes a frame dump for the next present (window_host.c
 * frame_dump) and puts the sidecar in its zip.  Any thread (an atomic). */
void rd_set_vu_skin_capture_dir(const char *dir);
bool rd_vu_skin_capture_due(char *path, size_t size);

/* Issue 123's ladder (rd_vu_bones.c; docs/port/VU_SKIN_CHECK.md "The
 * ladder"): the skin check's evidence so far this run, which the window's
 * pump (window_bones.c) decides from (bones_ladder.h) before it writes
 * [dev] vu_bones = ring or turnip_debug = nobin for the next start.
 * ring: the skinned entries read their bones through the ring this run;
 * replays: replays whose twins were read; twins read, differ of them with
 * A and B differing (each a twin event); ringClear the evidence that the
 * ring read clears it (an event whose twin C, the ring read in the pass,
 * equalled B, or a wrong check with equal bytes whose column 3 was right),
 * ringFail the opposite; sceneOnly events whose probe of the same command
 * in the same replay drew right (the scene pass's execution), probeWrong
 * events whose probe was wrong; portRace wrong checks whose bytes differed
 * (H2: not the driver's read); addr the last wrong check's address; frame
 * the last event's; started: the renderer has chosen its modules
 * (rd__vu_policy_init ran: the driver and its environment are those of
 * this start); ringUsable: the ring builds could be put in force (the
 * program entries are the plain set, on Vulkan: rd__vu_policy_init).  Any
 * thread (each field an atomic). */
typedef struct RdVuBonesEvidence {
    bool started, ring, ringUsable;
    uint32_t replays, twins, differ;
    uint32_t ringClear, ringFail, sceneOnly, probeWrong, portRace;
    uint32_t addr, frame;
} RdVuBonesEvidence;

void rd_vu_bones_evidence(RdVuBonesEvidence *out);
/* The ladder's step 1 in the run (window_bones.c): mode "ring" or
 * "cbuffer" and its mark, taken by the next rd_init over ICO_RD_VU_BONES
 * and ICO_RD_VU_BONES_BY (the environment is not written while the
 * renderer's, the audio's and the driver's threads may read it).  NULL
 * mode: back to the environment.  The window's thread, before the
 * renderer is made again. */
void rd_set_vu_bones(const char *mode, const char *by);
/* The longest frame replay (CPU time of recording, pipeline creation,
 * submit and present) in ms since the last reset, and *count the replays
 * in that time; reset != 0 starts a new period.  For the window's 10 s
 * statistics line. */
double rd_replay_time_max(int reset, uint32_t *count);
void rd_set_host_call(RdHostCall call);
/* The window's hook for a first-start probe as a named phase of the run
 * (port/render/rd_subpass_probe.c: the subpass read's; port/platform
 * diag_host.h ico_diag_set_probe): called with the probe's name while the
 * device runs with what it tries, with NULL after its verdict.  NULL: no
 * hook (the tools and tests). */
void rd_set_probe_fn(void (*fn)(const char *name));

/* Frame rate Original (interpolation off): asked on the game thread before
 * rd_end_frame replays and presents a frame, with the frame's keep flag and
 * whether the render thread is still busy with the picture before (busy:
 * its job not ended, or its submit and present still on the submit thread;
 * rd_thread.h rd__thread_picture_busy; false when the picture would not be
 * handed over).  RD_GATE_PRESENT replays and presents it; RD_GATE_LATE and
 * RD_GATE_BUSY leave it unreplayed and unpresented (the last picture stays
 * on the screen), so a renderer slower than the game's step does not hold
 * the simulation below its rate (window_host.c's skip at Original,
 * pace_policy.h pace_original_gate).
 *
 * With a gate set and the render thread on, the picture is handed over as
 * the other frame rates' are (rd_thread.h rd__replay_frame_post): the
 * render thread walks it, the submit thread submits and presents it, and
 * the game's step waits for nothing but the hand-over (and, at its next
 * renderer call, the picture's reads: texLock).  A frame the gate presents
 * while the render thread is busy (a keep frame) waits for the picture
 * before to end, its present included, first: an acquire never waits
 * behind a present inside a picture's reads.  Without the render thread,
 * with it parked or in sync, with a capture or blended dump armed, under
 * and under [dev] original_async = false
 * (ICO_RD_ORIGINAL_ASYNC=0) the frame is replayed inside the step, the
 * game thread waiting, as without a gate.
 *
 * NULL (the default, tests and tools) replays every frame inside the step:
 * the caller reads its results after rd_end_frame.  Nothing else of the
 * frame changes: a replayed frame draws the same picture either way. */
/* RD_GATE_WAIT: busy, and worth a short wait: asked again at once (the gate
 * has slept a moment), with the busy state read anew */
enum { RD_GATE_PRESENT = 0, RD_GATE_LATE = 1, RD_GATE_BUSY = 2, RD_GATE_WAIT = 3 };

typedef int (*RdReplayGate)(int keep, bool busy);
void rd_set_replay_gate(RdReplayGate gate);
/* What made the gate's busy true for the frame it is asked about (RD_BUSY_*
 * below: the render thread's walk, its slot ahead, the submit thread;
 * RD_BUSY_NONE not busy): read inside the gate, on the game thread (the
 * per-picture table's orig-busy-* rows, port/platform/pic_log.h) */
int rd_original_busy_by(void);
/* The time since the last picture handed over at Original ended its reads,
 * ns (0 while a picture's are open, UINT64_MAX: none yet), for the gate on the
 * game thread */
uint64_t rd_original_reads_ago_ns(void);
/* The time since the last of those pictures to end stopped being busy (the
 * gate's busy: its job, and the submit thread's part of it), ns (UINT64_MAX:
 * none yet); while one is busy, the one before's */
uint64_t rd_original_ended_ago_ns(void);
/* The last of those pictures' own work after its reads (its lists' end and
 * submit, on whichever thread; not its present call) less the waits inside
 * its reads (the slot's fence, the acquire), ns: below 0 where they are
 * longer */
int64_t rd_original_rest_ns(void);
/* dl_Clear without dl_Swap (gsb_UpdateGSSystem(1)
 * on the movie path, gsb_UpdateGSSystem before gsSystemReady): the lists
 * recorded since rd_begin_frame are dropped unreplayed, as the PS2 drops a
 * display list it never kicks; its camera cut (rd_camera_cut) is carried
 * to the next frame.  No-op when no frame is open. */
void rd_discard_frame(void);
/* True between rd_begin_frame and rd_end_frame / rd_discard_frame. */
bool rd_frame_open(void);
/* The window's drawable size changed (SDL pixel-size event): resizes the
 * swapchain and the presenter's output box at once.  Host loop only, never
 * from inside a frame's replay. */
void rd_resize_output(uint32_t width, uint32_t height);
/* The backend rebuilt the swapchain at a size other than the
 * output's (out of date, a lost or recreated surface, an Android rotation
 * or unfold the window's events had not reported yet); the renderer's
 * output followed it at an acquire (as rd_resize_output, without a second
 * rebuild).  True once per such change, with the new size in *w, *h (either
 * may be NULL): the host loop then gives the size to the options that
 * follow the window (aspect auto, resolution window). */
bool rd_output_followed(uint32_t *w, uint32_t *h);
/* One log line now, "rd: frame state (<when>): ..." (the window after the
 * app came back, issue 129): the output's size and the one asked for, the
 * scene's scale, the aspect, the frame's width and exact width, cropped or
 * at its exact width, the reduction's border open or closed and the times
 * its outer columns were drawn as their neighbours.  Host loop; no-op
 * before rd_init. */
void rd_log_frame_state(const char *when);
/* gsb_SetVSMatrix: the camera for this frame (used by Enhanced projection,
 * interpolation and the WORLD-space 2D conversion).
 * Called from gsb_MakeCommonMatrix, the point where the view
 * (matrixptr+0x80) and the screen matrix (+0xC0) are both final; view is
 * +0x80, proj the GS screen matrix +0xC0 (view space to GS window
 * coordinates and GS Z after the divide by w), zoom vsParam[0], aspect
 * the frame's display aspect, nearZ/farZ vsParam[7]/[8].  Replay puts them
 * in FrameCB: g_view, g_proj = proj, g_viewProj = proj x view, g_cameraPos = the eye from
 * the view's inverse (w = cut), g_clip = near, far, zoom, aspect. */
void rd_set_camera(const RdCamera *cam);

/* The view's zoom for the texture level (rd_tex_zoom.h): asked at every
 * rd_set_camera.  gameScales: the disc's own code scales TEX1's K, so the
 * renderer does not.  percent: the zoom K carries, 100 without one: with
 * gameScales that code's whole product, else the zoom the renderer is to
 * scale K by.  NULL (the default): 100 % always. */
typedef struct RdTexZoom {
    float percent;
    uint8_t gameScales;
} RdTexZoom;

typedef void (*RdTexZoomFn)(const RdCamera *cam, RdTexZoom *out);
void rd_set_tex_zoom_fn(RdTexZoomFn fn);

/* --------------------------------------------------------- interpolation
 * The simulation keeps its tick; with RdSettings.interpolate on (either
 * preset) rd_end_frame only closes the frame, and the host presents as often
 * as it likes with rd_present(alpha): the last closed frame replayed with
 * every keyed draw blended from the frame before it by alpha in [0, 1)
 * (0 = the previous frame's data, so the picture is one tick late).
 * Unkeyed draws, CLUT animation, film noise, dissolve and every other state
 * stay at the tick's values.
 *
 * rd_interpolation_active  RdSettings.interpolate, either preset (as
 *                         applied at the last rd_begin_frame)
 * rd_present              replays and presents; false (nothing done) when
 *                         interpolation is off, before the first frame, or
 *                         while an FMV picture is on the output.  Every call
 *                         of a tick draws its feedback passes (motion blur,
 *                         aura) from what the tick started from, so they
 *                         advance once a tick, as on the PS2
 * rd_frame_number          the last closed frame's RdFrame number, 0 before
 *                         the first: the host's tick clock
 * rd_camera_cut            the frame being recorded starts a new shot (a hard
 *                         camera cut or a stage change): it is not blended
 *                         from the one before (RdCamera.cut).  Outside an
 *                         open frame it applies to the next one.  Called by
 *                         the window from the game's cut signal
 *                         (port/game/video_options.h ico_video_camera_cut) */
bool rd_interpolation_active(void);
bool rd_present(float alpha);
uint32_t rd_frame_number(void);
/* The last closed frame's number, display aspect and native GS width (the
 * frame header, dump version 10); false before the first.  The aspect sweep
 * (window_host.c) waits on it for a frame at the aspect it asked for. */
bool rd_last_frame_native(uint32_t *number, float *aspect, uint32_t *gsW);
/* The last closed frame is a keep frame (rd_end_frame's keep: lists 11 and
 * 12 drawn over the picture held), so the presents rd_present makes of it
 * now are keep frames' pictures: false before the first.  The game thread's
 * (the frame's closer): the window's step rule plans such a picture by the
 * keep frames' own GPU time (pace_policy.h pace_rt_post_gpu_ns) */
bool rd_last_frame_keep(void);
void rd_camera_cut(void);
/* rd_camera_cut_wall: the frame being recorded is not blended from the one
 * before because the eye's path between them crossed the stage's collision
 * (port/game/camera_wall.h; GsBase.c gsbHostCullFlip calls it at the flip
 * that closes the frame): RdCamera.cut RD_CAMERA_CUT_WALL, the snap
 * RD_SNAP_WALL.  A frame rd_camera_cut marks too stays a plain cut (1).
 * Outside an open frame it does nothing (the step belongs to no frame). */
void rd_camera_cut_wall(void);
/* rd_free_camera: the frame being recorded is drawn from the port's own free
 * camera (photo mode, port/game/photo_view.c), not a camera the game's
 * artists placed: RdCamera.freeCamera.  Outside an open frame it applies to
 * the next one. */
void rd_free_camera(void);
/* PC port: the game's box cull dropped a model's whole
 * object (rule 2, RegistPacket.c's object box) or one of its parts (rule 3,
 * the part's box) in the frame being recorded; views is how many cameras
 * the cull tested (gsb_HostCullViewsUsed: 1 the tick's alone, 2 or 3 the
 * blend span's, item 5) and, with one, why (oneWhy: GsBase.h
 * GSB_CULL_ONE_*, 1 the Original framerate, 2 a stage's first tick, 3 a
 * cut, 4 the camera standing still, 5 a step past the presenter's limits,
 * 6 a part locked to the camera, 7 no inverse; 0 more than one camera).
 * The frame keeps the first RD_CULL_DROPS_MAX with the count of all; F12
 * (rd_dump_on_demand) writes them to the log as one line, so a report's
 * log names the rule that dropped each part and why one camera did.
 * Nothing outside an open frame. */
#define RD_CULL_DROPS_MAX 48
void rd_note_cull_drop(const char *model, int part, int rule, int views, int oneWhy);

/* PC port: the scene ledger's notes from the game's sources
 * (port/render/rd_ledger.h, docs/port/SCENE_LEDGER.md), on the game's
 * thread, for the stage in play.  rd_note_packet_out: a packet of model
 * (Packet.c pac_hostBuild) has no geometry the port can read
 * (RD_PACKET_OUT_EMPTY: no mesh, nothing drawn) or its stream was cut short
 * (RD_PACKET_OUT_CUT: at the batch cap, the scratch's room or past its
 * data; the rest not drawn).  rd_note_game_hide: the game has model in the
 * scene and does not draw it this tick (StageAnimation.c
 * stage_DispAnimation*): its display flag is off (RD_GAME_HIDE_FLAG) or its
 * stage animation's row is not playing (RD_GAME_HIDE_IDLE). */
enum { RD_PACKET_OUT_EMPTY = 0, RD_PACKET_OUT_CUT = 1 };

enum { RD_GAME_HIDE_FLAG = 0, RD_GAME_HIDE_IDLE = 1 };

void rd_note_packet_out(const char *model, int why);
void rd_note_game_hide(const char *model, int why);

/* What the last present showed (rd_present's, or with interpolation off
 * rd_end_frame's one present of the frame), for the window's start-up log: the
 * frame's number, its keep flag, the strongest fade it recorded (1 + the
 * fade's alpha, GS 0x80 = 1.0; 0 for none), the frame-level snap against
 * the frame before (rd_internal.h RD_SNAP_*: 0 blended), whether it was
 * the tick's first present, and the alpha it was drawn at (rd_present's,
 * after its clamp to [0, 1]; 1 for rd_end_frame's present of the tick):
 * the replay tool's --interp with that alpha rebuilds the same picture
 * from the frame and the one before it.  False before the first present. */
typedef struct RdPresentInfo {
    uint32_t frame, keep, fade, snap, firstOfTick;
    float alpha;
} RdPresentInfo;

bool rd_last_present_info(RdPresentInfo *out);

/* DISPLAY's colour (RGBA, as stored) at RD_DISPLAY_PROBE_POINTS points: the
 * centre, then the centres of the top-left, top-right, bottom-left and
 * bottom-right quarters.  Five single-texel copies and a readback that
 * waits for the GPU: for tests (rd_boot_present_test), never per present
 * in a window.  False without a device or DISPLAY. */
#define RD_DISPLAY_PROBE_POINTS 5
bool rd_display_probe(uint8_t rgba[RD_DISPLAY_PROBE_POINTS][4]);

/* The present clock the host derives alpha from.  A present's
 * measured time carries the jitter of the simulation step and the sleeps
 * before it (a few ms: up to a fifth of a tick), which an alpha taken from it
 * directly passes on to every blended draw.  The clock advances by the
 * running mean of the intervals between presents (stepMs) and moves its
 * phase towards the measured time by an eighth of the error per present; an
 * error over half a tick, a pause of more than four steps or time going
 * backwards resets it to the measured time.  alpha = (clock - tickAtMs) /
 * tickMs in [0, 0.999], tickAtMs the simulated time the last frame closed
 * (never a measured close time).  While tickAtMs and tickMs stay the same
 * (one frame pair) the clock never goes back: a reset or the pull that
 * would move it below its last value keeps that value instead, unless time
 * went backwards.  nominalMs: the intended interval (the
 * frame rate cap, half a refresh in mailbox), 0 when unknown. */
typedef struct RdPresentClock {
    double clockMs, stepMs, lastMs;
    uint32_t presents; /* since the last reset; 0 = reset on the next call */
    uint32_t resets;
    /* the frame pair of the last call (its tickAtMs and tickMs; paired 0
     * before the first): within a pair the clock never goes back (a reset
     * or the pull that would move it back holds it, counted in held) */
    double pairAtMs, pairTickMs;
    uint32_t paired, held;
} RdPresentClock;

float rd_present_clock_alpha(RdPresentClock *c, double nowMs, double tickAtMs, double tickMs,
                             double nominalMs);

/* ----------------------------------------------------------- mirror mode
 * The game's mirror mode (chosen at New Game, port/game/options.h
 * ico_opt_mirror) flips the presented picture
 * horizontally: the presenter's step 2 samples DISPLAY right to left, so
 * every present (Original, Enhanced, interpolated) is mirrored; RD_SPACE_UI
 * screen prims drawn into SCENE or DISPLAY are flipped about the target's
 * centre at replay, so they read normally after the present flip.  Nothing
 * else changes (winding, culling, shadows, DATE, feedback).  rd_set_mirror is
 * the run's value, independent of RdSettings (the window rebuilds those from
 * the display options); the mirror is on when either RdSettings.mirror
 * (tests, the replay tool) or rd_set_mirror's flag is set.  It applies from
 * the next replay or present. */
void rd_set_mirror(int on);
bool rd_mirror_active(void);

/* The two-pass blend fallback for a device without
 * dual-source blending (rd_pipeline.c rd__expand_no_dual).  rd_init turns it
 * on when the device lacks dualSrcBlend or ICO_RD_NO_DUAL=1 is set (and logs
 * "blend: two-pass fallback (no dualSrcBlend)").  rd_set_no_dual switches it
 * for the next draws (tests: the same frame replayed both ways); turning it
 * off on a device without the feature is refused (false). */
bool rd_set_no_dual(bool on);
bool rd_no_dual(void);

/* The exact GS blend (rd_dst_read.c): the blends the GPU's blender rounds
 * (the LERPs, Cd*FIX + Cs, the Ad forms, Cd*As + Cd, PABE on the
 * premultiplied forms) computed in the fragment shader from the
 * destination, as the GS computes them, through the device's destination
 * read.  The fixed-function blend is the default on every device: rd_init
 * logs "blend: fixed-function (the default; ...)", and only
 * ICO_RD_BLEND=storage|attachment ([dev] blend; exact: the device's best)
 * opts into "exact (interlock)", "exact (rov)" or "exact (attachment
 * read)" where the device has it (one it lacks is refused and logged;
 * the renderer then makes nothing of the other mode).
 * rd_blend_selftest then checks the blend in force on the device.
 * rd_set_blend_exact switches it for the next draws (tests: the same frame
 * both ways) and returns false for a mode the device or its targets lack. */
typedef enum RdBlendExact {
    RD_BLEND_EXACT_OFF = 0,        /* the fixed-function blend (dual source) */
    RD_BLEND_EXACT_STORAGE = 1,    /* interlock (Vulkan) or ROV (D3D12) */
    RD_BLEND_EXACT_ATTACHMENT = 2, /* rasterization-order attachment read (Vulkan) */
    RD_BLEND_EXACT_COUNT
} RdBlendExact;

bool rd_set_blend_exact(RdBlendExact mode);
RdBlendExact rd_blend_exact(void);

/* -------------------------------------------------- presentation overlay
 * The port's own UI (port/ui's popups) drawn on the output itself, after the
 * presenter's box
 * blit (rd_present.c rd__present_record), at the output's resolution:
 * outside the game's frame, so it is never reduced, never in DISPLAY's
 * history (a keep frame cannot show it twice), never mirrored and never
 * interpolated.
 *
 * rd_set_present_overlay  registers fn (NULL: none; one at a time).  rd calls
 *                       fn(ctx, user) once per present that reaches an
 *                       output (rd_end_frame's with interpolation off, each
 *                       rd_present,
 *                       the replay tool's --present), before the frame's
 *                       replay, so the textures fn creates or updates
 *                       (rd_create_texture_r8, rd_update_texture_rect: the
 *                       font atlases) are uploaded with the frame.  Also at
 *                       the movie picture's presents (rd_video.c), laid out
 *                       in the picture's 4:3 box.  The registration
 *                       survives rd_shutdown / rd_init.  fn runs on the
 *                       thread that records (with the window's render
 *                       thread, before the picture is handed to it;
 *                       rd_thread.h), or on the render thread only inside a
 *                       call the recording thread waits for (rd_end_frame's
 *                       present with interpolation off, the movie's)
 * rd_overlay_prims       valid only inside fn, on fn's thread (ignored
 *                       elsewhere): prims in
 *                       12.4 fixed-point OUTPUT pixels, origin at the
 *                       output's top-left corner, an integer coordinate on
 *                       a pixel's top-left edge (pixel (x, y) is the square
 *                       [x, x + 1) x [y, y + 1); not the GS convention, so a
 *                       texture drawn 1:1 is sampled at its texel centres).
 *                       Up to 4095 pixels each way.  z is ignored (no depth
 *                       test, no Z write), s, t are 12.4 texels of tex
 *                       (uvFixed 1), q unused, rgba a GS colour (0x80 =
 *                       1.0).  tex id 0 draws untextured; otherwise
 *                       MODULATE with TCC RGBA, the texture's alpha in GS
 *                       units (an R8 texture through font_ps, as
 *                       rd_create_texture_r8 says), bilinear, clamped.  blend:
 *                       the GS equation (RD_BLEND_LERP_AS,
 *                       RD_BLEND_CS_AS_ADD_CD; ABE on),
 *                       no alpha test, no DATE, COLCLAMP on.  Drawn in
 *                       call order after the box blit, never flipped (the
 *                       mirror mode flips only the box blit), with no
 *                       scissor but the output
 * rd_read_presented      the last presented output, tightly packed RGBA8
 *                       (outputWidth x outputHeight x 4 bytes, the overlay
 *                       included): the headless output (tests, the replay
 *                       tool).  The window build presents the swapchain
 *                       image and keeps no copy, so it returns false there
 *                       (a capture copy in rd__present_record is the place
 *                       to add one)
 * rd_get_present_overlay  the registered fn (NULL: none) and its user, so a
 *                       caller can put back what it replaced
 * rd_present_blank       a present with no scene: the output
 *                       (the swapchain's next image, or the headless
 *                       output) cleared to 0, the registered overlay drawn
 *                       on it (its ctx as for a frame's present, the box
 *                       the aspect's; never on the CRT filter's grid, no
 *                       deferred text), and presented.  The frame being
 *                       recorded, DISPLAY and the retained frames are not
 *                       touched.  For the host's own screens before the
 *                       game runs (the Android first start's progress,
 *                       window_host.c ico_window_progress).  false with no
 *                       device or when the replay could not run
 * rd_set_present_overlay_top  a second callback, the top layer
 *                       (the touch controls; NULL: none).  Called after
 *                       fn at the same presents; its ctx is always the
 *                       output (outW x outH the output, box the aspect's),
 *                       never the CRT filter's grid, and its prims are
 *                       drawn on the output at its resolution: under fn's
 *                       prims without the filter, over the filtered
 *                       picture with it (fn's prims are inside that
 *                       picture).  rd_overlay_prims as for fn.  The capture
 *                       (rd_capture_presented) leaves both layers out.
 *                       rd_get_present_overlay_top as rd_get_present_overlay */
typedef struct RdRect {
    int32_t x, y;
    uint32_t w, h;
} RdRect;

typedef struct RdOverlayCtx {
    uint32_t outW, outH; /* the output, pixels */
    RdRect box;          /* the presentation box DISPLAY was blitted into */
    float boxScale;      /* box.h / 448: output pixels per 448-line frame line */
    int mirror;          /* the box blit was flipped (the overlay is not) */
} RdOverlayCtx;

typedef void (*RdOverlayFn)(const RdOverlayCtx *ctx, void *user);

/* The 2D layer's box: the game's 640 x 448 grid is a centred 4:3
 * box inside the presentation box, in output pixels.  At 4:3 it is the
 * presentation box; on a wider picture it is the pillar of the box that
 * holds the frame's 4:3 columns (GS 2048 -+ 256); a box narrower than 4:3
 * is kept whole.  rd_ui_box_of gives it for any presentation box (an
 * overlay's ctx->box); rd_ui_box for the box the presenter uses for the
 * output in force (g_rd.settings).  The pointer's mapping into the grid
 * (port/ui/ui_host.c), the deferred text's box and scissor and the movie's
 * box (rd_video.c) all read it. */
RdRect rd_ui_box_of(const RdRect *present);
RdRect rd_ui_box(void);

void rd_set_present_overlay(RdOverlayFn fn, void *user);
RdOverlayFn rd_get_present_overlay(void **user);
bool rd_present_blank(void);
/* The last picture once more, fitted to the output as it is now (a window
 * whose border the player holds, while the system keeps the game's thread):
 * no draw of it is run again.  False with none, or a movie's. */
bool rd_present_again(void);
void rd_set_present_overlay_top(RdOverlayFn fn, void *user);
RdOverlayFn rd_get_present_overlay_top(void **user);
void rd_overlay_prims(RdPrim type, const RdScreenVtx *v, uint32_t n, RdTex tex, RdBlend blend);
bool rd_read_presented(void *dst, uint32_t *w, uint32_t *h);

/* -------------------------------------------------- photo mode's picture
 * The paused game draws every tick from the photo camera
 * (port/game/photo_view.c), so its frames are presented like any other; this
 * saves one of them.
 *
 * rd_capture_presented   the next present that reaches an output (either
 *                       build: the headless output or the swapchain image)
 *                       copies the output before the presentation overlay
 *                       (the CRT filter and the deferred text applied, the
 *                       port's popups and photo HUD not) and writes it to
 *                       png (RGB, outputWidth x outputHeight) after the
 *                       submit.  false: no device or no path
 * rd_capture_result      1 (written) or -1 (failed) once for the last
 *                       capture, with its path in path; 0 while it is
 *                       pending or when there is none */
bool rd_capture_presented(const char *png);
/* The same, the picture box-downscaled (area average, same aspect) to at
 * most maxW pixels wide first when the output is wider (0: as it is).  The
 * bug-report picture, which goes in a zip a phone shares. */
bool rd_capture_presented_max(const char *png, uint32_t maxW);
int rd_capture_result(char *path, uint32_t pathSize);
/* With a temporal upscaler in force (FSR 3.1, or the test's), the next
 * dispatch of the upscale point also gives four pictures, written after the
 * submit of the present that follows it (before that present's own
 * picture): <stem>-scene.png (SCENE before the upscale, render size),
 * -velocity.png (the motion vectors), -depth.png (the depth the upscaler
 * received) and -composite.png (its output, before the display layer);
 * pictures wider than maxW (0: none) halved until they fit. Copies only:
 * no picture changes. false: no device or no stem. Without an upscaler at
 * the next present the request is dropped with a line
 * (rd_upscale_capture.h, docs/port/DISPLAY.md "The upscaler's pictures") */
bool rd_capture_upscale(const char *stem, uint32_t maxW);

/* The last rd_capture_upscale's outcome, readable from any thread:
 * RD_UPSCALE_CAPTURE_PENDING while it waits for a dispatch or for its
 * pictures to be written (a keep frame does not dispatch; the wait is
 * bounded: rd_upscale_capture.h), then one of the others; NONE before any
 * arm. The window holds the bug-report zip's pictures until it is not
 * PENDING (port/platform/upscale_pictures.h) */
enum {
    RD_UPSCALE_CAPTURE_NONE = 0,
    RD_UPSCALE_CAPTURE_PENDING,
    RD_UPSCALE_CAPTURE_WRITTEN,     /* all four (or those given) written */
    RD_UPSCALE_CAPTURE_FAILED,      /* a picture not written: the renderer's line says which */
    RD_UPSCALE_CAPTURE_NO_UPSCALER, /* no upscaler in force at the next present */
    RD_UPSCALE_CAPTURE_EXPIRED      /* no dispatch within the wait's bound */
};

int rd_upscale_capture_state(void);

/* ------------------------------------------------- a save state's picture
 * The picture a save state keeps (port/game/state_host.c): the game as it
 * was the moment before the pause menu came up, taken without the menu.
 *
 * rd_capture_shot        the next present of a frame begun by the time of
 *                       the call (the frame open now, or an earlier one)
 *                       copies the output as rd_capture_presented does
 *                       (before the overlay: no popup, no HUD), cropped
 *                       to the presentation box (the picture without the
 *                       bars around it), and after the submit hands fn
 *                       that box as RGBA8 (pitch w * 4, alpha 255) in a
 *                       malloc block fn owns and frees.  A present of a
 *                       later frame drops it instead, and so do a failed
 *                       copy and the renderer's shutdown: fn(NULL, 0, 0,
 *                       user).  fn runs once per accepted call, on the
 *                       thread that presents, after the present.  A second
 *                       call before the present replaces the first
 *                       (whose fn is then told NULL).  Its own slot beside
 *                       rd_capture_presented's: one copy serves both when
 *                       both are armed.  false: no device or fn NULL
 * rd_capture_shot_cancel  forgets an armed one (fn is not called)
 * rd_present_box_size    the size of the last present's presentation box in
 *                       output pixels (the picture's own aspect); false
 *                       before the first present */
typedef void (*RdShotFn)(uint8_t *rgba, uint32_t w, uint32_t h, void *user);
bool rd_capture_shot(RdShotFn fn, void *user);
void rd_capture_shot_cancel(void);
/* The same picture as a deferred answer, for a caller on the game thread
 * while the window's render thread presents (rd_thread.h): no fn runs on
 * the presenting thread.  rd_capture_shot_arm arms it as rd_capture_shot
 * does (false: no device); rd_capture_shot_take hands the answer once it
 * came: 1 with *rgba the box (or NULL when the present dropped it, as fn's
 * NULL), the caller owning the block; 0 while none is waiting.  An answer
 * not taken is freed by the next arm and by rd_capture_shot_cancel */
bool rd_capture_shot_arm(void);
int rd_capture_shot_take(uint8_t **rgba, uint32_t *w, uint32_t *h);
bool rd_present_box_size(uint32_t *w, uint32_t *h);
#if ICO_DIAG179
/* issue 179's test build: the first screen's marker drawn into DISPLAY's
   top-left corner at each present while on (two RD_D179_MARK-pixel
   blocks, magenta then green; Vulkan alone), so a DISPLAY read back
   (rd_read_display) shows whether the build's own drawing reaches the
   picture whatever the game shows */
#define RD_D179_MARK 8u
void rd_d179_marker(int on);
#endif

/* --------------------------------------------------------- deferred text
 * Text the game shows in lists 11 and 12 (the layout's menu rows, through
 * port/ui) recorded twice:
 * as an item that says what to write, and as the glyph quads that write it
 * into SCENE.  A present of the Enhanced preset with a renderer registered
 * draws the items on the output after the box blit, at the output's
 * resolution (glyphs rasterised at the shown size, a texel a pixel), and
 * skips the quads; every other replay (Original, no present, no renderer)
 * draws the quads and ignores the items, so its pixels are the quads'.
 *
 * rd_deferred_text        records an RDC_OVERLAY_TEXT item into the current
 *                        list, in place (the scissor and the post passes
 *                        that follow it in the lists apply to it at the
 *                        present).  key as for a draw (0: never blended)
 * rd_deferred_text_quads   on != 0: the RDC_SCREEN draws recorded until it is
 *                        called with 0 are the last item's quads, skipped
 *                        when the item is drawn deferred.  The state
 *                        commands between are kept either way
 * rd_set_deferred_text_fn   registers the renderer (NULL: none, the quads are
 *                        drawn).  Called once per deferred item and region
 *                        at a present, before the replay (as the overlay's
 *                        callback), with the item as the present sees it:
 *                        blended between ticks, the colour folded through
 *                        the fades, letterbox and brightness after it.
 *                        Inside it rd_overlay_prims adds prims to the
 *                        deferred layer, clipped to the region (the row's
 *                        scissor, the reduction's border crop, a letterbox
 *                        band), drawn before the overlay's.  The
 *                        registration survives rd_shutdown / rd_init
 * rd_deferred_text_active  whether the replay in progress draws items
 *                        deferred (inside the renderer: true) */
#define RD_TEXT_BYTES 256

typedef struct RdTextItem {
    char utf8[RD_TEXT_BYTES]; /* NUL-terminated */
    float x, y;               /* the anchor, layout grid (port/ui/font.h) */
    float size;               /* the em, grid y units */
    float xf[6];              /* originX, originY, scaleX, scaleY, offsetX, offsetY (UiXform) */
    uint32_t flags;           /* the font's flags (port/ui/font.h UI_*); opaque to rd */
    uint8_t rgba[4];          /* GS colour, 0x80 = 1.0, after the row's fade and dimming */
    uint8_t additive;         /* blend Cs * As + Cd (the glow pass), else the lerp */
    uint8_t hasXf;            /* xf applies */
    uint8_t pad[2];
} RdTextItem;

typedef void (*RdDeferredTextFn)(const RdOverlayCtx *ctx, const RdTextItem *item, void *user);

void rd_deferred_text(const RdTextItem *item, RdKey key);
void rd_deferred_text_quads(int on);
void rd_set_deferred_text_fn(RdDeferredTextFn fn, void *user);
bool rd_deferred_text_active(void);

/* ------------------------------------------------------- the draw filter
 * The model viewer (port/game/model_viewer.c) shows one object of a loaded
 * stage on its own:
 * every other world draw is left out of the frame where it is recorded.
 *
 * rd_set_draw_filter     on: from now on a world draw (rd_draw_vu_mesh,
 *                      rd_draw_vu_grid, rd_draw_vu_particles, rd_world_prims,
 *                      rd_shadow_strip, rd_shadow_tris, and rd_screen_prims in
 *                      RD_SPACE_WORLD after any space override) is recorded
 *                      only when its key's object (RD_KEY's objptr: the key
 *                      shifted right by 16) is one of the set's, which
 *                      starts as objs[0..n) (at most RD_DRAW_FILTER_MAX).
 *                      UI and full-screen screen prims, post passes, state
 *                      and targets are never filtered.  off (the default):
 *                      every draw is recorded; the set is emptied
 * rd_draw_filter_open    while open (and the filter on), every world draw is
 *                      recorded and a non-zero key's object joins the set,
 *                      so an object whose draws are keyed by several
 *                      display objects (the boy's head, body, cloth) is
 *                      learned from its own display list.  Closed by
 *                      rd_set_draw_filter
 * rd_draw_filter_keeps   whether a world draw with this key is recorded now
 *                      (no learning; tests) */
#define RD_DRAW_FILTER_MAX 64
void rd_set_draw_filter(bool on, const void *const *objs, uint32_t n);
void rd_draw_filter_open(bool open);
bool rd_draw_filter_keeps(RdKey key);

/* The menus' sprites left out where they are recorded: fn is asked for each
 * rd_screen_prims in list 11 (the layouts') in RD_SPACE_UI or
 * RD_SPACE_FULLFRAME that has a key, with the key's object; true leaves it
 * out.  Nothing else is asked about.  NULL (the default): all recorded */
typedef bool (*RdScreenHideFn)(const void *obj, RdSpace space);
void rd_set_screen_hide_fn(RdScreenHideFn fn);

/* ------------------------------------------------- the title's icon pass
 * The application icon is the title lettering's "I", cut out of two title
 * frames drawn with nothing but the letter over a black, then a white
 * clear (port/game/title_icon.c; the matte: port/platform/app_icon.h).  The
 * game side leaves every other object out by name (title_logo.c); this
 * leaves out the rest.
 *
 * rd_set_icon_pass      clearRgba non-NULL: on, from now on (the frame
 *                     open now included) a screen prim in RD_SPACE_UI or
 *                     RD_SPACE_FULLFRAME (after any space override: the
 *                     menus, the layouts' sprites and text quads) and a
 *                     deferred text item (rd_deferred_text) are not
 *                     recorded, and the frame head clears SCENE to
 *                     clearRgba (RGBAQ, GS units: rd_frame_head records the
 *                     clear even when the flip sends none, rd_frame_flip
 *                     writes clearRgba over the BG colour it is given).
 *                     rd_post leaves out the post effects over SCENE
 *                     that are not the letter's (rd_icon_hold.h
 *                     rd__icon_pass_drops_post: the fog, which over the
 *                     pass's cleared far depth covers the whole frame in
 *                     its colour, the glow and flare, the depth of field,
 *                     the motion blur, the aura, the eye blur, the film
 *                     noise); the fade, the brightness and the letterbox
 *                     go as full-frame screen prims.  World draws, the
 *                     reduction, copies, state and targets are untouched;
 *                     one log line at the off counts what was left out.
 *                     NULL: off (the default), everything as
 *                     before: a frame recorded after it is byte-identical
 *                     to one recorded with the pass never on
 * rd_icon_pass_on       whether it is on (the recording thread's view)
 * rd_icon_pass_last_frame  the newest frame number given out when the pass
 *                     was last turned on or off (the frame open then, or
 *                     the last begun): a frame numbered above it at the
 *                     pass's off was begun after it and holds none of it
 *                     (the hold below ends at a present past it) */
void rd_set_icon_pass(const uint8_t *clearRgba);
bool rd_icon_pass_on(void);
uint32_t rd_icon_pass_last_frame(void);

/* The pass's frames are never seen (rd_icon_hold.h): they are rendered and
 * presented as any other, and the capture reads them, but while a hold is
 * on each present whose picture holds the pass draws the last picture
 * presented before it over the whole output (before the overlay, after the
 * capture's copy), until the first present past the pass's frames.
 *
 * rd_icon_hold          on: from now on every present copies its output,
 *                     until the pass's first frame is presented (the copy
 *                     the player saw last); then the copy is shown in place
 *                     of the pass's pictures.  Off: the copy freed (the
 *                     capture's end, title_icon.c, once a present past the
 *                     pass was seen).  Game thread
 * rd_icon_hold_ready    a copy was taken since the hold came on: the pass
 *                     may start (title_icon.c waits for it a few ticks) */
void rd_icon_hold(bool on);
bool rd_icon_hold_ready(void);

/* ------------------------------------------------------------- lists */

/* dl_SetDLPriority(pri): selects the list that subsequent calls record into. */
void rd_select_list(int list);
int rd_current_list(void);

/* --------------------------------------------------------- state deltas
 * Each records a state change into the current list.  Callers:
 *   rd_blend     gif_SetAlpha, material packets (Packet.c), raw ALPHA writes
 *   rd_test      gif_SetZTest, gsb_set*Reg, raw TEST writes (rd_test_from_gs)
 *   rd_z_write    gif_SetZWrite, raw ZBUF writes
 *   rd_fba       material packets, raw FBA writes
 *   rd_pabe      specular/reflection passes (RegistPacket.c), raw PABE writes
 *   rd_col_clamp  shadow_Reset (Shadow.c)
 *   rd_tex_a      gsb_set*Reg, 2D sprite paths, raw TEXA writes
 *   rd_sampler   tex_TransTexture (TexExt filters), raw TEX1/CLAMP writes
 *   rd_texture   tex_TransTexture, raw TEX0 writes (hand-converted sites only)
 *   rd_uv_offset  tex_TransTexture uOfs/vOfs
 *   rd_color_mask raw FRAME.FBMSK writes (darkVolume.c)
 */
void rd_blend(RdBlend eq, uint8_t fix, int abe);
void rd_test(const RdTestState *test);
void rd_test_gs(uint64_t gsTestWord); /* convenience: rd_test(rd_test_from_gs(v)) */
void rd_z_write(int on);
void rd_fba(int on);
void rd_pabe(int on);
void rd_col_clamp(int on);
void rd_tex_a(RdTexA mode);
void rd_sampler(RdFilter mag, RdFilter min, RdWrap s, RdWrap t);
void rd_texture(RdTex tex, RdTexFn fn, RdTcc tcc);
void rd_texture_off(void);
void rd_uv_offset(float u, float v);
void rd_color_mask(uint32_t fbmsk);

/* For GifPacket.c's GS register decoding (raw
 * gif_SetGsReg writes set one register, never a group):
 *   rd_abe           PRIM.ABE alone (rd_blend sets the equation and ABE together)
 *   rd_blend_func     the ALPHA register alone: equation and FIX, ABE untouched
 *   rd_scissor       SCISSOR_1, GS pixels of the bound target, inclusive
 *                    (rd_set_target resets it to the target's size)
 *   rd_sampler_filter TEX1 alone (MMAG, MMIN base filter); wrap untouched;
 *                    no mipmapping (a texture with GS levels draws level 0)
 *   rd_sampler_tex1   the whole TEX1 word: the filters as rd_sampler_filter
 *                    takes them from it, and its mipmap fields (MXL, MMIN,
 *                    LCM, L, K: rd_tex1_lod), which pick the level a texture
 *                    with GS levels is drawn at (rdtex_store_levels), K
 *                    scaled by the view's zoom (rd_set_tex_zoom_fn)
 *   rd_sampler_wrap   CLAMP alone; filters untouched
 *   rd_gouraud       PRIM.IIP: 1 = Gouraud (the default), 0 = flat, where the
 *                    GS takes the colour of a primitive's last vertex
 *                    (triangles, strips, fans, lines; sprites always use the
 *                    second vertex) */
void rd_abe(int abe);
void rd_blend_func(RdBlend eq, uint8_t fix);
void rd_scissor(int32_t x0, int32_t y0, int32_t x1, int32_t y1);
void rd_sampler_filter(RdFilter mag, RdFilter min);
void rd_sampler_tex1(uint64_t tex1);
void rd_sampler_wrap(RdWrap s, RdWrap t);
void rd_gouraud(int iip);
/* PRIM.AA1, the GS's edge antialiasing (0 = off, the default).  It acts on
 * lines and triangles only: their edge pixels take the coverage as As and
 * write no Z; points and sprites ignore it.  GifPacket.c sets it from PRIM
 * and returns it to 0 at the end of the packet, so the state never leaks
 * into another list. */
void rd_aa1(int aa1);

/* ------------------------------------------------------------ targets */

/* Named target handle; gsb_SetFrame, gif_SetDrawEnviroment with the fixed
 * TBPs (0, 0x800, 0x2800, 0x2C00, 0x3000, 0x3F00, 0x142 ...) map to these. */
RdTarget rd_target(RdTargetId id);
/* tex_AllocVramAuto / per-priority VRAM bump allocation for render-to-texture
 * (puddle.c, pool.c, queen_barrier_disp.c): a target that lives until
 * rd_begin_frame unless keepAcrossFrames is set. */
RdTarget rd_temp_target(uint32_t gsW, uint32_t gsH, int withDepth, int keepAcrossFrames);
/* gif_SetDrawEnviroment(tbp, psm, w, h, ...) / gsb_SetFrame: direct
 * subsequent draws in the current list to the target.  gsW/gsH are the GS
 * size the caller believes it is drawing into; useOffset applies the
 * XYOFFSET centre (2048 - w/2, 2048 - h/2) the game sets alongside. */
void rd_set_target(RdTarget color, RdTarget depth, uint32_t gsW, uint32_t gsH, int useOffset);
/* Note (from GifPacket.c gif_SetDrawEnviroment): the GS always
 * centres XYOFFSET at (2048 - w/2, 2048 - h/2); useOffset adds the
 * screenOffsetX/Y field offset on top, which the preset supplies (zero in
 * Original; the field parity's half line is RD_TARGET_HALF_Y).  depth names the
 * target whose depth buffer is bound (pass the colour target again for
 * SCENE; id 0 = none).  The call also resets the scissor to gsW x gsH, as
 * gif_SetDrawEnviroment writes SCISSOR_1. */
/* gsb_UpdateGSSystem's clears / gif_Sprite full-screen clears at the frame
 * head: clear colour and optionally depth+stencil of a target. */
void rd_clear_target(RdTarget t, const uint8_t rgba[4], int clearDepth, uint32_t z);
/* The light sources with the glow off (rd_glow_source.c; staticBlur.c is the
 * caller): begin before the commands that open list 7 for them (SCENE with
 * its depth), ready after them (the draws that follow are light sources),
 * close when the list holds the frame's, before anything else draws in it
 * (without a surface the opening commands are taken back), end where the
 * glow's light would be added: true when the list holds one. */
void rd_glow_source_begin(void);
void rd_glow_source_ready(void);
void rd_glow_source_close(void);
bool rd_glow_source_end(void);
/* Use a target as a texture (puddle/pool reflection, motion blur history
 * reading DISPLAY as RGB24, fog/DoF reading SCENE depth). */
RdTex rd_target_texture(RdTarget t, RdTexView view);

/* ------------------------------------------------------------- textures */

/* tex_loadImage / TIM2 decode in Texture.c: upload an RGBA8 image.  texaMode
 * tells the cache which TEXA variant this expansion was baked with (only
 * meaningful for PSMCT16/24 sources). */
RdTex rd_create_texture(uint32_t w, uint32_t h, const void *rgba8, RdTexA texaMode,
                        const char *debugName);

/* A texture whose alpha byte is still the source
 * format's, expanded by the shader under the TEXA state in force at replay
 * (so TEXA leaks between lists exactly as on the GS) instead of being baked
 * per TEXA mode.  RGB24: the alpha byte is ignored (TA0, AEM).  RGBA16: the
 * alpha byte holds the 1-bit A (0 or 1; TA1 when set, else TA0).  The values
 * equal TEXFMT_* in port/shaders/gs_math.hlsli. */
typedef enum RdTexSrc { RD_TEXSRC_RGBA32 = 0, RD_TEXSRC_RGB24 = 1, RD_TEXSRC_RGBA16 = 2 } RdTexSrc;

RdTex rd_create_texture_src(uint32_t w, uint32_t h, const void *rgba8, RdTexSrc src,
                            const char *debugName);
/* tex_scrollClut: the CLUT changed, re-expanded pixels follow (the whole
 * texture, in its own format: w * h bytes for an R8 one). */
void rd_update_texture(RdTex t, const void *rgba8);
void rd_destroy_texture(RdTex t);

/* A one-channel coverage texture (R8), w * h bytes (null: zero), the
 * port's font atlas pages.  A byte
 * is the coverage in GS alpha units (0x80 = full, as an RGBA8 texture's
 * alpha byte) and stands for a white texel with that alpha: screen prims
 * and overlay prims that sample it are drawn with font_ps, whose texture
 * function, TCC, alpha test and output are sprite_ps's, so the pixels are
 * those of the same texels as RGBA8 (255, 255, 255, cov) at a quarter of
 * the memory.  Never mipmapped, whatever the filter option. */
RdTex rd_create_texture_r8(uint32_t w, uint32_t h, const uint8_t *cov, const char *debugName);
/* Replaces the w x h texels at (x, y) of an image texture with
 * px (tightly packed rows in the texture's format: w * h bytes for R8,
 * w * h * 4 for RGBA8).  The rectangle is clipped to the texture; the
 * next replay uploads the union of the rectangles changed since the last
 * upload, not the whole texture.  An update that changes nothing is not
 * uploaded. */
void rd_update_texture_rect(RdTex t, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            const void *px);
/* The texels of image texture t's CPU copy in the rectangle (x, y, w, h)
 * into out (w * h * 4 bytes, tightly packed RGBA8, the alpha byte as the
 * texture holds it) and the alpha's source format into *src (may be NULL):
 * what a draw of t samples there, for a copy that outlives t (touch_ui.c:
 * the disc's button pictures through a load).  1 copied; 0 copied but all
 * zeros (a game texture whose decode is still queued holds zeros until
 * rdtex_settle puts its texels in: try again later); -1 nothing to read (a
 * texture pack's replacement, which keeps no CPU copy; a coverage or
 * target texture; a dead id; a rectangle not inside t). */
int rd_texture_texels(RdTex t, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint8_t *out,
                      RdTexSrc *src);

/* Sheet text.  The menus' words drawn in the look of
 * the game's 4-bit menu sheets (text/menu_PAL_*.tm2: light letters, a
 * darker rim around them, the antialiasing mixed into a few colours) from a
 * plain coverage strip, so a font rasterised on the sheets' own texel grid
 * reads like the sheets did in every preset and scale.
 *
 * rd_create_texture_sheet  a one-channel texture, w * h bytes of coverage
 *                        (null: zero): 0 none to 255 full (a rasteriser's
 *                        8-bit bitmap, not GS units), one byte a sheet
 *                        texel (1 x unit wide, one field line tall); style
 *                        null is {1, 0, 255, 1} (rim on, black rim, white
 *                        fill, dithered).  It is drawn, by screen prims
 *                        and overlay prims alike, with font_sheet_ps
 *                        (RD_FS_FONT_SHEET), which makes
 *                        each texel (x, y) of the sheet from the coverage
 *                        around it (texels outside the texture have
 *                        coverage 0):
 *                          c  the coverage at (x, y);
 *                          r  the largest coverage within ICO_SHEET_RX
 *                             texels across and ICO_SHEET_RY down, each
 *                             scaled by the falloff ICO_SHEET_WX[|dx|] *
 *                             ICO_SHEET_WY[|dy|] (per mille,
 *                             shader_consts.h), rounded: the rim, a solid
 *                             dark band that fades out quickly (the
 *                             outline picked in v0.11.1);
 *                          a  rimOn ? max(c, r * w) : c, the texel's
 *                             opacity, w the rim's weight (rimWeight / 64,
 *                             rounded; 1 when rimWeight is 0 or 64 or more);
 *                          t  c / a (0 where a is 0): rim (0) to fill (1);
 *                          a and t quantised to ICO_SHEET_LEVELS levels,
 *                          against a 4x4 Bayer threshold picked by (x, y)
 *                          (the sheets' mottled antialiasing; fixed to the
 *                          texel, so the grain moves with the text) or, with
 *                          dither 0, rounded; a texel whose a is at least
 *                          ICO_SHEET_SOLID_ABOVE is rounded whatever the
 *                          dither (sheet_solid_threshold: the band is
 *                          solid, only its faint fringe dithers);
 *                          grey  the rim level lerped to the fill level by t;
 *                          alpha a in GS units (full = 0x80).
 *                        A sampled pixel blends the four sheet texels around
 *                        its position bilinearly, as the GS's bilinear read
 *                        of a 4-bit sheet did, whatever the draw's filter
 *                        and wrap (clamped, never mipmapped).  The texel
 *                        (grey, grey, grey, alpha) then takes sprite_ps's
 *                        path: MODULATE (or DECAL) with the vertex colour,
 *                        TCC, the alpha test, DATE and the blend, so a row's
 *                        colour, fades and the glow's additive draw
 *                        multiply in as for a sheet sprite.
 *                        port/render/test/sheet_ref.c computes the same
 *                        texels and samples on the CPU (the tests' oracle).
 *                        At scale 1 the renderer computes these texels
 *                        itself when it uploads the texture (the changed
 *                        rectangle and the rim's reach round it, the whole
 *                        page after a style change) and the device holds
 *                        them as RGBA8 with an apron
 *                        (ICO_SHEET_BAKE_AX/AY) for the texels outside;
 *                        font_sheet_baked_ps (RD_FS_FONT_SHEET_BAKED)
 *                        blends four of them as font_sheet_ps blends the
 *                        texels it rebuilds, so the bytes are the same at
 *                        a fraction of the cost (issue 173).  A
 *                        scaled strip's page of scale 2 is baked the
 *                        same way (rd_tex.c rd__sheet_bake_scaled_rect:
 *                        its rim magnified as blocks, in integers as
 *                        the shader computes it), both halves'
 *                        rows with the apron; 3 and 4 are drawn by
 *                        font_sheet_ps.  ICO_RD_SHEET_SHADER=1 ([dev]
 *                        sheet_shader) draws every scale through
 *                        font_sheet_ps instead (the A/B)
 * rd_set_texture_sheet_style  the style the next replays draw t with (the
 *                        language's rim level, without rasterising
 *                        again); ignored for any other texture.  The style
 *                        is read when a frame is replayed, not when its
 *                        draws are recorded (a baked sheet is baked again
 *                        whole at the next replay)
 * rd_update_texture_rect   takes a sheet texture's rectangles as R8's: w * h
 *                        bytes of coverage
 * Scaled strips: with
 *                        style.scale s > 1 the coverage holds s x s texels
 *                        for each sheet texel (a strip rasterised s times
 *                        finer for a scene or an output s times the GS's).
 *                        The letters are those texels' own and the rim is
 *                        the sheet's, magnified as blocks: each sheet
 *                        texel (X, Y) (texels sX ..
 *                        sX + s - 1 across, sY .. down) has the coverage
 *                        C, the mean of its s x s texels rounded, and the
 *                        rim R, the 1x dilation of C (ICO_SHEET_RX and
 *                        ICO_SHEET_RY sheet texels, the per-mille tables as
 *                        they are); its rim level is
 *                        L = quantise(rimOn ? R * weight : 0) against its
 *                        own Bayer threshold (X & 3, Y & 3; rounded from
 *                        ICO_SHEET_SOLID_ABOVE up).  A texel (x, y) takes
 *                        the L of the sheet texel it lies in
 *                        (floor(x / s), floor(y / s)), until v0.11.1 the
 *                        bilinear blend of the four round its centre (the
 *                        blend turned the solid band and the dither's
 *                        grain into a soft gradient at 4K): Am is
 *                        (L * 128 + 127) / 255 in GS units.  With c the
 *                        texel's own coverage and th that sheet texel's
 *                        threshold:
 *                          alpha  the larger of Am and the fill's
 *                                 quantise(c) in GS units;
 *                          grey   the rim level lerped to the fill level
 *                                 by t = c / max(c, L), quantised;
 *                        so outside the letters a texel is the 1x strip's
 *                        rim magnified s times (its steps, its grain the
 *                        sheet texel's), and the letters' edge is the fine
 *                        texel's.  The bilinear blend of a sample is of
 *                        the texture's own texels.  Such a texture is
 *                        w x h with the coverage in rows 0 .. h/2 - 1 and
 *                        R in rows h/2 .. h - 1, each sheet texel's over
 *                        its s x s texels (the caller fills them with
 *                        rd_sheet_rim); the coverage and the rim are 0
 *                        outside their halves, and a draw addresses the
 *                        top half.  s = 1 draws the unscaled path above
 *                        (the rim made from the coverage, baked).
 * rd_sheet_rim            R of the sheet texels (s x s texels each) that
 *                        the rw x rh texels at (x, y) of a w x h coverage
 *                        at scale s touch (rows packed, 0 outside it),
 *                        into rim at those sheet texels' texels (w bytes a
 *                        row), whole sheet texels: a rectangle on the
 *                        sheet texels' corners writes only itself.  The
 *                        rectangle is clipped to the coverage
 * A dump keeps a sheet texture's coverage and style (rd_dump.c). */
typedef struct RdSheetStyle {
    uint8_t rimOn;     /* nonzero: the rim is drawn (light ink: the menus' words) */
    uint8_t rimLevel;  /* grey of the rim, 0..255 (the menus' European rows 100) */
    uint8_t fillLevel; /* grey of the letters' fill, 0..255 */
    uint8_t dither;    /* nonzero: the Bayer threshold; 0: rounded to the levels */
    uint8_t rimWeight; /* the rim's strength in 64ths (a faint halo); 0 or 64 and more:
                          full */
    uint8_t scale;     /* coverage texels a sheet texel, across and down
                          (a strip rasterised at the scene's scale); 0 or 1: one,
                          above ICO_SHEET_SCALE_MAX: that */
} RdSheetStyle;

RdTex rd_create_texture_sheet(uint32_t w, uint32_t h, const uint8_t *coverage,
                              const RdSheetStyle *style, const char *name);
void rd_set_texture_sheet_style(RdTex t, const RdSheetStyle *style);
void rd_sheet_rim(const uint8_t *coverage, uint32_t w, uint32_t h, uint32_t scale, int32_t x,
                  int32_t y, int32_t rw, int32_t rh, uint8_t *rim);

/* -------------------------------------------------------------- meshes */

/* The mesh path is rd_mesh.h's: the VU1 program shaders on the packets the
 * game builds. */

/* --------------------------------------------------- immediate prims */

/* gif_Sprite, gif_Draw*Strip*, gif_Line, gif_Point, layout_texture.c,
 * jimaku.c, DisplayFont.c, staticBlur.c quads: primitives in GS window
 * space.  space tags UI vs WORLD for mirror/widescreen. uvFixed: s,t are
 * 12.4 texels (UV register) rather than STQ. */
/* Port UI text: uvFixed = RD_UV_FIXED_CONTINUOUS is uvFixed 1 for
 * sprites that are not PS2 content (port/ui's glyph quads): on a scaled
 * target they rasterise continuously, without the GS-pixel snapping and the
 * UV shift.  At scale 1 it is uvFixed 1. */
#define RD_UV_FIXED_CONTINUOUS 2
void rd_screen_prims(RdPrim type, const RdScreenVtx *v, uint32_t count, RdSpace space, int uvFixed,
                     RdKey key);
/* While space >= 0, rd_screen_prims records that space instead
 * of its argument (a test's: no game code calls it since the game tags its
 * full-frame items with GifPacket.h's gif_FullFrameBegin).  -1 ends it.
 * Returns the previous value. */
int rd_set_space_override(int space);
/* (tests) World-space vertices with a matrix.  No game code calls it and the
 * replay has no model for its command (rd__not_implemented); rd_filter_test
 * records it for the draw filter. */
void rd_world_prims(RdPrim type, const RdWorldVtx *v, uint32_t count, const float *mtx, RdKey key);
/* (tests) A shadow volume as one float strip: v[i] = (GS 12.4 window X, Y,
 * GS Z, unused), every triangle counted with sign (stencil increment or
 * decrement), depth-tested against SCENE, no writes to colour or depth.  No
 * game code calls it (Shadow.c uses rd_shadow_tris below); rd_state_test and
 * rd_filter_test keep the strip path recorded and replayed. */
void rd_shadow_strip(const float (*v)[4], uint32_t count, float sign, RdKey key);

/* --------------------------------------------------------------- shadows
 * Shadow.c's count.  The PS2 adds each
 * volume face into FBP 0x142 with ALPHA 0x68 FIX 0x80 and COLCLAMP 0, the
 * face colour 0x04 or 0xFC by its facing, so a pixel ends at 4 n mod 256
 * for n the net count of the faces in front of the scene.  rd keeps n mod
 * 64 in the stencil of the bound depth target (INCR_WRAP / DECR_WRAP under
 * write mask 0x3F) and writes the same colour at the resolve.  The North
 * American disc and the 2001 previews use 0x08 and 0xF8, the step 8: a
 * pixel ends at 8 n mod 256 = 8 (n mod 32), the count's low five bits.
 *
 * rd_shadow_count_target  the per-frame stand-in for FBP 0x142: an RGBA8
 *                       target of the scene size gsW x gsH, created by the
 *                       first call in the open frame (rd_temp_target); {0}
 *                       outside a frame
 * rd_shadow_reset        shadow_Reset's clear of FBP 0x142: the stencil of
 *                       the bound depth target to 0 (the colour target is
 *                       written whole by the resolve); the step 4
 * rd_shadow_reset_step   the same with the disc's step, 4 (0x04 / 0xFC) or
 *                       8 (0x08 / 0xF8; anything else is taken as 4): the
 *                       reset and the resolve after it carry it, so a dump
 *                       replays with it on any machine
 * rd_shadow_tris         shadow_RenderVolume's strips as triangles: v holds
 *                       3 x triCount XYZ2 (x, y, z; the rest unused), sign[t]
 *                       > 0 for a triangle whose last vertex had the colour
 *                       0x04 or 0x08 (flat shading), < 0 for 0xFC or
 *                       0xF8.  Depth-tested with the state's TEST against
 *                       the bound depth target, no colour or depth writes
 * rd_shadow_resolve      the count into the bound colour target: RGB =
 *                       step x n mod 256, A = 0x80 where that is not 0, else 0
 *                       (the TEXA expansion shadow_Draw's PSMCT24 read of
 *                       FBP 0x142 applies, TA0 0x80 AEM, baked so the chain
 *                       filters expanded texels as the GS does) */
RdTarget rd_shadow_count_target(uint32_t gsW, uint32_t gsH);
void rd_shadow_reset(void);
void rd_shadow_reset_step(uint32_t step);
void rd_shadow_tris(const RdScreenVtx *v, const int8_t *sign, uint32_t triCount, RdKey key);
void rd_shadow_resolve(void);

/* ------------------------------------ render-to-texture surfaces (rd_water.c)
 * puddle.c, pool.c and queen_barrier_disp.c draw into a VRAM block from
 * tex_AllocVramAuto right after tex_ResetVramPri, which is always TBP 0x2800
 * in their lists (4 and 10), and sample it with TEX0 at that block.  The
 * register decoder (GifPacket.c) maps that block to the named AA0 target,
 * which has no depth buffer and is 256 x 256 (the queen barrier's block is
 * 512 x 256).  These calls let the game files bind a per-frame target of the
 * block's own size in its place:
 *
 * rd_gs_named_block  the named target GifPacket.c's decoder maps a FRAME at
 *                  block tbp (FBP = tbp / 32) of gsW x gsH to (its
 *                  gsTargetOfFbp table: 0, 0x800, 0x2800, 0x2840, 0x2C00,
 *                  0x3000, 0x3F00); {0} when the decoder makes its own
 *                  temporary target for the block
 * rd_block_target   the target standing for VRAM block tbp of gsW x gsH in
 *                  the open frame: created by the first call (rd_temp_target,
 *                  with a depth buffer when withDepth), the same target for
 *                  the same (tbp, gsW, gsH) for the rest of the frame, as
 *                  the VRAM block is one block whoever draws into it; {0}
 *                  outside a frame.  Any width, at every aspect: the block
 *                  takes the scene's scale, its picture the scene's texels
 *                  per GS pixel (one the game sizes as the native frame,
 *                  gsFrame.w x ScreenHeight, is scene-class like SCENE; one
 *                  of any other size too; rd_core.c rd__target_scale_of);
 *                  ICO_RD_WATER_SCALE=0, the tests' switch, keeps the other
 *                  sizes at their GS size, as on the PS2
 * rd_alias_target   from here on, in the current list and the open frame,
 *                  rd_set_target and rd_clear_target of `from` and rd_texture
 *                  of a view of `from` (rd_target_texture) record `to`
 *                  instead; rd_set_target binds `to`'s depth buffer when it
 *                  was given none or `from`.  to = {0} ends it.  Recording
 *                  only: the commands name `to`, so replay and dumps see an
 *                  ordinary target.  At most 4 aliases a list
 * rd_push_camera    the camera of the draws recorded from here until the
 *  rd_pop_camera    matching rd_pop_camera in the current list (puddle.c and
 *                  pool.c call gsb_SetVSMatrix mid-frame for their
 *                  reflection views and restore the matrices by copying).
 *                  The frame camera (rd_set_camera, gsb_MakeCommonMatrix) is
 *                  untouched; the scope is kept with the open frame for the
 *                  Enhanced projection and interpolation (not dumped).  The
 *                  Original preset draws from the matrices the VU packets
 *                  carry and does not read it.  Nesting depth 4, 8 scopes a
 *                  frame
 * rd_grid_screen_st the next grid draw (rd_draw_vu_grid, from
 *                  prim_DispMesh3D) has STs that pool.c computed as a screen
 *                  position of each vertex through the frame's world to
 *                  screen matrix (an RdGridSt formula below), with sx = 1 /
 *                  ScreenWidth and sy = 1 / ScreenHeight as the game had
 *                  them and each vertex's wave height in its ST's w.  While
 *                  pictures are blended and the camera moves, the
 *                  interpolation computes those STs again through the
 *                  blended camera instead of blending the two ticks' STs
 *                  (rd_interp.c).  Recorded in the grid's command (b[5],
 *                  f[0], f[1]), so dumps keep it; it applies to one draw */
RdTarget rd_gs_named_block(uint32_t tbp, uint32_t gsW, uint32_t gsH);
RdTarget rd_block_target(uint32_t tbp, uint32_t gsW, uint32_t gsH, int withDepth);
void rd_alias_target(RdTarget from, RdTarget to);
void rd_push_camera(const RdCamera *cam);
void rd_pop_camera(void);
/* rd_camera_depth     the rd_push_camera scopes open in the frame being
 *                    recorded (0 outside a frame)
 * rd_frame_projected  while on, the screen prims (rd_screen_prims) and
 *                    shadow volumes (rd_shadow_tris) recorded are marked as
 *                    projected on the CPU by the frame camera (rd_set_camera:
 *                    GsBase.c's +0x80 view and +0xC0 screen matrix, whose
 *                    product is +0x100): their GS X, Y and Z are a world
 *                    point seen through that camera, so the presenter may
 *                    see the point through the camera it blends between
 *                    ticks.  Never inside an rd_push_camera scope (a
 *                    reflection's camera).  Recording only; off by default */
int rd_camera_depth(void);
void rd_frame_projected(int on);
/* rd_frame_projected_st  while (dsx, dsy) is not (0, 0), the screen prims
 *                    recorded under rd_frame_projected have STQs that follow
 *                    the screen: S / Q grows by dsx and T / Q by dsy per 12.4
 *                    unit of GS X and Y (puddle.c drawRipples: its STs into
 *                    the reflection block are its projected points scaled,
 *                    0.9 / width and 0.9 / height a pixel).  Where the
 *                    presenter re-projects a vertex through the blended
 *                    camera it moves the vertex's S / Q and T / Q by its own
 *                    screen move times these (rd_interp.c), as the block
 *                    moves; the STs are never made from the position (a
 *                    ripple's outer ring's are a rotated point's).  Recorded
 *                    in the draw (RDC_SCREEN b[5], f[0], f[1]); recording
 *                    only; (0, 0) by default */
void rd_frame_projected_st(float dsx, float dsy);

/* rd_grid_screen_st's formulas, pool.c's per vertex q (h its wave height in
 * ST.w, M the grid's world to GS screen, (x, y) = (M q).xy / w its GS
 * position, iw = 1 / w):
 *   SURFACE        updatePoolGeo's refracting surface:
 *                  s = (x - 2048) sx + 0.5 + 30 h iw, t the same with y, sy
 *   REFLECT        updatePoolGeo's reflecting surface: the ray from the eye
 *                  to q reflected about the normal (0.1 h, -1, 0.1 h), its y
 *                  negated, is r; d is the GS position of q + r less (x, y);
 *                  s = (x - 2048 + 1000 d.x) 0.8 sx + 0.5, t the same with
 *                  y, d.y, sy
 *   RIPPLE         SetLimitedPoolReflactionMesh: SURFACE with 50 h iw
 *   RIPPLE_CLAMPED SetLayoutedPoolReflactionMesh: RIPPLE, s at least 0 and
 *                  t at most 1 */
typedef enum RdGridSt {
    RD_GRID_ST_NONE = 0,
    RD_GRID_ST_SURFACE = 1,
    RD_GRID_ST_REFLECT = 2,
    RD_GRID_ST_RIPPLE = 3,
    RD_GRID_ST_RIPPLE_CLAMPED = 4,
    RD_GRID_ST_COUNT
} RdGridSt;

void rd_grid_screen_st(RdGridSt kind, float sx, float sy);

/* --------------------------------------------------------------- post */

/* gsb_PostEffect family, staticBlur.c, ZFog.c, Shadow.c composites, and
 * gif_MoveImage: fullscreen or rectangle passes between targets.  Recorded
 * into the current list like any draw. */
void rd_post(RdPostKind kind, const RdPostParams *params);
/* RD_POST_FOG (fog_DrawFog): the fog sprite alone, drawn with the state in
 * force (the caller records ZFog.c's register writes as rd state first: the
 * colour target,
 * TEX0 as rd_target_texture(SCENE, RD_VIEW_DEPTH) with MODULATE and TCC RGBA,
 * TEX1, ALPHA, TEST, ZBUF mask, ABE).  The texel the sprite reads at UV
 * (u, v) is LUT[(Z >> 16) & 0xFF], Z the 32-bit GS Z of the depth view's
 * target at that texel (the PSMT8H read of the Z copy after ZFog.c's PSMT4
 * byte copy); the Z test compares params->z with that target's depth.
 * Fields:
 *   lut      256 x RGBA in index order (the CLUT as the GS looks it up)
 *   rgba     RGBAQ of the sprite (0x80, 0x80, 0x80, fogStrength)
 *   z        the sprite's GS Z (0xFFFFFF)
 *   rect     the two XYZ2 corners as the GS gets them, 12.4 window
 *            coordinates: x0, y0, x1, y1
 *   uv       the two UVs, 12.4 texels: u0, v0, u1, v1 */
/* RD_POST_MOTION_BLUR .. RD_POST_EYE_BLUR (staticBlur.c): one GS sprite,
 * PRIM 0x116 or 0x406 with ABE as gif_SpriteSensitiveOrg sends it, drawn
 * with the state in force
 * (target, depth, texture, TEX1, CLAMP, TEXA, ALPHA, ABE, PABE, FBA, TEST,
 * COLCLAMP, ZBUF, scissor: the caller records staticBlur.c's register
 * writes as rd state first) in the GS integer arithmetic: GS coverage, the
 * sprite's UV stepped in 12.4, nearest or the GS bilinear on 4-bit
 * fractions with TEXA applied to each texel before filtering, the texture
 * function (MODULATE, DECAL, HIGHLIGHT, HIGHLIGHT2), the alpha test, DATE
 * and the blend on integers against the destination as it was before the
 * sprite.  Fields:
 *   rect     the two XYZ2 corners as the GS gets them (12.4): x0, y0, x1, y1
 *   uv       the two UVs (12.4 texels): u0, v0, u1, v1
 *   rgba     RGBAQ
 *   z        the GS Z of the second vertex
 *   scalar   [0], [1] the TEX0 size 2^TW, 2^TH (CLAMP/REPEAT wrap there);
 *            [2] 1, not read (every present of a tick draws the tick's FIX
 *            over the tick's old frame, rd_interp.c feedback)
 *   lines    TEX0.TFX: 0 MODULATE, 1 DECAL, 2 HIGHLIGHT, 3 HIGHLIGHT2
 *   exactInt 1 */

/* ------------------------------------------- frame lifecycle and camera */

/* The flip (gsb_UpdateGSSystem -> sceGsSwapDBuff)
 * sends the scene's draw environment and, with fbClear, its clear packet on
 * GIF path 3 right before dl_Swap kicks the frame's lists, so the PS2 drew
 * every frame (keep frames too) over:
 *   FRAME FBP 0x40, ZBUF 0xC0 PSMZ32 write on, XYOFFSET centred (+0.5 line
 *   when the draw environment carries sceGsSetHalfOffset's half offset),
 *   SCISSOR full, PRMODECONT 1, COLCLAMP 1, DTHE 0, TEST 0x50000; then
 *   TEST 0x30000, PRIM 6 (sprite, no ABE, no TME, flat), RGBAQ = the BG
 *   colour, the full-scene sprite at Z 0, TEST 0x50000.
 * rd_frame_head records that, as rd state and an rd_clear_target, at the head
 * of list 0 and again at the head of list 11 of the open frame (call it right
 * after rd_begin_frame).  rd_frame_flip, called before the frame closes, sets
 * what the flip actually sent: the BG colour current at the flip (the PS2
 * consumes gsb_SetBGColor's packet then, one tick after the frame opened) and
 * the half offset of the draw environment that flip sends.  rd_end_frame keeps
 * the copy in the first replayed list (11 for a keep frame, 0 otherwise) and
 * turns the other into no-ops, so a full frame's list 11 runs in whatever
 * state list 10 left, as on the GS. */
typedef struct RdFrameHead {
    uint8_t rgba[4];   /* RGBAQ of the clear sprite (gsb_SetBGColor, alpha 0x80) */
    uint32_t z;        /* the clear sprite's Z (sceGsSetDefClear: 0) */
    uint32_t gsW, gsH; /* the scene size (GsBase.c gsFrame.w, ScreenHeight) */
    float aspect;      /* gsFrame.aspect, wExact: gsFrame.wExact (dump version 10); 0 = 4:3 */
    float wExact;
    uint8_t halfY; /* XYOFFSET.y + 8 (sceGsSetHalfOffset with half != 0) */
    uint8_t clear; /* fbClear: the clear packet is part of the flip */
    uint8_t _pad[2];
} RdFrameHead;

void rd_frame_head(const RdFrameHead *head);
/* Rewrites the recorded head's clear colour and half offset; no-op without a
 * recorded head in the open frame. */
void rd_frame_flip(const uint8_t rgba[4], int halfY);

/* rd_set_target's useOffset, bit 1: XYOFFSET.y + 0.5 GS pixel, the
 * field half offset sceGsSetHalfOffset writes into the flip's draw
 * environment.  Bit 0 keeps its meaning. */
#define RD_TARGET_OFFSET 1
#define RD_TARGET_HALF_Y 2

/* The ZBUF.PSM of a target's depth buffer, which fixes how GS Z maps to
 * depth (FrameCB g_z.x, gs_z_to_depth): every ZBUF the game writes is PSMZ32
 * (ZBUF 0x...000C0 with PSM nibble 0), so that is the default for SCENE and
 * temporary targets; PSMZ24/16 exist for completeness. */
typedef enum RdZFormat { RD_ZFMT_32 = 0, RD_ZFMT_24 = 1, RD_ZFMT_16 = 2 } RdZFormat;

void rd_set_target_z_format(RdTarget t, RdZFormat fmt);
/* GS Z to depth for a target's Z format: the scale FrameCB g_z.x carries
 * (PSMZ32: 2^-33 on a D32S8 depth buffer, 2^-32 on D24S8; PSMZ24 2^-24,
 * PSMZ16 2^-16). */
float rd_target_z_scale(RdTarget t);

/* gsb_MakeCommonMatrix's per-frame VU1 parameter block: the 16 quadwords
 * the packet unpacks (VIF UNPACK V4-32, 16 qw) to VU1 data memory 0..15,
 * referenced from the current position of every one of the 13 lists each
 * time it is built.  Matrices are column-major float[16] as the scratchpad
 * holds them (matrixptr offsets in parentheses).  rd keeps the last one
 * recorded in the open frame. */
typedef struct RdVuCommon {
    float unitW[4];       /* qw 0: 0, 0, 0, 1 */
    float clip[4];        /* qw 1: 4095, 4095, 0, 16777215 */
    float zero[4];        /* qw 2: 0 */
    uint32_t giftag[4];   /* qw 3: 0x8000, 0x302EC000, 0x512, 0 (EOP, PRE PRIM 0x5D, PACKED
                             ST RGBAQ XYZ2) */
    float screenView[16]; /* qw 4..7: world to GS screen, screen (+0xC0) x view (+0x80) = +0x100 */
    float viewport[16];   /* qw 8..11: +0x340 */
    float invView[16];    /* qw 12..15: inverse of the view, +0x380 */
} RdVuCommon;

void rd_set_vu_common(const RdVuCommon *block);
/* The block of the open frame, else of the last closed frame; NULL before
 * the first one. */
const RdVuCommon *rd_get_vu_common(void);

/* ------------------------------------------------------- verification */

/* rd can serialise the current RdFrame (all lists, payload arena, textures
 * referenced by id) so the replay tool (port/render/tools/rd_replay_tool.c)
 * can replay it headless on another backend.  Dumps contain game assets and
 * are never committed. */
bool rd_dump_frame(const char *path);
/* The tick before the last closed frame (the one the presenter blends
 * from), when it is closed and the tick right before; false (nothing
 * written) otherwise.  F12 zips it beside the frame, so `rd_replay_tool
 * --interp T` rebuilds the pictures between the two. */
bool rd_dump_prev_frame(const char *path);
/* The same three dumps as one malloc block (the caller frees it), for a
 * worker thread to write: the game thread pays a memory copy (and the wait
 * for the render thread every dump has), the disk and the zip are the
 * worker's (port/platform/dump_auto.c, issues 123 and 179). false: nothing
 * to dump, or the frame is over the 192 MiB limit (logged). */
bool rd_dump_frame_mem(void **buf, size_t *len);
bool rd_dump_prev_frame_mem(void **buf, size_t *len);
/* rd_dump_retained_frame below, in memory */
bool rd_dump_retained_frame_mem(uint32_t number, void **buf, size_t *len, uint32_t *dumped);
/* The log lines rd_dump_on_demand writes about the frame (the cull drops,
 * the water's blocks), without the files */
void rd_dump_on_demand_log(void);
/* The blended present's frame (F12, port/platform/window_host.c): the next
 * rd_present that draws a picture between two ticks (alpha below 1, not a
 * keep frame) writes the frame it drew (rd_interp.c's blended copy of the
 * tick, its commands, payload, scratch meshes and the ticks' cameras) to
 * path as an ordinary dump, after the present, so rd_replay_tool replays
 * it as drawn without --interp; a present at alpha 1 or of a keep frame,
 * the tick's own picture, writes nothing.  The next rd_present takes the
 * arm either way; NULL or "" disarms.  false: interpolation is off (no
 * rd_present draws), nothing armed.  An rd_present that draws nothing (a
 * movie, interpolation off, no closed frame) expires the arm, as does a
 * result poll with interpolation off or two frames closed since the arm.
 * rd_dump_blended_result  once the arm is taken: 1 written, 0 the present
 *                         was the tick's own picture, -1 the write failed,
 *                         with the present's frame and alpha; -3 the arm
 *                         expired, nothing written (the last closed frame,
 *                         alpha 1); -2 while armed or with nothing armed
 *                         (nothing reported) */
bool rd_dump_blended_arm(const char *path);
/* The last closed frame's character draws in words, for a capture's scene.txt
 * (rd_shot_draws.h): the length.  On the thread that closes frames. */
size_t rd_shot_draws_text(char *out, size_t cap);
int rd_dump_blended_result(uint32_t *frame, float *alpha);

/* The device-loss dump (port/platform/window_host.c loss_dump;
 * docs/port/RENDER.md, "The loss dump"): the frames the renderer still holds
 * are written as two ordinary dumps, the last closed frame (the one the lost
 * replay drew, or the tick it was blended towards) and the one before it
 * when the ring still holds it.  CPU data only (the commands, the payload,
 * the image texels and VU streams the renderer keeps), so it works after the
 * device is gone.  rd_dump_retained_frames says which frames those are
 * (held: the ring has one there; closed; its number), and the window writes
 * each with rd_dump_retained_frame below, logging before each write, so a
 * write that never returns names its frame and file (issue 123). */
typedef struct RdRetainedFrame {
    bool held, closed;
    uint32_t number;
} RdRetainedFrame;

void rd_dump_retained_frames(RdRetainedFrame *last, RdRetainedFrame *prev);
/* One retained frame by number (the slow-scene dump, window_host.c
 * slow_scene_write, issue 179): the frame `number` to path when the ring
 * still holds it as the last closed frame or the one before; nothing when
 * it does not (rd_frame_retained says which beforehand).  The number
 * written into *dumped (0: nothing written; may be NULL).  True when the
 * frame was written. */
bool rd_dump_retained_frame(uint32_t number, const char *path, uint32_t *dumped);
/* Whether the ring holds frame `number` as the last closed frame or the one
 * before (the thread that records frames) */
bool rd_frame_retained(uint32_t number);
/* The rc bench's pick of the hall cutscenes' frames (port/render/rd_bench.h
   RD_BENCH_STATUE_PREFIX, RD_BENCH_GUARD_PREFIX): the draws in a frame the
   renderer still holds of the meshes named for the statue and for the
   guards, on the game's thread; false when it does not hold the frame */
bool rd_frame_retained_named(uint32_t number, uint32_t *statue, uint32_t *guards);

/* Which frames the loss dump writes (issue 179; rd_loss_pick.h): the frame
 * of the submission that failed, and the one replayed before it.  The
 * backend's tags say which submission it was (RhiGpuProgress: the wait that
 * failed, else the first not seen finished, else the frame after the newest
 * numbered); the ring holds only the newest closed frames, so a frame the
 * GPU may not have finished is copied to memory when the ring reuses its
 * slot while a slot wait has stalled 100 ms or more (at most 4 copies, 16
 * MiB each, held only while a submission is open at or after them; a loss
 * with no stall before it finds no copy, and the pick falls back to the
 * frames the ring holds).  rd_loss_plan stops the copies for good (no
 * recycle copies or frees after it; one in progress is waited for, up to
 * 3 s, else the copies are not used) and reads all of it (the main thread,
 * with the render thread drained, or the watchdog's while the main thread
 * is blocked); the fields tell which frame is which and what is held.
 * how: an RdLossHow (rd_loss_pick.h).  writeFrame/writeBefore: the frames
 * to write (the lost one and the one before it when held, else the nearest
 * held, 0 none), writeFromCopy: it is a memory copy, not a ring slot.
 * rd_dump_loss_frame writes one of them to path (the ring's closed slot or
 * the copy); false when it is held by neither or the write fails.
 * rd_loss_plan_text: one line saying all of it. */
typedef struct RdLossPlan {
    int how;
    uint32_t replay, frame, before;
    bool frameHeld, beforeHeld;
    uint32_t writeFrame, writeBefore;
    bool writeFromCopy, writeBeforeFromCopy;
    uint32_t waitFrame, openFrame, newestFrame, newestReplay;
    uint32_t heldCount, heldOldest, heldNewest;
    uint32_t copies, copyKB, copyMaxKB;
    uint64_t copiesTaken, copiesSeen, copiesBig, copiesFailed, copiesThrottled;
    /* a copy in progress on the game thread did not finish in time (its
     * drain blocked): the copies were left alone, the frames come from the
     * ring */
    bool copiesUnused;
} RdLossPlan;

void rd_loss_plan(RdLossPlan *plan);
void rd_loss_plan_text(const RdLossPlan *plan, char *out, size_t size);
bool rd_dump_loss_frame(uint32_t number, const char *path, uint32_t *dumped, bool *fromCopy);

/* The loss bisect (docs/port/RENDER.md, "The loss bisect"): the frame of
 * the dump at path replayed in this renderer one pass longer each time
 * (the pass window, rd_internal.h rd__replay_set_window: passes 1..k),
 * waiting for the GPU after each (rhi_wait_idle), until the device is lost
 * or the whole frame has run.  Nothing is presented.  The frame's pipelines
 * are made first through rhi_create_pipelines in batches, with the progress
 * function (rd_set_pipeline_progress) as rd_precreate_pipelines runs it; a
 * nonzero return stops the bisect (RD_BISECT_NOT_RUN).  The renderer must
 * have a device; a loss leaves it lost (the caller shuts it down). */
typedef enum RdBisectResult {
    RD_BISECT_NOT_RUN = 0, /* no device, the dump could not be read, or the progress function
                              stopped it: line says why */
    RD_BISECT_LOST,        /* pass `pass` lost the device: line names it */
    RD_BISECT_CLEAN        /* every pass ran without a loss */
} RdBisectResult;

typedef struct RdLossBisect {
    RdBisectResult result;
    uint32_t frame;   /* the dump's frame number */
    uint32_t pass;    /* RD_BISECT_LOST: the pass (1, 2, ...); 0: before any pass drew */
    uint32_t draws;   /* RD_BISECT_LOST: the draws that pass asked for (the second level's N) */
    uint32_t passes;  /* the frame's passes, counted by a replay that draws nothing */
    uint32_t replays; /* the replays it took (the count and passes 1..k; not the
                         replays that only name the frame's pipelines) */
    double ms;        /* the wall time */
    /* RD_BISECT_LOST: the pass that lost the device, in the pass ring's
     * words (rd_passring.h rd_passring_format_bisect); RD_BISECT_NOT_RUN:
     * why; RD_BISECT_CLEAN: empty */
    char line[320];
    /* RD_BISECT_LOST: the pass that began after it (its first command ran
     * up to that pass's start and drew nothing), "" when none */
    char next[320];
} RdLossBisect;

void rd_loss_bisect(const char *path, RdLossBisect *out);

/* The loss bisect's last step (issue 179): the bisect above waits for the
 * GPU after every replay, so two pictures never overlap as they do in the
 * game.  This replays the frame of the dump at beforePath (NULL or
 * unreadable: left out) and the frame of lostPath alternately, `rounds`
 * times each, with no wait for the GPU between them (only the frame slot's
 * own wait, two in flight, as the game's pictures have), then waits once.
 * Nothing is presented (no overlay or swapchain: the start-up has no UI to
 * draw).  result: RD_BISECT_LOST (the device was lost: lostAt, the replay of
 * `replays` made that did, 0 when the final wait did), RD_BISECT_CLEAN,
 * RD_BISECT_NOT_RUN with line saying why.  The renderer must have a device;
 * a loss leaves it lost. */
typedef struct RdLossOverlap {
    RdBisectResult result;
    uint32_t lostFrame, beforeFrame; /* the frames replayed (0: beforeFrame not) */
    uint32_t rounds, replays, lostAt;
    double ms;
    char line[320];
} RdLossOverlap;

void rd_loss_overlap(const char *lostPath, const char *beforePath, uint32_t rounds,
                     RdLossOverlap *out);

/* The loss bisect's second level (port/render/rd_bisect_plan.h): what one
 * draw of the window was, noted while a draw window is set (no work
 * otherwise).  The draw's place (list, command, its number in the pass),
 * kind (RDC_* type; vu: a VU draw), the mesh, the program and its shaders,
 * the index range drawn (count from first) and the values' span and
 * marked triangles, the batch, the clip mode, the texture bound (id, size,
 * texel format, mip levels) and the pipeline key's words. */
typedef struct RdDrawNote {
    uint8_t valid, vu, type, prog, vs, fs, clip, skinned;
    int8_t list;
    uint8_t texFormat, texMips;
    uint32_t cmd, ordinal, count, first, batch;
    uint32_t tex, texW, texH;
    uint32_t spanLo, spanHi, marked;
    char mesh[25];
    char key[96];
    /* a VU draw's uniform block as the CPU wrote it (its IcoVuCB, 64-bit
       FNV-1a; 0 not a VU draw): the why steps' inputs */
    uint64_t cbHash;
} RdDrawNote;

/* the note in a line ("list 0 command 27, mesh st26a_p1, prog 0 vs 5 fs 5
 * clip 0, ...") */
void rd_draw_note_text(const RdDrawNote *n, char *out, size_t size);

/* One step of the second level: the frame of the dump at path (its
 * pipelines made first, as rd_loss_bisect does) replayed once with passes
 * 1 .. pass - 1 and draws drawFirst .. drawLast of pass `pass` (numbered
 * as the first level counted them) that pass filter (RdBisectFilter, arg
 * its value: 0 every draw, 1 every draw with the VU draws' marks left out,
 * 2 the draws of vertex shader arg, 3 the VU draws of clip mode arg, 4 the
 * skinned draws, 5 the draws binding texture arg), then a wait for the
 * GPU.  result: RD_BISECT_LOST or RD_BISECT_CLEAN, RD_BISECT_NOT_RUN with
 * line saying why; note: the last draw the step recorded. */
typedef struct RdLossStep {
    RdBisectResult result;
    uint32_t passes; /* the frame's passes */
    uint32_t draws;  /* the draws pass `pass` asked for (before the window) */
    uint32_t drawn;  /* the draws the step recorded in it */
    double ms;
    RdDrawNote note;
    char line[320];
} RdLossStep;

void rd_loss_bisect_step(const char *path, uint32_t pass, uint32_t drawFirst, uint32_t drawLast,
                         int filter, uint32_t arg, RdLossStep *out);
/* A dump's frame size and aspect without loading it (the loss bisect sizes
 * its renderer with them); false when path is no dump this version reads
 * or its size is outside 1..4096. */
bool rd_dump_frame_size(const char *path, uint32_t *gsW, uint32_t *gsH, float *aspect);
/* DISPLAY (the reduced frame; the output: rd_read_presented) read back,
 * tightly packed RGBA8.  dst NULL: *w and *h get the size dst must have room
 * for (a read may give less), nothing read.  The game's: the port's own calls
 * are rd_read_display_here (rd_read_site.h). */
bool rd_read_display(void *dst, uint32_t *w, uint32_t *h);

/* --------------------------------------------------------- statistics */
typedef struct RdStats {
    uint32_t draws, pipelines, pipelineCreates, textureUploads, tempTargets, bytesPayload;
    float gpuMs;
    uint32_t tempReused; /* temporary targets that took a pooled texture */
} RdStats;

const RdStats *rd_get_stats(void);

/* The region rule's card verdicts decided on the CPU since the start
 * (rd_mesh.c, rd_mesh.h RdVuCards): free-standing strips tested, triangles
 * tested (the first passing one ends a strip), and the time it took in ms,
 * all on the simulation's thread as the draws are recorded (the window's
 * summary line gives them per step) */
void rd_vu_card_counts(uint64_t *strips, uint64_t *triangles, double *ms);

/* One record per replay (rd_end_frame's, rd_present's, the replay tool's).
 * CPU phases in ms: interp (rd__interp_frame building the blended copy), wait
 * (rhi_wait_frame:
 * the GPU finishing the frame RHI_FRAMES_IN_FLIGHT replays ago), acquire
 * (the swapchain image), upload (textures, meshes, temporary target clears
 * into the ring and their copies), walk (the command lists: state, geometry
 * expansion, ring writes and command encoding), of which bind (bind group
 * creation), submit, present (the present call), readback (synchronous
 * readbacks: dumps and screenshots only).  The counts are RhiStats deltas
 * since the previous record, so they include what the recording of the
 * frame created (temporary targets, textures).  GPU times come from
 * timestamps when the backend has them (gpuValid), RHI_FRAMES_IN_FLIGHT
 * replays later; rd_perf_pop returns a record once they are in. */

/* The picture effects RdPerfRecord.gpuPostMs times apart.  Each is part of
 * the list (or, for the CRT filter, the present) it runs in, so their times
 * are also inside gpuListMs and gpuPresentMs.  The replay tells them by the
 * effect a post sprite names and by the target a pass draws into:
 * REDUCTION the scene shrunk into the shown picture (gsb_Reduction), FOG,
 * MOTION_BLUR (the motion blur), AURA (the feedback blur of the aura: its
 * own targets AURA_WORK, AURA_TAP, FEED128 and its sprites), GLOW (flare,
 * bloom and the sun's eye blur), DOF (depth of field), SOFTEN (the screen
 * softening: the AA0/AA1 passes and the pass into SCENE right after them),
 * CRT (the CRT filter's passes in the present), MSAA (the anti-aliasing's
 * resolve of the multisampled SCENE, rd_replay.c msaaEnd), CRACK (the crack
 * filler above 1x before the fog: its copies of SCENE's colour and depth,
 * its count and its draw, rd_crack_fill.c; inside the fog's list). */
enum {
    RD_PERF_POST_REDUCTION = 0,
    RD_PERF_POST_FOG,
    RD_PERF_POST_MOTION_BLUR,
    RD_PERF_POST_AURA,
    RD_PERF_POST_GLOW,
    RD_PERF_POST_DOF,
    RD_PERF_POST_SOFTEN,
    RD_PERF_POST_CRT,
    /* the MSAA epoch's resolves of SCENE (rd_replay.c msaaEnd) */
    RD_PERF_POST_MSAA,
    /* the crack filler above 1x (rd_crack_fill.c rd__crack_fill) */
    RD_PERF_POST_CRACK,
    RD_PERF_POST_COUNT
};

/* A RD_PERF_POST_* in plain words ("reduction", "depth of field", ...) */
const char *rd_perf_post_name(int post);

/* The pieces of GPU work the per-pass timing tells apart (RdPerfPass.kind,
 * RdPerfRecord.passKinds; rd_perf.c rd__perf_pass, docs/port/RENDER.md,
 * "Performance records"), each begun outside any render pass: UPLOAD the
 * uploads at the replay's head (textures, meshes, the new targets' clears),
 * PREPASS the VU vertex pre-pass and its copies into the record buffer,
 * RENDER a render pass of the lists (rd_replay.c beginPass: a draw's, a
 * clear's own, the COLCLAMP 0 wrap's, the shadow count's reduction), COPY a
 * target copied into another (RDC_COPY), SNAP a target copied into its
 * snapshot (a draw that reads the target it draws into), DATE the DATE
 * snapshot's pass, FOG_COPY the fog's depth read made ready (the copy of
 * the depth on the copy path, the buffer path's two transfers, the fog
 * table's upload), EXACT the exact blend's copies and pass, MSAA the MSAA
 * epoch's resolves and spreads, STENCIL a shadow reset's stencil clear as a
 * pass of its own, PRESENT the present (DISPLAY onto the window, the CRT
 * filter), WAIT the display wait: no pass, the stretch from the end of a
 * presenting picture's scene list (its start stamp, the list's last
 * command) to the start of the present's own list, which alone waits for
 * the window's image (rd_submit.c; RdPerfRecord.gpuDisplayWaitMs; not
 * counted among the passes). */
enum {
    RD_PERF_PASS_UPLOAD = 0,
    RD_PERF_PASS_PREPASS,
    RD_PERF_PASS_RENDER,
    RD_PERF_PASS_COPY,
    RD_PERF_PASS_SNAP,
    RD_PERF_PASS_DATE,
    RD_PERF_PASS_FOG_COPY,
    RD_PERF_PASS_EXACT,
    RD_PERF_PASS_MSAA,
    RD_PERF_PASS_STENCIL,
    RD_PERF_PASS_PRESENT,
    RD_PERF_PASS_WAIT,
    RD_PERF_PASS_KIND_COUNT
};

/* A RD_PERF_PASS_* in plain words ("uploads", "DATE snapshot", ...) */
const char *rd_perf_pass_kind_name(int kind);
/* The name a log line prints: the same, but "before list 0" for the uploads
   on a tile-based GPU (the CSV `kind` keeps rd_perf_pass_kind_name) */
const char *rd_perf_pass_kind_display(int kind, bool tiler);

struct RdPerfRecord;
/* The GPU time a picture that pacing reads (the present allowance's figure
 * and budget, the step rule, automatic resolution): the record's span
 * (gpuMs) less its display wait (gpuDisplayWaitMs), never below 0; 0 for a
 * record without GPU times.  The present's own list waits for the window's
 * image between the two lists' stamps (rd_submit.c), so under vsync on a
 * driver that waits whole batches the span now holds the wait, which fell
 * before the first stamp while a picture was one list; less the wait,
 * pacing reads the GPU's own work as before.  Where the stamps run ahead of
 * the wait (issue 179's Mali) the wait figure is about 0 and the input is
 * the span, as it was there.  The perf lines print the span and the wait
 * apart. */
double rd_perf_pace_gpu_ms(const struct RdPerfRecord *r);

/* RdPerfPass.target: a named target (RdTargetId: SCENE, WORK0, ...) or one
 * of these */
enum {
    RD_PERF_TARGET_BLOCK = RD_TARGET_COUNT, /* a render-to-texture block */
    RD_PERF_TARGET_TEMP,                    /* another temporary target */
    RD_PERF_TARGET_NONE,                    /* none (the uploads), or gone */
    RD_PERF_TARGET_WINDOW,                  /* the window (the present) */
    RD_PERF_TARGET_RECORD,                  /* the VU pre-pass's record */
    RD_PERF_TARGET_ROWBOX,                  /* the aura's row sums (rd_aura_box.c) */
    RD_PERF_TARGET_SHADOW_COUNT             /* the shadow count at its GS size (rd_shadow_one.c) */
};

/* RdPerfPass.target as text: "SCENE", "block", "window", "ROWBOX", ... */
const char *rd_perf_target_name(int code);

/* One piece of a timed replay's GPU work (rd_perf_passes_of): what it is,
 * the list walked and the effect in force when it began, its colour target
 * and size in texels (a copy's source; the present: the window), the draws
 * and pipeline binds the RHI recorded in it, its GPU time (from its
 * timestamp to the next one, so the barriers before it and any work the
 * replay did not name in between count for it; -1 when a stamp is missing)
 * and the CPU time the replay took to record it, in microseconds; where
 * the backend has a busy clock (rhi.h rhi_read_timestamps_busy: OpenGL),
 * busyValid and gpuBusyUs, the part of gpuUs the GPU ran after the work
 * was handed over (the rest it waited for the CPU). */
typedef struct RdPerfPass {
    uint8_t kind;   /* RD_PERF_PASS_* */
    uint8_t target; /* RdTargetId or RD_PERF_TARGET_* */
    int8_t list;    /* 0 .. RD_LIST_COUNT - 1; -1: the uploads, the pre-pass, the present */
    int8_t post;    /* RD_PERF_POST_*, -1 none */
    uint16_t w, h;
    uint32_t draws, pipelineBinds;
    float gpuUs, cpuUs;
    float gpuBusyUs;
    uint8_t busyValid;
    /* what part of its target's work it is (RD_PERF_SUB_*: the shadow levels'
     * step or tent, rd_shadowres.c through rd__perf_pass_sub; 0 none) */
    uint8_t sub;
    /* OpenGL: the bound groups' entries in it and those skipped as already
     * bound (RhiStats.entryBinds, entryBindsSkipped; 0 elsewhere) */
    uint32_t entryBinds, entrySkipped;
    /* a render pass's area (rd_pass_area.c, RhiRenderPassDesc.area): its
     * offset and size in texels; aw 0 the whole target */
    uint16_t ax, ay, aw, ah;
    /* the attachment memory the piece's render passes asked for and its
     * texture copies' bytes (RhiStats.passColorLoadBytes ... copyTextureBytes
     * between two starts, rhi_traffic.h), KB: colour and depth-stencil
     * loaded and stored, cleared in tile memory; and the passes' render-area
     * texels, thousands */
    uint32_t colorLoadKB, colorStoreKB, depthLoadKB, depthStoreKB, clearKB, copyKB;
    uint32_t kTexels;
} RdPerfPass;

/* RdPerfPass.sub: the shadow levels' passes (rd_shadowres.c): a level's step
 * (its first pass of the chain, from the count or the level before) and its
 * tent (the blur across and down, or the cuts' one pass, or the clear of an
 * empty count); a release candidate's flicker watch's pass (rd_live_flick.c,
 * which reads its own pieces' times) */
enum { RD_PERF_SUB_NONE = 0, RD_PERF_SUB_SR_STEP, RD_PERF_SUB_SR_TENT, RD_PERF_SUB_FLICK };

/* A piece's label as the window's summary writes it: the effect for a
 * render pass of one, "shadow" for the shadow count's (its target "count":
 * "shadow count 848x448"), "list N" for another render pass, else the kind
 * ("DATE snapshot"); the length written, as snprintf */
int rd_perf_pass_label(const RdPerfPass *p, char *buf, size_t n);

/* Why a code 36 batch's cut and kick draws were kept apart
 * (RdPerfRecord.vuFuseKept; rd_replay_vu.c vuFuseVerdict, in this order):
 * OFF the fuse off ([dev] vu_fuse = false, or the draw merge off); BUILD
 * the program's entry has no merge build (only those mark the kick's
 * pixels); PASSES a plan of two passes or more (the alpha test's split, no
 * dual-source blending); DST a destination read or DATE through the
 * stencil bit; BLEND the cut's blend form cannot give Cs per pixel (the
 * premultiplied adds and subtracts, the Ad forms, Cd*As + Cd); PLANES the
 * cut's pixel shader reads no mark (neither vu_ps / vu_texa_ps, which read
 * VuVSOut.r.w, nor a no-planes twin without a clip plane, which reads the
 * plane distance's sign: none expected); PLANS the two plans differ in more
 * than the blend */
enum {
    RD_VU_FUSE_OFF,
    RD_VU_FUSE_BUILD,
    RD_VU_FUSE_PASSES,
    RD_VU_FUSE_DST,
    RD_VU_FUSE_BLEND,
    RD_VU_FUSE_PLANES,
    RD_VU_FUSE_PLANS,
    RD_VU_FUSE_WHY_COUNT
};

/* Why a mesh has no facing data, so its draws have no side bands on a frame
 * wider than 4:3 (RdMeshRec.facingWhy; RdPerfRecord.vuBesideNoFacing, the 10
 * s line's "side bands:" clause; docs/port/VU1_PROGRAMS.md "The winding
 * mark"): NO_TABLE a prelit mesh built without the EE's table (rebuilt from
 * its packet where no strip records were written and none was kept for its
 * stream in this run: a save state loaded into a fresh run, a morphed
 * stream, the store emptied past 32 MiB, a vertex without a normal; an older
 * dump's prelit mesh), REPLACED a model pack's prelit replacement (no
 * normals, no table), COPY a copy whose index list differs from its
 * source's (rd__vu_mesh_copy_marks), OTHER no memory for the marks or a
 * stream the marks do not fit (a sheet) */
enum {
    RD_VU_NOFACE_NO_TABLE,
    RD_VU_NOFACE_REPLACED,
    RD_VU_NOFACE_COPY,
    RD_VU_NOFACE_OTHER,
    RD_VU_NOFACE_COUNT
};

/* Why a planned replay dropped no depth store (RdPerfRecord.storeWhy;
 * rd_store_plan.c rd__store_plan_end, docs/port/WORK_BUFFERS.md "The store
 * plan"), for the depth the line names (SCENE's where the replay has it):
 * NONE a store was dropped, or no pass had a depth; EFFECTS the present
 * reads SCENE's depth for an effects program ([video] effects_depth with
 * one loaded); KEEP a read before the clear or a readback kept it; STENCIL
 * a shadow window was open on it (rd__stencil_live); ANY a command the plan
 * does not know came later; LAST no pass with the depth bound began after
 * its last touch; FULL more depths than the plan holds; UPSCALE the
 * upscale point reads SCENE's depth after the lists */
enum {
    RD_STORE_WHY_NONE,
    RD_STORE_WHY_EFFECTS,
    RD_STORE_WHY_KEEP,
    RD_STORE_WHY_STENCIL,
    RD_STORE_WHY_ANY,
    RD_STORE_WHY_LAST,
    RD_STORE_WHY_FULL,
    RD_STORE_WHY_UPSCALE,
    RD_STORE_WHY_COUNT
};

/* Why a DATE snapshot was taken (RdPerfRecord.dateRetakeWhy; rd_date_cut.c
 * rd__date_snapshot, rd__date_retake's inputs): FIRST none taken yet this
 * replay, TARGET it held another target, WRITTEN something may have written
 * the target's alpha since (the write serial moved), AREA nothing wrote it
 * but the draw's area was not held, TOUCHED the snapshot texture was used
 * elsewhere since.  rd__date_retake_word gives the 10 s line's words. */
enum {
    RD_DATE_RETAKE_FIRST,
    RD_DATE_RETAKE_TARGET,
    RD_DATE_RETAKE_WRITTEN,
    RD_DATE_RETAKE_AREA,
    RD_DATE_RETAKE_TOUCHED,
    RD_DATE_RETAKE_COUNT
};

/* RdPerfRecord.passAreaWhy: why a render pass on a target with its own
 * depth (SCENE) began whole, the first that holds (rd_pass_area.c
 * rd__pass_area_begin; docs/port/WORK_BUFFERS.md "The pass area"): SCAN no
 * scan entry for the command it began at (the switch off, a pass window,
 * another replay's scan, the target's size changed); CLEAR it takes a clear
 * as its load; MSAA in the MSAA epoch; STORAGE a storage pass; BEGIN begun
 * at a command no area starts at (a clear's pass, a fold's or a flush's
 * draw); VU, FOG, SHADOW, POST, SCREEN the first command of the pass's run
 * whose texels only the GPU knows: a VU draw (mesh, skinned, grid,
 * particles), the fog, a shadow command, a post sprite other than the
 * aura's, a flat draw under DATE or COLCLAMP 0's wrap; EMPTY nothing drawn;
 * LARGE the draws' tiles leave no tile column or row of the target out (a
 * full-frame sprite: the aura's paste, list 11's fades) */
enum {
    RD_AREA_WHY_SCAN,
    RD_AREA_WHY_CLEAR,
    RD_AREA_WHY_MSAA,
    RD_AREA_WHY_STORAGE,
    RD_AREA_WHY_BEGIN,
    RD_AREA_WHY_VU,
    RD_AREA_WHY_FOG,
    RD_AREA_WHY_SHADOW,
    RD_AREA_WHY_POST,
    RD_AREA_WHY_SCREEN,
    RD_AREA_WHY_EMPTY,
    RD_AREA_WHY_LARGE,
    RD_AREA_WHY_COUNT
};

/* RdPerfRecord.lastStoreWhy: why the pass holding a depth's last touch kept
 * its store (rd_pass_cut.c rd__last_store_drop, counted once a depth a
 * replay at rd__store_plan_end: the reason of the last pass begun with the
 * depth bound before its last touch was done; docs/port/WORK_BUFFERS.md
 * "Passes cut"): NOSCAN no scan this replay; SETTING MSAA, the exact blend,
 * GS state as shader data, the pass split or the tool's pass window; PASS
 * the pass was not begun by a draw on its colour and this depth (a post
 * sprite's, a clear's or a fold's pass); LOAD the depth not loaded (a
 * clear's load); SHADOW a shadow window open on the depth; UNKNOWN a
 * command the store plan does not know; and the first command of the pass
 * (its start, or between it and the last touch) the walk may end the pass
 * at: DATE a DATE draw; TARGET a draw sampling its own target, a depth
 * view, or a target not readable when the pass began; WRAP a flat draw
 * under COLCLAMP 0's wrap; POST a post sprite; FOG the fog other than at
 * the pass's start on the local read with no probe and no edge read due;
 * ELSEWHERE a draw on another colour or depth; OTHER a clear, a copy, an
 * exact blend, a shadow command or another action */
enum {
    RD_LAST_WHY_NOSCAN,
    RD_LAST_WHY_SETTING,
    RD_LAST_WHY_PASS,
    RD_LAST_WHY_LOAD,
    RD_LAST_WHY_SHADOW,
    RD_LAST_WHY_UNKNOWN,
    RD_LAST_WHY_DATE,
    RD_LAST_WHY_TARGET,
    RD_LAST_WHY_WRAP,
    RD_LAST_WHY_POST,
    RD_LAST_WHY_FOG,
    RD_LAST_WHY_ELSEWHERE,
    RD_LAST_WHY_OTHER,
    RD_LAST_WHY_COUNT
};

/* RdPerfRecord.pipeFamily's counts: one per pipeline key family
 * (rd_internal.h RdKeyFamily) */
#define RD_PERF_PIPE_FAMILIES 8
/* RdPerfRecord.cullHizOcc's counts: the occlusion test's occluder
 * candidates by reason (rd_vis.h RD_VIS_HZ_OCC_USED .. RD_VIS_HZ_OCC_NOTRI) */
#define RD_PERF_HIZ_OCC 9

enum { RD_PRESENT_ELSEWHERE = 0, RD_PRESENT_ON_SUBMIT = 1, RD_PRESENT_IN_STEP = 2 };

/* the reasons rd_shadow_box.c counts (RdPerfRecord.shadowBoxWhy) */
#define RD_SHADOW_BOX_WHYS 8
/* the reasons rd_shadow_tile.c counts (RdPerfRecord.shadowTileWhy) */
#define RD_SHADOW_TILE_WHYS 8
/* the reasons rd_no_volume.c counts (RdPerfRecord.noVolumeWhy) */
#define RD_NO_VOLUME_WHYS 8

/* Why SCENE's render pass ended mid-picture and was begun again
 * (RdPerfRecord.breakN; rd_perf_hooks.c, the first other piece of GPU work
 * between the two: rd_perf_more.h rd_perf_break_of; docs/port/
 * ANDROID_DIAGNOSTICS.md "The cost counters"): DATE a DATE snapshot,
 * SHADOW the shadow count, its levels or a shadow reset's stencil pass,
 * AURA the aura's passes, REDUCTION the reduction, CRACK the crack fill,
 * GLOW the glow's passes, LAMPS a work buffer's pass outside the glow's
 * effect (the lamps), COPY a copy, a snapshot, the fog's depth read, the
 * exact blend's or MSAA's copies, PRESENT the present, AGAIN SCENE begun
 * again with no piece between (a pass split for another reason: a
 * destination-read switch, a depth change), OTHER another pass */
enum {
    RD_BREAK_DATE = 0,
    RD_BREAK_SHADOW,
    RD_BREAK_AURA,
    RD_BREAK_REDUCTION,
    RD_BREAK_CRACK,
    RD_BREAK_GLOW,
    RD_BREAK_LAMPS,
    RD_BREAK_COPY,
    RD_BREAK_PRESENT,
    RD_BREAK_AGAIN,
    RD_BREAK_OTHER,
    RD_BREAK_COUNT
};

/* Each break's names (RdPerfRecord.breakPiece, breakSub, breakPost;
 * rd_perf_hooks.c): the first piece between the two SCENE passes
 * (RD_BREAK_PIECE_*, NONE for AGAIN: rd_perf_more.h rd_perf_break_piece),
 * what the pass begun again changed against SCENE's last pass begun
 * (RD_BREAK_SUB_*: rd_replay.c beginPass's note, rd__perf_hooks_scene),
 * and the effect in force as it began (RD_PERF_POST_* + 1, 0 the lists) */
enum {
    RD_BREAK_PIECE_NONE = 0,
    RD_BREAK_PIECE_DATE,      /* a DATE snapshot */
    RD_BREAK_PIECE_STENCIL,   /* a stencil pass (a shadow reset's) */
    RD_BREAK_PIECE_COUNT_PS2, /* the shadow count at the GS's size */
    RD_BREAK_PIECE_LEVELS,    /* the shadow levels (SHADOW0-2) */
    RD_BREAK_PIECE_ROWBOX,    /* the aura's row sums */
    RD_BREAK_PIECE_AURA_WORK, /* the aura's buffer */
    RD_BREAK_PIECE_AURA_TAP,  /* the aura's taps */
    RD_BREAK_PIECE_FEED,      /* the aura's feedback (FEED128, held) */
    RD_BREAK_PIECE_WORK,      /* a work buffer (WORK0-3, the pad) */
    RD_BREAK_PIECE_DISPLAY,   /* DISPLAY (held) */
    RD_BREAK_PIECE_AA,        /* the softening's buffers (AA0, AA1) */
    RD_BREAK_PIECE_COPY,      /* a copy */
    RD_BREAK_PIECE_SNAP,      /* a snapshot */
    RD_BREAK_PIECE_FOG_COPY,  /* the fog's depth read */
    RD_BREAK_PIECE_EXACT,     /* the exact blend's copy */
    RD_BREAK_PIECE_MSAA,      /* the MSAA resolve */
    RD_BREAK_PIECE_PRESENT,   /* the present */
    RD_BREAK_PIECE_PREPASS,   /* the VU pre-pass */
    RD_BREAK_PIECE_OTHER,     /* another pass (a block, a temporary target) */
    RD_BREAK_PIECE_COUNT
};

enum {
    RD_BREAK_SUB_UNIT = 0,   /* begun by a unit's own pass (not rd_replay.c beginPass) */
    RD_BREAK_SUB_CLEAR,      /* a clear as its load op */
    RD_BREAK_SUB_TARGET,     /* SCENE's colour texture swapped (a blur's swap) */
    RD_BREAK_SUB_STORAGE,    /* into or out of the exact blend's storage read */
    RD_BREAK_SUB_MSAA,       /* into or out of the MSAA epoch */
    RD_BREAK_SUB_DEPTH,      /* another depth (or none) attached */
    RD_BREAK_SUB_DEPTH_READ, /* the depth readable or not (the fog's local read) */
    RD_BREAK_SUB_AREA,       /* the same state, ended past its area commands (rd_pass_area.c) */
    RD_BREAK_SUB_LAYER,      /* the same state, ended at the display layer or upscale point */
    RD_BREAK_SUB_BENCH,      /* the same state, ended by the rc bench's extra break */
    RD_BREAK_SUB_ENDED,      /* the same state, ended by a unit (rd__replay_end_pass) */
    RD_BREAK_SUB_AFTER_UNIT, /* the same state, the pass before a unit's own */
    RD_BREAK_SUB_SAME,       /* the same state, ended by the replay itself */
    RD_BREAK_SUB_COUNT
};

#define RD_BREAK_POSTS (RD_PERF_POST_COUNT + 1)

/* the reasons a shadow above 1x is drawn at the PS2's size
 * (RdPerfRecord.shadowFineWhy; rd_shadowres.h RD_SR_WHY_*) */
#define RD_SHADOW_FINE_WHYS 12

typedef struct RdPerfRecord {
    uint32_t replay; /* 1, 2, ... */
    uint32_t frame;  /* the replayed frame's number */
    uint8_t interpolated, keep, presented, gpuValid;
    double totalMs, interpMs, waitMs, acquireMs, uploadMs, walkMs, bindMs, submitMs, presentMs,
        readbackMs;
    double fenceWaitMs; /* the backend's blocked time on GPU completion (inside wait, readback) */
    /* presentMs timed apart (rhi.h rhi_present_split, Vulkan, and OpenGL's
     * swap as the driver's call; presentSplit 0 elsewhere, 1 with the
     * driver's call, 3 the same for the log alone (OpenGL), 2 the lock's wait only, no
     * present call made): the swapchain lock's wait, the driver's present call
     * (vkQueuePresentKHR), the surface poll after it; presentEndMs the
     * present's end on rd's monotonic ms clock (startMs's), 0 when nothing
     * was presented.  The window's lines on a present that blocked (issue
     * 123, window_stall.c) */
    uint8_t presentSplit;
    double presentLockMs, presentCallMs, presentPollMs, presentEndMs;
    /* where the present ran (RD_PRESENT_*): the submit thread (its job's
     * times taken, rd__perf_submit_times), inside the game's step (Frame
     * rate Original's replay with the game thread waiting, rd_end_frame),
     * or elsewhere (the render thread's own job, a present of the window's);
     * the window's line on a present that blocked names the first two */
    uint8_t presentThread;
    /* the earlier pictures still on the GPU when the submit thread handed
     * this one to it, + 1 (rd_submit_thread.c gpuHandOver: the last two jobs'
     * submissions read, no wait; RdSubmitJob.onGpu); 0 not known (no submit
     * thread: the render thread submits).  The per-picture table's on_gpu
     * (port/platform/pic_log.h) */
    uint8_t handOnGpu;
    uint32_t buffersCreated, buffersDestroyed, texturesCreated, texturesDestroyed;
    uint32_t memoryAllocs, memoryFrees, bindGroups, pipelineBinds, bindGroupBinds;
    /* the binds and state sets the RHI's bind cache found already in force
     * and recorded nothing for (RhiStats.pipelineBindsSkipped,
     * bindGroupBindsSkipped, stateSetsSkipped) */
    uint32_t pipelineBindsSkipped, bindGroupBindsSkipped, stateSetsSkipped;
    uint32_t dynamicSets; /* dynamic depth and blend commands (RhiStats.dynamicSets) */
    /* of those, the blend equations for draws without blending and those
     * that replaced a dual-source one (RhiStats.blendEqOffSets,
     * dualLeftovers) */
    uint32_t blendEqOffSets, dualLeftovers;
    uint32_t draws, renderPasses, barriers, copies, fenceWaits, waitIdles, readbacks;
    /* compute dispatches (RhiStats.dispatches: the VU record's under the
     * compute builds, rd_vu_record.h; not in draws) */
    uint32_t dispatches;
    /* of renderPasses, those begun as VkRenderPass objects (RhiStats.passObjects:
     * Vulkan on a driver row of rhi_pass_row.h, Qualcomm's included; 0 elsewhere) */
    uint32_t passObjects;
    /* the queue submits (RhiStats.submits; the submit thread's land in the
     * record closed after them): a presenting picture's two lists, its
     * scene's and its present's (rd_submit.c), on Vulkan an empty one
     * where no list signalled the present's semaphore */
    uint32_t submits;
    uint32_t textureUploads, meshUploads, tempClears, dateSnapshots, exactBlends;
    uint32_t pipelineCreates; /* pipelines created (a key the start-up set missed) */
    /* draws that sampled a render-to-texture block (RdTargetRec.block: the
     * puddles', the pools', the queen barrier's) drawn at a scale other than
     * SCENE's (rd_core.c rd__target_scale_of, the other-size rule) */
    uint32_t blockOtherScaleReads;
    /* Of bindGroups, rd's own by kind.  uniformGroups: the
     * frame, draw and VU layouts' groups, whose uniforms take dynamic
     * offsets, so one group per layout and buffer serves the replay (the VU
     * layout's stream buffer is the mesh arena chunk or the ring);
     * textureGroups: one per (texture, sampler, DATE snapshot) set. */
    uint32_t uniformGroups, textureGroups;
    /* Screen-prim draws.  screenCmds: the draws the screen-prim
     * commands make one by one (a command's passes); screenDraws: the draws
     * recorded after consecutive commands under the same state are merged */
    uint32_t screenCmds, screenDraws;
    uint64_t uploadBytes;     /* everything written into the upload ring */
    uint64_t meshUploadBytes; /* of which mesh streams and indices */
    /* Direct3D 11: the bytes its submits wrote from the upload buffers' CPU
     * copies into the GPU's (RhiStats.uploadWriteBytes); 0 elsewhere */
    uint64_t backendWriteBytes;
    double gpuMs;                    /* first timestamp to last */
    double gpuUploadMs;              /* the upload copies at the head */
    double gpuListMs[RD_LIST_COUNT]; /* per command list (0 for a list not replayed) */
    double gpuPresentMs;             /* the present blits */
    /* the display wait: from the scene list's last stamp to the present's
     * own list's first (RD_PERF_PASS_WAIT), inside gpuMs.  Where the GPU
     * writes that stamp only once the list's wait for the window's image
     * is over (a whole-batch wait) it holds the wait; where the wait holds
     * colour output alone (a Mali in the v0.10.4 logs) the stamp comes
     * early and the wait shows in gpuPresentMs instead */
    double gpuDisplayWaitMs;
    /* the rc bench's calibration pass (rd_gpuclock.h): its two stamps' span,
     * gpuCalValid when both came; gpuMs and gpuDisplayWaitMs above are given
     * without it */
    double gpuCalMs;
    uint8_t gpuCalValid;
    /* per picture effect (RD_PERF_POST_*), inside the times above */
    double gpuPostMs[RD_PERF_POST_COUNT];
    double startMs;      /* the replay's start (rd's monotonic ms clock) */
    float alpha;         /* rd_present's alpha; -1 for a replay that is not one */
    uint8_t firstOfTick; /* the first present of its frame */
    /* a present handed over to the render thread: the alpha's sample (its
     * drain's start) and the hand-over (the drain's end), startMs's clock;
     * 0 and 0 for one made where it was asked (rd_even.h) */
    double evenAskMs, evenHandMs;
    /* the on-glass line (rd_glass.h): the moment's alpha by each rule (the
     * hand-over, the GPU's predicted end, the own timer, the screen's
     * refresh: rd_pace_rules.h RD_RULE_COUNT; -1 not computed), the rule
     * drawn (RD_RULE_CLOCK: paced), the tick, the screen's prediction (the
     * GPU end it came from, rd's clock, and the refresh predicted, the
     * display's clock: rd_pace_screen.h; 0 none), and the display-times id
     * its present carried (rhi_present_glass; 0 none) */
    float ruleAlpha[4];
    uint8_t rule;
    double ruleTickMs;
    double screenEndMs, screenAtMs;
    /* the even cadence's desired present time (rd_pace_even.h; the
       display's clock, ms; 0 none), from the note */
    double desiredMs;
    uint32_t glassId;
    /* the replay changed effect more often than there were timestamps:
       the later changes were not timed apart (their time stayed with the
       effect, or the scene, before them) */
    uint8_t gpuPostPartial;
    /* MSAA: where the replay's epoch closed (rd_replay.c msaaEnd): 0 not
     * closed (no epoch), else the list + 1, RD_LIST_COUNT + 1 the replay's
     * end */
    uint8_t msaaCloseAt;
    uint8_t reshown;  /* a between-tick present shown again without a replay (rd_reshow.c) */
    uint8_t glowHeld; /* a between-tick present that pasted the tick's glow (rd_glow_hold.c) */
    /* MSAA (RdSettings.antiAlias): the replay's sample count (0 without)
     * and the epoch's resolves of SCENE (0 or 1 a replay) */
    uint32_t msaaSamples, msaaResolves;
    /* the slots of the replay's bind groups left without a binding (each
     * slot of rd's layouts gets one; 0 in every replay) */
    uint32_t unboundSlots;
    /* The exact blend's cost (rd_dst_read.c, issue 103): dstDraws the
     * draws recorded through a destination-read shader (either
     * realisation), storagePasses the passes begun without the colour
     * attached for the storage read, dstSwitches the passes ended and begun
     * again on the same targets to change between a storage pass and one
     * with the colour attached (rd_replay.c dstPassMode).  0 under the
     * fixed-function blend; the attachment read never switches. */
    uint32_t dstDraws, storagePasses, dstSwitches;
    /* glowPasses: the render passes begun while the replay drew the glow
     * (RD_PERF_POST_GLOW: flare, bloom, the sun's eye blur).  snapshots:
     * copies of a target into its snapshot texture (a draw reading the
     * target it draws into, a staticBlur sprite reading its destination);
     * snapSwaps: staticBlur sprites that cover their whole target and drew
     * into the snapshot texture, swapped with the target's, instead of a
     * copy (rd_replay.c doBlurSpriteDraw, blurSwapTarget) */
    uint32_t glowPasses, snapshots, snapSwaps;
    /* a1xDraws: the draw passes that took the above-1x kernels (the area
     * box, the B-spline, the fog's table read between its entries:
     * rd_fx_plan.c rd__sprite_above1x, rd_replay.c blurAbove1xSteps,
     * doFog), g_rd.above1xDraws counted per replay; each planned pass of a
     * draw counts (fillDrawCB runs per pass: the AFAIL split's two, the
     * two-pass blend's two), so a draw can count twice; 0 at scale 1.  A
     * work buffer drawn onto the frame is never among them (rd_internal.h
     * rd__work_class), nor a shadow composite unless [dev] shadow_bspline
     * (RdProfile.shadowBspline) */
    uint32_t a1xDraws;
    /* texaDraws: the draw passes through the per-texel TEXA filter
     * (sprite_texa_ps, vu_texa_ps, sprite_stq_ps's four taps: a 24- or
     * 16-bit texture under a TEXA with AEM and a linear filter,
     * rd_pipeline.c rd__texa_per_texel); gridDraws: those with GS levels in
     * the Original preset drawn through the sampler on the GS's grid
     * instead (ICO_DF_GS_BILINEAR_GRID: RGBA32 and TEXA 80/80 textures,
     * rd__gs_filter_int).  Counted per planned pass as a1xDraws (fillDrawCB).
     * uintDraws: the staticBlur sprites drawn through fx_sprite_u_ps (the
     * UINT views, rd_replay.c doBlurSpriteDraw) */
    uint32_t texaDraws, gridDraws, uintDraws;
    /* The tiler passes (docs/port/RENDER.md, "The replay"): dateStencilDraws
     * the DATE draw passes tested through the stencil bit instead of the R8
     * snapshot (each planned pass, as fillDrawCB counts), dateStencilTakes
     * the setups that wrote the bit (two draws and two barriers each,
     * rd_replay_tiler.c rd__replay_date_take); fogLocalDraws the fog draws that read
     * the depth inside the scene pass (RD_FOG_LOCAL); blurFolds the
     * staticBlur pairs drawn as one pass (fx_blur2_ps, rd_replay.c
     * rd__replay_blur_fold) */
    uint32_t dateStencilDraws, dateStencilTakes, fogLocalDraws, blurFolds;
    /* GS state as shader data (rd_uber.c): the DATE draws whose shader read
     * the alpha from the colour attachment (rd_replay.c prepareDrawEx), no
     * snapshot or stencil bit taken */
    uint32_t dateDstDraws;
    /* The pixel diet (docs/port/RENDER.md, "The device profile"):
     * alphaOnePass the draws the alpha/blend planner drew in one pass where
     * their plan had the alpha test's two, alphaOpaque those it drew
     * without the test and the blending (rd_alpha_plan.c); fxConstant,
     * fxAdditive and fxLocal the staticBlur sprites the frame-size plan drew
     * as a constant fold, through the fixed-function premultiplied add, and
     * reading their destination by local read (rd_fx_plan.c); vuNoPlanes
     * the VU draw passes through vu_np_ps or vu_texa_np_ps (rd_pixel_plan.c);
     * spriteNoPlanes the screen-prim triangle commands drawn through the
     * plain sprite builds because the sprite planes builds are off for the
     * run (rd_set_sprite_planes_off, issue 161; rd_replay.c doScreen);
     * fxLocalDate those of fxLocal under DATE (the shader's test against
     * the alpha it read, no snapshot, no stencil bit) */
    uint32_t alphaOnePass, alphaOpaque, fxConstant, fxAdditive, fxLocal, vuNoPlanes;
    uint32_t spriteNoPlanes, fxLocalDate;
    /* Motion blur: Smooth (rd_blur_smooth.c): blurSmoothPasses the
     * accumulator's passes this replay (the resolve and the accumulate, two
     * a present; one on a restart) */
    uint32_t blurSmoothPasses;
    /* The crack filler above 1x (rd_crack_fill.c): crackFillPasses its
     * fills this replay (0 or 1, before the fog; on the local read drawn in
     * the pass the fog then keeps, not a pass of its own), crackCountPasses the
     * passes that counted what it filled (the tests and the replay tool's
     * --stats only; the count is read back later, rd__crack_fill_counts) */
    uint32_t crackFillPasses, crackCountPasses;
    /* The shadow count's resolves this replay (rd_replay.c doShadowResolve):
     * shadowOne in one draw reading the stencil (shadowCountOne),
     * shadowSeven through the seven stencil-tested draws (and the box
     * reduction above 1x) */
    uint32_t shadowOne, shadowSeven;
    /* The shadow's levels at the scene's scale (rd_shadowres.c): shadowFineChains
     * the shadow chains drawn at the scene's scale this replay (their
     * composites read the fine levels), shadowFinePasses their passes (the
     * full-size count, three levels, six tent passes), shadowFineRefused the
     * chains above 1x drawn at the PS2's size (a level the rule does not take) */
    uint32_t shadowFineChains, shadowFinePasses, shadowFineRefused;
    /* of shadowFineRefused, by reason (rd_shadowres.c's RD_SR_WHY_*) */
    uint16_t shadowFineWhy[RD_SHADOW_FINE_WHYS];
    /* the cuts (rd_shadowres.c): the texels the chain's passes drew this
     * replay (their boxes) and the texels of the targets those passes cover
     * (the levels' and temporaries' whole area, a pass each) */
    uint32_t shadowFineTexels, shadowFineArea;
    /* of shadowFineArea, the texels of the passes' render areas (the box and
     * what the texture still held nonzero: a tile-based GPU's work) */
    uint32_t shadowFineRendered;
    /* the tent's forms under the cuts (rd_shadowres.c "The tent's empty
     * skip", "The tent in two passes"; the tests' switches and the rc
     * bench's candidates, neither the default): the levels' masks drawn or
     * cleared, the tents drawn with the empty skip, the tents drawn in two
     * passes */
    uint16_t shadowFineMasks, shadowFineSkipTents, shadowFineTwoTents;
    /* the first steps drawn with their columns once (rd_shadowres.c "The
     * first step's columns once"; the tests' switch and the bench's
     * candidate, not the default) */
    uint16_t shadowFineHoistSteps;
    /* of shadowOne, the draws that read the stencil four texels a gather
     * (the rest a texel a load: g_rd.shadowLoad, rd_shadow_selftest.c) */
    uint32_t shadowGathered;
    /* The count at its full size above 1x (rd_shadow_count.h; issue 123,
     * v0.11.8): shadowCountStencil the first levels stepped from the
     * stencil (no full-size pass), shadowCountFull the full-size count
     * passes drawn (rd_shadow_one.c fullPass), shadowCountSeven the counts
     * above 1x the seven draws made by the form's choice, shadowCountGuard
     * the guard's fallbacks (the pass after all, or a chain refused);
     * shadowCountForm the form asked this replay + 1 (RD_SC_*; 0 none) */
    uint16_t shadowCountStencil, shadowCountFull, shadowCountSeven, shadowCountGuard;
    uint8_t shadowCountForm;
    /* The one draw's pass (rd_shadow_one.c): its colour, written whole,
     * shadowOneW x shadowOneH (no depth attachment), and the stencil it
     * reads through its view, shadowReadW x shadowReadH texels (the last
     * one draw of the replay).  The count target's colour passes the store
     * plan left neither loaded nor stored between the reset and the
     * resolve (shadowColorDropped, also in storeColorDropped; the reset's
     * own pass and the volumes' passes), that colour shadowColorW x
     * shadowColorH texels (rd_store_plan.c rd__store_plan_count_color) */
    uint16_t shadowOneW, shadowOneH, shadowReadW, shadowReadH, shadowColorW, shadowColorH;
    uint32_t shadowColorDropped;
    /* A cleared source read as its colour (rd_const_read.c): constReads the
     * staticBlur sprites drawn untextured in the colour of a target that
     * held only its clear, constKept those reading another target that
     * were not (the source drawn since its clear, or not cleared in this
     * replay) */
    uint32_t constReads, constKept;
    /* The fades fold (rd_fades_fold.c): list 11's last full-frame lerp
     * sprites the reduction applied instead of drawing them into SCENE */
    uint32_t fadesFolded;
    /* The present from SCENE (rd_present_scene.c; off by default in
     * v0.11.5): presentSceneSkipped 1 when this replay's reduction was not
     * drawn (DISPLAY owed, SCENE through the reduction's steps),
     * presentSceneShown 1 when its present sampled SCENE instead of
     * DISPLAY, presentSceneKept 1 when the switch was on and the reduction
     * was drawn (presentSceneWhy why, rd_present_scene.h RD_PS_WHY_*),
     * presentSceneDrawn the times DISPLAY was drawn on demand from SCENE in
     * this replay's span (presentSceneDrawWhy the last one's why) */
    uint32_t presentSceneSkipped, presentSceneShown, presentSceneKept, presentSceneWhy;
    uint32_t presentSceneDrawn, presentSceneDrawWhy;
    /* the rc bench: the draws a row that replaces draws (the reduction rows,
     * rd_reduce_rows.h) drew by its own body in this replay; the bench's
     * line and its CSV flags say a row that replaced none */
    uint32_t rowReplaced;
    /* The display layer (rd_layer.h): the actions of lists 11-12 drawn into
     * the display-scale composite after a temporal upscaler, 0 without it */
    uint32_t layerDraws;
    /* The glow's mask folded into its reduction (rd_glow_fold.c): glowFolded
     * 1 when this replay's reduction computed the mask in its box (WORK2
     * neither drawn nor read), glowKept 1 when a glow frame drew the mask
     * into WORK2 instead, glowWhy why (RD_GLOW_FOLD_WHY_*); glowFoldRead 1
     * when the fold read WORK2 as the fill and the sun's fans left it (only
     * the mask's pass gone) */
    uint32_t glowFolded, glowKept, glowWhy, glowFoldRead;
    /* The glow drawn only where it can add light (rd_glow_light.c): the
     * plan of this replay's glow (RD_GLOW_LIGHT_*), why it was drawn whole
     * (RD_GLOW_LIGHT_WHY_*), the lazy clears of the glow's buffers a plan
     * left undrawn that were drawn since (read before covered), and the
     * render passes begun from the chain's first command to its paste under
     * a plan (dark: WORK1's zero draw where WORK1 is not zero already, and
     * a clear a non-sprite command reads; 0 in a steady dark room) */
    uint32_t glowLight, glowLightWhy, glowLightLazy, glowLightPasses;
    /* The late passes on SCENE (rd_late_pass.c): the crack fill's draw held
     * from its snapshot to the aura's paste pass and drawn there
     * (latePassHeld), a held fill drawn in a pass of its own after all
     * (latePassFlushed; latePassWhy the last one's reason, rd_late_pass.h
     * RD_LATE_WHY_*); latePassTexels SCENE's texels of the held fills drawn
     * in the aura's pass (the colour not loaded or stored by a pass of the
     * fill's own: 4 bytes a texel each way); latePassJoined the list 11 screen
     * prims drawn in the open pass without SCENE's depth, latePassJoinPasses
     * the passes they joined (each a pass begun with the depth before, of
     * latePassJoinTexels texels in all) */
    uint32_t latePassHeld, latePassFlushed, latePassWhy, latePassTexels;
    uint32_t latePassJoined, latePassJoinPasses, latePassJoinTexels;
    /* of latePassHeld, the fills drawn in the glow's paste pass (a LAMPS or
     * WHOLE frame), not the aura's */
    uint32_t latePassGlowHeld;
    /* the glow's paste deferred to the aura's paste pass (RD_LATE_DEFER):
     * drawn there (latePassDeferred, of latePassDeferTexels SCENE texels),
     * drawn early in a pass of its own after all (latePassDeferEarly) */
    uint32_t latePassDeferred, latePassDeferTexels, latePassDeferEarly;
    /* the targets of glowLightLazy's clears, bit k: WORK2_PAD, WORK2, WORK3,
     * WORK0 (rd__glow_light_lazy_text's order) */
    uint32_t glowLightLazyWhich;
    /* the draws a held fill drew more than one when it was drawn past
     * SCENE's border repeat (a draw of the middle and one a repeated block,
     * rd_crack_fill.c fillDrawHeld) */
    uint32_t latePassBlockDraws;
    /* fills the walk did not hold because the scan found no paste in the
     * replay that takes them (rd_late_pass.c rd__late_pass_no_land) */
    uint32_t latePassNoLand;
    /* The aura's paste split (rd_aura_paste.c): pastes drawn as the alpha
     * alone over the rows that read proven alpha 0 rows of their source
     * (auraPasteRows of SCENE's rows) and as the paste over the band
     * (auraPasteBand rows); pastes drawn whole (auraPasteKept; auraPasteWhy
     * the last one's reason, rd_aura_paste.h RD_AP_WHY_*) */
    uint32_t auraPasteSplit, auraPasteRows, auraPasteBand, auraPasteKept, auraPasteWhy;
    /* The crack fill's cost (rd_crack_fill.c): its snapshots taken by the
     * swap (crackSwaps, of crackSwapTexels of SCENE's colour not copied
     * and as many not loaded) and copied (crackSwapCopied; crackSwapWhy the
     * last one's reason, the file's SWAP_WHY_*), and its draws with the
     * general shader's early leave, at every reach (crackTap2) */
    uint32_t crackSwaps, crackSwapTexels, crackSwapCopied, crackSwapWhy, crackTap2;
    /* The aura's read of SCENE into FEED128 in two passes (rd_aura_box.c):
     * the reads drawn so this replay (each one pass more, ROWBOX's: 0 or 1
     * a replay; none while the game is paused) */
    uint32_t auraBoxDraws;
    /* The pass area (rd_pass_area.c): the render passes begun this replay
     * with an area smaller than their target (only the tiles the draws
     * touch loaded and stored), the 32 x 32 tiles their areas hold and the
     * tiles their whole targets hold (passAreaTiles / passAreaTargetTiles:
     * the share of those passes' tiles a tile-based GPU loads and stores),
     * and the passes ended early at the end of their area's commands (the
     * walk would have gone on in the same pass: 0 in a usual replay) */
    uint32_t passAreas, passAreaTiles, passAreaTargetTiles, passAreaEnds;
    /* the passes on a target with its own depth begun whole, by why
     * (RD_AREA_WHY_*: the 10 s line's "kept whole" clause) */
    uint16_t passAreaWhy[RD_AREA_WHY_COUNT];
    /* Passes cut (rd_pass_cut.c; docs/port/WORK_BUFFERS.md "Passes cut"):
     * clearsCarried the pending clears carried past a source's barrier
     * that the next pass on their target took as its load op (a pass
     * fewer each; the reduction's DISPLAY clear in a play replay),
     * clearsSkipped the clears not recorded because nothing read their
     * target before it was cleared again (AURA_WORK's under the constant
     * read), storeLastDropped the depth stores dropped at the pass that
     * holds the depth's last touch (counted in storeDepthDropped too) */
    uint32_t clearsCarried, clearsSkipped, storeLastDropped;
    /* The shadow volumes in the scene's pass (rd_shadow_merge.c;
     * docs/port/WORK_BUFFERS.md "The shadow volumes in the scene's pass"):
     * shadowMerged the shadow resets whose volumes were drawn in the
     * scene's open pass (a pass fewer each, and the scene's depth not
     * stored and loaded again), shadowMergeArmed the passes begun with
     * their stencil stored for a later reset (those not taken stored it
     * for nothing) */
    uint32_t shadowMerged, shadowMergeArmed;
    /* the shadow count targets whose new-target clear was not drawn
     * (rd_shadow_merge.c rd__shadow_count_clear: nothing reads them before
     * their resolve; 9.7 MB written fewer each at the phone's size) */
    uint32_t shadowClearSkipped;
    /* the depths whose last touch's pass kept its store, by why
     * (RD_LAST_WHY_*: the "last store kept" clause) */
    uint16_t lastStoreWhy[RD_LAST_WHY_COUNT];
    /* The VU vertex and triangle pre-passes (rd_replay_vu.c rd__vu_prepass;
     * docs/port/PIPELINES.md, "The vertex and triangle pre-passes"):
     * vuPrePasses their render passes (0, 1: the vertices and sprites, or 2:
     * and the triangles), vuPreVertices the vertices recorded, vuPreSprites
     * the sprites, vuTriSlots the triangles' record slots (two a kick, three
     * under the tick cameras), vuPreDraws the draws of both passes (a vertex
     * draw a mesh or grid command, two a particle command, and the record
     * stages' three, five with the tick cameras, a mesh or grid command),
     * vuPreFallbacks the VU draws drawn the old way while they are on (a
     * command past the record, a pipeline missing; 0 in a usual replay),
     * gpuPrepassMs their GPU time (the passes and the copies into the record
     * buffer, between the uploads and list 0; inside gpuMs, not in
     * gpuUploadMs) */
    uint32_t vuPrePasses, vuPreVertices, vuPreDraws, vuPreFallbacks;
    uint32_t vuPreSprites, vuTriSlots;
    /* the VU draws drawn under the ticks' cameras (rd_replay_vu.c doVuDraw:
     * a frame blended between two ticks, a draw marked RD_VU_TICK_CAMERAS,
     * vuSource), once a draw whether the pre-pass recorded it or not */
    uint32_t vuTickDraws;
    /* the VU draws issued (rd_replay_vu.c vuDraw, before any merge: a cut
     * and a kick draw count one each) and the triangles in them (their
     * index lists in threes; a particle's six indices a quad): the work the
     * vertex shader does where the pre-pass is off (9 invocations a
     * triangle; window_scene.h) */
    uint32_t vuDraws, vuTris;
    /* of vuTris, those the native draw drew from the meshes' own streams
     * (rd_native.h) and its vertex invocations at most: one a shared vertex or
     * three a triangle, not nine */
    uint32_t vuNativeTris, vuNativeInv;
    /* of vuTris, the triangles the index compaction left out as drawing
     * nothing (rd_vu_compact.h: written as a filler, one vertex invocation
     * where the GPU reuses an index within a triangle), as the counters
     * last read back in the replay's frame slot gave them (the picture two
     * frame slots back; 0 without the compaction) */
    uint32_t vuTrisLeftOut;
    /* of the draws' vu_main_vs invocations (3 a triangle), those the shared
     * vertices' lists save (rd_vu_share.h: a draw's values less its distinct
     * ones; 0 without them) */
    uint32_t vuShareSaved;
    /* the skin check's twins (rd_vu_skin_check.c twinDraw, issue 123): the
     * draws they added (A, B and C each one) and their vertex invocations,
     * 9 a triangle (the twins never read the pre-pass record): what the
     * check costs, on the window's VU line */
    uint32_t skinTwinDraws, skinTwinInvocations;
    /* The draw-merge count (rd_replay_vu.c vuMergeNote; counting only, no
     * draw or record changes): per list the VU draws that could join the
     * previous draw's run (vuMergeDraws) and the runs started (vuMergeRuns:
     * a draw that cannot join, or cannot be merged at all, is a run of
     * one); of the runs begun after a draw in the same pass, vuMergeBlocked
     * the first differing key: 0 pipeline, 1 texture group (or stream
     * group), 2 DrawCB bytes, 3 split or DATE stencil or storage pass or
     * skinned or something else drawn between, 4 scissor, FrameCB or
     * target.  prepassBatches the distinct (stage key, FrameCB, stream
     * buffer, bones class) of the pre-pass's draws (vuPreDraws of them) */
    uint32_t vuMergeDraws[RD_LIST_COUNT], vuMergeRuns[RD_LIST_COUNT], vuMergeBlocked[5];
    /* The draw merge as drawn (rd_replay_vu.c vuRunFlush; g_rd.vuMerge):
     * vuMergeIn the VU draws drawn inside a merged GPU draw (a run of two
     * or more), vuMergeGpu those GPU draws, vuMergeAlone the merge builds'
     * draws drawn one a GPU draw (a run of one, or a draw that cannot merge:
     * two passes, DATE through the stencil, a destination read, code 36's
     * pairs); 0 with the merge off */
    uint32_t vuMergeIn, vuMergeGpu, vuMergeAlone;
    /* The fused scissor pairs (rd_replay_vu.c doVuDraw, vuFuseVerdict;
     * g_rd.vuFuse): of code 36's batches (a cut draw and a kick draw each),
     * vuFusePairs those whose kick took its cut's pipeline (PRIM.ABE on),
     * its pixels written unblended (ICO_VU_FUSED), so the draw merge may
     * join them; vuFuseSame those whose two draws had one plan already
     * (the state's ABE on, or the alpha plan's blending off); vuFuseKept
     * the others, by reason (RD_VU_FUSE_*) */
    uint32_t vuFusePairs, vuFuseSame, vuFuseKept[RD_VU_FUSE_WHY_COUNT];
    /* The VU draws that kept the PS2's drops because their mesh has no
     * facing data, by why (RD_VU_NOFACE_*; rd_replay_vu.c vuDropMode):
     * under the camera rule every such draw, under region_rule = ps2 those
     * on a frame wider than 4:3 with the side bands not turned off */
    uint32_t vuBesideNoFacing[RD_VU_NOFACE_COUNT];
    /* The VU draws with side bands that carry the card test's verdicts (a
     * strip of the draw a card at either tick; rd_replay_vu.c vuSource):
     * their cards' triangles keep the drop beside the picture as inside it
     * (vu_common.hlsli vu_rule_beside; issue 189's mist quads) */
    uint32_t vuBesideCards;
    /* The VU draws under the camera rule (ICO_VU_CAMERA; rd_replay_vu.c
     * vuSource; [dev] region_rule = camera): their triangles the PS2's rule
     * drops are drawn clipped when they face the eye, their sprites outside
     * the VU's window drawn whole */
    uint32_t vuCameraDraws;
    /* On a device that keeps the VU plain set (g_rd.vuNoBeside; issue 123,
     * rd_plain_camera.h): the mesh and grid draws under the camera rule
     * (vuPlainCamera, of vuCameraDraws) and the skinned draws that kept the
     * PS2's drops (vuPlainKept, issue 163; under region_rule = ps2 too) */
    uint32_t vuPlainCamera, vuPlainKept;
    /* The visibility test (rd_vis.c rd__vis_frame; [dev] cull): the VU draw
     * commands of the replayed lists (cullDraws), those turned into NOPs
     * (cullSkipped: by the frustum test, cullFrustum, or by occlusion,
     * cullOccluded, under [dev] cull = full), and the test's time on the CPU
     * (cullMs; cullHizMs of it the occlusion test's) */
    uint32_t cullDraws, cullSkipped, cullFrustum, cullOccluded;
    double cullMs, cullHizMs;
    /* The occlusion test's cost by part (rd_vis.h RdVisCounts' hiz
     * fields): cullHizMs is the collect (cullHizCollectMs: of it the alpha
     * proofs, cullHizAlphaMs, and the vertex pass, cullHizVertMs), the
     * occludees' test (cullHizTestMs) and the rasterisation
     * (cullHizRasterMs); the decodes settled before the collect
     * (cullHizSettleMs) are outside it.  The vertices projected
     * (cullHizVerts), the triangles read and kept as occluders before the
     * budget (cullHizTrisRead, cullHizTrisKept), the cells covered, the
     * draws tested, the triangles past the budget, the occluder draws that
     * took their triangles from the collect cache of those that reached
     * the vertex pass (cullHizCacheHits, cullHizCacheDraws), and the
     * occluder candidates by reason (cullHizOcc: used, then refused by
     * state, chain plane, target, bound, program, alpha, small box, no
     * triangle: rd_vis.h RD_VIS_HZ_OCC_USED .. RD_VIS_HZ_OCC_NOTRI) */
    double cullHizSettleMs, cullHizCollectMs, cullHizAlphaMs, cullHizVertMs, cullHizRasterMs;
    double cullHizTestMs;
    uint32_t cullHizVerts, cullHizTrisRead, cullHizTrisKept, cullHizTested, cullHizOverBudget;
    uint32_t cullHizCacheHits, cullHizCacheDraws;
    uint64_t cullHizCells;
    uint32_t cullHizOcc[RD_PERF_HIZ_OCC];
    uint32_t prepassBatches;
    double gpuPrepassMs;
    /* The store plan (rd_replay.c storePlanScan; RdProfile.storePlan): of
     * the render passes the walk began (storePasses; not the passes begun
     * outside it, docs/port/WORK_BUFFERS.md "The store plan"), those with a
     * depth outside the MSAA epoch (storeDepthPasses), the depth stores
     * dropped (storeDepthDropped: the depth and its stencil neither loaded
     * nor stored) and the colour stores dropped (storeColorDropped: the
     * shadow count's colour while it is made, rd__store_plan_count_color;
     * every other colour is kept); storePlanMode 0 every store kept ([dev]
     * store_plan = false, or a pass window), 1 the plan, 2 every depth
     * store dropped (ICO_RD_STORE_PLAN=all, tests); storeKept the
     * replay's depths whose stores the plan keeps from an earlier replay on
     * (a read before the clear, a readback), and the first such depth's
     * target (storeKeptTarget, RD_PERF_TARGET_* codes) and the frame that
     * kept it (storeKeptFrame), where this replay has that depth;
     * storeWhy, in a planned replay that dropped no depth store with a
     * depth bound, why (RD_STORE_WHY_*; NONE otherwise) */
    uint32_t storePasses, storeDepthPasses, storeDepthDropped, storeColorDropped;
    uint8_t storePlanMode;
    uint8_t storeKept, storeKeptTarget, storeWhy;
    uint32_t storeKeptFrame;
    /* The stencil outside the shadow window (rd_stencil_selftest.c,
     * rd__stencil_cut_pass): the passes begun by the walk with a depth
     * whose depth store was asked and its stencil's not (stencilCutStores),
     * whose depth load was asked and its stencil's not, outside a shadow
     * window (stencilCutLoads), and their texels (a byte of stencil each;
     * the pass's area where it has one).  Outside the MSAA epoch; 0 where
     * the stencil is loaded and stored with the depth */
    uint32_t stencilCutStores, stencilCutLoads;
    uint64_t stencilCutStoreTexels, stencilCutLoadTexels;
    /* The shadows over the volumes' box (rd_shadow_box.c): the counts drawn
     * over it (shadowBoxCounts) and the composites (shadowBoxComposites, of
     * them shadowBoxEmpty with nothing left to draw), the composites'
     * scissors' texels with the box and without it (shadowBoxTexels,
     * shadowBoxAllTexels), and the counts and composites drawn whole by why
     * (shadowBoxWhy, rd_shadow_box.h RD_SB_WHY_*) */
    uint32_t shadowBoxCounts, shadowBoxComposites, shadowBoxEmpty;
    uint64_t shadowBoxTexels, shadowBoxAllTexels;
    uint16_t shadowBoxWhy[RD_SHADOW_BOX_WHYS];
    /* The shadow tiles (rd_shadow_tile.c): the composites drawn over the
     * tile mask (shadowTileComposites), the masks drawn (shadowTileMasks),
     * and the boxed composites on DATE's stencil path drawn whole by why
     * (shadowTileWhy, rd_shadow_tile.h RD_ST_WHY_*) */
    uint32_t shadowTileComposites, shadowTileMasks;
    uint16_t shadowTileWhy[RD_SHADOW_TILE_WHYS];
    /* A shadow window with no volume (rd_no_volume.c): the windows taken
     * (noVolumeKept), of them those with a pass open at the resolve
     * (noVolumeOpen: that pass's texels noVolumePassW x noVolumePassH, its
     * depth bound noVolumePassDepth), the zero clears owed, the level
     * targets' texels among them, the levels and composites not drawn
     * (noVolumeSkipped), the windows with a volume (noVolumeWith) and the
     * windows not taken by why (noVolumeWhy, rd_no_volume.h RD_NV_WHY_*) */
    uint16_t noVolumeKept, noVolumeOpen, noVolumeWith, noVolumeClears, noVolumeSkipped;
    uint16_t noVolumePassW, noVolumePassH;
    uint8_t noVolumePassDepth;
    uint32_t noVolumeLevelTexels;
    uint16_t noVolumeWhy[RD_NO_VOLUME_WHYS];
    /* DATE's passes without the depth (rd_date_cut.c; docs/port/
     * WORK_BUFFERS.md "DATE's passes without the depth"): the runs the
     * scan found depth-free, the passes begun without the depth and the
     * draws drawn in them, the depth target's texels those passes left
     * out (each 4 bytes of depth and 1 of stencil, each way), the passes
     * begun again with the depth for a draw that needed it (a wrong
     * prediction: a pass more), the runs' draws that kept the depth (an
     * open pass with it, the stencil path, MSAA, the exact blend, a shadow
     * window); the DATE snapshots by why each was taken (RD_DATE_RETAKE_*;
     * their sum is dateSnapshots) and those reused */
    uint32_t dateCutRuns, dateCutPasses, dateCutDraws, dateCutAgain, dateCutKept;
    uint64_t dateCutTexels;
    uint32_t dateRetakeWhy[RD_DATE_RETAKE_COUNT], dateSnapReused;
    /* One DATE set-up for the shadow composites (rd_date_one.c): the
     * composites that used the set-up before them (dateOneShared; their
     * targets' texels dateOneTexels), those kept to their own by the bound
     * or at the replay (dateOneRefused).  The empty composites skipped
     * (rd_shadow_box.c: emptySkipped, of them with DATE emptySkippedDate).
     * A shadow window with no volume taken with SCENE's pass ended at the
     * resolve (rd_no_volume.c: noVolumeBreak) and its zero clears not
     * recorded because the target held zero already (noVolumeHeld) */
    uint32_t dateOneShared, dateOneRefused;
    uint64_t dateOneTexels;
    uint32_t emptySkipped, emptySkippedDate;
    uint16_t noVolumeBreak, noVolumeHeld;
    /* GS state as shader data (rd_uber.c): uber 1 while it is in force;
     * pipeFamily the pipeline cache by family at the replay's end, in
     * rd_internal.h RdKeyFamily's order (2D, VU, VU point, shadow, fog,
     * CRT, fx, DATE): the 10 s summary's "pipelines by family"
     * (rd_perf_backend_text) */
    uint8_t uber;
    uint16_t pipeFamily[RD_PERF_PIPE_FAMILIES];
    /* The per-pass timing (rd_perf_passes_of; docs/port/RENDER.md,
     * "Performance records").  passKinds: the pieces of GPU work begun, by
     * RD_PERF_PASS_* (every replay); passEffects: of the render passes, those
     * begun while a picture effect was in force, by RD_PERF_POST_*.
     * passTimed: the replay was timed piece by piece (every replay with
     * [dev] perf_passes, else one every 250 ms), passCount its pieces,
     * passPartial: it began more than the stamps allow (222) and the later
     * ones were timed with the last. */
    uint16_t passKinds[RD_PERF_PASS_KIND_COUNT];
    uint16_t passEffects[RD_PERF_POST_COUNT];
    uint8_t passTimed, passPartial;
    uint16_t passCount;
    /* The walk's CPU time by list, ms (from the lists' start to each list's
     * end: the binds made in it included), 0 for a list not walked */
    double walkListMs[RD_LIST_COUNT];
    /* Of uploadBytes: the textures (their levels, the white texel),
     * the uniform blocks (DrawCB, VuCB, VuBoneCB, FrameCB: rd_replay.c
     * uniformGroup, rd_replay_vu.c cbCopy), the interpolation's scratch
     * meshes (of meshUploadBytes: the transient meshes rd_interp.c blends
     * for each present), the VU streams without a mesh and the grids' index
     * lists; the rest is the screen prims' vertices, the fog's table and the
     * alignment between them */
    uint64_t uploadTextureBytes, uploadUniformBytes, uploadInterpBytes, uploadStreamBytes;
    /* The busy clock's share of gpuMs (rhi.h rhi_read_timestamps_busy,
     * OpenGL, in the replays timed pass by pass and a sprite-check trial's):
     * gpuBusyValid, and gpuBusyMs the GPU time over the same stamps less the
     * GPU's waits for the CPU to hand the work over (a lower bound of the
     * GPU's own time; gpuMs counts both); gpuBusyListMs, gpuBusyPrepassMs
     * and gpuBusySceneMs the same of gpuListMs, gpuPrepassMs and the scene's
     * work (rd_ab.h rd_ab_scene_ms).  gpuWaits: gpuMs and its parts hold
     * those waits (OpenGL: a list runs while it is recorded), so they may not
     * be added to the render thread's time over the same lists */
    uint8_t gpuBusyValid, gpuWaits;
    double gpuBusyMs, gpuBusySceneMs, gpuBusyPrepassMs;
    double gpuBusyListMs[RD_LIST_COUNT];
    /* gpuGapValid: a timed replay came before this one (within 60 s,
     * rd_perf_gap.h); gpuGapNs this replay's first stamp less that one's
     * last (the same GPU clock): over 0 the GPU idle between them (waiting
     * for this replay's submit), under 0 this replay's first stamp written
     * before the one before ended, so gpuMs counts that end too (the
     * window's 10 s 'GPU between replays' line, pace_policy.h PaceGpuGap;
     * the step rule's GPU time a picture is the median of
     * rd_perf_pace_gpu_ms, gpuMs less the display wait);
     * gpuGapSkipped the replays without timestamps between (their GPU work
     * is inside the gap then) */
    uint8_t gpuGapValid;
    int64_t gpuGapNs;
    uint32_t gpuGapSkipped;
    /* the GPU's timestamp clock went back between the replay before and this
     * one (rd_perf_gap.h rd_perf_gap_step_ex): by this many ns (0: it did
     * not); gpuGapValid is 0 then */
    uint64_t gpuGapBackNs;
    /* the VU pre-pass's end stamped at the compute stage (rd_internal.h
     * RD_PERF_TS_PREPASS_STAGE; Vulkan, the record by compute): gpuStageValid
     * when it was written and read and the replay before was timed right
     * before this one (gpuGapValid, none between); gpuStageLeadNs that
     * replay's last stamp less this stamp: over 0 the record ended before
     * the replay before ended (it ran beside that replay's last work) */
    uint8_t gpuStageValid;
    int64_t gpuStageLeadNs;
    /* the slot's clock (rd_perf_clock.h, issue 123): the replay's first
     * stamp after its first submit on the CPU's clock, ms (gpuLateValid 1
     * from the calibrated clocks, 2 estimated from its wait's end, 0 not
     * known); gpuRanTwice 1 when its queries were reset again while the CPU
     * waited for it (its first list ran a second time: a driver's reset and
     * replay); gpuStampsMissing its recorded stamps that came back unwritten
     * after its work was signalled finished */
    double gpuLateMs;
    uint8_t gpuLateValid, gpuRanTwice;
    uint16_t gpuStampsMissing;
    /* the slot's wait (rd_perf_clock.h, the CPU's times of the wait the
     * backend makes in any case, no read of the work in flight): how long
     * the recycle blocked for this replay's slot (gpuSlotWaitMs, 0 it had
     * finished), and the time from its last submit to the wait's return
     * (gpuDoneMs: the GPU's end of it when the wait blocked, gpuDoneValid
     * 1; an upper bound when it had finished before, 2; 0 not known) */
    double gpuSlotWaitMs, gpuDoneMs;
    uint8_t gpuDoneValid;
    /* The GPU's own sign of a reset in this record (rd_perf_clock.h
     * rd_perf_reset_sign, issue 123; RD_RESET_*): its stamps unwritten, its
     * first list run twice, its counter gone back with the GPU kept busy,
     * or gone back after a span with no GPU work (a pause, a capture, the
     * app away: not a sign; gpuIdleMs the span where measured, -1 noted
     * only).  The skin check's span and the window's stall lines read it */
    uint8_t gpuResetSign;
    double gpuIdleMs;
    /* The replay's submissions (rd_perf_sub.h, issue 123): its first
     * submit and the slot's last submission's signal as the recycle's wait
     * saw it (gpuSignalMs: the wait's end with gpuDoneValid 1, its start, a
     * bound, with 2), rd's clock, 0 not known; the submissions made
     * (gpuSubAll) and kept (gpuSubN), and the one holding the first
     * unwritten stamp (gpuSubHung, 1-based; 0 none), named
     * (gpuFirstMissing) for a stalled replay */
    double gpuFirstSubmitMs, gpuSignalMs;
    uint8_t gpuSubN, gpuSubAll, gpuSubHung;
    RdPerfSub gpuSub[RD_PERF_SUBS];
    char gpuFirstMissing[48];
    /* the attachment memory the replay's render passes asked a tile-based
     * GPU to move (rhi_traffic.h, RhiStats.pass*Bytes): colour and
     * depth-stencil loaded and stored, cleared in tile memory, the
     * render-area texels, and the texture copies' bytes; passUntracked the
     * passes with an attachment of a format the table did not know (counted
     * at 4 bytes a texel: the window's image) */
    uint64_t colorLoadBytes, colorStoreBytes, depthLoadBytes, depthStoreBytes, clearBytes;
    uint64_t passTexels, copyBytes;
    uint32_t passUntracked;
    /* The lamps' glow for less (rd_lamps.c, rd_lamps.h): this replay's
     * lamps pass on WORK2 drawn with an area (lampsAreas, 0 or 1: the area
     * lampsAreaX, Y, W, H in texels, lampsAreaTexels of the pass's
     * lampsTexels) or whole (lampsWhole; lampsWhy its RD_LAMPS_WHY_*), the
     * bytes the area did not clear, store (colour) and load and store
     * (depth and stencil) against the whole pass (rhi_traffic_pass_sum's
     * figures of the two), and WORK2_PAD's bands left a lazy clear
     * (lampsPads: a pass fewer each) */
    uint32_t lampsAreas, lampsWhole, lampsWhy, lampsPads;
    int32_t lampsAreaX, lampsAreaY;
    uint32_t lampsAreaW, lampsAreaH, lampsAreaTexels, lampsTexels;
    uint32_t lampsSavedClear, lampsSavedColorStore, lampsSavedDepthLoad, lampsSavedDepthStore;
    /* the last lamp whose screen box was not known this replay: why
     * (RD_LAMPS_BOX_*, rd_lamps.h; 0 none) */
    uint32_t lampsBoxWhy;
    /* round 3 (rd_lamps.h RD_LAMPS_OWED, RD_LAMPS_FOLD4): WORK0's alpha
     * sprites a DARK chain left a lazy clear (lampsOwed: a pass fewer each);
     * the passes that drew two staticBlur pairs (lampsFold4: fx_blur4_ps,
     * one pass where two fx_blur2_ps passes were: a pass fewer each) and the
     * last reason a pair that could have gone with the next was drawn alone
     * (lampsFold4Why, RD_LAMPS_F4_*; 0 none) */
    uint32_t lampsOwed, lampsFold4, lampsFold4Why;
    /* The cost counters (rd_perf_hooks.c; docs/port/ANDROID_DIAGNOSTICS.md
     * "The cost counters"; issue 179).  The two-pass blend (no dual-source
     * blending, rd__expand_no_dual): noDualPairs the draws drawn twice (a
     * colour pass, then an alpha pass), noDualColour those drawn once
     * through the colour pass alone (the mask without A), noDualTris the
     * triangles of the VU draws drawn twice (their vertex work done twice);
     * counted as the passes are filled (rd_fx_plan.c rd__sprite_above1x's
     * head, every drawn pass of a 2D draw) and per VU draw (rd_replay_vu.c
     * vuDraw); 0 with dual-source blending */
    uint32_t noDualPairs, noDualColour, noDualTris;
    /* SCENE's pass ended and begun again in the replay, by why (RD_BREAK_*),
     * and the KB each moved: the stores of SCENE's pass ended and the loads
     * of the one begun again (colour and depth-stencil, rhi_traffic.h) */
    uint16_t breakN[RD_BREAK_COUNT];
    uint32_t breakKB[RD_BREAK_COUNT];
    /* each break's names by why (RD_BREAK_PIECE_*, RD_BREAK_SUB_*, the
     * effect: RD_PERF_POST_* + 1, 0 the lists) */
    uint16_t breakPiece[RD_BREAK_COUNT][RD_BREAK_PIECE_COUNT];
    uint16_t breakSub[RD_BREAK_COUNT][RD_BREAK_SUB_COUNT];
    uint16_t breakPost[RD_BREAK_COUNT][RD_BREAK_POSTS];
    /* Per list: the screen boxes of the VU draw commands the culler kept
     * (rd_vis.c cmdVerdict: the bound of the batches the draw reads under
     * its VU matrix), GS pixels clipped to the target (listBoxPx), those
     * commands (listBoxDraws), those with no box (listBoxNone: no bound, a
     * skinned draw, particles are not counted), the target's GS area
     * (listBoxTargetPx, the last); 0 everywhere with [dev] cull off.  The
     * VU triangles drawn per list (vuListTris; vuTris by list) */
    uint64_t listBoxPx[RD_LIST_COUNT];
    uint16_t listBoxDraws[RD_LIST_COUNT], listBoxNone[RD_LIST_COUNT];
    uint32_t listBoxTargetPx[RD_LIST_COUNT];
    uint32_t vuListTris[RD_LIST_COUNT];
    /* Per list, for the where table's rate card clause (rd_perf_where.h;
     * issue 179): vuListAgainTris the VU triangles drawn again by a draw's
     * passes after its first (rd_replay_vu.c vuDraw: the two-pass blend's
     * alpha pass without dual-source blending, or any second pass its plan
     * makes; a merged run draws every pass too), shadowListTris the shadow
     * volumes' triangles drawn (rd_replay.c doShadowStripIn, each half of a
     * strip whose pipeline was made) */
    uint32_t vuListAgainTris[RD_LIST_COUNT], shadowListTris[RD_LIST_COUNT];
    /* The in-play A/B judge (port/render/rd_ab.h, rd_ab_run.h): the arms
     * the replay was recorded under, set at its start (rd__perf_begin), so
     * its GPU span read back later is judged as theirs: abTrial the trial's
     * serial (0 not a trial's replay), abSeq its place in the trial,
     * abStage its stage (-1 not known), abOff the subjects at their off arm
     * (a bit a subject, RD_AB_ZERO the zero-area cull; only subjects that
     * may be tried), abUsed the subjects that had work in it (the cull: a
     * target with a lattice word) */
    uint32_t abTrial, abSeq;
    int32_t abStage;
    uint8_t abOff, abUsed;
    uint16_t abEpoch; /* the renderer it was drawn by (rd_ab.h rd_ab_forget) */
    /* The VU pre-pass timed in play (rd_pp_judge.h RdPpTag, the same way):
     * ppOff drawn without it, ppUsed it had work, ppUnmade a pipeline of
     * either form was not made (not a picture to time) */
    uint32_t ppTrial, ppSeq;
    int32_t ppStage;
    uint16_t ppEpoch;
    uint8_t ppOff, ppUsed, ppUnmade;
    /* The zero cut's sprite check timed in play (rd_zc_judge.h RdZcjTag, the
     * same way): zcOff drawn without it, zcSprites the sprites of the
     * commands it may take, on either arm */
    uint32_t zcTrial, zcSeq, zcSprites;
    uint8_t zcOff;
    /* The occlusion test's in-play measure (rd_occ_pay.h, issue 230):
     * occPay's bits RD_OCC_PAY_REC_* (the test ran, the game in play at the
     * replay's start, the replay under the rule), occList0Kept list 0's VU
     * draw commands drawn (rd_vis.h RdVisCounts.list0Kept); 0 with [dev]
     * cull off */
    uint8_t occPay;
    uint32_t occList0Kept;
    /* The draw joins (port/render/rd_drawjoin.h): djJoinable the draw
     * merge's two-pass runs that followed a run of the same two pipelines
     * in the pass with nothing drawn between, djJoined of them those drawn
     * pass by pass after it (the colour passes one after the other, then
     * the alpha passes), djBindsFewer the pipeline binds that left out;
     * djPipeChanges the pipelines rd__set_pipeline bound in turn,
     * djPipeDepth of them those whose key differed from the one before in
     * the depth test, write and compare alone (what dynamic depth state
     * would keep in one pipeline); djGroupsMade the bind groups the replay
     * made, djGroupsAlike of them those whose bindings one of the two
     * replays before made too (what groups kept across pictures would not
     * make again); bindGroupCalls and bindGroupOffsetBinds RhiStats' (the
     * Vulkan calls that bound bindGroupBinds' sets, and the binds of a set
     * already bound with other dynamic offsets alone) */
    uint32_t djJoinable, djJoined, djBindsFewer, djPipeChanges, djPipeDepth, djGroupsMade,
        djGroupsAlike;
    uint32_t bindGroupCalls, bindGroupOffsetBinds;
} RdPerfRecord;

/* The oldest finished record not yet popped (a queue of 64; the oldest are
 * dropped when nobody pops); false when there is none. */
bool rd_perf_pop(RdPerfRecord *out);
/* A span the game was not presenting (the window's notes, port/ui/ui_fps.h
 * ui_fps_gap: the app back in the foreground, a pause of the host, a
 * capture): a timestamp counter that went back across it is the GPU idle,
 * not a sign of a reset (rd_perf_clock.h rd_perf_reset_sign; issue 123's
 * capture at its log's :2736).  One atomic add; any thread. */
void rd_perf_idle_note(void);
/* "; Direct3D 11 submits wrote N KB to the GPU": the mean backendWriteBytes
 * a record of those rd_perf_pop handed out since the last call, "" when
 * they wrote none (every other backend); the count starts again.  The
 * window's uploaded KB line ends with it (docs/port/DISPLAY.md). */
const char *rd_perf_backend_text(void);
/* "N passes kept whole (A <why>, B <why>, ...)" from per-reason counts
 * over `replays` replays (the mean a replay; 1 the replay tool's one):
 * which 0 the pass area's (RD_AREA_WHY_*, RD_AREA_WHY_COUNT counts), 1 the
 * last store's (RD_LAST_WHY_*: "N last stores kept (...)"); the reasons
 * that hold none are left out, "" with none at all.  Into buf (size). */
void rd_perf_why_text(char *buf, size_t size, int which, const uint64_t *counts, double replays);

/* The visibility test's sums over records (rd_perf_backend_text's cull
 * part): rd_perf_cull_add adds record r's cull* fields; rd_perf_cull_text
 * writes the part, the mean a replay over `replays`, into buf (size), ""
 * when no draw was walked: "; cull: N of M scene draws skipped a replay (F
 * frustum, O occluded), T ms (occlusion H) ([dev] cull)", and when the
 * occlusion test ran "; occlusion: collect C ms (settle S, alpha A,
 * vertices V ms for Nv vertices, Nt triangles kept of Na; cache Hc of Dc
 * draws), raster R ms (Nc cells), test X ms (Nd draws tested); occluders
 * used U, refused: state/chain/target/bound/program/alpha/small/no-tri
 * a/b/c/d/e/f/g/h; past the budget B" (docs/port/RENDER.md, "Culling") */
typedef struct RdPerfCullSum {
    uint64_t draws, skipped, frustum, occluded;
    double ms, hizMs, settleMs, collectMs, alphaMs, vertMs, rasterMs, testMs;
    uint64_t verts, trisRead, trisKept, cells, tested, overBudget, cacheHits, cacheDraws;
    uint64_t occ[RD_PERF_HIZ_OCC];
} RdPerfCullSum;

void rd_perf_cull_add(RdPerfCullSum *s, const RdPerfRecord *r);
void rd_perf_cull_text(char *buf, size_t size, const RdPerfCullSum *s, double replays);

/* RdPerfRecord.glowWhy (rd_glow_fold.c): why a glow frame drew its mask into
 * WORK2 (docs/port/RENDER_POST.md, "The glow's mask in its reduction"):
 * FANS not given (the sun's fans between the fill and the mask fold the
 * mask alone, RdPerfRecord.glowFoldRead),
 * LAMPS a draw into WORK2 between the mask and the reduction (the lamps'
 * meshes), SCENE a draw into SCENE between them, OTHER WORK2 drawn or read
 * elsewhere in the frame, FORM the fill,
 * the mask or the reduction not in the fold's form, MSAA the MSAA epoch,
 * PLAN the fx plan off or no fx_frame_ps, UNDONE a reduction that could not
 * take a planned fold (the fill and the mask drawn after all).
 * rd_glow_fold_why_text gives the words the 10 s line and --stats print. */
enum {
    RD_GLOW_FOLD_WHY_NONE,
    RD_GLOW_FOLD_WHY_FANS,
    RD_GLOW_FOLD_WHY_LAMPS,
    RD_GLOW_FOLD_WHY_OTHER,
    RD_GLOW_FOLD_WHY_FORM,
    RD_GLOW_FOLD_WHY_MSAA,
    RD_GLOW_FOLD_WHY_PLAN,
    RD_GLOW_FOLD_WHY_UNDONE,
    RD_GLOW_FOLD_WHY_SCENE,
    RD_GLOW_FOLD_WHY_COUNT
};

const char *rd_glow_fold_why_text(uint32_t why);

/* RdPerfRecord.glowLight (rd_glow_light.c; docs/port/RENDER_POST.md, "The
 * glow where it adds light"): NONE no glow in the replay, DARK the chain not
 * drawn (no light in it), LAMPS the mask not drawn (the lamps' light alone),
 * WHOLE the chain drawn as before (glowLightWhy says why), OFF a glow with
 * ICO_RD_GLOW_LIGHT=0 or under a pass window (not counted); at every scale.
 * rd_glow_light_text and rd_glow_light_why_text give the words;
 * rd_glow_light_line prints the window's 10 s clause "window: glow: light
 * (every scale): ..." for the replays since its last call (nothing when none
 * had a glow). */
enum {
    RD_GLOW_LIGHT_NONE,
    RD_GLOW_LIGHT_DARK,
    RD_GLOW_LIGHT_LAMPS,
    RD_GLOW_LIGHT_WHOLE,
    RD_GLOW_LIGHT_OFF,
    RD_GLOW_LIGHT_COUNT
};

enum {
    RD_GLOW_LIGHT_WHY_NONE,
    RD_GLOW_LIGHT_WHY_GREY,
    RD_GLOW_LIGHT_WHY_FORM,
    RD_GLOW_LIGHT_WHY_MSAA,
    RD_GLOW_LIGHT_WHY_FANS,
    RD_GLOW_LIGHT_WHY_SUN,
    RD_GLOW_LIGHT_WHY_SCENE,
    RD_GLOW_LIGHT_WHY_WORK,
    RD_GLOW_LIGHT_WHY_OFF,
    RD_GLOW_LIGHT_WHY_COUNT
};

const char *rd_glow_light_text(uint32_t plan);
const char *rd_glow_light_why_text(uint32_t why);
void rd_glow_light_line(void);
/* the late passes on SCENE (rd_late_pass.c): the window's 10 s clause
 * "window: late pass: ..." for the replays since its last call (nothing
 * when no fill was held) */
void rd_late_pass_line(void);
/* The paused scene's hold (rd_hold.c; docs/port/RENDER.md "The paused
 * scene's hold"): rd_set_paused_source(fn) has rd_end_frame mark each frame
 * paused while fn() returns non-zero (the window: the game's pause, not
 * photo mode; NULL: never); rd_hold_line writes the 10 s line `window: still
 * scene: ...` when a paused picture was made in the block; rd_hold_replay_kind
 * says what replay `replay` (RdPerfRecord.replay) was: 0 not paused or not
 * known, 1 drawn from the held scene, 2 drawn in full while paused (the
 * window's stall lines; any thread) */
void rd_set_paused_source(int (*fn)(void));
void rd_hold_line(void);
int rd_hold_replay_kind(uint32_t replay);
/* the lamps' glow for less (rd_lamps.c): the 10 s "window: lamps: N lamps
 * passes on WORK2 with an area (...), M whole (why); P bands left lazy"
 * line, nothing in a block without a lamps frame */
void rd_lamps_line(void);
/* the aura's paste split (rd_aura_paste.c): the window's 10 s clause
 * "window: aura paste: ..." (nothing when no paste was seen) */
void rd_aura_paste_line(void);
/* the CPU phases a picture: "window: CPU phases ms a picture ..." (rd_cpu_phase.c) */
void rd_cpu_phase_line(void);
/* the pictures' evenness: "window: evenness in 10 s: ..." (rd_even.c); refreshMs the
 * display's refresh, 0 unknown */
void rd_even_line(double refreshMs);
/* the window's presents are pictures as made (vsync off, uncapped, the
 * render thread on: pace_policy.h pace_rt_as_made), set at every step: the
 * handed-over present's alpha is then the measured hand-over less the
 * drain's running mean, not the present clock's (rd_thread.c presentRebase,
 * rd_rebase.h; docs/port/DISPLAY.md "The alpha") */
void rd_present_as_made(bool on);
/* the even cadence (rd_pace_even.h; off by default, ICO_RD_PACE_EVEN=1): with
 * pictures as made, how long the window's pacer holds the next hand-over
  * (ms; 0 none), untilDeadlineMs the time left before the game's next step,
 * tickMs the game's frame, untilRuleMs for a further picture the time from
 * which the step rule would hold it (0 none); the window's thread
 * (window_present.c window_present_pace, the poster's) */
double rd_present_even_hold(double untilDeadlineMs, double tickMs, double untilRuleMs);
/* the plan's switch: on, ICO_RD_GLOW_LIGHT=0 off (the tests' A/B, no config
 * key); rd__glow_light_force sets it (-1 the environment's) and forgets the
 * plan's off and the plan frame before */
bool rd__glow_light_on(void);
void rd__glow_light_force(int on);
/* the render passes begun in the last plan's chain, each named after the
 * command it followed and the pass open then (the tests print it) */
const char *rd__glow_light_debug(void);
/* rd_date_cut.c: the 10 s line's DATE clause (rd_perf.c): each popped
 * record's counts summed (rd__date_cut_pop, rd_perf_pop), then
 * "; DATE: ..." at *at of out and the sums cleared (rd__date_cut_text,
 * rd_perf_backend_text; nothing when no DATE snapshot or cut pass ran);
 * a RD_DATE_RETAKE_* reason's words; rd__date_cut_on: the cut in force
 * (the DATE snapshot path: RdProfile.dateStencil off, GS state as shader
 * data off; not ICO_RD_DATE_CUT=0) */
bool rd__date_cut_on(void);
/* the tests' switch: -1 ICO_RD_DATE_CUT's and the profile's, 0 off, 1 on
 * (still the snapshot path only) */
void rd__date_cut_force(int mode);
/* the tests' view of the last scan's depth-free runs: [start[i], end[i])
 * ordinals (the store plan's, g_rdStoreOrd), up to max; returns the count */
uint32_t rd__date_cut_last_runs(uint32_t *start, uint32_t *end, uint32_t max);
void rd__date_cut_pop(const RdPerfRecord *r);
void rd__date_cut_text(char *out, size_t n, size_t *at);
const char *rd__date_retake_word(int why);
/* this replay's render passes on WORK2_PAD, WORK2, WORK3 or WORK0 (named,
 * an RdTargetId) from the glow chain's first command on (a frame's head
 * clears not counted), *cleared those that load a CLEAR (the tests) */
uint32_t rd__glow_light_passes_on(int named, uint32_t *cleared);
/* "N (WORK2 n, ...)" of the lazy clears drawn per target n[4] (WORK2_PAD,
 * WORK2, WORK3, WORK0): the 10 s line's and --stats' words */
void rd__glow_light_lazy_text(char *buf, size_t size, const uint64_t n[4]);

/* The CPU time of the replay finished last (its RdPerfRecord.totalMs,
 * popped or not; a picture handed over is still running when the step
 * ends, so the window's pacing reads rd_frame_post_last_take instead). */
double rd_last_replay_ms(void);

/* The CPU-side vertex work of the replay finished last (the slow-scene
 * dump's pick, window_host.c slow_scene_poll, issue 179): its replay number,
 * the frame it drew (RdPerfRecord.frame), its VU triangles and the
 * pre-pass's vertices (vuTris, vuPreVertices), noted at the replay's end
 * (rd__perf_end), before its GPU times come and while the ring still holds
 * that frame as the last closed or the one before.  Any thread.  False when
 * no replay has been noted yet or the note was being written. */
typedef struct RdReplayWork {
    uint32_t replay, frame, vuTris, vuPreVertices;
} RdReplayWork;

bool rd_perf_last_replay_work(RdReplayWork *out);

/* The game thread's own cost of closing a frame since the last take:
 * rd_end_frame's walk of the frame for its end state and the rest of its
 * bookkeeping, from after its wait for a picture's reads (the window's read
 * waits) to before the replay it makes with interpolation off (that is the
 * picture's); the record of the frame's draws is inside the game's step.
 * The closes counted, their mean and the longest in ms; the sums start
 * again.  The window's 10 s line gives it (render_thread.c). */
void rd_frame_close_take(unsigned *closes, double *meanMs, double *maxMs);

/* Frame rate Original's pictures as the game thread made them in
 * rd_end_frame (rd_set_replay_gate), since the last take: posts, the
 * pictures handed over to the render thread (postMs their hand-over's time
 * on the game thread in all, postMaxMs the longest); postWaits of them,
 * those that waited for the picture before to end first (a keep frame
 * while the render thread was busy, or no gate), postWaitMs that wait in
 * all; inlines, the pictures replayed and presented inside the step, the
 * game thread waiting (no render thread, parked, sync, a capture, [dev]
 * original_async = false), inlineMs their time in all; busySkips, the
 * frames the gate left out because the render thread was busy (RD_GATE_BUSY),
 * busyBy those by what was busy (RD_BUSY_*: index 0 unused), lateSkips
 * those it left out late.  The sums start again.  The window's 10 s
 * game-thread line (render_thread.c, rd_frame_post_text). */
/* What the gate's busy input found busy (rd_thread.h rd__thread_picture_busy):
 * nothing; the render thread on the picture before (its interpolation,
 * uploads, acquire or walk); its wait at that picture's end for the next
 * picture's frame slot, the picture two before's GPU work (the slot ahead);
 * the submit thread's job of the picture before (its present, one picture
 * on the GPU at a time: the next acquire would wait for it) */
enum { RD_BUSY_NONE, RD_BUSY_RENDER, RD_BUSY_SLOT, RD_BUSY_SUBMIT, RD_BUSY_REASONS };

typedef struct RdFramePost {
    unsigned posts, postWaits, inlines, busySkips, lateSkips;
    unsigned busyBy[RD_BUSY_REASONS];
    double postMs, postMaxMs, postWaitMs, inlineMs;
    double keptMs; /* from the closes to the hand-overs, the next frame opened between */
} RdFramePost;

void rd_frame_post_take(RdFramePost *out);
/* The frames Frame rate Original handed over while the submit thread's
 * picture before waited for its GPU work to end before its present (the
 * GPU's end first, port/render/rd_submit_thread.h: those frames were
 * skipped as busy before it), since the last take; the count starts again.
 * The window's 10 s "frames not presented" clause (window_lines.c
 * window_orig_words). */
unsigned rd_thread_gpu_wait_posts_take(void);
/* The clause of the 10 s line from p: "; its picture handed over in 0.6 ms
 * (longest 14.2 ms; 0.8 ms after the close; 3 waited for the picture before,
 * 31.0 ms in all; 12
 * skipped: render thread busy (2 on the picture before, 10 at its wait for
 * the picture two before's GPU work, 0 for the submit thread's present));
 * presents waited inside the step: 0 (0.0 ms)"; empty when p counts nothing
 * (the other frame rates); out always terminated */
void rd_frame_post_text(const RdFramePost *p, char *out, size_t cap);

/* The last Original picture rd_end_frame made since the last take (false:
 * none): how (RD_POST_HANDED, RD_POST_INLINE, RD_POST_SKIP_LATE,
 * RD_POST_SKIP_BUSY), its frame, ms the game thread spent on it (the
 * hand-over, its wait included, or the replay inside the step) and waitMs
 * the hand-over's wait for the picture before.  The window takes it every
 * pace: the slow-step line and the first present's pause on a new
 * swapchain (window_present.c). */
enum { RD_POST_HANDED = 1, RD_POST_INLINE, RD_POST_SKIP_LATE, RD_POST_SKIP_BUSY };

typedef struct RdFramePostLast {
    uint32_t frame;
    int how;
    double ms, waitMs;
    double askedMs; /* the gate's asks at the close while the one before was busy (RD_GATE_WAIT) */
} RdFramePostLast;

bool rd_frame_post_last_take(RdFramePostLast *out);
/* The slow-step line's words for p: ", the picture handed over 0.5 ms (0.0
 * ms waiting for the one before)", ", the picture replayed inside the step
 * 165.6 ms", ", the picture not presented (the render thread busy)" or ",
 * the picture not presented (the step late)", and where the close waited for
 * the picture before (askedMs) "; the close waited 12.3 ms for the one
 * before"; out always terminated */
void rd_frame_post_last_text(const RdFramePostLast *p, char *out, size_t cap);

/* The pieces of timed replay `replay` (RdPerfRecord.passTimed): their
 * count, *out pointing at them until the next replay; 0 when that replay was
 * not timed or its pieces were dropped (the queue holds 8 replays).  Pieces
 * of earlier replays still queued are dropped.  Call it after rd_perf_pop
 * handed out the record. */
uint32_t rd_perf_passes_of(uint32_t replay, const RdPerfPass **out);

/* [dev] perf_passes (ICO_RD_PERF_PASSES=1): every replay is timed piece by
 * piece (the window writes ico-pc-passes.csv) */
bool rd_perf_passes_mode(void);

/* Issue 123: every replay timed piece by piece from now on (on: the
 * window's first present that blocked, so the next stall's replay is
 * timed; ~47 more bottom-of-pipe stamps a replay, no CSV), or back to one
 * every 250 ms (off).  True when that changed something: timestamps exist,
 * the backend is one rd_perf_passes_arm_backend allows (on only) and it
 * was not so already (never on iOS, where pass timing is off).  Any
 * thread; the render thread reads it at its next replay. */
bool rd_perf_passes_arm(bool on);
/* Whether a present that blocked arms rd_perf_passes_arm: only when its
 * record carries the present split (presentSplit, the Vulkan backend's)
 * on Vulkan (MoltenVK included; kind an rhi.h RhiBackendKind); never on
 * OpenGL, where each armed stamp's issue-time read may hold the CPU, nor
 * on Direct3D (pure) */
bool rd_perf_passes_arm_backend(int kind, bool presentSplit);
/* "every replay timed pass by pass from here on Vulkan (a present blocked
 * 359 ms at replay 2941): the next stalled replay's passes are compared
 * with the block's" (the window's line, once; backend: the armed
 * backend's name, rhi_backend_kind_name) */
int rd_perf_passes_arm_text(uint32_t replay, double presentMs, const char *backend, char *buf,
                            size_t n);

/* The CSV of the pieces (the window's ico-pc-passes.csv): the header line
 * and one piece's line, each with its newline; the length written, as
 * snprintf */
int rd_perf_pass_csv_header(char *buf, size_t n);
int rd_perf_pass_csv_line(uint32_t replay, uint32_t frame, uint32_t index, const RdPerfPass *p,
                          char *buf, size_t n);

/* The window's 10 s summary of the timed replays' pieces: the pieces summed
 * by what they are (kind, list, effect, target and size), the most
 * expensive first.  Zero-initialise or rd_perf_pass_agg_reset. */
#define RD_PERF_PASS_AGG_MAX 128

typedef struct RdPerfPassAggEntry {
    uint8_t kind, target;
    int8_t list, post;
    uint16_t w, h;
    uint64_t passes, draws;
    double gpuMs, cpuMs;
    double busyMs;  /* of gpuMs, the GPU busy time (RdPerfPass.gpuBusyUs) */
    uint64_t busyN; /* the pieces that had one */
    /* the piece before its pieces (the last seen, when another entry's),
       how many had one and how many of those were a render pass of the
       replay's largest area (a full-size target ended just before: on a
       tile-based GPU its tile work may land in this one's stamps) */
    uint8_t prevKind, prevTarget;
    int8_t prevList, prevPost;
    uint16_t prevW, prevH;
    uint64_t prevN, prevFull;
} RdPerfPassAggEntry;

typedef struct RdPerfPassAgg {
    uint32_t replays;      /* timed replays added */
    uint32_t count;        /* entries */
    uint64_t passes;       /* their pieces */
    uint64_t small;        /* of them, under 0.05 ms on the GPU */
    uint64_t dropped;      /* pieces whose entry found no room (in passes only) */
    double gpuMs, smallMs; /* the pieces' GPU time, and the small ones' */
    /* the pieces with a busy time (OpenGL): their busy time and their GPU
       time (the span between the same stamps) */
    double busyMs, busySpanMs;
    uint64_t entryBinds, entrySkipped; /* the pieces' (OpenGL) */
    RdPerfPassAggEntry e[RD_PERF_PASS_AGG_MAX];
} RdPerfPassAgg;

void rd_perf_pass_agg_reset(RdPerfPassAgg *a);
void rd_perf_pass_agg_add(RdPerfPassAgg *a, const RdPerfPass *p, uint32_t n);
/* "list 0 SCENE 848x448 420 draws 4.12 ms, glow WORK1 256x128 10.0 passes
 * 10 draws 1.21 ms, ... (5 of 47.0 passes a replay, 16 timed replays;
 * passes under 0.05 ms: 31.0 a replay, 0.62 ms)": the top entries by GPU
 * time, per timed replay ("N passes" only where an entry is not one pass a
 * replay; "4.12 ms (busy 1.30)" where its pieces had a busy time, OpenGL,
 * and the trailer then ends "; GPU busy 9.10 ms, span 30.20 ms a timed
 * replay", after "; group entries 2100 a timed replay, 1800 already bound"
 * where the pieces bound some); the length of the text in buf (cut to fit
 * n) */
int rd_perf_pass_agg_text(const RdPerfPassAgg *a, unsigned top, char *buf, size_t n);
/* The same for the window's line: tiler, the uploads' entry joined to list
 * 0's largest as "before list 0 + list 0" (they trade at a constant sum on
 * a tile-based GPU, issue 179); before, each entry followed by the piece
 * before it, "after list 0 SCENE 1728x1344 (the last seen; the piece before was full size in 12 of 12)" */
int rd_perf_pass_agg_text_ex(const RdPerfPassAgg *a, unsigned top, bool tiler, bool before,
                             char *buf, size_t n);
/* The block's mean GPU time of one piece like p (same kind, target, list,
 * effect and size: rd_perf_pass_agg_add's entry), ms a piece; false when
 * the block has none like it */
bool rd_perf_pass_agg_mean(const RdPerfPassAgg *a, const RdPerfPass *p, double *ms);
/* Issue 123: a timed replay whose present blocked against the block's
 * timed replays before it (a, without it), the window's line:
 *   "stalled replay 2941 (present 352 ms, GPU 71.3 ms against the block's
 *   27.0): the first pass 52.1 ms (the block's 1.2: it waits for the
 *   display's image), the other 46 timed passes 27.0 ms (the block's 25.8);
 *   list 0 SCENE 3048x2032 52.1 ms (the block's 1.2), ...; 31 of 47
 *   passes over 2x their block mean, the rest within 1.3x (16 timed
 *   replays in the block so far)"
 * first its first render pass apart (the GPU's wait for the display's
 * image lands inside it: grown alone, the display held the image) and the
 * other timed pieces summed against the sum of their block means; then
 * its `top` most expensive pieces, each with the block's mean of one like
 * it ("(new to the block)" for one the block has none like), then of its
 * pieces the block has a mean of 0.05 ms or more for, how many took over
 * twice that mean and the largest ratio of the rest ("; 12 under 0.05 ms
 * left out", "; 2 new to the block", "; 1 not timed" for the others).  No
 * timed replay in the block before it (a empty): the pieces without the
 * block's means and "no timed replay in the block before it to compare".
 * gpuValid 0: "GPU not timed"; blockGpuMs under 0 (no GPU span in the
 * block before it): "GPU 71.3 ms, the block's first". The length of the
 * text in buf (cut to fit n) */
int rd_perf_pass_grow_text(const RdPerfPassAgg *a, const RdPerfPass *p, uint32_t count,
                           uint32_t replay, double presentMs, int gpuValid, double gpuMs,
                           double blockGpuMs, unsigned top, char *buf, size_t n);
/* "47.0: render passes 32.0 (lists 9.0, fog 1.0, glow 17.0, ...), DATE
 * snapshot 1.5, ...": RdPerfRecord.passKinds and passEffects summed over
 * `replays` replays, as means (kinds and effects never begun left out); the
 * length of the text in buf (cut to fit n) */
int rd_perf_pass_kinds_text(const double kinds[RD_PERF_PASS_KIND_COUNT],
                            const double effects[RD_PERF_POST_COUNT], double replays, char *buf,
                            size_t n);

#ifdef __cplusplus
}

#endif
#endif /* PORT_RENDER_RD_H */
