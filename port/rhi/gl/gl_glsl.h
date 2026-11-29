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

#endif
