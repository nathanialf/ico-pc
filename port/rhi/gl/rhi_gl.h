/* rhi_gl.h: test-only extras of the OpenGL backend, and the dispatcher's
 * calls for its leftovers and its profile; port/render never includes it. */
#ifndef PORT_RHI_GL_RHI_GL_H
#define PORT_RHI_GL_RHI_GL_H

#include <stdbool.h>
#include <stdint.h>

/* The next rhi_init reports RhiLimits.dualSourceBlend false whatever the
 * driver offers (the renderer's two-pass blend; ICO_GL_FAKE_NO_DUAL=1 does
 * the same).  Kept across rhi_shutdown. */
void rhi_gl_fake_no_dual(bool on);
/* Errors the driver's debug output (KHR_debug) reported since the last
 * rhi_init with RhiDeviceDesc.debugLayers (still readable after
 * rhi_shutdown): GL_DEBUG_TYPE_ERROR and _UNDEFINED_BEHAVIOR messages. */
uint32_t rhi_gl_debug_error_count(void);
/* The debug output was on for the last rhi_init (a context with
 * KHR_debug, debugLayers asked for). */
bool rhi_gl_debug_active(void);

/* The compile threads given up on (gl_compile.c) whose compiles have
 * since returned: joined, their contexts and own windows destroyed, the
 * library loads they held released, a line each naming when (NULL: the
 * window's pump); on the window's thread only, else nothing.  The
 * dispatcher's rhi_release_leftovers (rhi.h) calls it for every backend;
 * the OpenGL backend at its own start and end. */
void rhi_gl_release_leftovers(const char *when);

/* rhi.h's rhi_read_later, _take and _drop (gl_compile.c, gl_read_later.h) */
bool rhi_gl_read_later(uint32_t texture, uint32_t w, uint32_t h);
bool rhi_gl_read_later_ok(void);
int rhi_gl_read_later_take(uint8_t **rgba, double *ms);
void rhi_gl_read_later_drop(void);
/* The compile threads given up on that are still inside the driver (after
 * a release pass, on the window's thread): their count, and in
 * *holdsWindow (may be NULL) whether one has its context current on window
 * (the game's, where no hidden window of its own could be made).  The
 * window's close leaves SDL's video to the process's end while any is
 * (rhi.h rhi_left_in_driver). */
uint32_t rhi_gl_left_in_driver(const void *window, bool *holdsWindow);

/* The library's profile for the next rhi_init (es: OpenGL ES; else desktop
 * OpenGL), set by the dispatcher (rhi_backend.c) when it selects one of the
 * library's two tables (rhi_backend_gl "opengl", rhi_backend_gles
 * "opengles").  The library's rhi_backend answers RHI_BACKEND_OPENGL_ES
 * while it is ES.  Kept across rhi_shutdown. */
void rhi_gl_set_profile(bool es);

/* The tests' check of the OpenGL ES depth read (gl_es_read.c): the depth
 * reads this device made by a draw (no GL_NV_read_depth, or
 * ICO_GL_FAKE_NO_EXT=GL_NV_read_depth), and whether it reads depth with
 * glReadPixels instead; both 0 / false on desktop OpenGL and before
 * rhi_init. */
uint32_t rhi_gl_es_depth_draws(void);
bool rhi_gl_es_reads_depth(void);

/* The program cache's counts of the last device (gl_binprog.c; still
 * readable after rhi_shutdown, cleared at the next rhi_init): the entries
 * its file gave, the programs loaded from them, those compiled, the
 * binaries the driver refused (each compiled instead), the compiled ones
 * not kept (no binary, past the size limit), the file's writes and their
 * bytes, the entries dropped at a write because neither this build nor the
 * one before used them.  All 0 without a cache path or a binary format. */
typedef struct RhiGlBinCounts {
    uint32_t loaded, hits, misses, refused, notKept, writes;
    uint64_t written;
    uint32_t pruned; /* dropped at a write: used by neither this build nor the one before */
} RhiGlBinCounts;

void rhi_gl_bincache_counts(RhiGlBinCounts *out);
/* the link word the backend's programs are keyed with (gl_bincache.h): the
 * hash of the program parameters it sets before a link */
uint32_t rhi_gl_bincache_link_word(void);

/* The tests' check of the OpenGL ES replacements (gl_es_fall.c): the ones
 * this device uses (RHI_GL_ES_FALL_NOPERSPECTIVE and _VERTEX_BLOCKS of
 * gl_glsl.h, RHI_GL_ES_FALL_BUFFERS for the buffers' CPU copies), the shader
 * texts each text rewrite changed, and the bytes the buffers' copies and
 * the vertex textures were sent (still readable after rhi_shutdown,
 * cleared at the next rhi_init; all 0 on desktop OpenGL). */
#define RHI_GL_ES_FALL_BUFFERS (1u << 8)

typedef struct RhiGlEsFallCounts {
    unsigned used;
    uint32_t noperspective, vertexBlocks;
    uint64_t bufferBytes, textureBytes;
    uint64_t createdBytes; /* sent as the buffers were made: 0, a buffer starts without contents */
    uint32_t
        btexWindows; /* buffer textures' ranges set past the first (the replaced vertex blocks) */
} RhiGlEsFallCounts;

void rhi_gl_es_fall_counts(RhiGlEsFallCounts *out);

#endif /* PORT_RHI_GL_RHI_GL_H */
