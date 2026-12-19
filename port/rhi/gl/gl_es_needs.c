/* gl_es_needs.c: the OpenGL ES requirement check (gl_es_needs.h).  Pure: no
 * GL call; the extension list comes through GlEsFacts.hasExt. */
#include "gl_es_needs.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    CLS_HARD = 0,     /* absent: the start is refused */
    CLS_OPTIONAL,     /* absent: off, the renderer goes without */
    CLS_REPLACE,      /* absent: the backend's replacement */
    CLS_LIMIT,        /* a limit at or above a need, else refused */
    CLS_FIXED,        /* the same on every ES context: the backend's own way */
    CLS_LIMIT_REPLACE /* a limit at or above a need, else the backend's replacement */
};

typedef struct ItemDef {
    const char *name;
    const char *use; /* what it is for (the refusal line) */
    uint8_t cls;
    uint8_t core;          /* the ES version it is core in: 31, 32, 0 never */
    bool all;              /* every extension listed is needed (else the first offered) */
    const char *ext[3];    /* in the order tried */
    const char *otherwise; /* absent (or CLS_FIXED): the words */
    int need;              /* CLS_LIMIT */
    const char *why;       /* a hard item: why the backend has no replacement (the refusal
                              line), NULL nothing said */
} ItemDef;

static const ItemDef s_items[GL_ES_ITEM_COUNT] = {
    [GL_ES_NOPERSPECTIVE] = {"noperspective varyings",
                             "screen-space varyings (noperspective in the shaders that draw the "
                             "game's 2D and its sprites)",
                             CLS_REPLACE,
                             0,
                             false,
                             {"GL_NV_shader_noperspective_interpolation", NULL, NULL},
                             "the shaders rewritten (times w at the vertex, times gl_FragCoord.w "
                             "at the pixel)",
                             0,
                             NULL},
    [GL_ES_PRECISE] = {"precise",
                       "exact arithmetic (precise in the shaders' positions)",
                       CLS_HARD,
                       32,
                       false,
                       {"GL_EXT_gpu_shader5", "GL_OES_gpu_shader5", NULL},
                       NULL,
                       0,
                       NULL},
    [GL_ES_VERTEX_STORAGE] = {"vertex storage blocks",
                              "storage buffers in the VU vertex shaders (the stream, the record "
                              "and the ring)",
                              CLS_LIMIT_REPLACE,
                              0,
                              false,
                              {NULL, NULL, NULL},
                              "the data through textures for the shaders that read more",
                              GL_ES_VERTEX_STORAGE_NEEDED,
                              NULL},
    [GL_ES_STORAGE_BINDINGS] = {"storage bindings",
                                "the storage buffers' binding points",
                                CLS_LIMIT,
                                0,
                                false,
                                {NULL, NULL, NULL},
                                NULL,
                                GL_ES_STORAGE_BINDINGS_NEEDED,
                                NULL},
    [GL_ES_CLIP_CONTROL] = {"clip control",
                            "the clip origin and the 0 to 1 depth range",
                            CLS_HARD,
                            0,
                            false,
                            {"GL_EXT_clip_control", NULL, NULL},
                            NULL,
                            0,
                            /* gs_math.hlsli gs_z_to_depth: the game's 3D depths lie near
                               2^-9 of a float depth buffer, a step 2^-32 there; a depth of
                               -1 to 1 leaves the vertex shader as 2 d - 1 near -1, a float
                               step of 2^-24, which is 2^-25 of depth: 128 times coarser
                               before the driver has done anything, so no rewrite of the
                               shaders gives the 0 to 1 range's depths (BACKENDS.md) */
                            "no replacement: without it a depth leaves the vertex shader between "
                            "-1 and 1, in steps 128 times coarser than the game's own where its "
                            "3D depths lie, and layers the game draws apart tie"},
    [GL_ES_BUFFER_STORAGE] = {"buffer storage",
                              "persistently mapped buffers (every upload)",
                              CLS_REPLACE,
                              0,
                              false,
                              {"GL_EXT_buffer_storage", NULL, NULL},
                              "a CPU copy per buffer, its written ranges sent",
                              0,
                              NULL},
    [GL_ES_COPY_IMAGE] = {"copy image",
                          "texture copies",
                          CLS_HARD,
                          32,
                          false,
                          {"GL_EXT_copy_image", "GL_OES_copy_image", NULL},
                          NULL,
                          0,
                          NULL},
    [GL_ES_BASE_VERTEX] = {"base vertex",
                           "indexed draws with a vertex offset",
                           CLS_HARD,
                           32,
                           false,
                           {"GL_EXT_draw_elements_base_vertex", "GL_OES_draw_elements_base_vertex",
                            NULL},
                           NULL,
                           0,
                           NULL},
    [GL_ES_INDEXED_BLEND] = {"indexed blend",
                             "blending and colour masks per render target",
                             CLS_HARD,
                             32,
                             false,
                             {"GL_EXT_draw_buffers_indexed", "GL_OES_draw_buffers_indexed", NULL},
                             NULL,
                             0,
                             NULL},
    [GL_ES_HALF_FLOAT_TARGETS] = {"RGBA16F targets",
                                  "half-float render targets (glow, crt, motion)",
                                  CLS_HARD,
                                  32,
                                  false,
                                  {"GL_EXT_color_buffer_half_float", "GL_EXT_color_buffer_float",
                                   NULL},
                                  NULL,
                                  0,
                                  NULL},
    [GL_ES_TEXTURE_VIEW] = {"texture views",
                            NULL,
                            CLS_OPTIONAL,
                            0,
                            false,
                            {"GL_EXT_texture_view", "GL_OES_texture_view", NULL},
                            "no UINT or stencil views",
                            0,
                            NULL},
    [GL_ES_SAMPLE_VARIABLES] = {"sample variables",
                                NULL,
                                CLS_OPTIONAL,
                                32,
                                false,
                                {"GL_OES_sample_variables", NULL, NULL},
                                "no sample-rate shading",
                                0,
                                NULL},
    [GL_ES_DUAL_SOURCE] = {"dual-source blend",
                           NULL,
                           CLS_OPTIONAL,
                           0,
                           false,
                           {"GL_EXT_blend_func_extended", NULL, NULL},
                           "the renderer blends in two passes",
                           0,
                           NULL},
    [GL_ES_TIMESTAMPS] = {"timestamps",
                          NULL,
                          CLS_OPTIONAL,
                          0,
                          false,
                          {"GL_EXT_disjoint_timer_query", NULL, NULL},
                          "no GPU timestamps",
                          0,
                          NULL},
    [GL_ES_DEPTH_READ] = {"depth read",
                          NULL,
                          CLS_REPLACE,
                          0,
                          false,
                          {"GL_NV_read_depth", NULL, NULL},
                          "a draw of the depth's bits into an RGBA8 target",
                          0,
                          NULL},
    [GL_ES_VIEWPORT] = {"fractional viewport",
                        NULL,
                        CLS_REPLACE,
                        0,
                        false,
                        {"GL_OES_viewport_array", NULL, NULL},
                        "whole pixels (a fraction logged)",
                        0,
                        NULL},
    [GL_ES_BC] = {"BC textures",
                  NULL,
                  CLS_OPTIONAL,
                  0,
                  true,
                  {"GL_EXT_texture_compression_s3tc", "GL_EXT_texture_compression_bptc", NULL},
                  "texture packs decoded",
                  0,
                  NULL},
    [GL_ES_DEBUG] = {"debug output",
                     NULL,
                     CLS_OPTIONAL,
                     32,
                     false,
                     {"GL_KHR_debug", NULL, NULL},
                     "no labels or debug output",
                     0,
                     NULL},
    [GL_ES_ANISOTROPY] = {"anisotropy",
                          NULL,
                          CLS_OPTIONAL,
                          0,
                          false,
                          {"GL_EXT_texture_filter_anisotropic", NULL, NULL},
                          "no anisotropy",
                          0,
                          NULL},
    [GL_ES_PROVOKING_VERTEX] = {"provoking vertex",
                                NULL,
                                CLS_FIXED,
                                0,
                                false,
                                {NULL, NULL, NULL},
                                "the last (the renderer's every-corner shaders)",
                                0,
                                NULL},
    [GL_ES_COLOR_READ] = {"colour read-back",
                          NULL,
                          CLS_FIXED,
                          0,
                          false,
                          {NULL, NULL, NULL},
                          "RGBA bytes, RGBA words or the driver's own format, else read wide "
                          "and narrowed",
                          0,
                          NULL},
    [GL_ES_BGRA] = {"BGRA8 transfers",
                    NULL,
                    CLS_FIXED,
                    0,
                    false,
                    {NULL, NULL, NULL},
                    "swapped on the CPU",
                    0,
                    NULL},
    [GL_ES_LOD_BIAS] = {"LOD bias",
                        NULL,
                        CLS_FIXED,
                        0,
                        false,
                        {NULL, NULL, NULL},
                        "none (a non-zero bias logged)",
                        0,
                        NULL},
    [GL_ES_DRAW_BUFFER] =
        {"glDrawBuffer", NULL, CLS_FIXED, 0, false, {NULL, NULL, NULL}, "glDrawBuffers", 0, NULL},
    [GL_ES_ENABLES] = {"depth clamp, primitive restart, point size, sRGB",
                       NULL,
                       CLS_FIXED,
                       0,
                       false,
                       {NULL, NULL, NULL},
                       "not set (none is ever on)",
                       0,
                       NULL},
    [GL_ES_INTERLOCK] = {"destination read",
                         NULL,
                         CLS_FIXED,
                         0,
                         false,
                         {NULL, NULL, NULL},
                         "off (no image interlock on OpenGL ES)",
                         0,
                         NULL},
    [GL_ES_MULTI_BIND] = {"multi bind",
                          NULL,
                          CLS_FIXED,
                          0,
                          false,
                          {NULL, NULL, NULL},
                          "one glBindBufferRange each",
                          0,
                          NULL},
};

const char *gl_es_item_name(GlEsItem item)
{
    return (unsigned)item < GL_ES_ITEM_COUNT ? s_items[item].name : NULL;
}

const char *gl_es_item_why(GlEsItem item)
{
    return (unsigned)item < GL_ES_ITEM_COUNT ? s_items[item].why : NULL;
}

const char *gl_es_item_use(GlEsItem item)
{
    return (unsigned)item < GL_ES_ITEM_COUNT ? s_items[item].use : NULL;
}

bool gl_es_item_hard(GlEsItem item)
{
    return (unsigned)item < GL_ES_ITEM_COUNT &&
           (s_items[item].cls == CLS_HARD || s_items[item].cls == CLS_LIMIT);
}

static bool has(const GlEsFacts *f, const char *name)
{
    return f->hasExt != NULL && name != NULL && f->hasExt(name, f->user);
}

static bool atLeast(const GlEsFacts *f, int core)
{
    if (core <= 0) {
        return false;
    }
    const int v = f->major * 10 + f->minor;
    return v >= core;
}

/* appends to buf (len kept, truncation leaves the text cut) */
static void add(char *buf, size_t cap, size_t *len, const char *fmt, ...)
{
    if (*len + 1 >= cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int k = vsnprintf(buf + *len, cap - *len, fmt, ap);
    va_end(ap);
    if (k > 0) {
        *len += (size_t)k < cap - *len ? (size_t)k : cap - *len - 1u;
    }
}

static GlEsResult judgeOne(const GlEsFacts *f, GlEsItem i)
{
    const ItemDef *d = &s_items[i];
    GlEsResult r = {GL_ES_HOW_MISSING, NULL, 0};
    if (d->cls == CLS_FIXED) {
        r.how = GL_ES_HOW_REPLACED;
        return r;
    }
    if (d->cls == CLS_LIMIT || d->cls == CLS_LIMIT_REPLACE) {
        r.value = i == GL_ES_VERTEX_STORAGE ? f->vertexStorageBlocks : f->storageBindings;
        r.how = r.value >= d->need            ? GL_ES_HOW_LIMIT
                : d->cls == CLS_LIMIT_REPLACE ? GL_ES_HOW_REPLACED
                                              : GL_ES_HOW_MISSING;
        return r;
    }
    if (atLeast(f, d->core)) {
        r.how = GL_ES_HOW_CORE;
        return r;
    }
    bool got = d->all;
    for (int k = 0; k < 3 && d->ext[k]; k++) {
        const bool h = has(f, d->ext[k]);
        if (d->all) {
            got = got && h;
        } else if (h) {
            r.how = GL_ES_HOW_EXT;
            r.ext = d->ext[k];
            return r;
        }
    }
    if (d->all && got && d->ext[0]) {
        r.how = GL_ES_HOW_EXT;
        r.ext = d->ext[0];
        return r;
    }
    r.how = d->cls == CLS_HARD       ? GL_ES_HOW_MISSING
            : d->cls == CLS_OPTIONAL ? GL_ES_HOW_OFF
                                     : GL_ES_HOW_REPLACED;
    return r;
}

void gl_es_needs_judge(const GlEsFacts *f, GlEsNeeds *out)
{
    memset(out, 0, sizeof(*out));
    size_t ll = 0, rl = 0;
    add(out->line, sizeof out->line, &ll, "OpenGL ES %d.%d requirements: ", f->major, f->minor);
    char missing[GL_ES_LINE_MAX] = "";
    size_t ml = 0;
    for (int i = 0; i < GL_ES_ITEM_COUNT; i++) {
        const ItemDef *d = &s_items[i];
        const GlEsResult r = judgeOne(f, (GlEsItem)i);
        out->item[i] = r;
        add(out->line, sizeof out->line, &ll, "%s%s ", i ? "; " : "", d->name);
        switch (r.how) {
        case GL_ES_HOW_CORE:
            add(out->line, sizeof out->line, &ll, "core");
            break;
        case GL_ES_HOW_EXT:
            if (d->all) {
                for (int k = 0; k < 3 && d->ext[k]; k++) {
                    add(out->line, sizeof out->line, &ll, "%s%s", k ? " + " : "", d->ext[k]);
                }
            } else {
                add(out->line, sizeof out->line, &ll, "%s", r.ext);
            }
            break;
        case GL_ES_HOW_LIMIT:
            add(out->line, sizeof out->line, &ll, "%d (%d needed)", r.value, d->need);
            break;
        case GL_ES_HOW_REPLACED:
            if (d->cls == CLS_LIMIT_REPLACE) {
                add(out->line, sizeof out->line, &ll, "%d, replacement (%d needed): %s", r.value,
                    d->need, d->otherwise);
            } else if (d->cls == CLS_REPLACE) {
                add(out->line, sizeof out->line, &ll, "replacement: %s", d->otherwise);
            } else {
                add(out->line, sizeof out->line, &ll, "%s", d->otherwise);
            }
            break;
        case GL_ES_HOW_OFF:
            add(out->line, sizeof out->line, &ll, "off (%s)", d->otherwise);
            break;
        case GL_ES_HOW_MISSING:
        default:
            if (d->cls == CLS_LIMIT) {
                add(out->line, sizeof out->line, &ll, "%d, MISSING (%d needed)", r.value, d->need);
                add(missing, sizeof missing, &ml, "%s%s %d of %d (%s)",
                    out->missingHard ? ", " : "", d->name, r.value, d->need, d->use);
            } else {
                add(out->line, sizeof out->line, &ll, "MISSING");
                add(missing, sizeof missing, &ml, "%s%s: ", out->missingHard ? ", " : "", d->name);
                for (int k = 0; k < 3 && d->ext[k]; k++) {
                    add(missing, sizeof missing, &ml, "%s%s", k ? (d->all ? " and " : " or ") : "",
                        d->ext[k]);
                }
                if (d->core) {
                    add(missing, sizeof missing, &ml, " (core in OpenGL ES %d.%d)", d->core / 10,
                        d->core % 10);
                }
                add(missing, sizeof missing, &ml, " for %s", d->use);
                if (d->why) {
                    add(missing, sizeof missing, &ml, " (%s)", d->why);
                }
            }
            out->missingHard++;
            break;
        }
    }
    out->ok = out->missingHard == 0;
    add(out->line, sizeof out->line, &ll, "; verdict: %s",
        out->ok ? "every hard requirement met" : "refused");
    if (!out->ok) {
        add(out->refusal, sizeof out->refusal, &rl,
            "OpenGL ES %d.%d context: refused: the driver lacks %u of the features the game needs: "
            "%s; it offers %s (%s); the game needs another Graphics API on this driver (Vulkan "
            "where the device offers it: Options > Graphics, or backend = \"vulkan\" in the "
            "config file)",
            f->major, f->minor, out->missingHard, missing, f->version ? f->version : "?",
            f->renderer ? f->renderer : "?");
        snprintf(out->note, sizeof out->note,
                 "the graphics driver offers OpenGL ES %d.%d without %u of the features the game "
                 "needs (the log names them)",
                 f->major, f->minor, out->missingHard);
    }
}
