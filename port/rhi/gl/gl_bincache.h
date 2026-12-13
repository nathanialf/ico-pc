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
 * What a program's binary is made from, and so what finds it again:
 *   - the driver: GL_VENDOR, GL_RENDERER, GL_VERSION,
 *     GL_SHADING_LANGUAGE_VERSION and the profile (the driver text, one a
 *     line; the whole file is for one driver text);
 *   - the driver's binary format (an entry of a format the driver no
 *     longer lists is dropped at the load, gl_bincache_keep_formats);
 *   - the program's inputs: its stage, its final text (two 64-bit hashes
 *     and the length: everything the backend rewrites is in the text, and
 *     the backend sets no binding through the API, each is a layout
 *     qualifier of the text) and the link word, a hash of the program
 *     parameters set before the link (gl_bincache_link; gl_binprog.c's
 *     one table of them).
 * The build is NOT in it: a program whose inputs a new build left alone is
 * loaded, one whose inputs changed has another key and is compiled.  The
 * build's text is kept in the file only to count builds (the build number,
 * raised by one at the load of a file another build wrote): each entry
 * holds the build number that last used it, and an entry that neither this
 * build nor the GL_BINCACHE_BUILDS_KEPT before it used is dropped at the
 * next write (gl_bincache_prune), so the file does not keep the programs of
 * shaders long changed.
 *
 * The file (all numbers little-endian), format 2:
 *   "ICOGLBIN", the format version (GL_BINCACHE_VERSION), the entry count,
 *   the run number of its last write, the build number, the driver text's
 *   length, the build text's length, the driver text, the build text (the
 *   commit of the build that wrote it);
 *   each entry: its key (the text's two hashes and length, the stage, the
 *   link word), the driver's binary format, the run and the build number
 *   that last used it, the byte count, the bytes;
 *   then the seal of everything before it (rhi_cache_seal.h).
 * Format 1 (GL_BINCACHE_VERSION_BUILD_KEYED, the files written while the
 * build was a sixth line of the driver text) is read once: its entries
 * were keyed by the same hashes of the same final text and made with the
 * program parameters of gl_bincache_link_first, so each is taken with that
 * link word where the five driver lines are this driver's, and the next
 * write is format 2.
 * A file whose seal, magic, version or sizes do not hold is dropped whole
 * with one line; one written for another driver text likewise.  The file
 * is written to <path>.tmp and moved over <path>.  Past
 * GL_BINCACHE_MAX_BYTES of binaries the entries used longest ago go first
 * (the run that last used each), with a line.
 *
 * Pure C (the file system through stdio, and the folder's listing for
 * gl_bincache_old_names): ctest rhi_gl_bincache builds this file with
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
#define GL_BINCACHE_VERSION 2u
/* the format before, keyed by the build as well: read once (above) */
#define GL_BINCACHE_VERSION_BUILD_KEYED 1u
/* the builds before this one whose programs are kept without being used:
 * 1 keeps what the last build used and this one has not reached yet (a
 * room's programs are made in play, long after the start's write) */
#define GL_BINCACHE_BUILDS_KEPT 1u
/* the build text's length the file may hold */
#define GL_BINCACHE_BUILD_MAX 127u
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

/* a program's key: its final text's two hashes and length, its stage, the
 * link word (gl_bincache_link) */
typedef struct GlBinKey {
    uint64_t h1, h2;
    uint32_t len;
    uint32_t stage;
    uint32_t link;
} GlBinKey;

typedef struct GlBinEntry {
    GlBinKey key;
    uint32_t format;  /* the driver's binary format (GL_PROGRAM_BINARY_FORMATS) */
    uint32_t lastRun; /* the run that last used or made it */
    uint32_t size;
    uint8_t *bytes;
    uint32_t build; /* the build number that last used or made it */
} GlBinEntry;

typedef struct GlBinCache {
    GlBinEntry *e;
    uint32_t n, cap;
    uint64_t bytes; /* the binaries' total */
    uint32_t run;   /* this run's number (the file's last write's + 1) */
    bool dirty;     /* something to write: an entry made, dropped or evicted */
    char driver[GL_BINCACHE_DRIVER_MAX + 1];
    uint32_t build;                            /* this build's number */
    char buildText[GL_BINCACHE_BUILD_MAX + 1]; /* this build's commit */
    char fileBuild[GL_BINCACHE_BUILD_MAX + 1]; /* the build that wrote the file loaded */
    uint32_t fileVersion;                      /* the loaded file's format, 0 none */
} GlBinCache;

typedef enum GlBinLoad {
    GL_BINCACHE_LOADED = 0,  /* the file's entries taken (maybe none) */
    GL_BINCACHE_EMPTY = 1,   /* no file, or an empty one */
    GL_BINCACHE_CORRUPT = 2, /* dropped: not a whole file of this format */
    GL_BINCACHE_DRIVER = 3,  /* dropped: written for another driver text */
} GlBinLoad;

/* an empty cache for the driver text (five lines, cut at
 * GL_BINCACHE_DRIVER_MAX) and the build's text (cut at
 * GL_BINCACHE_BUILD_MAX; it finds nothing, it counts the builds) */
void gl_bincache_init(GlBinCache *c, const char *driver, const char *build);
void gl_bincache_free(GlBinCache *c);
/* the link word of the program parameters set before the link: n pairs of
 * (name, value) in the order set, hashed */
uint32_t gl_bincache_link(const uint32_t *pairs, uint32_t n);
/* the link word of every format 1 entry: GL_PROGRAM_SEPARABLE true, then
 * GL_PROGRAM_BINARY_RETRIEVABLE_HINT true (what gl_binprog.c set while that
 * format was written) */
uint32_t gl_bincache_link_first(void);
/* the key of a program of the stage made from len bytes of text with the
 * link word */
GlBinKey gl_bincache_key(uint32_t stage, uint32_t link, const char *text, size_t len);
/* the file's n bytes into c (init'd, empty): the result, and in why (may
 * be NULL) the reason in the log's words for CORRUPT and DRIVER (DRIVER:
 * the first line of the driver text that differs, as it was and as it
 * is); c is left empty but for the run number unless LOADED.  LOADED:
 * fileVersion and fileBuild say what was read; the build number is the
 * file's, one more where another build wrote it; a format 1 file leaves c
 * dirty (the next write is this format's). */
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
/* entries that neither this build nor the GL_BINCACHE_BUILDS_KEPT before
 * it used, dropped: their count, and their bytes in *freed (may be NULL) */
uint32_t gl_bincache_prune(GlBinCache *c, uint64_t *freed);
/* entries whose binary format is none of the n the driver lists, dropped:
 * their count */
uint32_t gl_bincache_keep_formats(GlBinCache *c, const uint32_t *formats, uint32_t n);
/* from's entries (a file loaded for the same driver text) copied into c
 * where c holds none of their key, as used by the build before this one:
 * their count; *held (may be NULL) those c held already */
uint32_t gl_bincache_merge(GlBinCache *c, const GlBinCache *from, uint32_t *held);
/* the file's bytes for c (malloc'd, *n its size), NULL without memory */
uint8_t *gl_bincache_serialize(const GlBinCache *c, size_t *n);

/* the file's path for the path the window set (rhi_set_pipeline_cache_path):
 * <dir>/pipelines-<key>.vkcache gives <dir>/programs.glcache (OpenGL) or
 * programs.glescache (OpenGL ES): one file whatever the shader set, since
 * each entry is found by its own inputs; any other path (a test's) gets
 * .gl or .gles appended.  false (out "") when it does not fit. */
bool gl_bincache_path(const char *base, bool es, char *out, size_t size);
/* a file's bytes (malloc'd, *n its size): NULL with *absent true when
 * there is none, NULL with *absent false when it could not be read or is
 * larger than max */
uint8_t *gl_bincache_read_file(const char *path, size_t max, size_t *n, bool *absent);
/* n bytes to <path>.tmp, onto the disk, then moved over path in one step;
 * false (the old file kept) on any failure */
bool gl_bincache_write_file(const char *path, const void *data, size_t n);
/* the files of the name before, pipelines-<key>.glcache (or .glescache,
 * path's own suffix: one per shader set, format 1) and their .tmp, beside
 * path; only for the window's programs.glcache / programs.glescache (any
 * other path: none).  Their count; their paths, one a line, into names
 * (may be NULL; those that do not fit are not counted). */
uint32_t gl_bincache_old_names(const char *path, char *names, size_t namesSize);

#ifdef __cplusplus
}
#endif

#endif /* GL_BINCACHE_H */
