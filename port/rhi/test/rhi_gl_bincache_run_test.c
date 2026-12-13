/* rhi_gl_bincache_run_test.c: the OpenGL program cache (port/rhi/gl/
 * gl_binprog.c, gl_bincache.c) on a real driver, run after run in one
 * process, each run a device of its own (rhi_init to rhi_shutdown) with the
 * cache path set (rhi_set_pipeline_cache_path):
 *
 *   rhi_gl_bincache_run_test <cache path>
 *
 * Each run makes the same four shaders (two vertex, two fragment; one
 * vertex shader with RhiShaderDesc.later) and three pipelines of them, draws
 * each pipeline's triangle over an 8 x 8 target and reads the three back.
 * On OpenGL ES two of the pipelines pair stages whose varyings differ, so
 * the backend links a padded program for each (gl_pipeline.c
 * gl_es_pair_programs): six programs there, four on desktop OpenGL.
 *  1. no file: every program compiled and kept (misses = the programs,
 *     hits 0), the file written;
 *  2. the next start: every program loaded from the file (hits = the
 *     programs, misses 0), the same bytes drawn;
 *  3. the same on a window with the wait hooks set, so the programs go
 *     through the compile thread and the after-the-start thread
 *     (gl_compile.c): hits = the programs, misses 0, the same bytes;
 *  4. one entry's binary damaged in the file (the file's seal made again,
 *     so only the driver can tell): that binary refused by the driver and
 *     its program compiled instead (refused 1, hits one less, misses 1), the
 *     same bytes;
 *  5. the next start: the replaced entry loaded again (hits = the
 *     programs, refused 0);
 *  6. the file as another build wrote it (its build text changed, sealed
 *     again): every program still loaded (hits = the programs, misses 0),
 *     the same bytes, the file written with this build's marks;
 *  7. one fragment shader's text changed (another colour): its programs
 *     compiled, never the kept binary of the text before (misses at least
 *     1, the others loaded, none refused), the first pipeline's picture
 *     changed and the other two's the same;
 *  8. the text before again: every program loaded (the entry of the text
 *     before was kept), the first run's bytes;
 *  9. the format and the name before: the file rewritten as format 1
 *     (keyed by the build as well, by this test's own writer) under
 *     pipelines-<key>.glcache / .glescache in a folder of its own, the
 *     path the window's pipelines-<key>.vkcache: every program loaded from
 *     it (read once: the same key of the same text, the link word of its
 *     day, which is still the backend's), programs.glcache / .glescache
 *     written, the old file and a stray .tmp of its name removed;
 * 10. the file as written two builds ago: the programs this run uses are
 *     loaded and kept, the entries no build used since (run 7's) dropped at
 *     the write (pruned = the rest);
 * 11. the next start: the file holds this run's programs alone.
 * Every run but the fourth with the debug output on and no error from it.
 * ICO_RHI_BACKEND=opengles (or gles) runs it on the OpenGL ES profile
 * (ctest rhi_gles_bincache_run), else desktop OpenGL (rhi_gl_bincache_run).
 * Exit 0 passed, 1 failed, 77 no OpenGL device (the first run's rhi_init). */
#include "gl/gl_bincache.h"
#include "gl/rhi_gl.h"
#include "rhi.h"
#include "rhi_cache_seal.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TW = 8, TH = 8, NPIPE = 3 };

static const char *s_backend = "opengl";
static bool s_es;
static int s_fail;

#define FAIL(...)                                                                                  \
    do {                                                                                           \
        printf("FAIL: " __VA_ARGS__);                                                              \
        printf("\n");                                                                              \
        s_fail++;                                                                                  \
    } while (0)

/* vs_a: colour at 0 and coordinates at 1; vs_b (later): colour at 0 only;
   fs_a: colour at 0; fs_b: colour at 0 and coordinates at 1 */
static const char kVsADesk[] =
    "#version 430\n"
    "layout(location = 0) out vec4 c;\n"
    "layout(location = 1) out vec2 uv;\n"
    "void main()\n"
    "{\n"
    "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
    "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
    "    c = vec4(p[gl_VertexID] * 0.25 + 0.5, 0.3, 1.0);\n"
    "    uv = p[gl_VertexID] * 0.5 + 0.5;\n"
    "}\n";
static const char kVsBDesk[] =
    "#version 430\n"
    "layout(location = 0) out vec4 c;\n"
    "void main()\n"
    "{\n"
    "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
    "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
    "    c = vec4(0.9, p[gl_VertexID].yx * 0.2 + 0.5, 1.0);\n"
    "}\n";
static const char kFsADesk[] = "#version 430\n"
                               "layout(location = 0) in vec4 c;\n"
                               "layout(location = 0) out vec4 o;\n"
                               "void main()\n"
                               "{\n"
                               "    o = c;\n"
                               "}\n";
static const char kFsBDesk[] = "#version 430\n"
                               "layout(location = 0) in vec4 c;\n"
                               "layout(location = 1) in vec2 uv;\n"
                               "layout(location = 0) out vec4 o;\n"
                               "void main()\n"
                               "{\n"
                               "    o = vec4(c.r * uv.x, uv.y, c.b, 1.0);\n"
                               "}\n";
static const char kVsAEs[] =
    "#version 320 es\n"
    "layout(location = 0) out highp vec4 c;\n"
    "layout(location = 1) out highp vec2 uv;\n"
    "void main()\n"
    "{\n"
    "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
    "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
    "    c = vec4(p[gl_VertexID] * 0.25 + 0.5, 0.3, 1.0);\n"
    "    uv = p[gl_VertexID] * 0.5 + 0.5;\n"
    "}\n";
static const char kVsBEs[] =
    "#version 320 es\n"
    "layout(location = 0) out highp vec4 c;\n"
    "void main()\n"
    "{\n"
    "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
    "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
    "    c = vec4(0.9, p[gl_VertexID].yx * 0.2 + 0.5, 1.0);\n"
    "}\n";
static const char kFsAEs[] = "#version 320 es\n"
                             "precision highp float;\n"
                             "layout(location = 0) in highp vec4 c;\n"
                             "layout(location = 0) out highp vec4 o;\n"
                             "void main()\n"
                             "{\n"
                             "    o = c;\n"
                             "}\n";
static const char kFsBEs[] = "#version 320 es\n"
                             "precision highp float;\n"
                             "layout(location = 0) in highp vec4 c;\n"
                             "layout(location = 1) in highp vec2 uv;\n"
                             "layout(location = 0) out highp vec4 o;\n"
                             "void main()\n"
                             "{\n"
                             "    o = vec4(c.r * uv.x, uv.y, c.b, 1.0);\n"
                             "}\n";

/* fs_a with another colour (run 7): the same name, the same interface */
static const char kFsA2Desk[] = "#version 430\n"
                                "layout(location = 0) in vec4 c;\n"
                                "layout(location = 0) out vec4 o;\n"
                                "void main()\n"
                                "{\n"
                                "    o = vec4(c.b, c.r, c.g, 1.0);\n"
                                "}\n";
static const char kFsA2Es[] = "#version 320 es\n"
                              "precision highp float;\n"
                              "layout(location = 0) in highp vec4 c;\n"
                              "layout(location = 0) out highp vec4 o;\n"
                              "void main()\n"
                              "{\n"
                              "    o = vec4(c.b, c.r, c.g, 1.0);\n"
                              "}\n";
/* run 7's switch: fs_a's other text */
static bool s_changed;

static RhiShader shader(RhiShaderStage stage, const char *text, const char *name, bool later)
{
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = stage;
    d.bytecode = text;
    d.bytecodeSize = strlen(text);
    d.entryPoint = "main";
    d.debugName = name;
    d.later = later;
    return rhi_create_shader(&d);
}

static RhiPipeline pipeline(RhiShader vs, RhiShader fs, const char *name)
{
    RhiPipelineDesc pd;
    memset(&pd, 0, sizeof(pd));
    pd.vertex = vs;
    pd.fragment = fs;
    pd.topology = RHI_TOPO_TRIANGLE_LIST;
    pd.cullNone = true;
    pd.blend[0].writeMask = 0xF;
    pd.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    pd.colorCount = 1;
    pd.debugName = name;
    return rhi_create_pipeline(&pd);
}

/* the window's hooks for the window run */
static void pump(void *ctx, const char *what, uint64_t heldNs)
{
    (void)ctx;
    (void)what;
    (void)heldNs;
    if (SDL_IsMainThread()) {
        SDL_PumpEvents();
    }
}

static void stalled(void *ctx, const char *what, uint64_t heldNs)
{
    (void)ctx;
    (void)heldNs;
    printf("stalled hook: %s\n", what ? what : "?");
}

static void made(void *ctx)
{
    (void)ctx;
}

/* one run: a device, the shaders, the pipelines, the draws read back into
   px (NPIPE targets of TW x TH RGBA8), the cache saved, the device ended;
   false when the device did not start (the reason logged) */
static bool runOnce(const char *path, SDL_Window *win, bool debug, uint8_t *px, RhiGlBinCounts *out)
{
    if (!rhi_create_backend(s_backend)) {
        printf("no backend %s in this build\n", s_backend);
        return false;
    }
    rhi_set_pipeline_cache_path(path);
    RhiDeviceDesc dd = {win, false, debug, "rhi_gl_bincache_run_test", NULL};
    if (!rhi_init(&dd)) {
        return false;
    }
    const RhiShader vsA =
        shader(RHI_STAGE_VERTEX, s_es ? kVsAEs : kVsADesk, "bincache vs_a", false);
    const RhiShader vsB = shader(RHI_STAGE_VERTEX, s_es ? kVsBEs : kVsBDesk, "bincache vs_b", true);
    const RhiShader fsA = shader(
        RHI_STAGE_FRAGMENT, s_changed ? (s_es ? kFsA2Es : kFsA2Desk) : (s_es ? kFsAEs : kFsADesk),
        "bincache fs_a", false);
    const RhiShader fsB =
        shader(RHI_STAGE_FRAGMENT, s_es ? kFsBEs : kFsBDesk, "bincache fs_b", false);
    RhiPipeline p[NPIPE] = {pipeline(vsA, fsA, "bincache a+a"), pipeline(vsA, fsB, "bincache a+b"),
                            pipeline(vsB, fsB, "bincache b+b")};
    RhiTexture t[NPIPE];
    for (int i = 0; i < NPIPE; i++) {
        t[i] = rhi_create_texture(&(RhiTextureDesc){TW, TH, 1, RHI_FMT_RGBA8_UNORM,
                                                    RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                    "bincache target", 0});
        if (!p[i].id || !t[i].id) {
            FAIL("pipeline %d or its target not made (shaders %u %u %u %u)", i, vsA.id, vsB.id,
                 fsA.id, fsB.id);
        }
    }
    memset(px, 0, (size_t)NPIPE * TW * TH * 4);
    if (!s_fail) {
        rhi_wait_frame();
        RhiCommandList cl = rhi_begin_commands();
        for (int i = 0; i < NPIPE; i++) {
            RhiTextureBarrier to = {t[i], RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
            rhi_cmd_barrier(cl, &to, 1);
            RhiRenderPassDesc rp;
            memset(&rp, 0, sizeof(rp));
            rp.color[0].texture = t[i];
            rp.color[0].load = RHI_LOAD_CLEAR;
            rp.colorCount = 1;
            rp.width = TW;
            rp.height = TH;
            rhi_cmd_begin_render_pass(cl, &rp);
            rhi_cmd_set_viewport(cl, &(RhiViewport){0.0f, 0.0f, (float)TW, (float)TH, 0.0f, 1.0f});
            rhi_cmd_set_scissor(cl, &(RhiRect){0, 0, TW, TH});
            rhi_cmd_set_pipeline(cl, p[i]);
            rhi_cmd_draw(cl, 3, 0, 1);
            rhi_cmd_end_render_pass(cl);
            RhiTextureBarrier back = {t[i], RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
            rhi_cmd_barrier(cl, &back, 1);
        }
        rhi_end_commands(cl);
        rhi_submit(cl);
        for (int i = 0; i < NPIPE; i++) {
            uint32_t pitch = 0;
            if (!rhi_readback_texture(t[i], RHI_ASPECT_COLOR, px + (size_t)i * TW * TH * 4,
                                      TW * TH * 4, &pitch) ||
                pitch != TW * 4) {
                FAIL("target %d not read back (pitch %u)", i, pitch);
            }
        }
    }
    if (!rhi_pipeline_cache_save()) {
        FAIL("rhi_pipeline_cache_save: the file does not hold the cache");
    }
    for (int i = 0; i < NPIPE; i++) {
        rhi_destroy_pipeline(p[i]);
        rhi_destroy_texture(t[i]);
    }
    rhi_destroy_shader(vsA);
    rhi_destroy_shader(vsB);
    rhi_destroy_shader(fsA);
    rhi_destroy_shader(fsB);
    rhi_wait_idle();
    rhi_shutdown();
    rhi_gl_bincache_counts(out);
    return true;
}

static void expect(const char *run, const RhiGlBinCounts *c, uint32_t loaded, uint32_t hits,
                   uint32_t misses, uint32_t refused)
{
    printf("%s: %u entries loaded, %u loaded from the cache, %u compiled, %u refused, %u not "
           "kept, %u writes (%llu bytes)\n",
           run, c->loaded, c->hits, c->misses, c->refused, c->notKept, c->writes,
           (unsigned long long)c->written);
    if (c->loaded != loaded || c->hits != hits || c->misses != misses || c->refused != refused ||
        c->notKept != 0) {
        FAIL("%s: expected %u entries loaded, %u from the cache, %u compiled, %u refused, 0 not "
             "kept",
             run, loaded, hits, misses, refused);
    }
}

static void samePicture(const char *run, const uint8_t *a, const uint8_t *b)
{
    const size_t n = (size_t)NPIPE * TW * TH * 4;
    size_t bad = 0;
    for (size_t i = 0; i < n; i++) {
        bad += a[i] != b[i];
    }
    if (bad) {
        FAIL("%s: %zu bytes of the three targets differ from the first run's", run, bad);
    }
}

static void debugClean(const char *run)
{
    if (rhi_gl_debug_error_count()) {
        FAIL("%s: %u debug output error(s)", run, rhi_gl_debug_error_count());
    }
}

/* the file into c (gl_bincache.c's own reader: the driver text is the
   file's, the build's text as given) */
static bool loadFile(const char *file, const char *build, GlBinCache *c)
{
    size_t n = 0;
    bool absent = false;
    uint8_t *data = gl_bincache_read_file(file, GL_BINCACHE_FILE_MAX, &n, &absent);
    if (!data || n < 32) {
        free(data);
        return false;
    }
    const uint32_t dlen = (uint32_t)data[24] | ((uint32_t)data[25] << 8) |
                          ((uint32_t)data[26] << 16) | ((uint32_t)data[27] << 24);
    char driver[GL_BINCACHE_DRIVER_MAX + 1];
    if (dlen > GL_BINCACHE_DRIVER_MAX || 32u + dlen > n) {
        free(data);
        return false;
    }
    memcpy(driver, data + 32, dlen);
    driver[dlen] = '\0';
    gl_bincache_init(c, driver, build);
    const bool loaded = gl_bincache_load(c, data, n, NULL, 0) == GL_BINCACHE_LOADED && c->n > 0;
    free(data);
    if (!loaded) {
        gl_bincache_free(c);
    }
    return loaded;
}

static bool writeCache(const char *file, const GlBinCache *c)
{
    size_t n = 0;
    uint8_t *out = gl_bincache_serialize(c, &n);
    const bool ok = out && gl_bincache_write_file(file, out, n);
    free(out);
    return ok;
}

/* the file's first entry's binary changed in its middle, the file sealed
   again */
static bool damage(const char *file)
{
    GlBinCache c;
    if (!loadFile(file, "the test", &c)) {
        return false;
    }
    GlBinEntry *e = &c.e[0];
    for (uint32_t i = e->size / 2u; i < e->size / 2u + 16u && i < e->size; i++) {
        e->bytes[i] ^= 0xA5u;
    }
    printf("damaged: the binary of the first entry (%u bytes, format 0x%x), 16 bytes from its "
           "middle\n",
           e->size, e->format);
    const bool ok = writeCache(file, &c);
    gl_bincache_free(&c);
    return ok;
}

/* the file as a build of the given text wrote it, `ahead` builds before
   this one beyond the first (0: the build before this one; 1: two builds
   ago, with no entry used since): sealed again; the entries it holds */
static uint32_t asBuild(const char *file, const char *build, uint32_t ahead)
{
    GlBinCache c;
    if (!loadFile(file, build, &c)) {
        return 0;
    }
    /* the load took the file for another build's and counted one build on */
    c.build = c.build - 1u + ahead;
    const uint32_t n = c.n;
    const bool ok = writeCache(file, &c);
    gl_bincache_free(&c);
    return ok ? n : 0;
}

static void put32(uint8_t *o, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        o[i] = (uint8_t)(v >> (8 * i));
    }
}

static void put64(uint8_t *o, uint64_t v)
{
    put32(o, (uint32_t)v);
    put32(o + 4, (uint32_t)(v >> 32));
}

/* file's entries written to old in the format before (gl_bincache.h: the
   build the sixth line of the driver text, no link word, no build
   number); the entries written, 0 failed */
static uint32_t asFirstFormat(const char *file, const char *old)
{
    GlBinCache c;
    if (!loadFile(file, "the test", &c)) {
        return 0;
    }
    char driver[GL_BINCACHE_DRIVER_MAX + 64];
    snprintf(driver, sizeof(driver), "%s\nv0-the-build-before", c.driver);
    const size_t dlen = strlen(driver);
    size_t total = 24 + dlen + 32 /* the seal fits */;
    for (uint32_t i = 0; i < c.n; i++) {
        total += 36 + c.e[i].size;
    }
    uint8_t *b = malloc(total + RHI_CACHE_SEAL_BYTES);
    uint32_t n = 0;
    if (b) {
        memcpy(b, "ICOGLBIN", 8);
        put32(b + 8, GL_BINCACHE_VERSION_BUILD_KEYED);
        put32(b + 12, c.n);
        put32(b + 16, c.run);
        put32(b + 20, (uint32_t)dlen);
        memcpy(b + 24, driver, dlen);
        size_t at = 24 + dlen;
        for (uint32_t i = 0; i < c.n; i++) {
            const GlBinEntry *e = &c.e[i];
            put64(b + at, e->key.h1);
            put64(b + at + 8, e->key.h2);
            put32(b + at + 16, e->key.len);
            put32(b + at + 20, e->key.stage);
            put32(b + at + 24, e->format);
            put32(b + at + 28, e->lastRun);
            put32(b + at + 32, e->size);
            memcpy(b + at + 36, e->bytes, e->size);
            at += 36 + e->size;
        }
        rhi_cache_seal_make(b, at, b + at);
        if (gl_bincache_write_file(old, b, at + RHI_CACHE_SEAL_BYTES)) {
            n = c.n;
        }
        free(b);
    }
    gl_bincache_free(&c);
    return n;
}

static bool exists(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp) {
        fclose(fp);
    }
    return fp != NULL;
}

/* pipeline i's target differs between a and b */
static bool differs(const uint8_t *a, const uint8_t *b, int i)
{
    return memcmp(a + (size_t)i * TW * TH * 4, b + (size_t)i * TW * TH * 4, TW * TH * 4) != 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: rhi_gl_bincache_run_test <cache path>\n");
        return 2;
    }
    const char *want = getenv("ICO_RHI_BACKEND");
    s_es = want && (strcmp(want, "opengles") == 0 || strcmp(want, "gles") == 0);
    s_backend = s_es ? "opengles" : "opengl";
    const char *path = argv[1];
    char file[1100], tmp[1110];
    if (!gl_bincache_path(path, s_es, file, sizeof(file))) {
        FAIL("the path %s is too long", path);
        return 1;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", file);
    remove(file);
    remove(tmp);
    const uint32_t programs = s_es ? 6u : 4u;
    static uint8_t first[NPIPE * TW * TH * 4], px[NPIPE * TW * TH * 4];
    RhiGlBinCounts c;

    /* 1. no file */
    if (!runOnce(path, NULL, true, first, &c)) {
        printf("rhi_gl_bincache_run_test (%s): skipped (no OpenGL device)\n", s_backend);
        return 77;
    }
    if (c.loaded == 0 && c.hits == 0 && c.misses == 0) {
        FAIL("the program cache was off (the driver offers no program binary format: the log's "
             "shader cache line)");
    }
    expect("run 1 (no file)", &c, 0, 0, programs, 0);
    debugClean("run 1");
    if (c.writes < 1) {
        FAIL("run 1: the file was not written");
    }
    int lit = 0;
    for (size_t i = 0; i < sizeof(first); i += 4) {
        lit += first[i] || first[i + 1] || first[i + 2];
    }
    if (lit < NPIPE * TW * TH) {
        FAIL("run 1: %d of %d pixels drawn", lit, NPIPE * TW * TH);
    }

    /* 2. the next start */
    if (!runOnce(path, NULL, true, px, &c)) {
        FAIL("run 2: no device");
    }
    expect("run 2 (from the file)", &c, programs, programs, 0, 0);
    debugClean("run 2");
    samePicture("run 2", first, px);
    if (c.writes != 0) {
        FAIL("run 2: the file written again with nothing new (%u writes)", c.writes);
    }

    /* 3. the window's path: the compile thread and the after-the-start thread */
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        FAIL("SDL_Init: %s", SDL_GetError());
    } else {
        SDL_Window *win = SDL_CreateWindow("rhi_gl_bincache_run_test", 64, 48, SDL_WINDOW_OPENGL);
        if (!win) {
            FAIL("no OpenGL window: %s", SDL_GetError());
        } else {
            const RhiWaitHooks hooks = {pump, stalled, made, NULL, 30000000000ull, NULL};
            rhi_set_wait_hooks(&hooks);
            if (!runOnce(path, win, true, px, &c)) {
                FAIL("run 3: no device on the window");
            }
            rhi_set_wait_hooks(NULL);
            expect("run 3 (the window, the compile threads)", &c, programs, programs, 0, 0);
            debugClean("run 3");
            samePicture("run 3", first, px);
            SDL_DestroyWindow(win);
        }
        SDL_Quit();
    }

    /* 4. one binary damaged */
    if (!damage(file)) {
        FAIL("the file %s could not be read back and damaged", file);
    } else {
        if (!runOnce(path, NULL, true, px, &c)) {
            FAIL("run 4: no device");
        }
        expect("run 4 (one binary damaged)", &c, programs, programs - 1u, 1, 1);
        printf("run 4: %u debug output error(s) (not counted against it)\n",
               rhi_gl_debug_error_count());
        samePicture("run 4", first, px);
        if (c.writes < 1) {
            FAIL("run 4: the file was not written with the replaced entry");
        }
        /* 5. the replaced entry */
        if (!runOnce(path, NULL, true, px, &c)) {
            FAIL("run 5: no device");
        }
        expect("run 5 (the entry replaced)", &c, programs, programs, 0, 0);
        debugClean("run 5");
        samePicture("run 5", first, px);
    }
    /* 6. another build wrote the file */
    if (!asBuild(file, "v0-another-build", 0)) {
        FAIL("the file %s could not be rewritten as another build's", file);
    } else {
        if (!runOnce(path, NULL, true, px, &c)) {
            FAIL("run 6: no device");
        }
        expect("run 6 (another build's file)", &c, programs, programs, 0, 0);
        debugClean("run 6");
        samePicture("run 6", first, px);
        if (c.writes < 1 || c.pruned != 0) {
            FAIL("run 6: %u writes (this build's marks are to be written), %u pruned (none is "
                 "to be)",
                 c.writes, c.pruned);
        }
    }

    /* 7. one shader's text changed, 8. and back */
    s_changed = true;
    if (!runOnce(path, NULL, true, px, &c)) {
        FAIL("run 7: no device");
    }
    s_changed = false;
    printf("run 7 (fs_a's text changed): %u entries loaded, %u loaded from the cache, %u "
           "compiled, %u refused\n",
           c.loaded, c.hits, c.misses, c.refused);
    const uint32_t changedPrograms = c.misses;
    if (c.loaded != programs || c.misses < 1 || c.hits + c.misses != programs || c.refused != 0 ||
        c.notKept != 0 || (!s_es && c.misses != 1)) {
        FAIL("run 7: expected %u entries loaded, the changed text's program(s) compiled (1 on "
             "desktop OpenGL), the others loaded, none refused",
             programs);
    }
    debugClean("run 7");
    if (!differs(first, px, 0) || differs(first, px, 1) || differs(first, px, 2)) {
        FAIL("run 7: the first pipeline's picture is to change with fs_a's text (%s) and the "
             "other two's are not (%s, %s): a kept binary of the text before was drawn, or a "
             "wrong one",
             differs(first, px, 0) ? "changed" : "the same",
             differs(first, px, 1) ? "changed" : "the same",
             differs(first, px, 2) ? "changed" : "the same");
    }
    if (!runOnce(path, NULL, true, px, &c)) {
        FAIL("run 8: no device");
    }
    expect("run 8 (the text before again)", &c, programs + changedPrograms, programs, 0, 0);
    debugClean("run 8");
    samePicture("run 8", first, px);

    /* 9. the format before under the name before, at the window's path */
    {
        char dir[1100], win[1200], own[1200], old[1200], oldTmp[1210];
        snprintf(dir, sizeof(dir), "%s.d", path);
        snprintf(win, sizeof(win), "%s/pipelines-00000000000000aa.vkcache", dir);
        snprintf(old, sizeof(old), "%s/pipelines-00000000000000bb.%s", dir,
                 s_es ? "glescache" : "glcache");
        snprintf(oldTmp, sizeof(oldTmp), "%s.tmp", old);
        (void)SDL_CreateDirectory(dir);
        const bool named = gl_bincache_path(win, s_es, own, sizeof(own));
        remove(own);
        const uint32_t kept = named ? asFirstFormat(file, old) : 0;
        FILE *fp = fopen(oldTmp, "wb");
        if (fp) {
            fputs("x", fp);
            fclose(fp);
        }
        if (rhi_gl_bincache_link_word() != gl_bincache_link_first()) {
            FAIL("the backend's link word 0x%x is not the format before's 0x%x: its files are "
                 "no longer taken over (a program parameter changed: say so in "
                 "docs/port/RHI_GL_COMPILES.md and expect misses here)",
                 rhi_gl_bincache_link_word(), gl_bincache_link_first());
        }
        if (!kept || strstr(own, s_es ? "programs.glescache" : "programs.glcache") == NULL) {
            FAIL("run 9: the old file %s not written (%u entries) or the new name is %s", old, kept,
                 own);
        } else {
            if (!runOnce(win, NULL, true, px, &c)) {
                FAIL("run 9: no device");
            }
            expect("run 9 (the format and name before)", &c, kept, programs, 0, 0);
            debugClean("run 9");
            samePicture("run 9", first, px);
            if (c.writes < 1 || !exists(own) || exists(old) || exists(oldTmp)) {
                FAIL("run 9: %u writes, the new file %s, the old file %s, its .tmp %s", c.writes,
                     exists(own) ? "written" : "MISSING", exists(old) ? "STILL THERE" : "removed",
                     exists(oldTmp) ? "STILL THERE" : "removed");
            }
            /* 10. two builds on with nothing used: the rest dropped */
            const uint32_t held = asBuild(own, "v0-two-builds-ago", 1);
            if (held != kept) {
                FAIL("the file %s could not be rewritten as two builds ago's (%u entries)", own,
                     held);
            } else {
                if (!runOnce(win, NULL, true, px, &c)) {
                    FAIL("run 10: no device");
                }
                expect("run 10 (two builds on)", &c, kept, programs, 0, 0);
                debugClean("run 10");
                samePicture("run 10", first, px);
                printf("run 10: %u dropped that no build used since\n", c.pruned);
                if (c.pruned != kept - programs || c.pruned < 1) {
                    FAIL("run 10: %u dropped, expected %u (the entries of run 7's text)", c.pruned,
                         kept - programs);
                }
                /* 11. what is left */
                if (!runOnce(win, NULL, true, px, &c)) {
                    FAIL("run 11: no device");
                }
                expect("run 11 (this build's programs alone)", &c, programs, programs, 0, 0);
                debugClean("run 11");
                samePicture("run 11", first, px);
                if (c.pruned != 0) {
                    FAIL("run 11: %u dropped", c.pruned);
                }
            }
        }
        remove(own);
        remove(old);
        remove(oldTmp);
        (void)SDL_RemovePath(dir);
    }
    remove(file);
    printf("rhi_gl_bincache_run_test (%s): %s\n", s_backend, s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
