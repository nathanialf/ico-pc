/* rhi_gl_bincache_test.c: the OpenGL program cache's file and rules
 * (port/rhi/gl/gl_bincache.c), CPU only:
 *
 *  - the key: one text, stage and link word give one key; another stage,
 *    one byte changed, one byte more, a binding of the text changed (a
 *    layout location) or another link word (another program parameter set
 *    before the link) give another, and the cache finds nothing for it;
 *  - a cache of three entries written and read back whole (keys, formats,
 *    bytes, the run number raised by one), an entry replaced and removed;
 *  - a build change: the file another build wrote is loaded whole, every
 *    entry found by the same key, the build number one more; the same
 *    build: the number kept and nothing to write;
 *  - the entries no build uses any more: one that neither this build nor
 *    the one before used is dropped at the prune, one the build before
 *    used is kept, one found by this build is this build's;
 *  - the format before (build keyed): read once, every entry taken with
 *    the link word of its day and found by this format's key of the same
 *    text, the cache left to be written, the file written from it this
 *    format's; one of another driver dropped;
 *  - the binary formats: an entry of a format the driver lists no more is
 *    dropped; another file's entries merged where not held;
 *  - corrupt files dropped with a reason and nothing kept, never a crash:
 *    every truncation of a good file, every byte of it flipped, then files
 *    sealed whole but wrong inside (the magic, the version, an entry count
 *    past the limit, an entry past the end, a size of zero, bytes after the
 *    last entry, two entries of one key, a zero byte in the driver text)
 *    and 2000 sealed files of random bytes and of a good file's bytes with
 *    a few changed (the parser under fuzz);
 *  - a driver text that changed (another driver, another GPU): the whole
 *    file dropped, the reason naming the line that changed and both values;
 *  - eviction: past the cap the entries used longest ago go first (a tie
 *    to the earliest kept), an entry found this run is kept;
 *  - the file's path from the window's (pipelines-<key>.vkcache to
 *    programs.glcache, programs.glescache, whatever the key) and a test's;
 *    the write (through .tmp) and the read back; an absent file; the files
 *    of the name before listed beside it, nothing else.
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
                              "25.0.7-2\n4.50\nOpenGL";
static const char kDriver2[] = "Mesa\nllvmpipe (LLVM 20.1.0, 256 bits)\n4.5 (Core Profile) Mesa "
                               "25.0.7-2\n4.50\nOpenGL";
static const char kBuild[] = "abc1234";
/* a link word (gl_bincache_link of one parameter) */
#define LINK 0x1234abcdu

static uint32_t s_rand = 12345u;

static uint32_t rnd(void)
{
    s_rand = s_rand * 1664525u + 1013904223u;
    return s_rand >> 8;
}

static GlBinKey keyOf(const char *text, uint32_t stage)
{
    return gl_bincache_key(stage, LINK, text, strlen(text));
}

/* a cache with three entries of the given driver text */
static bool sameKey(const GlBinKey *a, const GlBinKey *b)
{
    return a->h1 == b->h1 && a->h2 == b->h2 && a->len == b->len && a->stage == b->stage &&
           a->link == b->link;
}

static void three(GlBinCache *c, const char *driver)
{
    static const uint8_t a[5] = {1, 2, 3, 4, 5};
    static const uint8_t b[3] = {9, 8, 7};
    static const uint8_t d[1] = {42};
    gl_bincache_init(c, driver, kBuild);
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
    /* a binding is a layout qualifier of the text: changed, another key */
    const GlBinKey b0 = keyOf("layout(location = 0) in vec4 c;\nvoid main() {}", FS);
    const GlBinKey b1 = keyOf("layout(location = 1) in vec4 c;\nvoid main() {}", FS);
    CHECK(b0.len == b1.len && (b0.h1 != b1.h1 || b0.h2 != b1.h2) && !sameKey(&b0, &b1),
          "a binding changed, another key");
    /* the program parameters set before the link: another set, another key */
    static const uint32_t sep[] = {0x8258u, 1u}, sepOff[] = {0x8258u, 0u};
    static const uint32_t both[] = {0x8258u, 1u, 0x8257u, 1u},
                          swapped[] = {0x8257u, 1u, 0x8258u, 1u};
    CHECK(gl_bincache_link(sep, 1) == gl_bincache_link(sep, 1), "one set, one link word");
    CHECK(gl_bincache_link(sep, 1) != gl_bincache_link(sepOff, 1), "a value changed");
    CHECK(gl_bincache_link(sep, 1) != gl_bincache_link(both, 2), "a parameter more");
    CHECK(gl_bincache_link(both, 2) != gl_bincache_link(swapped, 2), "another order");
    CHECK(gl_bincache_link(both, 2) == gl_bincache_link_first(), "the format before's link word");
    const char *t = "void main() {}";
    const GlBinKey l0 = gl_bincache_key(VS, gl_bincache_link(sep, 1), t, strlen(t));
    const GlBinKey l1 = gl_bincache_key(VS, gl_bincache_link(both, 2), t, strlen(t));
    CHECK(!sameKey(&l0, &l1) && l0.h1 == l1.h1, "another link word, another key of one text");
    GlBinCache held;
    gl_bincache_init(&held, kDriver, kBuild);
    static const uint8_t bin[2] = {1, 2};
    CHECK(gl_bincache_put(&held, &l0, 1u, bin, sizeof bin), "put");
    CHECK(gl_bincache_find(&held, &l0) != NULL && gl_bincache_find(&held, &l1) == NULL,
          "a program linked with other parameters is not found");
    CHECK(gl_bincache_find(&held, &b0) == NULL, "another text is not found");
    gl_bincache_free(&held);
}

static void roundTrip(void)
{
    GlBinCache c, r;
    three(&c, kDriver);
    c.run = 7;
    size_t n = 0;
    uint8_t *f = gl_bincache_serialize(&c, &n);
    CHECK(f && n > RHI_CACHE_SEAL_BYTES, "serialized (%zu bytes)", n);
    gl_bincache_init(&r, kDriver, kBuild);
    char why[400];
    CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_LOADED, "loaded: %s", why);
    CHECK(r.n == 3 && r.bytes == 9 && r.run == 8 && !r.dirty,
          "three entries, 9 bytes, run 8 "
          "(%u, %llu, %u)",
          r.n, (unsigned long long)r.bytes, r.run);
    CHECK(r.build == 0 && r.fileVersion == GL_BINCACHE_VERSION && strcmp(r.fileBuild, kBuild) == 0,
          "the same build: its number kept (%u), the file's build \"%s\"", r.build, r.fileBuild);
    for (uint32_t i = 0; i < c.n && i < r.n; i++) {
        CHECK(sameKey(&c.e[i].key, &r.e[i].key) && r.e[i].key.link == LINK &&
                  c.e[i].format == r.e[i].format && c.e[i].size == r.e[i].size &&
                  memcmp(c.e[i].bytes, r.e[i].bytes, c.e[i].size) == 0 && r.e[i].lastRun == 1,
              "entry %u read back whole", i);
    }
    GlBinKey k = keyOf("void main() {}", FS);
    const GlBinEntry *e = gl_bincache_find(&r, &k);
    CHECK(e && e->size == 3 && e->bytes[0] == 9 && e->lastRun == 8, "found, marked used by run 8");
    CHECK(!r.dirty, "found by the build that wrote it: nothing to write");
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
    gl_bincache_init(&r, kDriver, kBuild);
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
        gl_bincache_init(&r, kDriver, kBuild);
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
        gl_bincache_init(&r, kDriver, kBuild);
        CHECK(gl_bincache_load(&r, g, n, NULL, 0) == GL_BINCACHE_CORRUPT && r.n == 0,
              "byte %zu flipped", i);
        gl_bincache_free(&r);
    }
    /* sealed whole, wrong inside (offsets: gl_bincache.c's layout) */
    const size_t dlen = strlen(kDriver), e0 = 32 + dlen + strlen(kBuild);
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
    put32(g + e0 + 40, 0u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "a size of zero", "size");
    free(h);
    memcpy(g, f, body);
    put32(g + e0 + 36, 5u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "an entry of a build after the file's", "after the file's");
    free(h);
    memcpy(g, f, body);
    put32(g + 28, GL_BINCACHE_BUILD_MAX + 1u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "the build text past the limit", "limits");
    free(h);
    memcpy(g, f, body);
    put32(g + e0 + 40, 0x7fffffffu);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "a size past the file", "size");
    free(h);
    memcpy(g, f, body);
    put32(g + 12, 2u);
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "bytes after the last entry", "after its last entry");
    free(h);
    memcpy(g, f, body);
    g[32 + 3] = '\0';
    h = sealed(g, body, &m);
    expectCorrupt(h, m, "a zero byte in the driver text", "zero byte");
    free(h);
    {
        /* two entries of one key: the second entry's key made the first's */
        const size_t e1 = e0 + 44 + 5;
        memcpy(g, f, body);
        memcpy(g + e1, g + e0, 28);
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
            if (len >= 12 && t % 8 == 0) {
                put32(g + 8, 1u + (uint32_t)(t / 8 % 2)); /* either format's reader */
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
        gl_bincache_init(&r, kDriver, kBuild);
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
    gl_bincache_init(&r, kDriver2, kBuild);
    char why[400] = "";
    CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_DRIVER && r.n == 0,
          "another renderer: dropped");
    CHECK(strstr(why, "GL_RENDERER was \"llvmpipe (LLVM 19.1.7, 256 bits)\", now \"llvmpipe (LLVM "
                      "20.1.0, 256 bits)\"") == why,
          "the reason names the line: %s", why);
    gl_bincache_free(&r);
    /* the driver updated (its version line), another GPU's driver (its
       vendor line), the other profile: each drops the file whole */
    static const char *const kOther[3] = {
        ("Mesa\nllvmpipe (LLVM 19.1.7, 256 bits)\n4.5 (Core Profile) Mesa "
         "25.1.0\n4.50\nOpenGL"),
        ("Qualcomm\nllvmpipe (LLVM 19.1.7, 256 bits)\n4.5 (Core Profile) Mesa "
         "25.0.7-2\n4.50\nOpenGL"),
        ("Mesa\nllvmpipe (LLVM 19.1.7, 256 bits)\n4.5 (Core Profile) Mesa "
         "25.0.7-2\n4.50\nOpenGL ES")};
    static const char *const kLine[3] = {"GL_VERSION was", "GL_VENDOR was", "the profile was"};
    for (int i = 0; i < 3; i++) {
        gl_bincache_init(&r, kOther[i], kBuild);
        CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_DRIVER && r.n == 0 &&
                  strstr(why, kLine[i]) == why,
              "driver text %d: %s", i, why);
        gl_bincache_free(&r);
    }
    free(f);
    gl_bincache_free(&c);
}

/* A build change is no reason to drop anything: the file another build
   wrote is loaded whole and every entry found by the same key. */
static void buildTests(void)
{
    GlBinCache c, r;
    three(&c, kDriver);
    c.run = 3;
    size_t n = 0;
    uint8_t *f = gl_bincache_serialize(&c, &n);
    gl_bincache_init(&r, kDriver, "abc123X-next-build");
    char why[400] = "";
    const GlBinLoad got = gl_bincache_load(&r, f, n, why, sizeof why);
    CHECK(got == GL_BINCACHE_LOADED && r.n == 3 && r.bytes == 9,
          "another build's file loaded whole (%d, %u entries: %s)", (int)got, r.n, why);
    CHECK(r.build == 1 && strcmp(r.fileBuild, kBuild) == 0 && !r.dirty,
          "the build number one more (%u), the file's build \"%s\"", r.build, r.fileBuild);
    const char *const text[3] = {"void main() {}", "void main() {}",
                                 "#version 320 es\nvoid main() {}"};
    const uint32_t stage[3] = {VS, FS, FS};
    for (int i = 0; i < 2; i++) {
        const GlBinKey k = keyOf(text[i], stage[i]);
        const GlBinEntry *e = gl_bincache_find(&r, &k);
        CHECK(e && e->build == 1, "entry %d found by the next build, marked its own", i);
    }
    CHECK(r.dirty, "a first use by this build is written");
    /* a shader the next build changed: its old entry is not found */
    const GlBinKey changed = keyOf("void main() { }", VS);
    CHECK(gl_bincache_find(&r, &changed) == NULL, "a changed text finds nothing");
    /* the third entry: not used by build 1; kept through it, dropped by the
       build after unless used */
    uint64_t freed = 7;
    CHECK(gl_bincache_prune(&r, &freed) == 0 && freed == 0 && r.n == 3,
          "what the build before used is kept");
    free(f);
    f = gl_bincache_serialize(&r, &n);
    gl_bincache_free(&r);
    gl_bincache_init(&r, kDriver, "abc123Y-the-build-after");
    CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_LOADED && r.build == 2 &&
              r.n == 3,
          "the build after: %s", why);
    GlBinKey k = keyOf(text[0], stage[0]);
    CHECK(gl_bincache_find(&r, &k) != NULL, "entry 0 used by the build after");
    CHECK(gl_bincache_prune(&r, &freed) == 1 && freed == 1 && r.n == 2 && r.bytes == 8 && r.dirty,
          "the entry two builds left unused is dropped (%llu bytes, %u left)",
          (unsigned long long)freed, r.n);
    k = keyOf(text[2], stage[2]);
    CHECK(gl_bincache_find(&r, &k) == NULL, "the dropped entry is gone");
    k = keyOf(text[1], stage[1]);
    CHECK(gl_bincache_find(&r, &k) != NULL, "what the build before used is still held");
    CHECK(gl_bincache_prune(&r, NULL) == 0, "nothing more to drop");
    /* many builds on: nothing of builds long gone is left */
    free(f);
    f = gl_bincache_serialize(&r, &n);
    gl_bincache_free(&r);
    for (int b = 0; b < 3; b++) {
        char name[32];
        snprintf(name, sizeof name, "later-%d", b);
        gl_bincache_init(&r, kDriver, name);
        CHECK(gl_bincache_load(&r, f, n, NULL, 0) == GL_BINCACHE_LOADED, "later build %d", b);
        (void)gl_bincache_prune(&r, NULL);
        free(f);
        r.dirty = true;
        f = gl_bincache_serialize(&r, &n);
        if (b < 2) {
            gl_bincache_free(&r);
        }
    }
    CHECK(r.n == 0 && r.bytes == 0 && r.build == 5, "unused for builds: none left (%u, build %u)",
          r.n, r.build);
    gl_bincache_free(&r);
    free(f);
    gl_bincache_free(&c);
}

static void put64(uint8_t *o, uint64_t v)
{
    for (int i = 0; i < 8; i++) {
        o[i] = (uint8_t)(v >> (8 * i));
    }
}

/* a file of the format before (gl_bincache.h): the build the sixth line of
   its driver text, entries without a link word or a build number */
static uint8_t *firstFormat(const char *driver5, const char *build, const GlBinKey *keys,
                            const uint8_t *const *bins, const uint32_t *sizes, uint32_t count,
                            size_t *n)
{
    char driver[GL_BINCACHE_DRIVER_MAX + 1];
    snprintf(driver, sizeof driver, "%s\n%s", driver5, build);
    const size_t dlen = strlen(driver);
    uint8_t *b = malloc(24 + dlen + (size_t)count * (36 + 64));
    memcpy(b, "ICOGLBIN", 8);
    put32(b + 8, 1u);
    put32(b + 12, count);
    put32(b + 16, 41u); /* the run */
    put32(b + 20, (uint32_t)dlen);
    memcpy(b + 24, driver, dlen);
    size_t at = 24 + dlen;
    for (uint32_t i = 0; i < count; i++) {
        put64(b + at, keys[i].h1);
        put64(b + at + 8, keys[i].h2);
        put32(b + at + 16, keys[i].len);
        put32(b + at + 20, keys[i].stage);
        put32(b + at + 24, 0x8740u + i);
        put32(b + at + 28, 40u);
        put32(b + at + 32, sizes[i]);
        memcpy(b + at + 36, bins[i], sizes[i]);
        at += 36 + sizes[i];
    }
    uint8_t *f = sealed(b, at, n);
    free(b);
    return f;
}

static void firstFormatTests(void)
{
    /* the keys as the format before made them: the same hashes of the text
       and the stage (the link word is not in the file) */
    const uint32_t link = gl_bincache_link_first();
    const char *const text[2] = {"void main() { gl_Position = vec4(0.0); }", "void main() {}"};
    const GlBinKey keys[2] = {gl_bincache_key(VS, link, text[0], strlen(text[0])),
                              gl_bincache_key(FS, link, text[1], strlen(text[1]))};
    static const uint8_t a[4] = {1, 2, 3, 4}, b[2] = {8, 9};
    const uint8_t *const bins[2] = {a, b};
    const uint32_t sizes[2] = {4, 2};
    size_t n = 0;
    uint8_t *f = firstFormat(kDriver, "v0-old-build", keys, bins, sizes, 2, &n);
    GlBinCache r;
    gl_bincache_init(&r, kDriver, kBuild);
    char why[400] = "";
    const GlBinLoad got = gl_bincache_load(&r, f, n, why, sizeof why);
    CHECK(got == GL_BINCACHE_LOADED && r.n == 2 && r.bytes == 6,
          "the format before read (%d, %u entries: %s)", (int)got, r.n, why);
    CHECK(r.fileVersion == GL_BINCACHE_VERSION_BUILD_KEYED &&
              strcmp(r.fileBuild, "v0-old-build") == 0 && r.build == 1 && r.run == 42 && r.dirty,
          "its build \"%s\", build number %u, run %u, to be written", r.fileBuild, r.build, r.run);
    for (int i = 0; i < 2; i++) {
        const GlBinEntry *e = gl_bincache_find(&r, &keys[i]);
        CHECK(e && e->size == sizes[i] && memcmp(e->bytes, bins[i], sizes[i]) == 0 &&
                  e->format == 0x8740u + (uint32_t)i,
              "entry %d found by this format's key of the same text", i);
    }
    /* linked with other parameters than the format before's: not found */
    const GlBinKey other = gl_bincache_key(VS, link + 1u, text[0], strlen(text[0]));
    CHECK(gl_bincache_find(&r, &other) == NULL, "another link word finds nothing of it");
    /* written again: this format, read back whole by the same build */
    size_t m = 0;
    uint8_t *g = gl_bincache_serialize(&r, &m);
    GlBinCache again;
    gl_bincache_init(&again, kDriver, kBuild);
    CHECK(gl_bincache_load(&again, g, m, why, sizeof why) == GL_BINCACHE_LOADED && again.n == 2 &&
              again.fileVersion == GL_BINCACHE_VERSION && !again.dirty && again.build == 1,
          "written as this format: %s", why);
    gl_bincache_free(&again);
    free(g);
    gl_bincache_free(&r);
    /* another driver's: dropped whole, the reason naming the line */
    gl_bincache_init(&r, kDriver2, kBuild);
    CHECK(gl_bincache_load(&r, f, n, why, sizeof why) == GL_BINCACHE_DRIVER && r.n == 0 &&
              strstr(why, "GL_RENDERER was") == why,
          "the format before of another driver: %s", why);
    gl_bincache_free(&r);
    /* every truncation and every flipped byte of it: dropped, no crash */
    uint8_t *h = malloc(n);
    for (size_t cut = 1; cut < n; cut++) {
        gl_bincache_init(&r, kDriver, kBuild);
        CHECK(gl_bincache_load(&r, f, cut, NULL, 0) == GL_BINCACHE_CORRUPT && r.n == 0,
              "the format before cut at %zu", cut);
        gl_bincache_free(&r);
    }
    for (size_t i = 0; i < n; i++) {
        memcpy(h, f, n);
        h[i] ^= 0x5a;
        gl_bincache_init(&r, kDriver, kBuild);
        CHECK(gl_bincache_load(&r, h, n, NULL, 0) == GL_BINCACHE_CORRUPT && r.n == 0,
              "the format before, byte %zu flipped", i);
        gl_bincache_free(&r);
    }
    free(h);
    free(f);
}

static void formatAndMergeTests(void)
{
    GlBinCache c, d;
    three(&c, kDriver); /* formats 0x8740, 0x8740, 7 */
    c.dirty = false;
    static const uint32_t listed[2] = {0x8740u, 0x9999u};
    CHECK(gl_bincache_keep_formats(&c, listed, 2) == 1 && c.n == 2 && c.bytes == 8 && c.dirty,
          "the entry of a format not listed dropped (%u left)", c.n);
    GlBinKey k = keyOf("#version 320 es\nvoid main() {}", FS);
    CHECK(gl_bincache_find(&c, &k) == NULL, "it is gone");
    CHECK(gl_bincache_keep_formats(&c, listed, 2) == 0, "the listed ones kept");
    three(&d, kDriver);
    d.build = 4;
    c.build = 4;
    c.dirty = false;
    uint32_t held = 0;
    CHECK(gl_bincache_merge(&c, &d, &held) == 1 && held == 2 && c.n == 3 && c.bytes == 9 && c.dirty,
          "one entry merged, two held already (%u)", held);
    CHECK(c.e[c.n - 1u].build == 3, "a merged entry is the build before's (%u)",
          c.e[c.n - 1u].build);
    CHECK(gl_bincache_find(&c, &k) != NULL, "the merged entry found");
    gl_bincache_free(&d);
    gl_bincache_free(&c);
}

static void evictTests(void)
{
    GlBinCache c;
    gl_bincache_init(&c, kDriver, kBuild);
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
              strcmp(out, "/p/programs.glcache") == 0,
          "OpenGL's name: %s", out);
    CHECK(gl_bincache_path("/p/pipelines-fedcba9876543210.vkcache", false, out, sizeof out) &&
              strcmp(out, "/p/programs.glcache") == 0,
          "another shader set, the same name: %s", out);
    CHECK(gl_bincache_path("C:\\p\\pipelines-0123456789abcdef.vkcache", true, out, sizeof out) &&
              strcmp(out, "C:\\p\\programs.glescache") == 0,
          "OpenGL ES's name: %s", out);
    CHECK(gl_bincache_path("pipelines-0123456789abcdef.vkcache", true, out, sizeof out) &&
              strcmp(out, "programs.glescache") == 0,
          "no folder: %s", out);
    CHECK(gl_bincache_path("t/cache.bin", true, out, sizeof out) &&
              strcmp(out, "t/cache.bin.gles") == 0,
          "a test's name: %s", out);
    CHECK(!gl_bincache_path("/p/pipelines-0123456789abcdef.vkcache", false, out, 12) && !out[0],
          "too long");
    CHECK(!gl_bincache_path("", false, out, sizeof out), "no path");

    const char *dir = "rhi_gl_bincache_test.d";
    (void)MKDIR(dir);
    char path[256], other[256], otherTmp[256], vk[256], es[256], test[256];
    snprintf(path, sizeof path, "%s/programs.glcache", dir);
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
    gl_bincache_init(&r, kDriver, kBuild);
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
    char log[1024];
    const uint32_t d = gl_bincache_old_names(path, log, sizeof log);
    char want[300];
    snprintf(want, sizeof want, "%s\n", other);
    CHECK(d == 2 && strstr(log, want) != NULL, "the files of the name before listed (%u): %s", d,
          log);
    snprintf(want, sizeof want, "%s\n", otherTmp);
    CHECK(strstr(log, want) != NULL, "and their .tmp: %s", log);
    CHECK(strstr(log, "vkcache") == NULL && strstr(log, "glescache") == NULL &&
              strstr(log, "cache.gl") == NULL && strstr(log, "programs") == NULL,
          "not ours, Vulkan's, OpenGL ES's or a test's: %s", log);
    CHECK(exists(other) && exists(otherTmp) && exists(path), "listed, not removed");
    CHECK(gl_bincache_old_names(path, NULL, 0) == 2, "counted without a buffer");
    CHECK(gl_bincache_old_names(test, log, sizeof log) == 0 && !log[0],
          "a test's path has no files of a name before");
    remove(other);
    remove(otherTmp);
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
    buildTests();
    firstFormatTests();
    formatAndMergeTests();
    evictTests();
    fileTests();
    if (failures) {
        printf("rhi_gl_bincache: %d failure(s)\n", failures);
        return 1;
    }
    printf("rhi_gl_bincache: ok\n");
    return 0;
}
