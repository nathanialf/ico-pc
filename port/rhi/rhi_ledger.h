/* rhi_ledger.h: a picture's attachment traffic pass by pass, with the reason
 * each load and store is needed (the replay tool's --traffic,
 * port/render/tools/rd_replay_traffic.c; docs/port/RENDER_PERF_3.md, "The
 * traffic ledger").
 *
 * Why.  On a binning tiler (the Pixel 4 XL's Adreno 640) a picture's GPU time
 * follows the megabytes its passes load into tile memory and store back, not
 * its triangles or draw calls (RENDER_PERF_3, "The traffic ledger").  The
 * traffic counters (rhi_traffic.h) say how many bytes each pass asks for; this
 * ledger says, for every one of those loads and stores, who reads the bytes
 * afterwards: the first later reader (a draw that blends over them, tests
 * against them or samples them, a copy, a readback), or none.  A load or store
 * with no reader is a cut to make.
 *
 * Recording.  Off unless rhi_ledger_enable(true) (the tool, before the device
 * is made: pipelines and bind groups are noted as they are created).  The
 * forwarders (rhi_backend.c) call the rhi_ledger_* entry points beside the
 * backend's own; each returns at once when off.  rhi_ledger_mark() starts a
 * new picture in the log (the tool marks twice: the picture analysed and the
 * one after it, so a store's reader in the next picture is found).
 *
 * The rules (rhi_ledger_analyse, pure over the log):
 *  - a draw READS its pass's colour where it blends with a factor of the
 *    destination (or a dst-read pipeline), its depth where the depth test is
 *    on with a compare other than ALWAYS, its stencil where the stencil test
 *    is on with a compare other than ALWAYS or an op other than KEEP or
 *    REPLACE; it reads every texture its bound groups sample (by aspect);
 *  - a draw never KILLS bytes (its coverage is not known here): bytes a pass
 *    loads and stores survive to the store unless something reads them;
 *  - a pass KILLS an aspect it loads with CLEAR or DONT_CARE; a copy into the
 *    whole texture kills it; a stencil left untouched (LOAD_OP_NONE) lets the
 *    bytes pass;
 *  - a store's reader: the walk from the pass's end to the first reader;
 *    a later pass that loads the aspect and stores it with no draw reading it
 *    CARRIES the bytes (the walk goes on after it, the carrier named);
 *  - a load's reason: the first draw of its own pass that reads the aspect;
 *    else, where the pass stores the aspect and that store has a reader, the
 *    load is kept for that reader (pixels the draws may leave); else none.
 * The window's image (a texture the table does not know) is presented: its
 * store's reader is the presentation.
 *
 * Pure apart from the log: port/rhi/test/rhi_ledger_test.c. */
#ifndef ICO_RHI_LEDGER_H
#define ICO_RHI_LEDGER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

extern bool g_rhiLedgerOn;

/* the attachments of a pass the ledger tells apart */
enum { RHI_LEDGER_AT_COLOR = 0, RHI_LEDGER_AT_DEPTH, RHI_LEDGER_AT_STENCIL, RHI_LEDGER_AT_COUNT };

/* why a load or store is needed (RhiLedgerWhy.kind) */
typedef enum RhiLedgerWhyKind {
    RHI_LEDGER_WHY_NONE = 0,  /* nothing reads the bytes: a cut */
    RHI_LEDGER_WHY_DRAW,      /* a draw of a later (or, for a load, its own) pass reads them */
    RHI_LEDGER_WHY_SAMPLED,   /* a draw samples the texture */
    RHI_LEDGER_WHY_COPIED,    /* a texture copy, a readback or a resolve reads them */
    RHI_LEDGER_WHY_PRESENTED, /* the window's image */
    RHI_LEDGER_WHY_END,       /* no reader and no overwrite before the log ends */
    RHI_LEDGER_WHY_NA         /* no load or store of bytes (CLEAR, DONT_CARE, none) */
} RhiLedgerWhyKind;

typedef struct RhiLedgerWhy {
    uint8_t kind;     /* RhiLedgerWhyKind */
    uint8_t reads;    /* for DRAW: 1 blends over colour, 2 depth-tests, 3 stencil-tests */
    bool kept;        /* a load kept for its pass's store's reader */
    uint32_t pass;    /* the reader's pass (its index in the log) */
    uint32_t draw;    /* the reader's draw in its pass (0 based) */
    uint32_t carrier; /* the first pass that carried the bytes, UINT32_MAX none */
    uint32_t pipe;    /* the reading draw's pipeline (its name: rhi_ledger_pipe_name) */
} RhiLedgerWhy;

typedef struct RhiLedgerAttach {
    uint32_t tex;   /* 0: not attached */
    uint8_t loadOp; /* RhiLoadOp; RHI_LOAD_COUNT: untouched (LOAD_OP_NONE) */
    uint8_t store;  /* 1 stored, 0 not */
    uint64_t loadBytes, storeBytes;
    RhiLedgerWhy load, st;
} RhiLedgerAttach;

typedef struct RhiLedgerPassInfo {
    char label[48];
    char texName[24];
    uint32_t w, h; /* the pass's size */
    RhiRect area;  /* its render area (w 0: the whole size) */
    uint32_t draws;
    uint32_t picture; /* the rhi_ledger_mark count it was recorded under */
    bool firstOpaque; /* its first draw: small, opaque, full mask, no depth or stencil read */
    RhiLedgerAttach at[RHI_LEDGER_AT_COUNT];
} RhiLedgerPassInfo;

void rhi_ledger_enable(bool on);
/* the log emptied (the tables of pipelines, bind groups and textures kept) */
void rhi_ledger_reset(void);
/* a new picture begins in the log */
void rhi_ledger_mark(void);
/* the next pass's name (the renderer's piece label; cleared at each pass) */
void rhi_ledger_label(const char *label);

/* the forwarders' calls (rhi_backend.c) */
void rhi_ledger_texture_made(RhiTexture t, const RhiTextureDesc *desc);
void rhi_ledger_pipeline_made(RhiPipeline p, const RhiPipelineDesc *desc);
void rhi_ledger_pipelines_begun(const void *jobs, const RhiPipelineDesc *descs, uint32_t n);
void rhi_ledger_pipelines_ended(const void *jobs, const RhiPipeline *out);
void rhi_ledger_bind_group_made(RhiBindGroup g, const RhiBindGroupDesc *desc);
/* loadOpNone, stencilAttachRo: the device's limits (a stencil left untouched
   or discarded only where offered, as the backend does) */
void rhi_ledger_pass(const RhiRenderPassDesc *pass, bool loadOpNone, bool stencilAttachRo);
void rhi_ledger_pass_end(void);
void rhi_ledger_set_pipeline(RhiPipeline p);
void rhi_ledger_set_bind_group(uint32_t group, RhiBindGroup g);
void rhi_ledger_depth_state(bool test, bool write, RhiCompare cmp);
void rhi_ledger_blend_state(const RhiBlendState *blend);
void rhi_ledger_scissor(const RhiRect *r);
void rhi_ledger_draw(uint32_t vertices, bool indexed);
/* src read (aspect), dst written over region (dst 0: none, a readback) */
void rhi_ledger_copy(RhiTexture src, RhiViewAspect aspect, RhiTexture dst, RhiRect region);

/* The analysis of the log's passes (pure over the log): n passes into out
   (at most max); the count of passes in the log */
uint32_t rhi_ledger_analyse(RhiLedgerPassInfo *out, uint32_t max);
const char *rhi_ledger_pipe_name(uint32_t pipe);
/* the reason as words ("none", "pass 5 (list 3 SCENE) draw 2 blends over it",
   "carried by pass 7, then ...") into buf; passes names out[] */
int rhi_ledger_why_text(const RhiLedgerWhy *w, const RhiLedgerPassInfo *passes, uint32_t n,
                        char *buf, size_t len);
/* every pass of picture `picture` and its totals, one line a pass, each
   prefixed with `prefix`; the totals: MB loaded, stored, and of them with no
   reader */
void rhi_ledger_print(FILE *f, const char *prefix, uint32_t picture);

/* The layers report (the replay tool's --layers,
 * port/render/tools/rd_replay_layers.c; docs/port/RENDER_PERF_4.md, "Full-screen
 * layers").  With g_rhiLedgerLayers set, every rasterising draw of picture 1
 * sits in an occlusion query of its own: the forwarders (rhi_backend.c) ask
 * rhi_ledger_layers_query(rhi_frame_slot()) after rhi_ledger_draw and begin
 * and end the query it returns around the backend's draw (-1: none).  The
 * tool reads the counts once the slot is recycled; rhi_ledger_draws hands
 * back each draw of a picture with its pass, its fragment shader's entry,
 * its blend, the tests it was drawn under and its scissor within the
 * render area (box). */
extern bool g_rhiLedgerLayers;

typedef struct RhiLedgerDrawInfo {
    uint32_t pass;     /* its pass's index in the log */
    uint32_t draw;     /* its index in the pass (0 based) */
    uint32_t vertices; /* vertices or indices */
    uint8_t indexed, blend, reads, depthTest, depthWrite, stencilTest, writeMask;
    uint8_t srcColor, dstColor, srcAlpha, dstAlpha; /* RhiBlendFactor */
    RhiRect box;   /* the scissor within the render area (w 0: empty) */
    int32_t query; /* its occlusion query, -1 none */
    uint32_t slot; /* the frame slot the query is in */
    int32_t tag;   /* the tagger's word at the draw, -1 none */
    char fs[40];   /* the fragment shader's name (its table entry) */
} RhiLedgerDrawInfo;

void rhi_ledger_shader_made(RhiShader s, const RhiShaderDesc *desc);
int rhi_ledger_layers_query(uint32_t slot);
/* the draws of picture `picture` into out (at most max); the count */
uint32_t rhi_ledger_draws(uint32_t picture, RhiLedgerDrawInfo *out, uint32_t max);
/* a word recorded with each draw (the replay tool: the list being replayed) */
void rhi_ledger_set_tagger(int (*fn)(void));
/* a pass's piece label ("" past the log) */
const char *rhi_ledger_pass_label(uint32_t pass);

#ifdef __cplusplus
}
#endif

#endif /* ICO_RHI_LEDGER_H */
