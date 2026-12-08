/* gl_bincache.h: the OpenGL backend's program binary cache, its file and
 * its rules (docs/port/RHI_GL_COMPILES.md, "Between runs").
 *
 * OpenGL hands a linked program back as bytes (glGetProgramBinary, core
 * in OpenGL 4.1 and OpenGL ES 3.0) that the same driver takes again
 * (glProgramBinary) without compiling.  A driver that keeps no shader
 * cache of its own (issue 233: an Intel HD Graphics 2500 under Mesa took
 * 49 to 59 s for one 300 KB vertex shader on every start) and a phone's
 * compiler, which the game cannot tune, compile every program again at
 * every start without it.  The backend keeps them in one file per
 * profile (gl_binprog.c reads and writes it, gl_compile.c makes the
 * programs).
 *
 * The file (all numbers little-endian):
 *   "ICOGLBIN", the format version (GL_BINCACHE_VERSION), the entry count,
 *   the run number of its last write, the driver text's length, the driver
 *   text: GL_VENDOR, GL_RENDERER, GL_VERSION, GL_SHADING_LANGUAGE_VERSION,
 *   the profile and the build's commit, one per line;
 *   each entry: its key (two 64-bit hashes of the program's final text,
 *   the text's length, the stage), the driver's binary format, the run
 *   that last used it, the byte count, the bytes;
 *   then the seal of everything before it (rhi_cache_seal.h).
 * A file whose seal, magic, version or sizes do not hold is dropped whole
 * with one line; one written for another driver text (another driver,
 * another build) likewise.  The file is written to <path>.tmp and moved
 * over <path>.  Past GL_BINCACHE_MAX_BYTES of binaries the entries used
 * longest ago go first (the run that last used each), with a line.
 *
 * Pure C (the file system through stdio, and the folder's listing for
 * gl_bincache_drop_others): ctest rhi_gl_bincache builds this file with
 * rhi_cache_seal.c alone. */
#ifndef GL_BINCACHE_H
#define GL_BINCACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the file's format; raised when a change must not read the files before */
#define GL_BINCACHE_VERSION 1u
/* the binaries' total a file keeps: past it the entries used longest ago
 * are dropped at the write (each logged in the save's line) */
#define GL_BINCACHE_MAX_BYTES (64ull * 1024ull * 1024ull)
/* one program's binary past this is not kept (nor read from a file) */
#define GL_BINCACHE_ENTRY_MAX (16u * 1024u * 1024u)
/* the entries a file may hold */
#define GL_BINCACHE_MAX_ENTRIES 16384u
/* the driver text's length the file may hold */
#define GL_BINCACHE_DRIVER_MAX 2048u
/* a file larger than this is not read (the cap, the headers and slack) */
#define GL_BINCACHE_FILE_MAX (GL_BINCACHE_MAX_BYTES + 4ull * 1024ull * 1024ull)

/* a program's key: its final text's two hashes and length, its stage */
typedef struct GlBinKey {
    uint64_t h1, h2;
    uint32_t len;
    uint32_t stage;
} GlBinKey;

typedef struct GlBinEntry {
    GlBinKey key;
    uint32_t format;  /* the driver's binary format (GL_PROGRAM_BINARY_FORMATS) */
    uint32_t lastRun; /* the run that last used or made it */
    uint32_t size;
    uint8_t *bytes;
} GlBinEntry;

typedef struct GlBinCache {
    GlBinEntry *e;
    uint32_t n, cap;
    uint64_t bytes; /* the binaries' total */
    uint32_t run;   /* this run's number (the file's last write's + 1) */
    bool dirty;     /* something to write: an entry made, dropped or evicted */
    char driver[GL_BINCACHE_DRIVER_MAX + 1];
} GlBinCache;

typedef enum GlBinLoad {
    GL_BINCACHE_LOADED = 0,  /* the file's entries taken (maybe none) */
    GL_BINCACHE_EMPTY = 1,   /* no file, or an empty one */
    GL_BINCACHE_CORRUPT = 2, /* dropped: not a whole file of this format */
    GL_BINCACHE_DRIVER = 3,  /* dropped: written for another driver text */
} GlBinLoad;

/* an empty cache for the driver text (cut at GL_BINCACHE_DRIVER_MAX) */
void gl_bincache_init(GlBinCache *c, const char *driver);
void gl_bincache_free(GlBinCache *c);
/* the key of a program of the stage made from len bytes of text */
GlBinKey gl_bincache_key(uint32_t stage, const char *text, size_t len);
/* the file's n bytes into c (init'd, empty): the result, and in why (may
 * be NULL) the reason in the log's words for CORRUPT and DRIVER (DRIVER:
 * the first line of the driver text that differs, as it was and as it
 * is); c is left empty but for the run number unless LOADED */
GlBinLoad gl_bincache_load(GlBinCache *c, const uint8_t *data, size_t n, char *why, size_t whySize);
/* the entry of key k, marked used by this run, or NULL */
const GlBinEntry *gl_bincache_find(GlBinCache *c, const GlBinKey *k);
/* the binary of key k kept (an entry of the same key replaced); false
 * when it is empty, past GL_BINCACHE_ENTRY_MAX, or no memory */
bool gl_bincache_put(GlBinCache *c, const GlBinKey *k, uint32_t format, const void *bytes,
                     uint32_t size);
/* the entry of key k dropped (a binary the driver refused); false: none */
bool gl_bincache_remove(GlBinCache *c, const GlBinKey *k);
/* entries dropped, those used longest ago first (in a tie the earliest
 * kept), until the binaries' total is at most maxBytes: their count, and
 * their bytes in *freed (may be NULL) */
uint32_t gl_bincache_evict(GlBinCache *c, uint64_t maxBytes, uint64_t *freed);
/* the file's bytes for c (malloc'd, *n its size), NULL without memory */
uint8_t *gl_bincache_serialize(const GlBinCache *c, size_t *n);

/* the file's path for the path the window set (rhi_set_pipeline_cache_path):
 * <dir>/pipelines-<key>.vkcache gives pipelines-<key>.glcache (OpenGL) or
 * .glescache (OpenGL ES); any other path (a test's) gets .gl or .gles
 * appended.  false (out "") when it does not fit. */
bool gl_bincache_path(const char *base, bool es, char *out, size_t size);
/* a file's bytes (malloc'd, *n its size): NULL with *absent true when
 * there is none, NULL with *absent false when it could not be read or is
 * larger than max */
uint8_t *gl_bincache_read_file(const char *path, size_t max, size_t *n, bool *absent);
/* n bytes to <path>.tmp, onto the disk, then moved over path in one step;
 * false (the old file kept) on any failure */
bool gl_bincache_write_file(const char *path, const void *data, size_t n);
/* the other pipelines-*.glcache (or .glescache, path's own suffix) files
 * beside path, and their .tmp, removed: another shader set's; only for the
 * window's pipelines-<key> name (any other path: nothing).  Their count;
 * their names, one a line, into log (may be NULL). */
uint32_t gl_bincache_drop_others(const char *path, char *log, size_t logSize);

#ifdef __cplusplus
}
#endif

#endif /* GL_BINCACHE_H */
