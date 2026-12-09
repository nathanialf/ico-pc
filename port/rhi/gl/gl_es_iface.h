/* gl_es_iface.h: the varyings between a vertex and a fragment program on
 * OpenGL ES, and the declarations that make the two match.
 *
 * The backend draws with program pipeline objects (one separable program a
 * stage, gl_pipeline.c).  Desktop OpenGL lets a vertex program write
 * outputs the fragment program does not read; OpenGL ES does not (the
 * OpenGL ES 3.1 and 3.2 specifications, 7.4.1 "Shader Interface
 * Matching": between program objects every input needs its output and
 * every user-defined output its input, with the same precision, else the
 * pipeline fails validation and a draw gives GL_INVALID_OPERATION; Mesa's
 * llvmpipe ES context fails a vertex program with two outputs paired with
 * a fragment program reading one, and validates the same pair once both
 * are read).  The game's
 * pairs mostly differ (a vertex shader writes every varying of its family,
 * each fragment shader reads its own), so on ES the pipeline pairs the two
 * texts: each output the fragment text lacks is declared there as an input
 * of the same location, qualifiers and type, unread (and each input the
 * vertex text lacks is declared there as an output, unwritten: a value as
 * undefined as desktop OpenGL's), and the pair compiled again.
 *
 * Pure text (no GL call): the CPU test rhi_gl_es_needs checks it.  The
 * texts are the translator's (tools/spirv_to_glsl.py --es): one
 * declaration a line, "layout(location = N) [qualifiers] in|out [precision]
 * type name[;|[k];]". */
#ifndef PORT_RHI_GL_GL_ES_IFACE_H
#define PORT_RHI_GL_GL_ES_IFACE_H

#include <stdbool.h>

/* the most varyings one text declares (GL_MAX_VARYING_VECTORS is 15 at
 * least on ES 3.x, the translator's texts use fewer) */
#define GL_ES_IFACE_MAX 32

typedef struct GlEsVarying {
    int location;
    int count;       /* the locations it takes: an array's length, else 1 */
    char interp[16]; /* "flat", "noperspective", "smooth" or "" */
    char aux[16];    /* "centroid", "sample" or "" */
    char type[24];   /* "vec4", "uvec2" */
    char line[192];  /* the declaration as written, without the newline */
} GlEsVarying;

/* The text's user-defined varyings in one direction (outputs of a vertex
 * text, inputs of a fragment text): their number, at most max. */
int gl_es_iface_list(const char *text, bool outputs, GlEsVarying *out, int max);

/* How a and b at the same location agree: 0 the same type and
 * qualifiers, 1 another type or count, 2 another interpolation or
 * auxiliary qualifier.  (Precision is not compared: the translator
 * writes highp or nothing, highp by default in either stage.) */
int gl_es_iface_differs(const GlEsVarying *a, const GlEsVarying *b);

/* A copy of text (malloc'd, NULL without memory) with each of the n
 * varyings declared in the other direction (an output of the vertex text
 * as an input when asOutputs is false, and back) under the name
 * ico_es_pad_<location>, after the text's #version, #extension and
 * precision lines; GL_NV_shader_noperspective_interpolation's #extension
 * line added when a declaration needs it and the text has none. */
char *gl_es_iface_pad(const char *text, const GlEsVarying *add, int n, bool asOutputs);

/* The fragment text of a pipeline without a fragment shader (OpenGL ES
 * draws nothing without one): no output, padded as any other. */
extern const char gl_es_iface_empty_fragment[];

/* The number of a GLSL text's first line "#version N[ es]" (320, 310), 0
 * when it has none.  OpenGL ES's one version rule (the Adreno 640's driver
 * refuses a program pipeline whose stages' #version lines differ, "shader
 * version mismatch", while Mesa draws it): every stage of a pipeline
 * carries the vertex text's version; gl_pipeline.c gl_es_pair_programs
 * makes the fragment text of a pipeline without a fragment shader with it
 * and refuses a pair whose texts differ. */
int gl_es_text_version(const char *text);

/* gl_es_iface_empty_fragment with the #version line of vsText (malloc'd;
 * NULL: no memory, or vsText has no #version line) */
char *gl_es_iface_empty_fragment_for(const char *vsText);

#endif /* PORT_RHI_GL_GL_ES_IFACE_H */
