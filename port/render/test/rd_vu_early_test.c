/* rd_vu_early_test.c: the premultiplied passes' early twins' pure part
 * (rd_vu_early.c, rd_vu_early.h), CPU only.  argv[1]:
 * port/shaders/vu_prelit.hlsl.
 *   rule     every one of the twenty-two premultiplied entries (rd_vu_pm.h)
 *            under the Z write off and no stencil: the nd forms refused (no
 *            discard: early already), every s, a and b form to its twin,
 *            whose name is the entry's with vu_np_ / vu_ in front replaced
 *            by vu_early_ / vu_early_planes_ (the same factor, levels and
 *            form), and back again (rd_vez_pm_of); the Z write on refused,
 *            any stencil mode refused (the Z write first, in the enum's
 *            order); the sabotage letting the Z write through, never the
 *            stencil; out of the table: -1
 *   lean     the lean entries' six twins vu_early_lean_<form>[_fba]_ps: nd
 *            and the two-pass roles refused, a two-pass key refused, the
 *            Z write and the stencil as above; the alpha-test split's
 *            passes by AFAIL and the draw's Z write (the title's FB_ONLY
 *            with the Z write: pass a refused, pass b taken)
 *   modules  every twin in the embedded table: its entry's SPIR-V word for
 *            word but one OpExecutionMode EarlyFragmentTests, an OpKill,
 *            the entry's defines with ICO_VU_EARLY=1
 *   pass     the renderer's hook before any self-test (state held or off):
 *            nothing turned, nothing counted (both hooks)
 *   names    every reason's words, the twenty-four twins' names against the
 *            slots (RD_FS_VU_EARLY .. RD_FS_VU_EARLY_LAST, rd__vez_key_is,
 *            rd__vez_fs_name), the switch's words
 *   shader   the attribute's condition in vu_prelit.hlsl takes ICO_VU_EARLY
 *            (the twins' build) beside ICO_VU_NODISCARD, under ICO_VU_LEAN
 *            and ICO_DST_MODE 0 alone */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vu_early.h"
#include "rd_vu_lean.h"
#include "rd_vu_pm.h"
#include "rd_internal.h"
#include "shaders_gen.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static RdVezPass pass(int pm)
{
    RdVezPass p;
    memset(&p, 0, sizeof(p));
    p.pm = pm;
    p.zwrite = RD_ZWRITE_OFF;
    p.stencil = RD_STENCIL_OFF;
    return p;
}

/* the twin's name the entry's implies */
static void twinName(const char *pm, char *out, size_t cap)
{
    if (strncmp(pm, "vu_np_", 6) == 0) {
        snprintf(out, cap, "vu_early_%s", pm + 6);
    } else if (strncmp(pm, "vu_", 3) == 0) {
        snprintf(out, cap, "vu_early_planes_%s", pm + 3);
    } else {
        snprintf(out, cap, "?");
    }
}

static void rule(void)
{
    int seen[RD_VEZ_ENTRIES] = {0};
    int nd = 0, twins = 0;
    for (int e = 0; e < RD_VPM_FBA; e++) {
        RdVezPass p = pass(e);
        int ez = -2;
        const int v = rd_vez_eligible(&p, &ez);
        const char *pn = rd_vpm_entry_name(e);
        const size_t n = strlen(pn);
        const bool isNd = n > 6 && strcmp(pn + n - 6, "_nd_ps") == 0;
        if (isNd) {
            CHECK(v == RD_VEZ_ND);
            CHECK(ez == -1);
            nd++;
            continue;
        }
        CHECK(v == RD_VEZ_ENTRY);
        CHECK(ez >= 0 && ez < RD_VEZ_ENTRIES);
        if (ez < 0 || ez >= RD_VEZ_ENTRIES) {
            continue;
        }
        twins++;
        seen[ez]++;
        char want[64];
        twinName(pn, want, sizeof(want));
        if (strcmp(rd_vez_entry_name(ez), want) != 0) {
            printf("FAIL %s:%d: %s took %s, not %s\n", __FILE__, __LINE__, pn,
                   rd_vez_entry_name(ez), want);
            failures++;
        }
        CHECK(rd_vez_pm_of(ez) == e);
        CHECK((ez >= RD_VEZ_NP) == (e >= RD_VPM_NP));
        /* the Z write on: refused, and let through by the sabotage alone */
        p.zwrite = RD_ZWRITE_ON;
        CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_ZWRITE && ez == -1);
        p.skipZ = true;
        CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_ENTRY && rd_vez_pm_of(ez) == e);
        /* any stencil mode: refused, with the sabotage too; the Z write's
           reason first where both hold */
        for (int s = RD_STENCIL_INCR; s <= RD_STENCIL_DATE_TEST1_T; s++) {
            p = pass(e);
            p.stencil = (uint8_t)s;
            CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_STENCIL && ez == -1);
            p.skipZ = true;
            CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_STENCIL);
            p.skipZ = false;
            p.zwrite = RD_ZWRITE_ON;
            CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_ZWRITE);
        }
    }
    CHECK(nd == 4);
    CHECK(twins == RD_VEZ_LEAN); /* the premultiplied entries' eighteen; the lean six below */
    for (int i = 0; i < RD_VEZ_LEAN; i++) {
        CHECK(seen[i] == 1);
    }
    RdVezPass p = pass(-1);
    int ez = 0;
    CHECK(rd_vez_eligible(&p, &ez) == -1 && ez == -1);
    p.pm = RD_VPM_ENTRIES;
    CHECK(rd_vez_eligible(&p, &ez) == -1);
    /* the FBA entries (rd_vu_pm.h): no early twin */
    for (int e = RD_VPM_FBA; e < RD_VPM_ENTRIES; e++) {
        p = pass(e);
        ez = 0;
        CHECK(rd_vez_eligible(&p, &ez) == -1 && ez == -1);
    }
    CHECK(rd_vez_pm_of(-1) == -1 && rd_vez_pm_of(RD_VEZ_ENTRIES) == -1);
}

static RdVezPass leanPass(int vl)
{
    RdVezPass p;
    memset(&p, 0, sizeof(p));
    p.pm = -1;
    p.lean = vl + 1;
    p.zwrite = RD_ZWRITE_OFF;
    p.stencil = RD_STENCIL_OFF;
    return p;
}

/* the lean entries (rd_vu_lean.h: 2 form + fba, then the two-pass roles):
   nd refused (early already), s, a, b with and without FBA to the six twins
   vu_early_lean_<form>[_fba]_ps and back (rd_vez_lean_of); the role entries
   and a two-pass key refused; the Z write on and a stencil mode refused (the
   sabotage letting the Z write alone through); and the split's passes as
   rd_pipeline.c plans them, by AFAIL and the draw's Z write: pass a (split
   1, AFAIL KEEP's one pass) keeps the draw's Z write, pass b (split 2) none
   under FB_ONLY and RGB_ONLY, the draw's under ZB_ONLY */
static void lean(void)
{
    int seen[RD_VEZ_ENTRIES] = {0};
    for (int vl = 0; vl < RD_VL_ALL; vl++) {
        RdVezPass p = leanPass(vl);
        int ez = -2;
        const int v = rd_vez_eligible(&p, &ez);
        if (vl < RD_VL_ENTRIES && vl / 2 == RD_VL_FORM_ND) {
            CHECK(v == RD_VEZ_ND && ez == -1);
            continue;
        }
        if (vl >= RD_VL_ENTRIES) {
            CHECK(v == RD_VEZ_NODUAL && ez == -1);
            continue;
        }
        CHECK(v == RD_VEZ_ENTRY && ez >= RD_VEZ_LEAN && ez < RD_VEZ_ENTRIES);
        if (ez < RD_VEZ_LEAN || ez >= RD_VEZ_ENTRIES) {
            continue;
        }
        seen[ez]++;
        CHECK(rd_vez_lean_of(ez) == vl && rd_vez_pm_of(ez) == -1);
        char want[64];
        snprintf(want, sizeof(want), "vu_early_lean_%s", rd_vl_entry_name(vl) + 11);
        CHECK(strcmp(rd_vez_entry_name(ez), want) == 0);
        CHECK(strncmp(rd_vl_entry_name(vl), "vu_np_lean_", 11) == 0);
        p.nodual = 1;
        CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_NODUAL && ez == -1);
        p = leanPass(vl);
        p.zwrite = RD_ZWRITE_ON;
        CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_ZWRITE);
        p.skipZ = true;
        CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_ENTRY && rd_vez_lean_of(ez) == vl);
        p = leanPass(vl);
        p.stencil = RD_STENCIL_DATE_TEST1;
        CHECK(rd_vez_eligible(&p, &ez) == RD_VEZ_STENCIL);
    }
    for (int i = RD_VEZ_LEAN; i < RD_VEZ_ENTRIES; i++) {
        CHECK(seen[i] == 1);
    }
    RdVezPass q = leanPass(RD_VL_ALL);
    int ez = 0;
    CHECK(rd_vez_eligible(&q, &ez) == -1 && ez == -1);
    CHECK(rd_vez_lean_of(RD_VEZ_LEAN - 1) == -1 && rd_vez_lean_of(RD_VEZ_ENTRIES) == -1);
    /* the split's passes: {AFAIL, the draw's Z write, pass a's verdict, pass b's (-9: none)} */
    static const int kForms[][4] = {
        {RD_AFAIL_FB_ONLY, 1, RD_VEZ_ZWRITE, RD_VEZ_ENTRY}, /* the title's list 2 */
        {RD_AFAIL_RGB_ONLY, 1, RD_VEZ_ZWRITE, RD_VEZ_ENTRY},
        {RD_AFAIL_RGB_ONLY, 0, RD_VEZ_ENTRY, RD_VEZ_ENTRY},
        {RD_AFAIL_ZB_ONLY, 1, RD_VEZ_ZWRITE, RD_VEZ_ZWRITE},
        {RD_AFAIL_KEEP, 1, RD_VEZ_ZWRITE, -9},
        {RD_AFAIL_KEEP, 0, RD_VEZ_ENTRY, -9},
    };
    for (size_t i = 0; i < sizeof(kForms) / sizeof(kForms[0]); i++) {
        RdVezPass a = leanPass(2 * RD_VL_FORM_A);
        a.zwrite = kForms[i][1] ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
        CHECK(rd_vez_eligible(&a, &ez) == kForms[i][2]);
        if (kForms[i][3] == -9) {
            continue;
        }
        RdVezPass b = leanPass(2 * RD_VL_FORM_B);
        b.zwrite = kForms[i][0] == RD_AFAIL_ZB_ONLY && kForms[i][1] ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
        CHECK(rd_vez_eligible(&b, &ez) == kForms[i][3]);
    }
}

/* each twin in the embedded table: its entry's SPIR-V word for word but one
   OpExecutionMode EarlyFragmentTests, at least one OpKill (the late test
   was the default), its defines the entry's with ICO_VU_EARLY=1; the entry
   itself without the mode */
static int spvOps(const uint32_t *w, size_t n, int *early, int *kills)
{
    *early = *kills = 0;
    for (size_t i = 5; i < n;) {
        const uint32_t len = w[i] >> 16;
        if (len == 0u || i + len > n) {
            return -1;
        }
        *early += (w[i] & 0xFFFFu) == 16u && len == 3u && w[i + 2] == 9u;
        *kills += (w[i] & 0xFFFFu) == 252u;
        i += len;
    }
    return 0;
}

static uint32_t *spvCopy(const IcoShaderBlob *s, size_t *n)
{
    uint32_t *w = malloc(s->spirv_len + 4u);
    *n = w ? s->spirv_len / 4u : 0u;
    if (w) {
        memcpy(w, s->spirv, s->spirv_len);
    }
    return w;
}

static bool sameButEarly(const uint32_t *x, size_t nx, const uint32_t *y, size_t ny)
{
    if (nx != ny + 3u || nx < 5u || memcmp(x, y, 5 * 4) != 0) {
        return false;
    }
    size_t j = 5;
    int left = 0;
    for (size_t i = 5; i < nx;) {
        const uint32_t len = x[i] >> 16;
        if (len == 0u || i + len > nx) {
            return false;
        }
        if ((x[i] & 0xFFFFu) == 16u && len == 3u && x[i + 2] == 9u) {
            left++;
        } else {
            if (j + len > ny || memcmp(x + i, y + j, len * 4u) != 0) {
                return false;
            }
            j += len;
        }
        i += len;
    }
    return left == 1 && j == ny;
}

static void modules(void)
{
    int checked = 0;
    for (int ez = 0; ez < RD_VEZ_ENTRIES; ez++) {
        const int vl = rd_vez_lean_of(ez), pm = rd_vez_pm_of(ez);
        const char *base = vl >= 0 ? rd_vl_entry_name(vl) : rd_vpm_entry_name(pm);
        const IcoShaderBlob *x = ico_find_shader(rd_vez_entry_name(ez));
        const IcoShaderBlob *y = ico_find_shader(base);
        CHECK(x != NULL && y != NULL);
        if (!x || !y) {
            continue;
        }
        size_t nx = 0, ny = 0;
        uint32_t *wx = spvCopy(x, &nx), *wy = spvCopy(y, &ny);
        int ex = 0, kx = 0, ey = 0, ky = 0;
        CHECK(wx && wy && spvOps(wx, nx, &ex, &kx) == 0 && spvOps(wy, ny, &ey, &ky) == 0);
        CHECK(ex == 1 && ey == 0 && kx >= 1 && kx == ky);
        CHECK(wx && wy && sameButEarly(wx, nx, wy, ny));
        char d[512];
        snprintf(d, sizeof(d), "%s,ICO_VU_EARLY=1", y->defines);
        CHECK(strcmp(x->defines, d) == 0);
        free(wx);
        free(wy);
        checked++;
    }
    CHECK(checked == RD_VEZ_ENTRIES);
    printf("  %d early twins: each its entry's SPIR-V but one OpExecutionMode EarlyFragmentTests; "
           "fragment entry slots %d of 256\n",
           checked, (int)RD_FS_SLOTS);
}

static void hook(void)
{
    /* no renderer: the unit is neither on nor testing, so nothing turns */
    RdPipeKeyInt key;
    memset(&key, 0, sizeof(key));
    key.fs = (uint8_t)rd_vpm_slot(9); /* vu_np_pmfix_s_ps */
    key.gs.zwrite = RD_ZWRITE_OFF;
    RhiPipeline pipe = {7};
    rd__vez_pass(&key, &pipe, 9, false);
    CHECK(key.fs == (uint8_t)rd_vpm_slot(9) && pipe.id == 7);
    CHECK(!rd__vez_on());
    CHECK(!rd__vez_self());
    CHECK(rd__vez_test_state() == -1);
    char st[2048];
    CHECK(rd__vez_stats_text(st, sizeof(st)) > 0);
    CHECK(strstr(st, "vu early: ") == st);
    CHECK(strstr(st, "vu early: 0 passes through the early twins (none)") == st);
    CHECK(strstr(st, "kept on the lean and premultiplied entries: none") != NULL);
    /* the lean entries' hook the same */
    key.fs = (uint8_t)RD_FS_VU_LEAN_B;
    rd__vez_pass_lean(&key, &pipe, 2 * RD_VL_FORM_B, false);
    CHECK(key.fs == (uint8_t)RD_FS_VU_LEAN_B && pipe.id == 7);
}

static void names(void)
{
    for (int i = 0; i < RD_VEZ_REASONS; i++) {
        CHECK(strcmp(rd_vez_reason_name(i), "?") != 0);
    }
    CHECK(strcmp(rd_vez_reason_name(RD_VEZ_ZWRITE), "Z write") == 0);
    CHECK(strcmp(rd_vez_reason_name(-1), "?") == 0);
    CHECK(strcmp(rd_vez_reason_name(RD_VEZ_REASONS), "?") == 0);
    CHECK(RD_FS_VU_EARLY_LAST - RD_FS_VU_EARLY + 1 == RD_VEZ_ENTRIES);
    CHECK(RD_FS_VU_EARLY_LAST < RD_FS_SLOTS);
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        const int fs = rd_vez_slot(i);
        CHECK(fs == RD_FS_VU_EARLY + i);
        CHECK(rd__vez_key_is((uint8_t)fs));
        CHECK(rd__vez_fs_name((uint8_t)fs) != NULL &&
              strcmp(rd__vez_fs_name((uint8_t)fs), rd_vez_entry_name(i)) == 0);
        CHECK(strncmp(rd_vez_entry_name(i), "vu_early_", 9) == 0);
        for (int j = 0; j < i; j++) {
            CHECK(strcmp(rd_vez_entry_name(i), rd_vez_entry_name(j)) != 0);
        }
    }
    CHECK(!rd__vez_key_is((uint8_t)RD_FS_VU_EARLY - 1));
    CHECK(!rd__vez_key_is((uint8_t)(RD_FS_VU_EARLY_LAST + 1)));
    CHECK(rd__vez_fs_name((uint8_t)RD_FS_VU_NP) == NULL);
    CHECK(strcmp(rd_vez_entry_name(RD_VEZ_ENTRIES), "?") == 0);
    CHECK(rd_vez_env("") == -1);
    CHECK(rd_vez_env("0") == 0);
    CHECK(rd_vez_env("1") == 1);
    CHECK(rd_vez_env("sabotage") == 2);
    CHECK(rd_vez_env("held") == 3);
}

static void shader(const char *path)
{
    if (!path) {
        printf("FAIL: no vu_prelit.hlsl path given\n");
        failures++;
        return;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        printf("FAIL: cannot read %s\n", path);
        failures++;
        return;
    }
    static char buf[1 << 16];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    const char *want = "#if defined(ICO_VU_LEAN) && (defined(ICO_VU_NODISCARD) || "
                       "defined(ICO_VU_EARLY)) &&";
    const char *at = strstr(buf, want);
    CHECK(at != NULL);
    if (at) {
        const char *next = strstr(at, "#define VU_PS_ATTR [earlydepthstencil]");
        const char *mode = strstr(at, "ICO_DST_MODE == 0");
        CHECK(mode != NULL && next != NULL && mode < next);
    }
}

int main(int argc, char **argv)
{
    rule();
    lean();
    modules();
    hook();
    names();
    shader(argc > 1 ? argv[1] : NULL);
    printf("rd_vu_early_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
