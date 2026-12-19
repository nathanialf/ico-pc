/* gl_es_needs.h: what the OpenGL backend needs of an OpenGL ES context, judged
 * from the context's version, extension list and limits.
 *
 * One pure function (no GL call, no global: the CPU test rhi_gl_es_needs runs
 * it on every host) takes what the driver reported and answers, per item, how
 * the backend gets it: core in the version, an extension (the one taken), a
 * limit, a replacement of the backend's own, off (an optional item the
 * renderer goes without) or missing (a hard item: the start is refused).  The
 * items, in table order, are listed in docs/port/BACKENDS.md, "OpenGL ES".
 *
 * gl_device.c logs the two lines this writes: `line` (every item, in table
 * order: the requirements line) and, when a hard item is missing,
 * `refusal` (every missing hard item and what it is for), and puts `note`
 * in the failed-start box (rhi_start_note "opengles"). */
#ifndef PORT_RHI_GL_GL_ES_NEEDS_H
#define PORT_RHI_GL_GL_ES_NEEDS_H

#include <stdbool.h>
#include <stddef.h>

/* the items, in table order */
typedef enum GlEsItem {
    GL_ES_NOPERSPECTIVE = 0,  /* noperspective varyings */
    GL_ES_PRECISE,            /* precise (gpu_shader5 on 3.1) */
    GL_ES_VERTEX_STORAGE,     /* storage blocks in a vertex shader */
    GL_ES_STORAGE_BINDINGS,   /* storage buffer binding points */
    GL_ES_CLIP_CONTROL,       /* glClipControl */
    GL_ES_BUFFER_STORAGE,     /* glBufferStorage, persistent maps */
    GL_ES_COPY_IMAGE,         /* glCopyImageSubData */
    GL_ES_BASE_VERTEX,        /* glDrawElements*BaseVertex */
    GL_ES_INDEXED_BLEND,      /* per-draw-buffer blend and colour mask */
    GL_ES_HALF_FLOAT_TARGETS, /* RGBA16F render targets */
    GL_ES_TEXTURE_VIEW,       /* glTextureView: the UINT and stencil views */
    GL_ES_SAMPLE_VARIABLES,   /* gl_SampleID */
    GL_ES_DUAL_SOURCE,        /* dual-source blending */
    GL_ES_TIMESTAMPS,         /* glQueryCounter GPU timestamps */
    GL_ES_DEPTH_READ,         /* glReadPixels of depth */
    GL_ES_VIEWPORT,           /* a viewport at fractional pixels */
    GL_ES_BC,                 /* BC1-3 and BC7 textures (texture packs) */
    GL_ES_DEBUG,              /* KHR_debug */
    GL_ES_ANISOTROPY,         /* anisotropic filtering */
    GL_ES_PROVOKING_VERTEX,   /* the vertex flat attributes come from */
    GL_ES_COLOR_READ,         /* colour read-back formats */
    GL_ES_BGRA,               /* BGRA8 transfers */
    GL_ES_LOD_BIAS,           /* the sampler's LOD bias */
    GL_ES_DRAW_BUFFER,        /* glDrawBuffer */
    GL_ES_ENABLES,            /* depth clamp, primitive restart, point size, sRGB enables */
    GL_ES_INTERLOCK,          /* the destination read through images */
    GL_ES_MULTI_BIND,         /* glBindBuffersRange */
    GL_ES_ITEM_COUNT
} GlEsItem;

/* how the backend gets an item */
typedef enum GlEsHow {
    GL_ES_HOW_CORE = 0, /* core in the context's version */
    GL_ES_HOW_EXT,      /* from the extension GlEsResult.ext */
    GL_ES_HOW_LIMIT,    /* a limit at or above the need (GlEsResult.value) */
    GL_ES_HOW_REPLACED, /* the backend's own replacement */
    GL_ES_HOW_OFF,      /* optional, absent: the renderer goes without */
    GL_ES_HOW_MISSING   /* hard, absent: the start is refused */
} GlEsHow;

/* the storage blocks one vertex shader reads (the VU vertex shaders: the
 * stream t0, the record t4, the ring t5) */
#define GL_ES_VERTEX_STORAGE_NEEDED 3
/* the storage binding points the ES column numbers (gl_es_bind.h
 * GL_ES_STORAGE_POINT_COUNT) */
#define GL_ES_STORAGE_BINDINGS_NEEDED 4

/* What the driver reported.  hasExt answers whether GL_EXTENSIONS lists a
 * name ("GL_EXT_clip_control"); the limits are the context's
 * GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS and GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS;
 * version and renderer are GL_VERSION and GL_RENDERER for the lines. */
typedef struct GlEsFacts {
    int major, minor;
    bool (*hasExt)(const char *name, void *user);
    void *user;
    int vertexStorageBlocks;
    int storageBindings;
    const char *version;
    const char *renderer;
} GlEsFacts;

typedef struct GlEsResult {
    GlEsHow how;
    const char *ext; /* GL_ES_HOW_EXT: the extension taken (static text) */
    int value;       /* GL_ES_HOW_LIMIT / MISSING of a limit item: the driver's value */
} GlEsResult;

#define GL_ES_LINE_MAX 3072
#define GL_ES_NOTE_MAX 256

typedef struct GlEsNeeds {
    GlEsResult item[GL_ES_ITEM_COUNT];
    bool ok;                      /* no hard item missing */
    unsigned missingHard;         /* the hard items missing */
    char line[GL_ES_LINE_MAX];    /* "OpenGL ES 3.2 requirements: ..." */
    char refusal[GL_ES_LINE_MAX]; /* "" when ok */
    char note[GL_ES_NOTE_MAX];    /* the failed-start box's words, "" when ok */
} GlEsNeeds;

/* Judges every item (facts->hasExt may be NULL: no extensions). */
void gl_es_needs_judge(const GlEsFacts *facts, GlEsNeeds *out);

/* The item's short name in the lines ("clip control"), NULL out of range. */
const char *gl_es_item_name(GlEsItem item);
/* What a hard item is for ("the clip origin and depth range"), NULL for
 * another. */
const char *gl_es_item_use(GlEsItem item);
/* Why a hard item has no replacement of the backend's own (clip control:
 * the depth steps it would cost), in the refusal line after its use; NULL
 * for an item that says nothing. */
const char *gl_es_item_why(GlEsItem item);
/* True for an item whose absence refuses the start. */
bool gl_es_item_hard(GlEsItem item);

#endif /* PORT_RHI_GL_GL_ES_NEEDS_H */
