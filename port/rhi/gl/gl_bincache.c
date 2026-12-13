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

/* format 2: magic, version, count, run, build number, driver length,
   build length */
#define HEAD_BYTES (8u + 4u * 6u)
/* h1, h2, len, stage, link, format, lastRun, build, size */
#define ENTRY_HEAD_BYTES (8u + 8u + 4u * 7u)
/* format 1: magic, version, count, run, driver length */
#define HEAD1_BYTES (8u + 4u * 4u)
/* h1, h2, len, stage, format, lastRun, size */
#define ENTRY1_HEAD_BYTES (8u + 8u + 4u * 5u)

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

void gl_bincache_init(GlBinCache *c, const char *driver, const char *build)
{
    memset(c, 0, sizeof(*c));
    c->run = 1;
    setDriver(c, driver);
    snprintf(c->buildText, sizeof(c->buildText), "%s", build ? build : "");
}

uint32_t gl_bincache_link(const uint32_t *pairs, uint32_t n)
{
    /* FNV-1a 32 over each word's four bytes, least significant first */
    uint32_t h = 0x811c9dc5u;
    for (uint32_t i = 0; i < 2u * n; i++) {
        for (int b = 0; b < 4; b++) {
            h = (h ^ ((pairs[i] >> (8 * b)) & 0xffu)) * 0x01000193u;
        }
    }
    return h;
}

uint32_t gl_bincache_link_first(void)
{
    /* GL_PROGRAM_SEPARABLE, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, both true */
    static const uint32_t k[] = {0x8258u, 1u, 0x8257u, 1u};
    return gl_bincache_link(k, 2u);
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

GlBinKey gl_bincache_key(uint32_t stage, uint32_t link, const char *text, size_t len)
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
    k.link = link;
    return k;
}

static bool sameKey(const GlBinKey *a, const GlBinKey *b)
{
    return a->h1 == b->h1 && a->h2 == b->h2 && a->len == b->len && a->stage == b->stage &&
           a->link == b->link;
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
    static const char *const kField[] = {"GL_VENDOR", "GL_RENDERER", "GL_VERSION",
                                         "GL_SHADING_LANGUAGE_VERSION", "the profile"};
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
    if (body < HEAD1_BYTES || memcmp(data, k_magic, sizeof k_magic) != 0) {
        return corrupt(c, why, whySize, "not a program cache file (no header)");
    }
    const uint32_t version = get32(data + 8), count = get32(data + 12), run = get32(data + 16);
    const bool first = version == GL_BINCACHE_VERSION_BUILD_KEYED;
    if (version != GL_BINCACHE_VERSION && !first) {
        char w[96];
        snprintf(w, sizeof w, "format %u, not this build's %u", version, GL_BINCACHE_VERSION);
        return corrupt(c, why, whySize, w);
    }
    const size_t head = first ? HEAD1_BYTES : HEAD_BYTES;
    const size_t entryHead = first ? ENTRY1_HEAD_BYTES : ENTRY_HEAD_BYTES;
    if (body < head) {
        return corrupt(c, why, whySize, "not a program cache file (no header)");
    }
    const uint32_t fileBuild = first ? 0u : get32(data + 20);
    const uint32_t dlen = get32(data + (first ? 20 : 24)), blen = first ? 0u : get32(data + 28);
    if (count > GL_BINCACHE_MAX_ENTRIES || dlen > GL_BINCACHE_DRIVER_MAX ||
        blen > GL_BINCACHE_BUILD_MAX || body - head < dlen || body - head - dlen < blen) {
        return corrupt(c, why, whySize, "its header's counts are past the limits or the file");
    }
    c->run = run + 1u;
    char driver[GL_BINCACHE_DRIVER_MAX + 1];
    char build[GL_BINCACHE_BUILD_MAX + 1];
    memcpy(driver, data + head, dlen);
    driver[dlen] = '\0';
    memcpy(build, data + head + dlen, blen);
    build[blen] = '\0';
    if (strlen(driver) != dlen || strlen(build) != blen) {
        return corrupt(c, why, whySize, "its driver text holds a zero byte");
    }
    if (first) {
        /* the build was the driver text's last line */
        char *nl = strrchr(driver, '\n');
        if (!nl) {
            return corrupt(c, why, whySize, "its driver text has no build line");
        }
        snprintf(build, sizeof build, "%s", nl + 1);
        *nl = '\0';
    }
    if (strcmp(driver, c->driver) != 0) {
        if (why && whySize) {
            driverDiff(driver, c->driver, why, whySize);
        }
        return GL_BINCACHE_DRIVER;
    }
    const uint32_t linkFirst = gl_bincache_link_first();
    size_t at = head + dlen + blen;
    for (uint32_t i = 0; i < count; i++) {
        if (body - at < entryHead) {
            return corrupt(c, why, whySize, "an entry past the file's end");
        }
        GlBinEntry e;
        memset(&e, 0, sizeof e);
        e.key.h1 = get64(data + at);
        e.key.h2 = get64(data + at + 8);
        e.key.len = get32(data + at + 16);
        e.key.stage = get32(data + at + 20);
        if (first) {
            e.key.link = linkFirst;
            e.format = get32(data + at + 24);
            e.lastRun = get32(data + at + 28);
            e.size = get32(data + at + 32);
        } else {
            e.key.link = get32(data + at + 24);
            e.format = get32(data + at + 28);
            e.lastRun = get32(data + at + 32);
            e.build = get32(data + at + 36);
            e.size = get32(data + at + 40);
        }
        at += entryHead;
        if (e.size == 0 || e.size > GL_BINCACHE_ENTRY_MAX || body - at < e.size) {
            return corrupt(c, why, whySize, "an entry's size is zero, past the limit or the file");
        }
        if (e.build > fileBuild) {
            return corrupt(c, why, whySize, "an entry used by a build after the file's");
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
    /* another build wrote it: this build is the next one */
    c->build = fileBuild + (strcmp(build, c->buildText) != 0 ? 1u : 0u);
    c->fileVersion = version;
    snprintf(c->fileBuild, sizeof(c->fileBuild), "%s", build);
    c->dirty = first;
    return GL_BINCACHE_LOADED;
}

const GlBinEntry *gl_bincache_find(GlBinCache *c, const GlBinKey *k)
{
    const int i = findIndex(c, k);
    if (i < 0) {
        return NULL;
    }
    c->e[i].lastRun = c->run;
    if (c->e[i].build != c->build) {
        /* this build's first use of it: written, so the next build knows */
        c->e[i].build = c->build;
        c->dirty = true;
    }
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
    e->build = c->build;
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

uint32_t gl_bincache_prune(GlBinCache *c, uint64_t *freed)
{
    uint32_t dropped = 0;
    uint64_t sum = 0;
    for (uint32_t i = c->n; i-- > 0;) {
        if (c->e[i].build < c->build && c->build - c->e[i].build > GL_BINCACHE_BUILDS_KEPT) {
            sum += c->e[i].size;
            removeAt(c, i);
            dropped++;
        }
    }
    if (dropped) {
        c->dirty = true;
    }
    if (freed) {
        *freed = sum;
    }
    return dropped;
}

uint32_t gl_bincache_keep_formats(GlBinCache *c, const uint32_t *formats, uint32_t n)
{
    uint32_t dropped = 0;
    for (uint32_t i = c->n; i-- > 0;) {
        bool listed = false;
        for (uint32_t f = 0; f < n && !listed; f++) {
            listed = formats[f] == c->e[i].format;
        }
        if (!listed) {
            removeAt(c, i);
            dropped++;
        }
    }
    if (dropped) {
        c->dirty = true;
    }
    return dropped;
}

uint32_t gl_bincache_merge(GlBinCache *c, const GlBinCache *from, uint32_t *held)
{
    uint32_t taken = 0, had = 0;
    for (uint32_t i = 0; i < from->n; i++) {
        const GlBinEntry *f = &from->e[i];
        if (findIndex(c, &f->key) >= 0) {
            had++;
            continue;
        }
        if (!gl_bincache_put(c, &f->key, f->format, f->bytes, f->size)) {
            continue;
        }
        /* as the build before used it: kept while this build may reach it */
        c->e[c->n - 1u].build = c->build ? c->build - 1u : 0u;
        taken++;
    }
    if (held) {
        *held = had;
    }
    return taken;
}

uint8_t *gl_bincache_serialize(const GlBinCache *c, size_t *n)
{
    const size_t dlen = strlen(c->driver), blen = strlen(c->buildText);
    size_t total = HEAD_BYTES + dlen + blen + RHI_CACHE_SEAL_BYTES;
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
    put32(out + 20, c->build);
    put32(out + 24, (uint32_t)dlen);
    put32(out + 28, (uint32_t)blen);
    memcpy(out + HEAD_BYTES, c->driver, dlen);
    memcpy(out + HEAD_BYTES + dlen, c->buildText, blen);
    size_t at = HEAD_BYTES + dlen + blen;
    for (uint32_t i = 0; i < c->n; i++) {
        const GlBinEntry *e = &c->e[i];
        put64(out + at, e->key.h1);
        put64(out + at + 8, e->key.h2);
        put32(out + at + 16, e->key.len);
        put32(out + at + 20, e->key.stage);
        put32(out + at + 24, e->key.link);
        put32(out + at + 28, e->format);
        put32(out + at + 32, e->lastRun);
        put32(out + at + 36, e->build);
        put32(out + at + 40, e->size);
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
    int k;
    const char *name = baseName(base);
    if (endsWith(base, vk) && strncmp(name, "pipelines", 9) == 0) {
        k = snprintf(out, size, "%.*sprograms%s", (int)(name - base), base,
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

/* a program cache file of the name before with the suffix, or its .tmp */
static bool isOldName(const char *name, const char *suffix)
{
    char tmpSuffix[32];
    snprintf(tmpSuffix, sizeof tmpSuffix, "%s.tmp", suffix);
    return strncmp(name, "pipelines", 9) == 0 &&
           (endsWith(name, suffix) || endsWith(name, tmpSuffix));
}

uint32_t gl_bincache_old_names(const char *path, char *names, size_t namesSize)
{
    if (names && namesSize) {
        names[0] = '\0';
    }
    if (!path) {
        return 0;
    }
    const char *cur = baseName(path);
    const char *suffix = strcmp(cur, "programs.glescache") == 0 ? ".glescache"
                         : strcmp(cur, "programs.glcache") == 0 ? ".glcache"
                                                                : NULL;
    const size_t plen = (size_t)(cur - path);
    char dir[1024];
    if (!suffix || plen >= sizeof dir) {
        return 0; /* a test's name: its neighbours left alone */
    }
    memcpy(dir, path, plen);
    dir[plen] = '\0';
    uint32_t n = 0;
    size_t at = 0;
#ifdef _WIN32
    char pat[sizeof dir + 16];
    WIN32_FIND_DATAA fd;
    snprintf(pat, sizeof pat, "%spipelines*", dir);
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        const char *name = fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            continue;
        }
#else
    DIR *d = opendir(dir[0] ? dir : ".");
    if (!d) {
        return 0;
    }
    for (struct dirent *e; (e = readdir(d)) != NULL;) {
        const char *name = e->d_name;
#endif
        const size_t need = plen + strlen(name) + 1u;
        if (isOldName(name, suffix) && names && at + need < namesSize) {
            memcpy(names + at, dir, plen);
            memcpy(names + at + plen, name, need - plen - 1u);
            names[at + need - 1u] = '\n';
            names[at + need] = '\0';
            at += need;
            n++;
        } else if (isOldName(name, suffix) && !names) {
            n++;
        }
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(d);
#endif
    return n;
}
