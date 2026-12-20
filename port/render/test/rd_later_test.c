/* rd_later_test.c: which VU modules OpenGL compiles after the start
 * (rd_later.c; rd_later.h says why), CPU only, rd_later.c alone with stubs
 * for the four calls it makes outside itself.
 *
 *  - the rule: with the draw merge asked for, the nine program entries the
 *    pre-pass's self-test does not draw (vu_prelit_vs and vu_lit_vs among
 *    them: their merge builds draw its references) and the five merge builds
 *    of the others go after the start; vu_skin_vs, vu_particle_vs, the
 *    prelit and lit merge builds and vu_merge_main_vs do not; with the merge
 *    off vu_prelit_vs and vu_lit_vs stay in the start; no other vertex
 *    shader ever goes (the sprites, the record's, the pre-pass entries);
 *  - a start: on OpenGL with the pre-pass asked for, rd__later_begin and
 *    rd__make_shader's rd__later_now follow the rule over the same loops as
 *    rd__gpu_init and vuMergeInit, 14 modules in all, and its line says so;
 *    on Vulkan, or with the pre-pass off before the start, none, and
 *    rd__later_now is false outside a begin/end pair;
 *  - OpenGL ES (the same library, rhi.h rhi_backend_is_gl): the same 14,
 *    its line naming OpenGL ES.
 *
 * Prints `rd_later_test: ok` and exits 0, or names each failure and exits
 * 1. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_later.h"

/* ICO_RD_VU_MERGE set or cleared on every system */
static void mergeEnv(const char *v)
{
#if defined(_WIN32)
    _putenv_s("ICO_RD_VU_MERGE", v ? v : "");
#else
    if (v) {
        setenv("ICO_RD_VU_MERGE", v, 1);
    } else {
        unsetenv("ICO_RD_VU_MERGE");
    }
#endif
}

static RhiBackendKind s_backend = RHI_BACKEND_OPENGL;
static bool s_prepass = true;
static char s_lastLog[512];
static int s_fail;

RhiBackendKind rhi_backend(void)
{
    return s_backend;
}

const char *rhi_backend_kind_name(RhiBackendKind kind)
{
    switch (kind) {
    case RHI_BACKEND_OPENGL:
        return "OpenGL";
    case RHI_BACKEND_OPENGL_ES:
        return "OpenGL ES";
    default:
        return "another";
    }
}

bool rd__vu_prepass_maybe(const RhiLimits *lim)
{
    (void)lim;
    return s_prepass;
}

void rd__log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_lastLog, sizeof(s_lastLog), fmt, ap);
    va_end(ap);
}

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

/* rd_gpu_init.c s_vsNames, in order */
static const char *const kVs[] = {"sprite_ui_vs",
                                  "sprite_world_vs",
                                  "blit_vs",
                                  "blend_int_vs",
                                  "vu_prelit_vs",
                                  "vu_lit_vs",
                                  "vu_lit_spec_vs",
                                  "vu_reflect_vs",
                                  "vu_skin_vs",
                                  "vu_skin_spec_vs",
                                  "vu_skin_debug_vs",
                                  "vu_grid_vs",
                                  "vu_grid_lit_vs",
                                  "vu_grid_spec_vs",
                                  "vu_particle_vs",
                                  "fx_rect_vs",
                                  "sprite_aa1_ui_vs",
                                  "sprite_aa1_world_vs",
                                  "sprite_stq_ui_vs",
                                  "sprite_stq_world_vs",
                                  "crt_vs",
                                  "sprite_plane_ui_vs",
                                  "sprite_plane_world_vs",
                                  "sprite_stq_plane_ui_vs",
                                  "sprite_stq_plane_world_vs",
                                  "vu_prelit_pre_vs",
                                  "vu_lit_pre_vs",
                                  "vu_lit_spec_pre_vs",
                                  "vu_reflect_pre_vs",
                                  "vu_skin_pre_vs",
                                  "vu_skin_spec_pre_vs",
                                  "vu_skin_debug_pre_vs",
                                  "vu_grid_pre_vs",
                                  "vu_grid_lit_pre_vs",
                                  "vu_grid_spec_pre_vs",
                                  "vu_main_vs",
                                  "vu_particle_main_vs",
                                  "vu_tri_rule_pre_vs",
                                  "vu_tri_tick_pre_vs",
                                  "vu_tri_planes_pre_vs",
                                  "vu_particle_pre_vs",
                                  "vu_tri_rule_zero_pre_vs",
                                  "plain_corner_vs",
                                  "vu_native_prelit_vs",
                                  "vu_native_prelit_marks_vs",
                                  "vu_native_lit_vs",
                                  "vu_native_lit_marks_vs",
                                  "vu_native_skin_vs",
                                  "vu_native_grid_vs",
                                  "snap_tile_quad_vs"};

/* rd_replay_vu.c kMergeVs, by their own names (rd__vs_name) */
static const char *const kMerge[] = {"vu_prelit_vs",    "vu_lit_vs",  "vu_lit_spec_vs",
                                     "vu_reflect_vs",   "vu_grid_vs", "vu_grid_lit_vs",
                                     "vu_grid_spec_vs", "vu_main_vs"};

#define N(a) (sizeof(a) / sizeof((a)[0]))

static bool inList(const char *v, const char *const *list, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (strcmp(v, list[i]) == 0) {
            return true;
        }
    }
    return false;
}

static void testRule(void)
{
    static const char *const later[] = {"vu_prelit_vs",  "vu_lit_vs",       "vu_lit_spec_vs",
                                        "vu_reflect_vs", "vu_skin_spec_vs", "vu_skin_debug_vs",
                                        "vu_grid_vs",    "vu_grid_lit_vs",  "vu_grid_spec_vs"};
    for (size_t i = 0; i < N(kVs); i++) {
        const char *v = kVs[i];
        const bool want = inList(v, later, N(later));
        CHECK(rd__later_rule(v, false, true) == want, "%s (merge asked): %d", v,
              (int)rd__later_rule(v, false, true));
        const bool wantOff = want && strcmp(v, "vu_prelit_vs") != 0 && strcmp(v, "vu_lit_vs") != 0;
        CHECK(rd__later_rule(v, false, false) == wantOff, "%s (merge off): %d", v,
              (int)rd__later_rule(v, false, false));
    }
    for (size_t i = 0; i < N(kMerge); i++) {
        const char *v = kMerge[i];
        const bool want = strcmp(v, "vu_prelit_vs") != 0 && strcmp(v, "vu_lit_vs") != 0 &&
                          strcmp(v, "vu_main_vs") != 0;
        CHECK(rd__later_rule(v, true, true) == want, "merge build of %s: %d", v,
              (int)rd__later_rule(v, true, true));
    }
    CHECK(!rd__later_rule("vu_skin_vs", false, true) &&
              !rd__later_rule("vu_particle_vs", false, true),
          "the self-test's skin and sprites");
    CHECK(!rd__later_rule(NULL, false, true) && !rd__later_rule("", true, true), "no name");
}

/* rd__gpu_init's and vuMergeInit's loops; the modules flagged */
static uint32_t runStart(void)
{
    uint32_t flagged = 0;
    rd__later_start(NULL);
    CHECK(!rd__later_now(), "rd__later_now outside a module");
    for (size_t i = 0; i < N(kVs); i++) {
        rd__later_begin(kVs[i], false);
        flagged += rd__later_now();
        rd__later_end();
        CHECK(!rd__later_now(), "rd__later_now after rd__later_end");
    }
    for (size_t i = 0; i < N(kMerge); i++) {
        rd__later_begin(kMerge[i], true);
        flagged += rd__later_now();
        rd__later_end();
    }
    CHECK(flagged == rd__later_count(), "flagged %u, counted %u", flagged, rd__later_count());
    return flagged;
}

int main(void)
{
    testRule();

    mergeEnv(NULL);
    s_backend = RHI_BACKEND_OPENGL;
    s_prepass = true;
    s_lastLog[0] = '\0';
    uint32_t n = runStart();
    CHECK(n == 14u, "OpenGL, pre-pass asked: %u modules after the start (14 wanted)", n);
    CHECK(strstr(s_lastLog, "compiled after the start") != NULL, "the line: %s", s_lastLog);

    mergeEnv("0");
    n = runStart();
    /* the merge's loop is not run with it off (vuMergeInit); the rule
       still keeps vu_prelit_vs and vu_lit_vs at the start */
    CHECK(n == 7u + 5u, "OpenGL, merge off: %u (the entries 7, the loop's builds 5)", n);
    mergeEnv(NULL);

    s_prepass = false;
    n = runStart();
    CHECK(n == 0u, "OpenGL, pre-pass off: %u", n);
    CHECK(strstr(s_lastLog, "every program entry in the start-up set") != NULL, "the line: %s",
          s_lastLog);

    s_backend = RHI_BACKEND_OPENGL_ES;
    s_prepass = true;
    s_lastLog[0] = '\0';
    n = runStart();
    CHECK(n == 14u, "OpenGL ES, pre-pass asked: %u modules after the start (14 wanted)", n);
    CHECK(strncmp(s_lastLog, "VU shaders on OpenGL ES: ", 25) == 0 &&
              strstr(s_lastLog, "compiled after the start") != NULL,
          "the OpenGL ES line: %s", s_lastLog);

    s_backend = RHI_BACKEND_VULKAN;
    s_prepass = true;
    s_lastLog[0] = '\0';
    n = runStart();
    CHECK(n == 0u, "Vulkan: %u", n);
    CHECK(s_lastLog[0] == '\0', "Vulkan wrote a line: %s", s_lastLog);

    if (s_fail) {
        printf("rd_later_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rd_later_test: ok\n");
    return 0;
}
