/* rd_gles_plan_test.c: OpenGL ES's start-up shader set, no device
 * (port/render/rd_shader_plan.c rd__shader_plan_walk, rd__shader_in_column;
 * docs/port/PIPELINES.md, "OpenGL ES").
 *
 *   rd_gles_plan_test
 *
 * The walk of rd__gpu_init's loops for an OpenGL ES device, with the
 * limits the ES profile reports (port/rhi/gl/gl_device.c gl_fill_limits and
 * gl_fill_limits_es: no interlock, no ROV, no raster-order attachment, so
 * neither destination-read twin set; sample-rate shading and dual-source
 * blending each way), the plain and native draws' vertex shaders asked too
 * (ICO_RD_PLAIN_DRAW=1, ICO_RD_NATIVE_DRAW=1):
 *   t1  every module the walk asks for is in the table (an optional one
 *       may be absent: left out on every backend); every one the start
 *       cannot do without has ES text; an optional one without ES text is
 *       one desktop OpenGL leaves out as well (no desktop GLSL): OpenGL ES
 *       makes the set desktop OpenGL makes, name for name, under the same
 *       limits; every ES text made inflates and starts #version 320 es.
 *       A text that reads the pass's attachments (IcoShaderBlob.
 *       glsl_es_local_read: the framebuffer fetch) is made only with
 *       RhiLimits.localRead, and then on OpenGL ES alone: the walks run
 *       without it and again with it (the local-read texts counted)
 *   t2  a module with a second blend output (`index = 1`, the blend
 *       extension line) is made only with dual-source blending; without it
 *       none is, and with it some are (the check ran)
 *   t3  the check bites: the same walk with the interlock twins asked
 *       (dstStorage, a device the ES profile never is) names them as
 *       modules without ES text
 * Exit 77 for a table built without the ES column (ICO_SHADERS_GLSL_ES
 * off: no entry has ES text). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gl_glsl.h"
#include "rd_shader_plan.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

#define MAX_NAMES 1024u

typedef struct Seen {
    unsigned n;
    const char *name[MAX_NAMES];
    bool optional[MAX_NAMES];
    bool made[MAX_NAMES];
    char store[MAX_NAMES][64];
} Seen;

static void visit(void *ctx, const char *name, bool optional, bool made)
{
    Seen *s = ctx;
    if (s->n >= MAX_NAMES) {
        return;
    }
    snprintf(s->store[s->n], sizeof(s->store[s->n]), "%s", name);
    s->name[s->n] = s->store[s->n];
    s->optional[s->n] = optional;
    s->made[s->n] = made;
    s->n++;
}

static bool madeIn(const Seen *s, const char *name)
{
    for (unsigned i = 0; i < s->n; i++) {
        if (s->made[i] && strcmp(s->name[i], name) == 0) {
            return true;
        }
    }
    return false;
}

/* b's ES text inflated (NULL: none, or it does not inflate) */
static char *esText(const IcoShaderBlob *b)
{
    return b && b->glsl_es ? rhi_gl_inflate_glsl_es(b->glsl_es, b->glsl_es_len, b->glsl_es_text_len)
                           : NULL;
}

static bool hasSecondOutput(const char *text)
{
    return strstr(text, "index = 1") != NULL ||
           strstr(text, "#extension GL_EXT_blend_func_extended") != NULL;
}

static bool s_localRead; /* the walks' RhiLimits.localRead */

static RhiLimits esLimits(bool dual)
{
    RhiLimits l;
    memset(&l, 0, sizeof(l));
    l.localRead = s_localRead;
    l.sampleRateShading = true; /* GL_OES_sample_variables or 3.2: the per-sample fog asked */
    l.dualSourceBlend = dual;
    l.provokingLast = true;
    return l;
}

/* t1 and t2 for one dual-source setting; the count of dual modules made */
static unsigned walkOnce(bool dual)
{
    static Seen es, gl;
    memset(&es, 0, sizeof(es));
    memset(&gl, 0, sizeof(gl));
    const RhiLimits lim = esLimits(dual);
    const uint32_t nEs =
        rd__shader_plan_walk(RHI_BACKEND_OPENGL_ES, &lim, false, false, visit, &es);
    const uint32_t nGl = rd__shader_plan_walk(RHI_BACKEND_OPENGL, &lim, false, false, visit, &gl);
    const char *how = dual ? "dual-source" : "no dual-source";
    CHECK(es.n > 100u && es.n < MAX_NAMES, "%s: the walk asked for %u names", how, es.n);
    unsigned made = 0, dualMade = 0, leftOut = 0, local = 0;
    for (unsigned i = 0; i < es.n; i++) {
        const char *name = es.name[i];
        const IcoShaderBlob *b = ico_find_shader(name);
        /* an optional name the table lacks (vu_pre_cs: the record's compute
           keys, no module) is left out on every backend */
        CHECK(b != NULL || es.optional[i], "%s: %s asked for, not in the table", how, name);
        if (!b) {
            leftOut++;
            continue;
        }
        const bool inColumn = b->glsl_es != NULL && (!b->glsl_es_local_read || lim.localRead);
        CHECK(es.made[i] == inColumn, "%s: %s made %d with ES text %d (local read %d)", how, name,
              (int)es.made[i], (int)(b->glsl_es != NULL), (int)b->glsl_es_local_read);
        if (b->glsl_es && !inColumn) {
            leftOut++;
            continue;
        }
        if (!b->glsl_es) {
            CHECK(es.optional[i], "%s: %s is asked for at every start and has no ES text", how,
                  name);
            CHECK(!b->glsl, "%s: %s has no ES text, but desktop OpenGL makes it", how, name);
            leftOut++;
            continue;
        }
        made++;
        char *text = esText(b);
        CHECK(text && strncmp(text, "#version 320 es\n", 16) == 0,
              "%s: %s's ES text does not inflate to #version 320 es", how, name);
        if (text && hasSecondOutput(text)) {
            dualMade++;
            CHECK(dual,
                  "%s: %s has a second blend output and is made without dual-source "
                  "blending",
                  how, name);
        }
        free(text);
        if (b->glsl_es_local_read) {
            local++;
            continue;
        }
        CHECK(madeIn(&gl, name), "%s: %s made on OpenGL ES, not on desktop OpenGL", how, name);
    }
    for (unsigned i = 0; i < gl.n; i++) {
        if (gl.made[i]) {
            CHECK(madeIn(&es, gl.name[i]), "%s: %s made on desktop OpenGL, not on OpenGL ES", how,
                  gl.name[i]);
        }
    }
    CHECK(nEs == made && nEs == nGl + local && (local > 0u) == lim.localRead,
          "%s: counts: OpenGL ES %u (%u walked, %u local-read), desktop OpenGL %u", how, nEs, made,
          local, nGl);
    printf("%s%s: %u names asked for, %u made on OpenGL ES (desktop OpenGL %u, %u local-read "
           "texts), %u left out, %u with a second blend output\n",
           how, lim.localRead ? ", local read" : "", es.n, nEs, nGl, local, leftOut, dualMade);
    return dualMade;
}

static void t3(void)
{
    static Seen es;
    memset(&es, 0, sizeof(es));
    const RhiLimits lim = esLimits(true);
    (void)rd__shader_plan_walk(RHI_BACKEND_OPENGL_ES, &lim, true, false, visit, &es);
    unsigned rov = 0, rovNoText = 0;
    for (unsigned i = 0; i < es.n; i++) {
        const size_t k = strlen(es.name[i]);
        if (k > 7 && strcmp(es.name[i] + k - 7, "_dstrov") == 0) {
            rov++;
            const IcoShaderBlob *b = ico_find_shader(es.name[i]);
            rovNoText += b && !b->glsl_es && !es.made[i] ? 1u : 0u;
        }
    }
    CHECK(rov > 0u && rovNoText == rov,
          "the interlock twins: %u asked for, %u named as without ES text", rov, rovNoText);
    printf("control: with the interlock twins asked, %u of %u named as without ES text\n",
           rovNoText, rov);
}

/* setenv for the tests: the mingw C runtime has _putenv_s instead */
static void testSetEnv(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value);
#else
    (void)setenv(name, value, 1);
#endif
}

int main(void)
{
    /* the tests' draws' vertex shaders asked as well (read once, at the
       walk's first question) */
    testSetEnv("ICO_RD_PLAIN_DRAW", "1");
    testSetEnv("ICO_RD_NATIVE_DRAW", "1");
    unsigned withText = 0;
    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        withText += g_icoShaders[i].glsl_es != NULL ? 1u : 0u;
    }
    if (withText == 0u) {
        printf("SKIP rd_gles_plan_test: the table has no OpenGL ES column\n");
        return 77;
    }
    const unsigned dualOn = walkOnce(true);
    const unsigned dualOff = walkOnce(false);
    CHECK(dualOn > 0u, "with dual-source blending no module with a second output was made");
    CHECK(dualOff == 0u, "without dual-source blending %u were made", dualOff);
    s_localRead = true;
    (void)walkOnce(true);
    (void)walkOnce(false);
    s_localRead = false;
    t3();
    if (s_fail) {
        printf("rd_gles_plan_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_gles_plan_test: ok\n");
    return 0;
}
