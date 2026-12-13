/* gl_binprog.c: the OpenGL backend's program cache at work (gl_internal.h
 * gl_prog_*, gl_binprog_*; the file and its rules are gl_bincache.h's;
 * docs/port/RHI_GL_COMPILES.md, "Between runs").
 *
 * The cache is on for a device when the window set a path
 * (rhi_set_pipeline_cache_path: <pref>/pipelines-<key>.vkcache gives
 * pipelines-<key>.glcache, or .glescache on OpenGL ES, beside it) and the
 * driver offers a program binary format (GL_NUM_PROGRAM_BINARY_FORMATS;
 * Mesa offers none where its own disk cache is off).  A program is keyed
 * by its stage, its final text (after every rewrite: the version line,
 * the y flip, the varyings padded for OpenGL ES's pairs, gl_resource.c and
 * gl_pipeline.c) and the link word of the program parameters set before
 * the link (k_linkParams, the one table both the load and the compile set
 * them from), so on OpenGL ES the unit kept is each program the pipelines
 * actually link; the file by the driver's four strings and the profile
 * (any change: the whole file dropped).  The build is not in the key: a
 * new build loads every program whose inputs it left alone and compiles
 * the others (gl_bincache.h says what the build's text still counts).
 *
 * Programs are made on the compile threads (gl_compile.c) and on the
 * calling thread; the cache and the counts are under s_binLock, which is
 * never held across a driver call.  A thread left inside the driver puts
 * nothing into a later device's cache (the generation, s_gen). */
#include "gl_bincache.h"
#include "gl_internal.h"
#include "ico_build_commit.h" /* ICO_BUILD_COMMIT, generated (port/rhi/CMakeLists.txt) */
#include "rhi_gl.h"
#include <stdlib.h>
#include <string.h>

/* the refusals named one by one in the log; the rest counted */
#define GL_BINPROG_REFUSALS_NAMED 8u
/* the compiled programs named in a save's line; the rest counted */
#define GL_BINPROG_MISSES_NAMED 8u

static SDL_Mutex *s_binLock;
static GlBinCache s_cache;
static bool s_open;    /* this device's cache is on */
static uint32_t s_gen; /* raised at each open */
static char s_base[1024];
static char s_path[1100];
static uint32_t s_loadedEntries;
/* this device's counts (under s_binLock); s_counts survives rhi_shutdown */
static RhiGlBinCounts s_counts;
static uint64_t s_missNs;
/* the counts at the last save line (a save that changes nothing says nothing) */
static RhiGlBinCounts s_said;

/* the file's end */
static uint32_t linkWord(void);
static void setLinkParams(const GlProgFns *f, GLuint p, bool loading);
static void noteMiss(const char *name);
static void missWords(char *out, size_t size);
static uint32_t s_link;

static bool sameCounts(const RhiGlBinCounts *a, const RhiGlBinCounts *b)
{
    return a->hits == b->hits && a->misses == b->misses && a->refused == b->refused &&
           a->notKept == b->notKept && a->pruned == b->pruned;
}

void gl_prog_fns(GlProgFns *f)
{
    f->CreateShaderProgramv = glf.CreateShaderProgramv;
    f->CreateShader = glf.CreateShader;
    f->ShaderSource = glf.ShaderSource;
    f->CompileShader = glf.CompileShader;
    f->GetShaderiv = glf.GetShaderiv;
    f->GetShaderInfoLog = glf.GetShaderInfoLog;
    f->DeleteShader = glf.DeleteShader;
    f->CreateProgram = glf.CreateProgram;
    f->AttachShader = glf.AttachShader;
    f->DetachShader = glf.DetachShader;
    f->LinkProgram = glf.LinkProgram;
    f->ProgramParameteri = glf.ProgramParameteri;
    f->GetProgramiv = glf.GetProgramiv;
    f->GetProgramInfoLog = glf.GetProgramInfoLog;
    f->DeleteProgram = glf.DeleteProgram;
    f->GetProgramBinary = glf.GetProgramBinary;
    f->ProgramBinary = glf.ProgramBinary;
    f->GetError = glf.GetError;
}

static void binLock(void)
{
    if (s_binLock) {
        SDL_LockMutex(s_binLock);
    }
}

static void binUnlock(void)
{
    if (s_binLock) {
        SDL_UnlockMutex(s_binLock);
    }
}

bool gl_binprog_on(void)
{
    binLock();
    const bool on = s_open;
    binUnlock();
    return on;
}

bool gl_binprog_has(GLenum type, const char *text)
{
    if (!text) {
        return false;
    }
    binLock();
    bool has = false;
    if (s_open) {
        const GlBinKey k = gl_bincache_key((uint32_t)type, s_link, text, strlen(text));
        for (uint32_t i = 0; i < s_cache.n && !has; i++) {
            const GlBinKey *e = &s_cache.e[i].key;
            has = e->h1 == k.h1 && e->h2 == k.h2 && e->len == k.len && e->stage == k.stage &&
                  e->link == k.link;
        }
    }
    binUnlock();
    return has;
}

/* the binary of b's key from the cache (malloc'd), NULL when none */
static uint8_t *takeBinary(const GlProgBuild *b, uint32_t *format, uint32_t *size)
{
    uint8_t *copy = NULL;
    binLock();
    if (s_open && s_gen == b->gen) {
        const GlBinKey k = {b->h1, b->h2, b->len, b->stage, b->link};
        const GlBinEntry *e = gl_bincache_find(&s_cache, &k);
        if (e) {
            copy = malloc(e->size);
            if (copy) {
                memcpy(copy, e->bytes, e->size);
                *format = e->format;
                *size = e->size;
            }
        }
    }
    binUnlock();
    return copy;
}

/* the driver refused b's binary: dropped, counted, named (the first few) */
static void refused(const GlProgBuild *b, uint32_t format, uint32_t size)
{
    binLock();
    uint32_t n = 0;
    if (s_gen == b->gen) {
        const GlBinKey k = {b->h1, b->h2, b->len, b->stage, b->link};
        (void)gl_bincache_remove(&s_cache, &k);
        n = ++s_counts.refused;
    }
    binUnlock();
    if (n && n <= GL_BINPROG_REFUSALS_NAMED) {
        GL_LOG_DIRECT("program cache: the driver refused the kept program of %s (format 0x%x, %u "
                      "bytes): compiled from its text instead%s",
                      b->name, format, size,
                      n == GL_BINPROG_REFUSALS_NAMED ? "; further refusals are counted only" : "");
    }
}

void gl_prog_begin(const GlProgFns *f, GLenum type, const char *text, const char *name,
                   GlProgBuild *b)
{
    memset(b, 0, sizeof(*b));
    snprintf(b->name, sizeof(b->name), "%s", name ? name : "?");
    b->t0 = gl_now_ns();
    const GLchar *src = text;
    binLock();
    if (s_open) {
        const GlBinKey k = gl_bincache_key((uint32_t)type, s_link, text, strlen(text));
        b->link = k.link;
        b->keyed = true;
        b->h1 = k.h1;
        b->h2 = k.h2;
        b->len = k.len;
        b->stage = k.stage;
        b->gen = s_gen;
    }
    binUnlock();
    if (!b->keyed) {
        b->program = f->CreateShaderProgramv(type, 1, &src);
        return;
    }
    uint32_t format = 0, size = 0;
    uint8_t *bin = takeBinary(b, &format, &size);
    if (bin) {
        const GLuint p = f->CreateProgram();
        GLint ok = GL_FALSE;
        if (p) {
            setLinkParams(f, p, true);
            f->ProgramBinary(p, (GLenum)format, bin, (GLsizei)size);
            f->GetProgramiv(p, GL_LINK_STATUS, &ok);
        }
        free(bin);
        if (ok == GL_TRUE) {
            b->program = p;
            b->hit = true;
            binLock();
            if (s_gen == b->gen) {
                s_counts.hits++;
            }
            binUnlock();
            return;
        }
        if (p) {
            f->DeleteProgram(p);
        }
        /* an unknown format is GL_INVALID_ENUM: not left for the next check */
        for (int i = 0; i < 8 && f->GetError() != GL_NO_ERROR; i++) {}
        refused(b, format, size);
    }
    /* by hand: the retrievable hint set before the link */
    const GLuint sh = f->CreateShader(type);
    if (!sh) {
        return;
    }
    f->ShaderSource(sh, 1, &src, NULL);
    f->CompileShader(sh);
    const GLuint p = f->CreateProgram();
    if (!p) {
        f->DeleteShader(sh);
        return;
    }
    setLinkParams(f, p, false);
    f->AttachShader(p, sh);
    f->LinkProgram(p);
    b->program = p;
    b->shader = sh;
}

/* the program's binary into the cache */
static void keep(const GlProgFns *f, const GlProgBuild *b)
{
    GLint len = 0;
    f->GetProgramiv(b->program, GL_PROGRAM_BINARY_LENGTH, &len);
    uint8_t *bin = len > 0 && (uint32_t)len <= GL_BINCACHE_ENTRY_MAX ? malloc((size_t)len) : NULL;
    GLsizei got = 0;
    GLenum format = 0;
    if (bin) {
        f->GetProgramBinary(b->program, len, &got, &format, bin);
    }
    const uint64_t ns = gl_now_ns() - b->t0;
    binLock();
    if (s_gen == b->gen) {
        s_counts.misses++;
        s_missNs += ns;
        noteMiss(b->name);
        if (!(bin && got > 0 && s_open &&
              gl_bincache_put(&s_cache, &(GlBinKey){b->h1, b->h2, b->len, b->stage, b->link},
                              (uint32_t)format, bin, (uint32_t)got))) {
            s_counts.notKept++;
        }
    }
    binUnlock();
    free(bin);
}

GLuint gl_prog_end(const GlProgFns *f, GlProgBuild *b, GLint *linked, char *log, size_t logSize)
{
    *linked = GL_FALSE;
    if (logSize > 0) {
        log[0] = '\0';
    }
    if (!b->program) {
        if (b->shader) {
            f->DeleteShader(b->shader);
            b->shader = 0;
        }
        return 0;
    }
    f->GetProgramiv(b->program, GL_LINK_STATUS, linked);
    if (*linked != GL_TRUE && logSize > 0) {
        /* the shader's log, then the program's (glCreateShaderProgramv's) */
        size_t at = 0;
        GLint compiled = GL_TRUE;
        if (b->shader) {
            f->GetShaderiv(b->shader, GL_COMPILE_STATUS, &compiled);
        }
        if (compiled != GL_TRUE) {
            GLsizei n = 0;
            f->GetShaderInfoLog(b->shader, (GLsizei)logSize, &n, log);
            at = n > 0 && (size_t)n < logSize ? (size_t)n : 0u;
            log[at] = '\0';
        }
        if (at + 1u < logSize) {
            GLsizei n = 0;
            f->GetProgramInfoLog(b->program, (GLsizei)(logSize - at), &n, log + at);
            at += n > 0 && (size_t)n < logSize - at ? (size_t)n : 0u;
            log[at] = '\0';
        }
    }
    if (b->shader) {
        f->DetachShader(b->program, b->shader);
        f->DeleteShader(b->shader);
        b->shader = 0;
    }
    if (*linked == GL_TRUE && b->keyed && !b->hit) {
        keep(f, b);
    }
    return b->program;
}

/* ------------------------------------------------------- the file's life */

void gl_binprog_set_path(const char *path)
{
    s_base[0] = '\0';
    if (path && strlen(path) < sizeof(s_base)) {
        strcpy(s_base, path);
    }
}

/* the driver text the file is keyed by (gl_bincache.h) */
static void driverText(char *out, size_t size)
{
    const char *v = (const char *)glf.GetString(GL_VENDOR);
    const char *r = (const char *)glf.GetString(GL_RENDERER);
    const char *ver = (const char *)glf.GetString(GL_VERSION);
    const char *sl = (const char *)glf.GetString(GL_SHADING_LANGUAGE_VERSION);
    snprintf(out, size, "%s\n%s\n%s\n%s\n%s", v ? v : "?", r ? r : "?", ver ? ver : "?",
             sl ? sl : "?", gl_profile_es() ? "OpenGL ES" : "OpenGL");
}

/* the files of the name before read at the open (gl_bincache_old_names) */
#define GL_BINPROG_OLD_FILES 8

static void openOld(const char *driver, char (*paths)[1100], uint8_t **data, size_t *size,
                    uint32_t *count);
static void takeOld(const char *driver, char (*paths)[1100], uint8_t **data, const size_t *size,
                    uint32_t count, char *said, size_t saidSize);
static void dropOld(void);
static uint32_t *readFormats(int formats);

void gl_binprog_open(int formats)
{
    if (!s_binLock) {
        s_binLock = SDL_CreateMutex();
    }
    binLock();
    s_gen++;
    s_open = false;
    gl_bincache_free(&s_cache);
    memset(&s_counts, 0, sizeof(s_counts));
    memset(&s_said, 0, sizeof(s_said));
    s_missNs = 0;
    s_loadedEntries = 0;
    s_link = linkWord();
    missWords(NULL, 0);
    binUnlock();
    s_path[0] = '\0';
    if (!s_base[0]) {
        return; /* the tests and tools: no file, no line */
    }
    if (!gl_bincache_path(s_base, gl_profile_es(), s_path, sizeof(s_path))) {
        GL_LOG_DIRECT("program cache: off (the path %s is too long)", s_base);
        return;
    }
    if (formats <= 0) {
        GL_LOG_DIRECT("program cache: off: the driver offers no program binary format (the shader "
                      "cache line says why), so every start compiles every shader");
        s_path[0] = '\0';
        return;
    }
    if (!s_binLock) {
        GL_LOG_DIRECT("program cache: off (no mutex)");
        s_path[0] = '\0';
        return;
    }
    char driver[GL_BINCACHE_DRIVER_MAX + 1];
    driverText(driver, sizeof(driver));
    char shown[GL_BINCACHE_DRIVER_MAX + 1];
    snprintf(shown, sizeof(shown), "%s", driver);
    for (char *c = shown; *c; c++) {
        if (*c == '\n') {
            *c = '|';
        }
    }
    size_t n = 0;
    bool absent = false;
    uint8_t *file = gl_bincache_read_file(s_path, GL_BINCACHE_FILE_MAX, &n, &absent);
    static char oldPaths[GL_BINPROG_OLD_FILES][1100];
    uint8_t *oldData[GL_BINPROG_OLD_FILES];
    size_t oldSize[GL_BINPROG_OLD_FILES];
    uint32_t oldCount = 0;
    openOld(driver, oldPaths, oldData, oldSize, &oldCount);
    uint32_t *listed = readFormats(formats);
    binLock();
    gl_bincache_init(&s_cache, driver, ICO_BUILD_COMMIT);
    char why[600];
    const GlBinLoad r =
        file ? gl_bincache_load(&s_cache, file, n, why, sizeof(why)) : GL_BINCACHE_EMPTY;
    if (r == GL_BINCACHE_CORRUPT || r == GL_BINCACHE_DRIVER) {
        s_cache.dirty = true; /* the next save writes over it */
    }
    const uint32_t fileEntries = s_cache.n;
    const uint32_t fileVersion = s_cache.fileVersion;
    char fileBuild[GL_BINCACHE_BUILD_MAX + 1];
    snprintf(fileBuild, sizeof(fileBuild), "%s", s_cache.fileBuild);
    const uint64_t bytes = s_cache.bytes;
    static char oldSaid[GL_BINPROG_OLD_FILES * 1500];
    takeOld(driver, oldPaths, oldData, oldSize, oldCount, oldSaid, sizeof(oldSaid));
    /* without the list the driver's own check of each binary still holds */
    const uint32_t badFormat =
        listed ? gl_bincache_keep_formats(&s_cache, listed, (uint32_t)formats) : 0u;
    s_loadedEntries = s_cache.n;
    s_counts.loaded = s_cache.n;
    s_open = true;
    binUnlock();
    free(file);
    free(listed);
    switch (r) {
    case GL_BINCACHE_LOADED: {
        char build[2 * GL_BINCACHE_BUILD_MAX + 160];
        if (strcmp(fileBuild, ICO_BUILD_COMMIT) == 0) {
            snprintf(build, sizeof(build), "written by this build, \"%s\"", fileBuild);
        } else {
            snprintf(build, sizeof(build),
                     "written by build \"%s\", this is \"%s\": each program is found by its own "
                     "inputs, whatever the build",
                     fileBuild, ICO_BUILD_COMMIT);
        }
        GL_LOG_DIRECT("program cache: %u entries, %llu bytes from %s (driver %s; %s%s); %d "
                      "program binary format%s",
                      fileEntries, (unsigned long long)bytes, s_path, shown, build,
                      fileVersion == GL_BINCACHE_VERSION_BUILD_KEYED
                          ? "; the format before, read once: its entries taken by the same key "
                            "of their text"
                          : "",
                      formats, formats == 1 ? "" : "s");
        break;
    }
    case GL_BINCACHE_EMPTY:
        GL_LOG_DIRECT("program cache: empty (%s at %s): the programs this run compiles are kept "
                      "for the next start (driver %s); %d program binary format%s",
                      file     ? "an empty file"
                      : absent ? "no file yet"
                               : "the file could not be read or is past the size limit",
                      s_path, shown, formats, formats == 1 ? "" : "s");
        break;
    case GL_BINCACHE_CORRUPT:
        GL_LOG_DIRECT("program cache: %s dropped (%s; %zu bytes): starting empty", s_path, why, n);
        break;
    case GL_BINCACHE_DRIVER:
        GL_LOG_DIRECT("program cache: %s dropped (written for another driver: %s): starting empty",
                      s_path, why);
        break;
    }
    for (const char *p = oldSaid; *p;) {
        const size_t l = strcspn(p, "\n");
        GL_LOG_DIRECT("program cache: %.*s", (int)l, p);
        p += l + (p[l] == '\n' ? 1u : 0u);
    }
    if (badFormat) {
        GL_LOG_DIRECT("program cache: %u entries dropped (their binary format is none of the %d "
                      "the driver lists now)",
                      badFormat, formats);
    }
}

bool gl_binprog_loaded(void)
{
    return s_loadedEntries > 0;
}

uint64_t gl_binprog_size(void)
{
    binLock();
    const uint64_t b = s_open ? s_cache.bytes : 0u;
    binUnlock();
    return b;
}

bool gl_binprog_save(bool atExit)
{
    binLock();
    if (!s_open) {
        binUnlock();
        return false;
    }
    uint64_t freed = 0, prunedBytes = 0;
    const uint32_t pruned = gl_bincache_prune(&s_cache, &prunedBytes);
    s_counts.pruned += pruned;
    const uint32_t evicted = gl_bincache_evict(&s_cache, GL_BINCACHE_MAX_BYTES, &freed);
    const bool dirty = s_cache.dirty;
    size_t n = 0;
    uint8_t *data = dirty ? gl_bincache_serialize(&s_cache, &n) : NULL;
    const uint32_t entries = s_cache.n;
    if (data) {
        s_cache.dirty = false;
    }
    const RhiGlBinCounts c = s_counts;
    const uint64_t missNs = s_missNs;
    binUnlock();
    const uint64_t t0 = gl_now_ns();
    bool ok = !dirty;
    if (data) {
        ok = gl_bincache_write_file(s_path, data, n);
        free(data);
        if (!ok) {
            binLock();
            s_cache.dirty = true; /* tried again at the next save */
            binUnlock();
        }
    }
    if (ok && data) {
        binLock();
        s_counts.written += n;
        s_counts.writes++;
        binUnlock();
    }
    if (ok) {
        dropOld(); /* the files of the name before: this one holds what they gave */
    }
    const bool changed = !sameCounts(&c, &s_said);
    if (data || changed) {
        s_said = c;
        char cap[360] = "";
        size_t capAt = 0;
        if (pruned) {
            capAt = (size_t)snprintf(cap, sizeof(cap),
                                     "; %u dropped (%llu bytes) that neither this build nor the "
                                     "one before used",
                                     pruned, (unsigned long long)prunedBytes);
        }
        if (evicted) {
            snprintf(cap + capAt, sizeof(cap) - capAt,
                     "; %u used longest ago dropped (%llu bytes) past the cap of "
                     "%llu MB",
                     evicted, (unsigned long long)freed,
                     (unsigned long long)(GL_BINCACHE_MAX_BYTES >> 20));
        }
        char names[GL_BINPROG_MISSES_NAMED * 100 + 64];
        binLock();
        missWords(names, sizeof(names));
        binUnlock();
        char wrote[1300];
        if (data && ok) {
            snprintf(wrote, sizeof(wrote), "%zu bytes written to %s in %.0f ms (%u entries)", n,
                     s_path, (double)(gl_now_ns() - t0) / 1e6, entries);
        } else if (data) {
            snprintf(wrote, sizeof(wrote), "%s could not be written (the file before kept)",
                     s_path);
        } else {
            snprintf(wrote, sizeof(wrote), "nothing new to write (%u entries in %s)", entries,
                     s_path);
        }
        GL_LOG_DIRECT("program cache%s: %u loaded from the cache, %u compiled because their inputs "
                      "changed or were new (%.1f s of compile%s), %u refused by the driver, %u "
                      "not kept; %s%s",
                      atExit ? " at the device's end" : "", c.hits, c.misses, (double)missNs / 1e9,
                      names, c.refused, c.notKept, wrote, cap);
    }
    return ok && (data || !dirty);
}

void gl_binprog_close(void)
{
    if (gl_binprog_on()) {
        (void)gl_binprog_save(true);
    }
    binLock();
    s_open = false;
    s_gen++;
    gl_bincache_free(&s_cache);
    binUnlock();
    s_loadedEntries = 0;
}

void rhi_gl_bincache_counts(RhiGlBinCounts *out)
{
    binLock();
    *out = s_counts;
    binUnlock();
}

/* ------------------------------------------- the key without the build
 * What follows is at the file's end (new statics after the old ones). */

/* The program parameters set before the link: beside the stage and the
 * text, all that the driver is handed for a program (no attribute, output
 * or block binding is set through the API: each is a layout qualifier of
 * the text).  Both the load and the compile set them from this table, and
 * the key's link word is its hash, so a change here finds none of the
 * programs kept before it.  load: set for glProgramBinary as well (the
 * hint only asks the driver to keep a binary of what it compiles). */
typedef struct GlLinkParam {
    GLenum name;
    GLint value;
    bool load;
} GlLinkParam;

static const GlLinkParam k_linkParams[] = {
    {GL_PROGRAM_SEPARABLE, GL_TRUE, true},
    {GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE, false},
};

#define GL_LINK_PARAMS (sizeof(k_linkParams) / sizeof(k_linkParams[0]))

static uint32_t linkWord(void)
{
    uint32_t pairs[2 * GL_LINK_PARAMS];
    for (size_t i = 0; i < GL_LINK_PARAMS; i++) {
        pairs[2 * i] = (uint32_t)k_linkParams[i].name;
        pairs[2 * i + 1] = (uint32_t)k_linkParams[i].value;
    }
    return gl_bincache_link(pairs, (uint32_t)GL_LINK_PARAMS);
}

static void setLinkParams(const GlProgFns *f, GLuint p, bool loading)
{
    for (size_t i = 0; i < GL_LINK_PARAMS; i++) {
        if (!loading || k_linkParams[i].load) {
            f->ProgramParameteri(p, k_linkParams[i].name, k_linkParams[i].value);
        }
    }
}

uint32_t rhi_gl_bincache_link_word(void)
{
    return linkWord();
}

/* the programs compiled since the last save's line: the first few's names
 * and the count (under s_binLock) */
static char s_missNames[GL_BINPROG_MISSES_NAMED][96];
static uint32_t s_missCount;

static void noteMiss(const char *name)
{
    if (s_missCount < GL_BINPROG_MISSES_NAMED) {
        snprintf(s_missNames[s_missCount], sizeof(s_missNames[0]), "%s", name);
    }
    s_missCount++;
}

/* ": a, b and N more" for the programs compiled since the last call, ""
 * when none; the list cleared (out NULL: only cleared) */
static void missWords(char *out, size_t size)
{
    if (out && size) {
        out[0] = '\0';
        size_t at = 0;
        const uint32_t named =
            s_missCount < GL_BINPROG_MISSES_NAMED ? s_missCount : GL_BINPROG_MISSES_NAMED;
        for (uint32_t i = 0; i < named && at + 1u < size; i++) {
            const int k = snprintf(out + at, size - at, "%s%s", i ? ", " : ": ", s_missNames[i]);
            at += k > 0 && (size_t)k < size - at ? (size_t)k : size - at - 1u;
        }
        if (s_missCount > named && at + 1u < size) {
            snprintf(out + at, size - at, " and %u more", s_missCount - named);
        }
    }
    s_missCount = 0;
}

/* the files of the name before (pipelines-<key>.glcache, one per shader
 * set, keyed by the build as well) still to be removed: after the first
 * write that holds what they gave */
static char s_oldNames[GL_BINPROG_OLD_FILES * 1100 + 1100];
static bool s_oldPending;

/* their paths and bytes read (no lock held: the disk) */
static void openOld(const char *driver, char (*paths)[1100], uint8_t **data, size_t *size,
                    uint32_t *count)
{
    (void)driver;
    *count = 0;
    s_oldPending = gl_bincache_old_names(s_path, s_oldNames, sizeof(s_oldNames)) > 0;
    for (const char *p = s_oldNames; *p && *count < GL_BINPROG_OLD_FILES;) {
        const size_t l = strcspn(p, "\n");
        if (l < sizeof(paths[0]) && !(l > 4 && memcmp(p + l - 4, ".tmp", 4) == 0)) {
            memcpy(paths[*count], p, l);
            paths[*count][l] = '\0';
            bool absent = false;
            data[*count] =
                gl_bincache_read_file(paths[*count], GL_BINCACHE_FILE_MAX, &size[*count], &absent);
            (*count)++;
        }
        p += l + (p[l] == '\n' ? 1u : 0u);
    }
}

/* their entries into s_cache (under s_binLock), the bytes freed; a line
 * for each into said, one a line */
static void takeOld(const char *driver, char (*paths)[1100], uint8_t **data, const size_t *size,
                    uint32_t count, char *said, size_t saidSize)
{
    size_t at = 0;
    said[0] = '\0';
    for (uint32_t i = 0; i < count; i++) {
        GlBinCache old;
        char why[600] = "";
        gl_bincache_init(&old, driver, ICO_BUILD_COMMIT);
        const GlBinLoad r = data[i] ? gl_bincache_load(&old, data[i], size[i], why, sizeof(why))
                                    : GL_BINCACHE_EMPTY;
        int k;
        if (r == GL_BINCACHE_LOADED) {
            uint32_t held = 0;
            const uint32_t taken = gl_bincache_merge(&s_cache, &old, &held);
            k = snprintf(said + at, saidSize - at,
                         "%u entries taken over from %s (the name before, a file per shader set; "
                         "written by build \"%s\"; each found by the same key of its text), %u "
                         "already held; the file is removed after the next write\n",
                         taken, paths[i], old.fileBuild, held);
        } else {
            k = snprintf(said + at, saidSize - at,
                         "nothing taken over from %s (the name before: %s); the file is removed "
                         "after the next write\n",
                         paths[i],
                         r == GL_BINCACHE_EMPTY    ? "empty or not read"
                         : r == GL_BINCACHE_DRIVER ? "written for another driver"
                                                   : why);
        }
        at += k > 0 && (size_t)k < saidSize - at ? (size_t)k : 0u;
        said[at] = '\0';
        gl_bincache_free(&old);
        free(data[i]);
    }
}

static void dropOld(void)
{
    if (!s_oldPending) {
        return;
    }
    s_oldPending = false;
    for (char *p = s_oldNames; *p;) {
        const size_t l = strcspn(p, "\n");
        const bool more = p[l] == '\n';
        p[l] = '\0';
        if (remove(p) == 0) {
            GL_LOG_DIRECT("program cache: removed %s (the name before; this file is %s)", p,
                          s_path);
        }
        p += l + (more ? 1u : 0u);
    }
    s_oldNames[0] = '\0';
}

/* the binary formats the driver lists (GL_PROGRAM_BINARY_FORMATS, formats
 * of them; malloc'd), NULL without memory: an entry of none of them is
 * dropped at the open */
static uint32_t *readFormats(int formats)
{
    GLint *list = formats > 0 ? calloc((size_t)formats, sizeof(GLint)) : NULL;
    uint32_t *u = list ? malloc((size_t)formats * sizeof(uint32_t)) : NULL;
    if (u) {
        glf.GetIntegerv(GL_PROGRAM_BINARY_FORMATS, list);
        for (int i = 0; i < formats; i++) {
            u[i] = (uint32_t)list[i];
        }
    }
    free(list);
    return u;
}
