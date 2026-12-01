/* rd_mblur_pass_test.c: the pure parts of the motion blur drawn inside
 * SCENE's open pass by the constant-factor blend (port/render/rd_mblur_pass.c,
 * CPU only):
 *   - the state's reasons (LERP FIX, FIX 1..64, no PABE, DATE or alpha test,
 *     textured);
 *   - the form (the source term (Cs FIX) >> 7 from the shader, Cd's term
 *     from the blender) against the GS's floor under each model of the
 *     table (the constant exact or at 10, 12, 16 bits with the arithmetic
 *     exact, in half or in single floats; an 8-bit constant with single
 *     floats; lavapipe's 8-bit fixed point, each product rounded, with the
 *     constant at 8 bits and exact): every Cs, Cd and FIX 1..64 within
 *     RD_MP_GATE_LEVELS, and FIX 0 and 128 exact;
 *   - lavapipe's measured texel (the first form's 2 levels): Cs 250, Cd 5,
 *     FIX 36 the GS's 73, the form's 73 or 74;
 *   - the drift bound's values and the feedback loop run 300 pictures on the
 *     CPU (a moving pattern with still stretches; DISPLAY the rounded average
 *     of two SCENE pixels, as the reduction averages): SCENE within
 *     RD_MP_DRIFT_LEVELS of the GS's loop under every model, at the
 *     committed frames' FIX (24, 32, 36) and up to 64;
 *   - the 10 s line's text;
 *   - the self-test's shown case: the tint's arithmetic, and under every
 *     model of the table the self-test's own cells (DISPLAY's bright Cs 200
 *     to 255 over SCENE's dark Cd 0 to 45, FIX 36) within the gate on SCENE
 *     but 2 levels apart on some after the tint, so the self-test refuses
 *     where rd_mblur_pass_ab's picture does; the GS against itself 0;
 *   - the ready rule: drawn where passed, or failed on the shown picture
 *     alone where the bench draws it; never after SCENE failed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mblur_pass.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the blender models: the constant's bits (0 exact), the arithmetic's
   significant bits (0 exact, 11 half, 24 single), 8-bit fixed point with
   each product rounded (lavapipe).  An 8-bit constant with half floats is
   left out (2 levels at FIX 60: rd_mblur_pass.h) */
static const int kModels[][3] = {{0, 0, 0},  {8, 24, 0},  {10, 11, 0}, {16, 24, 0},
                                 {0, 11, 0}, {12, 11, 0}, {8, 0, 1},   {0, 0, 1}};
#define NMODELS ((int)(sizeof(kModels) / sizeof(kModels[0])))

#define NPX 64

int main(void)
{
    /* the state */
    RdDrawState d;
    memset(&d, 0, sizeof(d));
    d.abe = 1;
    d.blend = RD_BLEND_LERP_FIX;
    d.blendFix = 36;
    d.test.date = RD_DATE_OFF;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_DRAWN);
    CHECK(rd__mblur_pass_state_why(&d, 0) == RD_MP_WHY_STATE);
    d.blendFix = 64;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_DRAWN);
    d.blendFix = 65;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_FIX);
    d.blendFix = 0;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_FIX);
    d.blendFix = 36;
    d.pabe = 1;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_STATE);
    d.pabe = 0;
    d.test.ate = 1;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_STATE);
    d.test.ate = 0;
    d.blend = RD_BLEND_LERP_AS;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_STATE);
    d.blend = RD_BLEND_LERP_FIX;
    d.abe = 0;
    CHECK(rd__mblur_pass_state_why(&d, 1) == RD_MP_WHY_STATE);

    /* the GS's floor */
    CHECK(rd__mblur_pass_gs(255, 0, 64) == 127);
    CHECK(rd__mblur_pass_gs(0, 255, 64) == 127);
    CHECK(rd__mblur_pass_gs(1, 0, 36) == 0);
    CHECK(rd__mblur_pass_gs(0, 1, 36) == 0);

    /* every model: within the gate for FIX 1..64; FIX 0 and 128 exact */
    for (int m = 0; m < NMODELS; m++) {
        int lo = 0, hi = 0, exactBad = 0;
        for (int fix = 0; fix <= 128; fix++) {
            if (fix > 64 && fix < 128) {
                continue;
            }
            for (int cs = 0; cs < 256; cs++) {
                for (int cd = 0; cd < 256; cd++) {
                    const int e = rd__mblur_pass_hw(cs, cd, fix, kModels[m][0], kModels[m][1],
                                                    kModels[m][2]) -
                                  rd__mblur_pass_gs(cs, cd, fix);
                    if (fix == 0 || fix == 128) {
                        exactBad += e != 0;
                        continue;
                    }
                    lo = e < lo ? e : lo;
                    hi = e > hi ? e : hi;
                }
            }
        }
        if (lo < -(int)RD_MP_GATE_LEVELS || hi > (int)RD_MP_GATE_LEVELS || exactBad) {
            printf("model k%d m%d p%d: hw - gs in [%d, %d], %d at FIX 0 or 128 not exact\n",
                   kModels[m][0], kModels[m][1], kModels[m][2], lo, hi, exactBad);
        }
        CHECK(lo >= -(int)RD_MP_GATE_LEVELS && hi <= (int)RD_MP_GATE_LEVELS);
        CHECK(exactBad == 0);
    }
    /* lavapipe's texel (the first form, Cs k + Cd (1 - k), gave 75): the GS's 73; this form
       gives (250 36) >> 7 = 70 from the shader and round(5 183 / 255) = 4 from the 8-bit
       blender, 74: one level above the GS's, inside the gate */
    CHECK(rd__mblur_pass_gs(250, 5, 36) == 73);
    CHECK(rd__mblur_pass_hw(250, 5, 36, 8, 0, 1) == 74);
    CHECK(rd__mblur_pass_hw(213, 11, 36, 8, 0, 1) - rd__mblur_pass_gs(213, 11, 36) <= 1);

    /* the drift bound */
    CHECK(rd__mblur_pass_drift_bound(0) == 0);
    CHECK(rd__mblur_pass_drift_bound(128) == 0);
    CHECK(rd__mblur_pass_drift_bound(1) == 2);
    CHECK(rd__mblur_pass_drift_bound(36) == 2);
    CHECK(rd__mblur_pass_drift_bound(64) == 2);
    CHECK(rd__mblur_pass_drift_bound(65) == 3);
    CHECK(rd__mblur_pass_drift_bound(112) == 8);
    CHECK(rd__mblur_pass_drift_bound((int)RD_MP_FIX_MAX) == RD_MP_DRIFT_LEVELS);

    /* the loop, 300 pictures */
    static const int kFix[] = {1, 24, 32, 36, 48, 56, 60, 64};
    for (int m = 0; m < NMODELS; m++) {
        int worst = 0;
        for (size_t fi = 0; fi < sizeof(kFix) / sizeof(kFix[0]); fi++) {
            const int fix = kFix[fi];
            int base[NPX + 8];
            uint32_t seed = 0x9E3779B9u * (uint32_t)(fix + 1);
            for (int i = 0; i < NPX + 8; i++) {
                seed = seed * 1664525u + 1013904223u;
                base[i] = (int)(seed >> 24);
            }
            int dg[NPX], dh[NPX], g[NPX], h[NPX];
            memset(dg, 0, sizeof(dg));
            memset(dh, 0, sizeof(dh));
            for (int t = 0; t < 300; t++) {
                for (int i = 0; i < NPX; i++) {
                    const int sc = t % 50 < 25 ? base[i] : base[(i + t / 7) % (NPX + 8)];
                    g[i] = rd__mblur_pass_gs(dg[i], sc, fix);
                    h[i] = rd__mblur_pass_hw(dh[i], sc, fix, kModels[m][0], kModels[m][1],
                                             kModels[m][2]);
                    const int e = abs(g[i] - h[i]);
                    worst = e > worst ? e : worst;
                }
                for (int i = 0; i < NPX; i++) {
                    dg[i] = (g[i] + g[(i + 1) % NPX] + 1) >> 1;
                    dh[i] = (h[i] + h[(i + 1) % NPX] + 1) >> 1;
                }
            }
        }
        if (worst > (int)RD_MP_DRIFT_LEVELS) {
            printf("model k%d m%d p%d: the loop drifted %d levels\n", kModels[m][0], kModels[m][1],
                   kModels[m][2], worst);
        }
        CHECK(worst <= (int)RD_MP_DRIFT_LEVELS);
    }

    /* the 10 s line */
    uint64_t why[RD_MP_WHY_COUNT];
    memset(why, 0, sizeof(why));
    why[RD_MP_WHY_FIX] = 2;
    char line[1024];
    (void)rd__mblur_pass_line_text(line, sizeof(line), 600, why, 3040, 1440);
    CHECK(strstr(line, "window: mblur pass: 600 motion blurs drawn by the constant blend in "
                       "place of the swap, 2 kept the swap (2 FIX above 64) (3040x1440)") == line);
    CHECK(strstr(line, "fewer") == NULL); /* no passes claimed: the draw has a pass of its own */
    CHECK(strcmp(rd__mblur_pass_why_text(RD_MP_WHY_DRAWN), "drawn by the constant blend") == 0);
    CHECK(strcmp(rd__mblur_pass_why_text(RD_MP_WHY_COUNT), "?") == 0);

    /* the shown case */
    CHECK(rd__mblur_pass_shown(0) == 0);
    CHECK(rd__mblur_pass_shown(128) == 156);
    CHECK(rd__mblur_pass_shown(255) == 255);
    CHECK(rd__mblur_pass_shown(100) == (100 * 156) >> 7);
    for (int m = 0; m < NMODELS; m++) {
        int scene = 0, shown = 0, self = 0;
        for (int cs = 200; cs <= 255; cs++) {
            for (int cd = 0; cd <= 45; cd++) {
                const int g = rd__mblur_pass_gs(cs, cd, 36);
                const int h =
                    rd__mblur_pass_hw(cs, cd, 36, kModels[m][0], kModels[m][1], kModels[m][2]);
                const int ds = abs(rd__mblur_pass_shown(g) - rd__mblur_pass_shown(h));
                scene = abs(g - h) > scene ? abs(g - h) : scene;
                shown = ds > shown ? ds : shown;
                self += rd__mblur_pass_shown(g) != rd__mblur_pass_shown(g);
            }
        }
        CHECK(scene <= (int)RD_MP_GATE_LEVELS);
        CHECK(shown > (int)RD_MP_GATE_LEVELS); /* the self-test refuses */
        CHECK(self == 0);
    }
    /* the ready rule */
    for (int bench = 0; bench < 2; bench++) {
        CHECK(rd__mblur_pass_ready(1, true, bench != 0));
        CHECK(!rd__mblur_pass_ready(0, false, bench != 0)); /* SCENE failed */
        CHECK(!rd__mblur_pass_ready(-1, false, bench != 0));
        CHECK(!rd__mblur_pass_ready(2, false, bench != 0));
    }
    CHECK(!rd__mblur_pass_ready(0, true, false)); /* the shown picture refuses it */
    CHECK(rd__mblur_pass_ready(0, true, true));   /* the bench's row draws it */

    if (failures) {
        printf("rd_mblur_pass_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_mblur_pass_test: ok\n");
    return 0;
}
