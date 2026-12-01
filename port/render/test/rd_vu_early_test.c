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
 *   pass     the renderer's hook before any self-test (state held or off):
 *            nothing turned, nothing counted
 *   names    every reason's words, the eighteen twins' names against the
 *            slots (RD_FS_VU_EARLY .. RD_FS_VU_EARLY_LAST, rd__vez_key_is,
 *            rd__vez_fs_name), the switch's words
 *   shader   the attribute's condition in vu_prelit.hlsl takes ICO_VU_EARLY
 *            (the twins' build) beside ICO_VU_NODISCARD, under ICO_VU_LEAN
 *            and ICO_DST_MODE 0 alone */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vu_early.h"
#include "rd_vu_pm.h"
#include "rd_internal.h"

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
    for (int e = 0; e < RD_VPM_ENTRIES; e++) {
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
    CHECK(twins == RD_VEZ_ENTRIES);
    for (int i = 0; i < RD_VEZ_ENTRIES; i++) {
        CHECK(seen[i] == 1);
    }
    RdVezPass p = pass(-1);
    int ez = 0;
    CHECK(rd_vez_eligible(&p, &ez) == -1 && ez == -1);
    p.pm = RD_VPM_ENTRIES;
    CHECK(rd_vez_eligible(&p, &ez) == -1);
    CHECK(rd_vez_pm_of(-1) == -1 && rd_vez_pm_of(RD_VEZ_ENTRIES) == -1);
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
    CHECK(strstr(st, "0 premultiplied passes through the early twins (none)") != NULL);
    CHECK(strstr(st, "kept on the premultiplied entries: none") != NULL);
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
    hook();
    names();
    shader(argc > 1 ? argv[1] : NULL);
    printf("rd_vu_early_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
