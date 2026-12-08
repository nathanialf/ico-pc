/* rhi_gl_bincache_test.c: the OpenGL program cache's file and rules
 * (port/rhi/gl/gl_bincache.c), CPU only:
 *
 *  - the key: one text and stage give one key; another stage, one byte
 *    changed or one byte more give another;
 *  - a cache of three entries written and read back whole (keys, formats,
 *    bytes, the run number raised by one), an entry replaced and removed;
 *  - corrupt files dropped with a reason and nothing kept, never a crash:
 *    every truncation of a good file, every byte of it flipped, then files
 *    sealed whole but wrong inside (the magic, the version, an entry count
 *    past the limit, an entry past the end, a size of zero, bytes after the
 *    last entry, two entries of one key, a zero byte in the driver text)
 *    and 2000 sealed files of random bytes and of a good file's bytes with
 *    a few changed (the parser under fuzz);
 *  - a driver text that changed: the whole file dropped, the reason naming
 *    the line that changed and both values;
 *  - eviction: past the cap the entries used longest ago go first (a tie
 *    to the earliest kept), an entry found this run is kept;
 *  - the file's path from the window's (.vkcache to .glcache, .glescache)
 *    and a test's; the write (through .tmp) and the read back; an absent
 *    file; the other shader sets' files dropped beside it, nothing else.
 *
 * Prints `rhi_gl_bincache: ok` and exits 0, or names each failure and exits 1. */
#include "gl/gl_bincache.h"
#include "rhi_cache_seal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(d) _mkdir(d)
#else
#include <sys/stat.h>
#define MKDIR(d) mkdir(d, 0755)
#endif

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rhi_gl_bincache: FAIL %s:%d: ", __FILE__, __LINE__);                  \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define VS 0x8B31u /* GL_VERTEX_SHADER */
#define FS 0x8B30u /* GL_FRAGMENT_SHADER */

static const char kDriver[] = "Mesa\nllvmpipe (LLVM 19.1.7, 256 bits)\n4.5 (Core Profile) Mesa "
                              "25.0.7-2\n4.50\nOpenGL\nabc1234";
static const char kDriver2[] = "Mesa\nllvmpipe (LLVM 20.1.0, 256 bits)\n4.5 (Core Profile) Mesa "
                               "25.0.7-2\n4.50\nOpenGL\nabc1234";

static uint32_t s_rand = 12345u;

static uint32_t rnd(void)
{
    s_rand = s_rand * 1664525u + 1013904223u;
    return s_rand >> 8;
}

static GlBinKey keyOf(const char *text, uint32_t stage)
{
    return gl_bincache_key(stage, text, strlen(text));
}

/* a cache with three entries of the given driver text */
static void three(GlBinCache *c, const char *driver)
{
    static const uint8_t a[5] = {1, 2, 3, 4, 5};
    static const uint8_t b[3] = {9, 8, 7};
    static const uint8_t d[1] = {42};
    gl_bincache_init(c, driver);
    CHECK(gl_bincache_put(c, &(GlBinKey){0}, 1u, a, 0u) == false, "a binary of 0 bytes taken");
    GlBinKey k = keyOf("void main() {}", VS);
    CHECK(gl_bincache_put(c, &k, 0x8740u, a, sizeof a), "put a");
    k = keyOf("void main() {}", FS);
    CHECK(gl_bincache_put(c, &k, 0x8740u, b, sizeof b), "put b");
    k = keyOf("#version 320 es\nvoid main() {}", FS);
    CHECK(gl_bincache_put(c, &k, 7u, d, sizeof d), "put d");
}

static void keyTests(void)
{
    const GlBinKey a = keyOf("void main() { gl_Position = vec4(0.0); }", VS);
    const GlBinKey b = keyOf("void main() { gl_Position = vec4(0.0); }", VS);
    const GlBinKey c = keyOf("void main() { gl_Position = vec4(0.0); }", FS);
    const GlBinKey d = keyOf("void main() { gl_Position = vec4(1.0); }", VS);
    const GlBinKey e = keyOf("void main() { gl_Position = vec4(0.0); } ", VS);
    CHECK(a.h1 == b.h1 && a.h2 == b.h2 && a.len == b.len && a.stage == b.stage,
          "one text, one key");
    CHECK(a.h1 != c.h1 && a.h2 != c.h2 && a.stage != c.stage, "another stage, another key");
    CHECK(a.h1 != d.h1 && a.h2 != d.h2, "one byte changed, another key");
    CHECK(a.h1 != e.h1 && a.h2 != e.h2 && a.len + 1u == e.len, "one byte more, another key");
}

static void roundTrip(void)
{
    GlBinCache c, r;
    three(&c, kDriver);
    c.run = 7;
    size_t n = 0;
    uint8_t *f = gl_bincache_serialize(&c, &n);
    CHECK(f && n > RHI_CACHE_SEAL_BYTES, "serialized (%zu bytes)", n);
    gl_bincache_init(&r, kDriver);
    char why[400];
    CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_LOADED, "loaded: %s", why);
    CHECK(r.n == 3 && r.bytes == 9 && r.run == 8 && !r.dirty,
          "three entries, 9 bytes, run 8 "
          "(%u, %llu, %u)",
          r.n, (unsigned long long)r.bytes, r.run);
    for (uint32_t i = 0; i < c.n && i < r.n; i++) {
        CHECK(memcmp(&c.e[i].key, &r.e[i].key, sizeof(GlBinKey)) == 0 &&
                  c.e[i].format == r.e[i].format && c.e[i].size == r.e[i].size &&
                  memcmp(c.e[i].bytes, r.e[i].bytes, c.e[i].size) == 0 && r.e[i].lastRun == 1,
              "entry %u read back whole", i);
    }
    GlBinKey k = keyOf("void main() {}", FS);
    const GlBinEntry *e = gl_bincache_find(&r, &k);
    CHECK(e && e->size == 3 && e->bytes[0] == 9 && e->lastRun == 8, "found, marked used by run 8");
    const GlBinKey missing = keyOf("void main() { }", FS);
    CHECK(gl_bincache_find(&r, &missing) == NULL, "another text not found");
    static const uint8_t z[4] = {4, 3, 2, 1};
    CHECK(gl_bincache_put(&r, &k, 2u, z, sizeof z) && r.n == 3 && r.bytes == 10 && r.dirty,
          "replaced (%u, %llu)", r.n, (unsigned long long)r.bytes);
    e = gl_bincache_find(&r, &k);
    CHECK(e && e->size == 4 && e->format == 2u && e->bytes[0] == 4, "the replacement found");
    CHECK(gl_bincache_remove(&r, &k) && r.n == 2 && r.bytes == 6 &&
              gl_bincache_find(&r, &k) == NULL,
          "removed");
    CHECK(!gl_bincache_remove(&r, &k), "removed twice");
    CHECK(!gl_bincache_put(&r, &k, 1u, z, GL_BINCACHE_ENTRY_MAX + 1u), "past the entry limit");
    gl_bincache_free(&r);
    gl_bincache_free(&c);
    free(f);
}

/* the sealed file of body (n bytes, its seal written after) */
static uint8_t *sealed(const uint8_t *body, size_t n, size_t *out)
{
    uint8_t *f = malloc(n + RHI_CACHE_SEAL_BYTES);
    memcpy(f, body, n);
    rhi_cache_seal_make(f, n, f + n);
    *out = n + RHI_CACHE_SEAL_BYTES;
    return f;
}

static void expectCorrupt(const uint8_t *f, size_t n, const char *what, const char *words)
{
    GlBinCache r;
    gl_bincache_init(&r, kDriver);
    char why[400] = "";
    const GlBinLoad got = gl_bincache_load(&r, f, n, why, sizeof why);
    CHECK(got == GL_BINCACHE_CORRUPT && r.n == 0 && r.bytes == 0, "%s: %d, %u entries", what,
          (int)got, r.n);
    CHECK(!words || strstr(why, words) != NULL, "%s: the reason \"%s\"", what, why);
    gl_bincache_free(&r);
}

static void put32(uint8_t *o, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        o[i] = (uint8_t)(v >> (8 * i));
    }
}

static void corruptTests(void)
{
    GlBinCache c;
    three(&c, kDriver);
    size_t n = 0;
    uint8_t *f = gl_bincache_serialize(&c, &n);
    const size_t body = n - RHI_CACHE_SEAL_BYTES;
    /* every truncation */
    for (size_t cut = 0; cut < n; cut++) {
        GlBinCache r;
        gl_bincache_init(&r, kDriver);
        const GlBinLoad got = gl_bincache_load(&r, f, cut, NULL, 0);
        CHECK(got == (cut == 0 ? GL_BINCACHE_EMPTY : GL_BINCACHE_CORRUPT) && r.n == 0,
              "cut at %zu: %d", cut, (int)got);
        gl_bincache_free(&r);
    }
    /* every byte flipped */
    uint8_t *g = malloc(n);
    for (size_t i = 0; i < n; i++) {
        memcpy(g, f, n);
        g[i] ^= 0x5a;
        GlBinCache r;
        gl_bincache_init(&r, kDriver);
        CHECK(gl_bincache_load(&r, g, n, NULL, 0) == GL_BINCACHE_CORRUPT && r.n == 0,
              "byte %zu flipped", i);
        gl_bincache_free(&r);
    }
    /* sealed whole, wrong inside (offsets: gl_bincache.c's layout) */
    const size_t dlen = strlen(kDriver), e0 = 24 + dlen;
    size_t m = 0;
    uint8_t *h;
    memcpy(g, f, body);
    g[0] = 'X';
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "the magic", "no header");
    free(h);
    memcpy(g, f, body);
    put32(g + 8, 99u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "the version", "format 99");
    free(h);
    memcpy(g, f, body);
    put32(g + 12, GL_BINCACHE_MAX_ENTRIES + 1u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "the count past the limit", "limits");
    free(h);
    memcpy(g, f, body);
    put32(g + 12, 4u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "an entry more than the file holds", "past the file's end");
    free(h);
    memcpy(g, f, body);
    put32(g + e0 + 32, 0u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "a size of zero", "size");
    free(h);
    memcpy(g, f, body);
    put32(g + e0 + 32, 0x7fffffffu);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "a size past the file", "size");
    free(h);
    memcpy(g, f, body);
    put32(g + 12, 2u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "bytes after the last entry", "after its last entry");
    free(h);
    memcpy(g, f, body);
    g[24 + 3] = '\0';
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "a zero byte in the driver text", "zero byte");
    free(h);
    {
        /* two entries of one key: the second entry's key made the first's */
        const size_t e1 = e0 + 36 + 5;
        memcpy(g, f, body);
        memcpy(g + e1, g + e0, 24);
        h = sealed(g, body, &m);
        expectCorrupt(h, m, "two entries of one key", "one key");
        free(h);
    }
    /* fuzz: sealed random files, and the good one with a few bytes changed */
    for (int t = 0; t < 2000; t++) {
        size_t len;
        if (t % 2 == 0) {
            len = rnd() % (body + 64u);
            for (size_t i = 0; i < len && i < n; i++) {
                g[i] = (uint8_t)rnd();
            }
            if (len >= 8 && t % 4 == 0) {
                memcpy(g, f, 8); /* past the magic */
            }
        } else {
            len = body;
            memcpy(g, f, body);
            for (int k = 0; k < 1 + (int)(rnd() % 4u); k++) {
                g[rnd() % body] = (uint8_t)rnd();
            }
        }
        if (len > n) {
            len = n;
        }
        h = sealed(g, len, &m);
        GlBinCache r;
        gl_bincache_init(&r, kDriver);
        const GlBinLoad got = gl_bincache_load(&r, h, m, NULL, 0);
        CHECK(got == GL_BINCACHE_LOADED || got == GL_BINCACHE_CORRUPT || got == GL_BINCACHE_DRIVER,
              "fuzz %d: %d", t, (int)got);
        CHECK(got == GL_BINCACHE_LOADED || r.n == 0, "fuzz %d: entries kept from a dropped file",
              t);
        gl_bincache_free(&r);
        free(h);
    }
    free(g);
    free(f);
    gl_bincache_free(&c);
}

static void driverTests(void)
{
    GlBinCache c, r;
    three(&c, kDriver);
    size_t n = 0;
    uint8_t *f = gl_bincache_serialize(&c, &n);
    gl_bincache_init(&r, kDriver2);
    char why[400] = "";
    CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_DRIVER && r.n == 0,
          "another renderer: dropped");
    CHECK(strstr(why, "GL_RENDERER was \"llvmpipe (LLVM 19.1.7, 256 bits)\", now \"llvmpipe (LLVM "
                      "20.1.0, 256 bits)\"") == why,
          "the reason names the line: %s", why);
    gl_bincache_free(&r);
    char other[sizeof kDriver + 8];
    snprintf(other, sizeof other, "%s", kDriver);
    other[strlen(other) - 1] = 'X'; /* the build's commit */
    gl_bincache_init(&r, other);
    CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_DRIVER &&
              strstr(why, "the build was \"abc1234\", now \"abc123X\"") == why,
          "another build: %s", why);
    gl_bincache_free(&r);
    free(f);
    gl_bincache_free(&c);
}

static void evictTests(void)
{
    GlBinCache c;
    gl_bincache_init(&c, kDriver);
    uint8_t blob[100];
    memset(blob, 1, sizeof blob);
    char text[32];
    for (uint32_t i = 0; i < 6; i++) {
        c.run = i < 3 ? 5u - i : 9u; /* runs 5, 4, 3, then 9, 9, 9 */
        snprintf(text, sizeof text, "t%u", i);
        const GlBinKey k = keyOf(text, VS);
        CHECK(gl_bincache_put(&c, &k, 1u, blob, sizeof blob), "put %u", i);
    }
    c.run = 10;
    const GlBinKey k2 = keyOf("t2", VS);
    CHECK(gl_bincache_find(&c, &k2) != NULL, "t2 found by run 10");
    c.dirty = false;
    uint64_t freed = 0;
    CHECK(gl_bincache_evict(&c, 600, &freed) == 0 && freed == 0 && !c.dirty, "under the cap");
    CHECK(gl_bincache_evict(&c, 350, &freed) == 3 && freed == 300 && c.bytes == 300 && c.dirty,
          "three dropped (%llu freed, %llu left)", (unsigned long long)freed,
          (unsigned long long)c.bytes);
    /* t1 (run 4), t0 (run 5), t3 (the earliest of run 9) gone; t2 (used by
       run 10), t4, t5 kept */
    const char *const kept[] = {"t2", "t4", "t5"};
    const char *const gone[] = {"t0", "t1", "t3"};
    for (int i = 0; i < 3; i++) {
        GlBinKey k = keyOf(kept[i], VS);
        CHECK(gl_bincache_find(&c, &k) != NULL, "%s kept", kept[i]);
        k = keyOf(gone[i], VS);
        CHECK(gl_bincache_find(&c, &k) == NULL, "%s dropped", gone[i]);
    }
    CHECK(gl_bincache_evict(&c, 0, &freed) == 3 && c.n == 0 && c.bytes == 0, "all past a cap of 0");
    gl_bincache_free(&c);
}

static bool exists(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp) {
        fclose(fp);
    }
    return fp != NULL;
}

static void touch(const char *path)
{
    FILE *fp = fopen(path, "wb");
    if (fp) {
        fputs("x", fp);
        fclose(fp);
    }
}

static void fileTests(void)
{
    char out[256];
    CHECK(gl_bincache_path("/p/pipelines-0123456789abcdef.vkcache", false, out, sizeof out) &&
              strcmp(out, "/p/pipelines-0123456789abcdef.glcache") == 0,
          "OpenGL's name: %s", out);
    CHECK(gl_bincache_path("C:\\p\\pipelines-0123456789abcdef.vkcache", true, out, sizeof out) &&
              strcmp(out, "C:\\p\\pipelines-0123456789abcdef.glescache") == 0,
          "OpenGL ES's name: %s", out);
    CHECK(gl_bincache_path("t/cache.bin", true, out, sizeof out) &&
              strcmp(out, "t/cache.bin.gles") == 0,
          "a test's name: %s", out);
    CHECK(!gl_bincache_path("/p/pipelines-0123456789abcdef.vkcache", false, out, 20) && !out[0],
          "too long");
    CHECK(!gl_bincache_path("", false, out, sizeof out), "no path");

    const char *dir = "rhi_gl_bincache_test.d";
    (void)MKDIR(dir);
    char path[256], other[256], otherTmp[256], vk[256], es[256], test[256];
    snprintf(path, sizeof path, "%s/pipelines-00000000000000aa.glcache", dir);
    snprintf(other, sizeof other, "%s/pipelines-00000000000000bb.glcache", dir);
    snprintf(otherTmp, sizeof otherTmp, "%s/pipelines-00000000000000cc.glcache.tmp", dir);
    snprintf(vk, sizeof vk, "%s/pipelines-00000000000000bb.vkcache", dir);
    snprintf(es, sizeof es, "%s/pipelines-00000000000000bb.glescache", dir);
    snprintf(test, sizeof test, "%s/cache.gl", dir);
    remove(path);
    size_t n = 1;
    bool absent = false;
    CHECK(gl_bincache_read_file(path, GL_BINCACHE_FILE_MAX, &n, &absent) == NULL && absent &&
              n == 0,
          "an absent file");
    GlBinCache c, r;
    three(&c, kDriver);
    size_t len = 0;
    uint8_t *f = gl_bincache_serialize(&c, &len);
    CHECK(gl_bincache_write_file(path, f, len), "written");
    char tmp[300];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    CHECK(!exists(tmp), "no .tmp left");
    uint8_t *back = gl_bincache_read_file(path, GL_BINCACHE_FILE_MAX, &n, &absent);
    CHECK(back && n == len && memcmp(back, f, len) == 0 && !absent, "read back whole");
    gl_bincache_init(&r, kDriver);
    CHECK(gl_bincache_load(&r, back, n, NULL, 0) == GL_BINCACHE_LOADED && r.n == 3, "loaded");
    free(back);
    CHECK(gl_bincache_read_file(path, 8, &n, &absent) == NULL && !absent, "past the size limit");
    gl_bincache_free(&r);
    gl_bincache_free(&c);
    free(f);

    touch(other);
    touch(otherTmp);
    touch(vk);
    touch(es);
    touch(test);
    char log[512];
    const uint32_t d = gl_bincache_drop_others(path, log, sizeof log);
    CHECK(d == 2 && !exists(other) && !exists(otherTmp), "the other sets' files dropped (%u)", d);
    CHECK(strstr(log, "pipelines-00000000000000bb.glcache\n") != NULL, "named: %s", log);
    CHECK(exists(path) && exists(vk) && exists(es) && exists(test),
          "ours, Vulkan's, OpenGL ES's and a test's kept");
    CHECK(gl_bincache_drop_others(test, NULL, 0) == 0 && exists(path),
          "a test's path drops nothing");
    remove(path);
    remove(vk);
    remove(es);
    remove(test);
}

int main(void)
{
    keyTests();
    roundTrip();
    corruptTests();
    driverTests();
    evictTests();
    fileTests();
    if (failures) {
        printf("rhi_gl_bincache: %d failure(s)\n", failures);
        return 1;
    }
    printf("rhi_gl_bincache: ok\n");
    return 0;
}
