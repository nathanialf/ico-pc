/* gl_bincache.c: the OpenGL program binary cache's file and rules
 * (gl_bincache.h says what and why). */
#include "gl_bincache.h"

#include "../rhi_cache_seal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <dirent.h>
#include <errno.h>
#include <unistd.h>
#endif

static const uint8_t k_magic[8] = {'I', 'C', 'O', 'G', 'L', 'B', 'I', 'N'};

/* magic, version, count, run, driver length */
#define HEAD_BYTES (8u + 4u * 4u)
/* h1, h2, len, stage, format, lastRun, size */
#define ENTRY_HEAD_BYTES (8u + 8u + 4u * 5u)

static void put32(uint8_t *o, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        o[i] = (uint8_t)(v >> (8 * i));
    }
}

static void put64(uint8_t *o, uint64_t v)
{
    for (int i = 0; i < 8; i++) {
        o[i] = (uint8_t)(v >> (8 * i));
    }
}

static uint32_t get32(const uint8_t *o)
{
    return (uint32_t)o[0] | ((uint32_t)o[1] << 8) | ((uint32_t)o[2] << 16) | ((uint32_t)o[3] << 24);
}

static uint64_t get64(const uint8_t *o)
{
    return (uint64_t)get32(o) | ((uint64_t)get32(o + 4) << 32);
}

static void setDriver(GlBinCache *c, const char *driver)
{
    snprintf(c->driver, sizeof(c->driver), "%s", driver ? driver : "");
}

void gl_bincache_init(GlBinCache *c, const char *driver)
{
    memset(c, 0, sizeof(*c));
    c->run = 1;
    setDriver(c, driver);
}

static void clearEntries(GlBinCache *c)
{
    for (uint32_t i = 0; i < c->n; i++) {
        free(c->e[i].bytes);
    }
    free(c->e);
    c->e = NULL;
    c->n = c->cap = 0;
    c->bytes = 0;
}

void gl_bincache_free(GlBinCache *c)
{
    clearEntries(c);
}

GlBinKey gl_bincache_key(uint32_t stage, const char *text, size_t len)
{
    /* FNV-1a 64 (rhi_cache_seal_hash) and a multiply-xorshift of its own,
     * each over the stage and the text: two hashes of one text agree by
     * chance about once in 2^128 */
    GlBinKey k;
    uint8_t st[4];
    put32(st, stage);
    uint64_t h = 0xcbf29ce484222325ull ^ rhi_cache_seal_hash(st, sizeof st);
    h = rhi_cache_seal_hash(text, len) ^ (h * 0x100000001b3ull);
    uint64_t g = 0x9e3779b97f4a7c15ull ^ ((uint64_t)stage << 32) ^ (uint64_t)len;
    for (size_t i = 0; i < len; i++) {
        g = (g ^ (uint8_t)text[i]) * 0xbf58476d1ce4e5b9ull;
        g ^= g >> 29;
    }
    k.h1 = h;
    k.h2 = g;
    k.len = (uint32_t)len;
    k.stage = stage;
    return k;
}

static bool sameKey(const GlBinKey *a, const GlBinKey *b)
{
    return a->h1 == b->h1 && a->h2 == b->h2 && a->len == b->len && a->stage == b->stage;
}

static int findIndex(const GlBinCache *c, const GlBinKey *k)
{
    for (uint32_t i = 0; i < c->n; i++) {
        if (sameKey(&c->e[i].key, k)) {
            return (int)i;
        }
    }
    return -1;
}

static bool grow(GlBinCache *c)
{
    if (c->n < c->cap) {
        return true;
    }
    const uint32_t cap = c->cap ? c->cap * 2u : 64u;
    GlBinEntry *e = realloc(c->e, (size_t)cap * sizeof(*e));
    if (!e) {
        return false;
    }
    c->e = e;
    c->cap = cap;
    return true;
}

static void removeAt(GlBinCache *c, uint32_t i)
{
    c->bytes -= c->e[i].size;
    free(c->e[i].bytes);
    /* the order kept: a tie in the eviction goes to the earliest kept */
    memmove(&c->e[i], &c->e[i + 1], (size_t)(c->n - i - 1u) * sizeof(c->e[0]));
    c->n--;
}

/* the first line of a and b that differs: its number (0 based) and both
   texts, into why */
static void driverDiff(const char *was, const char *now, char *why, size_t whySize)
{
    static const char *const kField[] = {"GL_VENDOR",   "GL_RENDERER",
                                         "GL_VERSION",  "GL_SHADING_LANGUAGE_VERSION",
                                         "the profile", "the build"};
    const char *a = was, *b = now;
    for (unsigned line = 0;; line++) {
        const size_t la = strcspn(a, "\n"), lb = strcspn(b, "\n");
        if (la != lb || memcmp(a, b, la) != 0) {
            const char *field =
                line < sizeof(kField) / sizeof(kField[0]) ? kField[line] : "the driver text";
            snprintf(why, whySize, "%s was \"%.*s\", now \"%.*s\"", field,
                     (int)(la < 200 ? la : 200), a, (int)(lb < 200 ? lb : 200), b);
            return;
        }
        if (a[la] == '\0' || b[lb] == '\0') {
            snprintf(why, whySize, "the driver text differs at its end");
            return;
        }
        a += la + 1;
        b += lb + 1;
    }
}

static GlBinLoad corrupt(GlBinCache *c, char *why, size_t whySize, const char *what)
{
    clearEntries(c);
    if (why && whySize) {
        snprintf(why, whySize, "%s", what);
    }
    return GL_BINCACHE_CORRUPT;
}

GlBinLoad gl_bincache_load(GlBinCache *c, const uint8_t *data, size_t n, char *why, size_t whySize)
{
    if (why && whySize) {
        why[0] = '\0';
    }
    clearEntries(c);
    if (!data || n == 0) {
        return GL_BINCACHE_EMPTY;
    }
    size_t body = 0;
    const RhiCacheSeal seal = rhi_cache_seal_check(data, n, &body);
    if (seal != RHI_CACHE_SEAL_OK) {
        return corrupt(c, why, whySize, rhi_cache_seal_words(seal));
    }
    if (body < HEAD_BYTES || memcmp(data, k_magic, sizeof k_magic) != 0) {
        return corrupt(c, why, whySize, "not a program cache file (no header)");
    }
    const uint32_t version = get32(data + 8), count = get32(data + 12), run = get32(data + 16),
                   dlen = get32(data + 20);
    if (version != GL_BINCACHE_VERSION) {
        char w[96];
        snprintf(w, sizeof w, "format %u, not this build's %u", version, GL_BINCACHE_VERSION);
        return corrupt(c, why, whySize, w);
    }
    if (count > GL_BINCACHE_MAX_ENTRIES || dlen > GL_BINCACHE_DRIVER_MAX ||
        body - HEAD_BYTES < dlen) {
        return corrupt(c, why, whySize, "its header's counts are past the limits or the file");
    }
    c->run = run + 1u;
    char driver[GL_BINCACHE_DRIVER_MAX + 1];
    memcpy(driver, data + HEAD_BYTES, dlen);
    driver[dlen] = '\0';
    if (strlen(driver) != dlen) {
        return corrupt(c, why, whySize, "its driver text holds a zero byte");
    }
    if (strcmp(driver, c->driver) != 0) {
        if (why && whySize) {
            driverDiff(driver, c->driver, why, whySize);
        }
        return GL_BINCACHE_DRIVER;
    }
    size_t at = HEAD_BYTES + dlen;
    for (uint32_t i = 0; i < count; i++) {
        if (body - at < ENTRY_HEAD_BYTES) {
            return corrupt(c, why, whySize, "an entry past the file's end");
        }
        GlBinEntry e;
        memset(&e, 0, sizeof e);
        e.key.h1 = get64(data + at);
        e.key.h2 = get64(data + at + 8);
        e.key.len = get32(data + at + 16);
        e.key.stage = get32(data + at + 20);
        e.format = get32(data + at + 24);
        e.lastRun = get32(data + at + 28);
        e.size = get32(data + at + 32);
        at += ENTRY_HEAD_BYTES;
        if (e.size == 0 || e.size > GL_BINCACHE_ENTRY_MAX || body - at < e.size) {
            return corrupt(c, why, whySize, "an entry's size is zero, past the limit or the file");
        }
        if (findIndex(c, &e.key) >= 0) {
            return corrupt(c, why, whySize, "two entries of one key");
        }
        e.bytes = malloc(e.size);
        if (!e.bytes || !grow(c)) {
            free(e.bytes);
            return corrupt(c, why, whySize, "no memory for its entries");
        }
        memcpy(e.bytes, data + at, e.size);
        at += e.size;
        c->e[c->n++] = e;
        c->bytes += e.size;
    }
    if (at != body) {
        return corrupt(c, why, whySize, "bytes after its last entry");
    }
    c->dirty = false;
    return GL_BINCACHE_LOADED;
}

const GlBinEntry *gl_bincache_find(GlBinCache *c, const GlBinKey *k)
{
    const int i = findIndex(c, k);
    if (i < 0) {
        return NULL;
    }
    c->e[i].lastRun = c->run;
    return &c->e[i];
}

bool gl_bincache_put(GlBinCache *c, const GlBinKey *k, uint32_t format, const void *bytes,
                     uint32_t size)
{
    if (!bytes || size == 0 || size > GL_BINCACHE_ENTRY_MAX) {
        return false;
    }
    uint8_t *copy = malloc(size);
    if (!copy) {
        return false;
    }
    memcpy(copy, bytes, size);
    const int i = findIndex(c, k);
    if (i >= 0) {
        removeAt(c, (uint32_t)i);
    }
    if (!grow(c)) {
        free(copy);
        c->dirty = true;
        return false;
    }
    GlBinEntry *e = &c->e[c->n++];
    e->key = *k;
    e->format = format;
    e->lastRun = c->run;
    e->size = size;
    e->bytes = copy;
    c->bytes += size;
    c->dirty = true;
    return true;
}

bool gl_bincache_remove(GlBinCache *c, const GlBinKey *k)
{
    const int i = findIndex(c, k);
    if (i < 0) {
        return false;
    }
    removeAt(c, (uint32_t)i);
    c->dirty = true;
    return true;
}

uint32_t gl_bincache_evict(GlBinCache *c, uint64_t maxBytes, uint64_t *freed)
{
    uint32_t dropped = 0;
    uint64_t sum = 0;
    while (c->bytes > maxBytes && c->n > 0) {
        uint32_t oldest = 0;
        for (uint32_t i = 1; i < c->n; i++) {
            if (c->e[i].lastRun < c->e[oldest].lastRun) {
                oldest = i;
            }
        }
        sum += c->e[oldest].size;
        removeAt(c, oldest);
        dropped++;
    }
    if (dropped) {
        c->dirty = true;
    }
    if (freed) {
        *freed = sum;
    }
    return dropped;
}

uint8_t *gl_bincache_serialize(const GlBinCache *c, size_t *n)
{
    const size_t dlen = strlen(c->driver);
    size_t total = HEAD_BYTES + dlen + RHI_CACHE_SEAL_BYTES;
    for (uint32_t i = 0; i < c->n; i++) {
        total += ENTRY_HEAD_BYTES + c->e[i].size;
    }
    uint8_t *out = malloc(total);
    if (!out) {
        *n = 0;
        return NULL;
    }
    memcpy(out, k_magic, sizeof k_magic);
    put32(out + 8, GL_BINCACHE_VERSION);
    put32(out + 12, c->n);
    put32(out + 16, c->run);
    put32(out + 20, (uint32_t)dlen);
    memcpy(out + HEAD_BYTES, c->driver, dlen);
    size_t at = HEAD_BYTES + dlen;
    for (uint32_t i = 0; i < c->n; i++) {
        const GlBinEntry *e = &c->e[i];
        put64(out + at, e->key.h1);
        put64(out + at + 8, e->key.h2);
        put32(out + at + 16, e->key.len);
        put32(out + at + 20, e->key.stage);
        put32(out + at + 24, e->format);
        put32(out + at + 28, e->lastRun);
        put32(out + at + 32, e->size);
        at += ENTRY_HEAD_BYTES;
        memcpy(out + at, e->bytes, e->size);
        at += e->size;
    }
    rhi_cache_seal_make(out, at, out + at);
    *n = total;
    return out;
}

/* ------------------------------------------------------------- the files */

static bool endsWith(const char *s, const char *tail)
{
    const size_t n = strlen(s), t = strlen(tail);
    return n >= t && strcmp(s + n - t, tail) == 0;
}

static const char *baseName(const char *path)
{
    const char *b = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\') {
            b = p + 1;
        }
    }
    return b;
}

bool gl_bincache_path(const char *base, bool es, char *out, size_t size)
{
    if (!out || size == 0) {
        return false;
    }
    out[0] = '\0';
    if (!base || !base[0]) {
        return false;
    }
    static const char vk[] = ".vkcache";
    const size_t n = strlen(base);
    int k;
    if (endsWith(base, vk) && strncmp(baseName(base), "pipelines", 9) == 0) {
        k = snprintf(out, size, "%.*s%s", (int)(n - (sizeof vk - 1u)), base,
                     es ? ".glescache" : ".glcache");
    } else {
        k = snprintf(out, size, "%s%s", base, es ? ".gles" : ".gl");
    }
    if (k < 0 || (size_t)k >= size) {
        out[0] = '\0';
        return false;
    }
    return true;
}

uint8_t *gl_bincache_read_file(const char *path, size_t max, size_t *n, bool *absent)
{
    *n = 0;
    *absent = false;
    FILE *fp = fopen(path, "rb");
    if (!fp) {
#ifndef _WIN32
        *absent = errno == ENOENT;
#else
        *absent = GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES;
#endif
        return NULL;
    }
    uint8_t *buf = NULL;
    size_t len = 0, cap = 0;
    for (;;) {
        if (len == cap) {
            const size_t want = cap ? cap * 2u : 65536u;
            if (cap > max) {
                free(buf);
                fclose(fp);
                return NULL; /* past the limit */
            }
            uint8_t *g = realloc(buf, want);
            if (!g) {
                free(buf);
                fclose(fp);
                return NULL;
            }
            buf = g;
            cap = want;
        }
        const size_t got = fread(buf + len, 1, cap - len, fp);
        len += got;
        if (got == 0) {
            break;
        }
    }
    const bool bad = ferror(fp) != 0;
    fclose(fp);
    if (bad || len > max) {
        free(buf);
        return NULL;
    }
    *n = len;
    return buf;
}

/* fflush, then the bytes onto the disk (vk_pipeline.c vkr_file_sync's way) */
static bool fileSync(FILE *fp)
{
    if (fflush(fp) != 0) {
        return false;
    }
#ifdef _WIN32
    return _commit(_fileno(fp)) == 0;
#else
    return fsync(fileno(fp)) == 0;
#endif
}

bool gl_bincache_write_file(const char *path, const void *data, size_t n)
{
    char tmp[1100];
    const int k = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (k < 0 || (size_t)k >= sizeof tmp) {
        return false;
    }
    FILE *fp = fopen(tmp, "wb");
    if (!fp) {
        return false;
    }
    bool ok = fwrite(data, 1, n, fp) == n;
    ok = ok && fileSync(fp);
    ok = fclose(fp) == 0 && ok;
#ifdef _WIN32
    ok = ok && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    ok = ok && rename(tmp, path) == 0;
#endif
    if (!ok) {
        remove(tmp);
    }
    return ok;
}

/* a program cache file of some shader set with path's suffix, or its .tmp */
static bool isOther(const char *name, const char *cur, const char *suffix)
{
    char tmpSuffix[32];
    snprintf(tmpSuffix, sizeof tmpSuffix, "%s.tmp", suffix);
    return strncmp(name, "pipelines", 9) == 0 &&
           (endsWith(name, suffix) || endsWith(name, tmpSuffix)) && strcmp(name, cur) != 0;
}

uint32_t gl_bincache_drop_others(const char *path, char *log, size_t logSize)
{
    if (log && logSize) {
        log[0] = '\0';
    }
    if (!path) {
        return 0;
    }
    const char *cur = baseName(path);
    const char *suffix = endsWith(cur, ".glescache") ? ".glescache"
                         : endsWith(cur, ".glcache") ? ".glcache"
                                                     : NULL;
    const size_t plen = (size_t)(cur - path);
    char dir[1024];
    if (!suffix || strncmp(cur, "pipelines", 9) != 0 || plen >= sizeof dir) {
        return 0; /* a test's name: its neighbours left alone */
    }
    memcpy(dir, path, plen);
    dir[plen] = '\0';

    enum { MAXN = 64 };

    static char names[MAXN][256];
    uint32_t n = 0;
#ifdef _WIN32
    char pat[sizeof dir + 16];
    WIN32_FIND_DATAA fd;
    snprintf(pat, sizeof pat, "%spipelines*", dir);
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            isOther(fd.cFileName, cur, suffix) && n < MAXN &&
            strlen(fd.cFileName) < sizeof names[0]) {
            strcpy(names[n++], fd.cFileName);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir[0] ? dir : ".");
    if (!d) {
        return 0;
    }
    for (struct dirent *e; (e = readdir(d)) != NULL;) {
        if (isOther(e->d_name, cur, suffix) && n < MAXN && strlen(e->d_name) < sizeof names[0]) {
            strcpy(names[n++], e->d_name);
        }
    }
    closedir(d);
#endif
    uint32_t dropped = 0;
    for (uint32_t i = 0; i < n; i++) {
        char full[sizeof dir + sizeof names[0]];
        const size_t nl = strlen(names[i]);
        memcpy(full, dir, plen);
        memcpy(full + plen, names[i], nl + 1u); /* plen < sizeof dir, nl < sizeof names[0] */
        if (remove(full) == 0) {
            dropped++;
            if (log && logSize > strlen(log) + strlen(names[i]) + 2u) {
                strcat(log, names[i]);
                strcat(log, "\n");
            }
        }
    }
    return dropped;
}
