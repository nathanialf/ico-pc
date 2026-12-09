/* gl_glsl.h: the OpenGL backend's GLSL text.
 *
 * The shader table (port/shaders, shaders_gen.h) holds each entry's GLSL
 * zlib-deflated (tools/spirv_to_glsl.py translates the SPIR-V, embed_shaders.py
 * deflates it); the backend inflates it when it creates a shader.  No GL
 * header: the unit runs in rhi_gl_glsl_test on every host.
 *
 * docs/port/SHADERS.md, "GLSL for the OpenGL backend"; docs/port/BACKENDS.md,
 * "OpenGL 4.2". */
#ifndef PORT_RHI_GL_GL_GLSL_H
#define PORT_RHI_GL_GL_GLSL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The text of a deflated GLSL stream (RhiShaderDesc.glsl, glslSize and
 * textSize), as a malloc'd NUL-terminated string the caller frees; NULL for
 * no stream, a stream that is not valid zlib, or one that inflates to other
 * than `textLen` bytes (a stale table), or no memory. */
char *rhi_gl_inflate_glsl(const void *deflated, size_t len, size_t textLen);

/* The GLSL 4.30 constructs a module's text uses that GLSL 4.20 has only
 * from an extension, as bits (rhi_gl_glsl_420_needs):
 *   SSBO               a storage block (`buffer`, `std430`):
 *                      GL_ARB_shader_storage_buffer_object
 *   ARRAYS_OF_ARRAYS   an array declared with two sizes ("uint a[6][6]",
 *                      "uint[6][6](...)", a block's "} b[2][2]"; one
 *                      declarator a statement, as SPIRV-Cross writes them):
 *                      GL_ARB_arrays_of_arrays
 *   IMAGE_SIZE         imageSize(): GL_ARB_shader_image_size
 *   QUERY_LEVELS       textureQueryLevels(): GL_ARB_texture_query_levels
 *   SAMPLES            textureSamples(), imageSamples():
 *                      GL_ARB_shader_texture_image_samples (the one reason
 *                      tools/spirv_to_glsl.py writes #version 450)
 * Comments and preprocessor lines are not read.  Every other construct of
 * the translated modules (layout(binding) on blocks and samplers, std140,
 * images, early_fragment_tests, precise, gl_SampleID, textureGather,
 * sampler2DMS, the dual-source output's index) is GLSL 4.20 or older. */
enum {
    RHI_GL_GLSL_SSBO = 1u << 0,
    RHI_GL_GLSL_ARRAYS_OF_ARRAYS = 1u << 1,
    RHI_GL_GLSL_IMAGE_SIZE = 1u << 2,
    RHI_GL_GLSL_QUERY_LEVELS = 1u << 3,
    RHI_GL_GLSL_SAMPLES = 1u << 4,
    RHI_GL_GLSL_EXT_COUNT = 5
};

unsigned rhi_gl_glsl_420_needs(const char *text);
/* The extension's name of one bit ("GL_ARB_arrays_of_arrays"), NULL for
 * anything else. */
const char *rhi_gl_glsl_ext_name(unsigned bit);

/* The text for a context of OpenGL major.minor.  Only on a 4.2 context, and
 * only a text whose first line is "#version 430" (every module of the
 * table) or "#version 450" (what tools/spirv_to_glsl.py writes for a
 * module that asks a texture for its sample count, none in the table; the
 * RHI tests' depth resolve): that line becomes "#version 420" followed by
 * one "#extension <name> : require" line for each construct
 * rhi_gl_glsl_420_needs finds, in the bit order above; the rest of the
 * text is kept byte for byte.  Takes `text` (malloc'd) and returns it
 * untouched on OpenGL 4.3 or later (the same pointer, the same bytes) and
 * for any other first line, or a new malloc'd text (the old one freed),
 * NULL on no memory (the old one freed).  *needs (optional): the bits
 * written, 0 when nothing was rewritten; *rewritten (optional): whether the
 * version line was rewritten. */
char *rhi_gl_glsl_for_version(char *text, int major, int minor, unsigned *needs, bool *rewritten);

/* ---- the OpenGL ES column (IcoShaderBlob.glsl_es, glsl_es_len,
 * glsl_es_text_len; tools/spirv_to_glsl.py --es writes ESSL 3.20) */

/* rhi_gl_inflate_glsl for the ES column: also NULL for a text that does not
 * start "#version 320 es\n" (the desktop column's text passed by mistake, a
 * stale table). */
char *rhi_gl_inflate_glsl_es(const void *deflated, size_t len, size_t textLen);

/* The ESSL 3.20 constructs the table's ES texts use that ESSL 3.10 has only
 * from an extension, as bits (rhi_gl_glsl_es_310_needs):
 *   GPU_SHADER5        `precise`: GL_EXT_gpu_shader5
 *   SAMPLE_VARIABLES   gl_SampleID, gl_SamplePosition, gl_SampleMaskIn,
 *                      gl_SampleMask: GL_OES_sample_variables
 * Comments and preprocessor lines are not read.  Every other construct of
 * the ES texts (storage blocks, sampler2DMS, textureGather with a constant
 * offset, arrays of arrays, early_fragment_tests, layout(binding)) is ESSL
 * 3.10; the extensions SPIRV-Cross writes itself
 * (GL_NV_shader_noperspective_interpolation, GL_EXT_blend_func_extended
 * from the translation step, the guarded control-flow attributes) are the
 * same on 3.1 and 3.2.  shaders_glsl_es_table fails on a module that uses a
 * 3.20 construct outside this list. */
enum {
    RHI_GL_GLSL_ES_GPU_SHADER5 = 1u << 0,
    RHI_GL_GLSL_ES_SAMPLE_VARIABLES = 1u << 1,
    RHI_GL_GLSL_ES_EXT_COUNT = 2
};

unsigned rhi_gl_glsl_es_310_needs(const char *text);
/* The extension's name of one bit ("GL_EXT_gpu_shader5"), NULL for anything
 * else. */
const char *rhi_gl_glsl_es_ext_name(unsigned bit);

/* The ES text for a context of OpenGL ES major.minor.  Only on an ES 3.1
 * context, and only a text whose first line is "#version 320 es": that line
 * becomes "#version 310 es" followed by one "#extension <name> : require"
 * line for each construct rhi_gl_glsl_es_310_needs finds, in the bit order
 * above; the rest of the text is kept byte for byte.  Takes `text`
 * (malloc'd) and returns it untouched on ES 3.2 or later (the same pointer,
 * the same bytes) and for any other first line, or a new malloc'd text (the
 * old one freed), NULL on no memory (the old one freed).  *needs
 * (optional): the bits written, 0 when nothing was rewritten; *rewritten
 * (optional): whether the version line was rewritten. */
char *rhi_gl_glsl_es_for_version(char *text, int major, int minor, unsigned *needs,
                                 bool *rewritten);
/* rhi_gl_glsl_es_for_version with the gpu_shader5 extension the device
 * offers (gpuShader5: "GL_OES_gpu_shader5" on a 3.1 driver that lists only
 * the OES one; NULL or "" for GL_EXT_gpu_shader5) written in its #extension
 * line; the backend passes the one its requirement check took
 * (gl_es_needs.h). */
char *rhi_gl_glsl_es_for_device(char *text, int major, int minor, const char *gpuShader5,
                                unsigned *needs, bool *rewritten);

/* ---- the OpenGL ES column's replacements for a device that lacks a
 * feature (docs/port/BACKENDS.md, "OpenGL ES", "Replacements"; each chosen
 * from the device at the start, gl_es_needs.h CLS_REPLACE):
 *   NOPERSPECTIVE  no GL_NV_shader_noperspective_interpolation: its
 *                  #extension line dropped; a vertex text's noperspective
 *                  outputs declared without the qualifier (perspective
 *                  interpolation) and multiplied by gl_Position.w after
 *                  its main; a fragment text's noperspective inputs read
 *                  as <name>_ico_np and multiplied by gl_FragCoord.w before
 *                  its main into a global <name>.  Perspective
 *                  interpolation of v*w gives (sum b_i v_i) / (sum b_i /
 *                  w_i) with b_i the screen-space weights, and
 *                  gl_FragCoord.w is sum b_i / w_i (1/w interpolated in
 *                  screen space), so the product is sum b_i v_i: the
 *                  screen-linear value noperspective gives.  Each product
 *                  through a `precise` temporary.
 *   VERTEX_BLOCKS  a vertex text declaring more storage blocks than the
 *                  device's vertex limit (f->vertexBlocks): each block
 *                  (only `readonly buffer X { uvec4 _m0[]; } name;`, the
 *                  table's one form) becomes an RGBA32UI texture at unit
 *                  f->unitBase + its binding and a uint at uniform location
 *                  f->locationBase + its binding (the bound range's first
 *                  element), and each `name._m0[i]` a texelFetch of element
 *                  base + i at (j & (2^texShift - 1), j >> texShift) through
 *                  ico_vsb_fetch<binding>(uint(i)).
 *   DEPTH_REMAP    no GL_EXT_clip_control (depth -1..1): a vertex text's
 *                  gl_Position.z becomes 2 z - w after its main (through a
 *                  `precise` temporary), so the window depth (z'/w + 1) / 2
 *                  is z / w, the 0..1 range's, before rounding.  Not
 *                  used by the backend: measured on llvmpipe it moved
 *                  colours and failed rd_fog's 1-LSB check, so clip
 *                  control stays a hard requirement (BACKENDS.md).
 * A vertex text with a rewrite after its main gets the backend's wrapper
 * (its main renamed ico_gl_vertex_main by a #define after the version
 * line), the y negation included (out->wrapped: the caller adds none). */
enum {
    RHI_GL_ES_FALL_NOPERSPECTIVE = 1u << 0,
    RHI_GL_ES_FALL_VERTEX_BLOCKS = 1u << 1,
    RHI_GL_ES_FALL_DEPTH_REMAP = 1u << 2,
    /* a vertex text's read-only block of type name f->only read through
     * its texture (the form f->bufferTex names) though the device's vertex
     * storage blocks suffice: the VU record's reads in the main draws
     * (ICO_RHI_GL_RECORD_TEX, a release candidate's A/B) */
    RHI_GL_ES_FALL_ONLY_BLOCK = 1u << 3
};

typedef struct RhiGlEsFall {
    unsigned what;         /* RHI_GL_ES_FALL_* the device needs */
    int vertexBlocks;      /* the device's vertex storage blocks */
    unsigned texShift;     /* the fetch textures' width: 1 << texShift texels */
    unsigned unitBase;     /* the texture unit of binding 0's texture */
    unsigned locationBase; /* the uniform location of binding 0's base */
    /* the fetches through a buffer texture (usamplerBuffer over the bound
     * buffer itself, texelFetch(tex, base + i): no copy) in place of the
     * RGBA32UI 2D texture */
    bool bufferTex;
    /* ONLY_BLOCK: the one read-only block of this type name rewritten (the
     * others kept as storage blocks) where the device's vertex blocks
     * suffice; NULL none */
    const char *only;
} RhiGlEsFall;

typedef struct RhiGlEsFallDone {
    unsigned done;     /* RHI_GL_ES_FALL_* rewritten in this text */
    uint32_t points;   /* VERTEX_BLOCKS: the bindings fetched through textures */
    unsigned varyings; /* NOPERSPECTIVE: the declarations rewritten */
    unsigned fetches;  /* VERTEX_BLOCKS: the element reads rewritten */
    bool wrapped;      /* a vertex text's main wrapped, the y negation in it */
    const char *error; /* NULL, or why the text was not rewritten (static) */
} RhiGlEsFallDone;

/* The text with the replacements f asks for that it needs (a vertex text
 * when `vertex`, else a fragment text).  Takes `text` (malloc'd) and
 * returns it untouched (the same pointer) when none applies, else a new
 * malloc'd text (the old one freed); NULL on no memory or on a text in a
 * form the rewrite does not know (out->error says which; the old one
 * freed).  Run on the table's ESSL 3.20 text before
 * rhi_gl_glsl_es_for_device (whose scan then sees the `precise` added). */
char *rhi_gl_glsl_es_fall(char *text, bool vertex, const RhiGlEsFall *f, RhiGlEsFallDone *out);

#endif
