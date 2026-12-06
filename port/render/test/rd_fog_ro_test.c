/* rd_fog_ro_test.c: the pure parts of the fog's depth read in place in
 * SCENE's read-only pass (port/render/rd_fog_ro.c, CPU only).
 *   rd__fog_ro_scan_step / _scan_verdict: after the frame's first fog, up to
 *     the first draw that certainly ends SCENE's pass (another colour
 *     target, or SCENE's colour without its depth), each command that could
 *     write SCENE's depth or stencil refuses with its reason (a Z-writing
 *     draw on SCENE's depth; DATE or PRIM.AA1 on it; a shadow command; a
 *     clear of SCENE; a copy, an exact blend or an unknown command), and
 *     nothing after that draw counts; another target's clear, a culled
 *     draw and a state command left alone; before the fog only the stencil's
 *     writes, which refuse a pass begun at or before them; no fog, no plan
 *   the 10 s line's text: held, here, the copies, stores and passes not
 *     made, the reasons
 *   the reasons' words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fog_ro.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

enum { SCENE = 1, AA1 = 7, WATER = 23 };

typedef struct Walk {
    RdFogRoScan s;
    RdStateBlock st;
    uint32_t ord;
} Walk;

static void walkBegin(Walk *w)
{
    rd__fog_ro_scan_reset(&w->s, SCENE);
    memset(&w->st, 0, sizeof(w->st));
    w->st.color = SCENE;
    w->st.depth = SCENE;
    w->st.ds.zwrite = RD_ZWRITE_ON;
    w->ord = 0;
}

/* one command of type t in list l with the walk's state; b0 a post stub's
 * kind, u0 a clear's target */
static void cmd(Walk *w, int l, uint8_t t, uint8_t b0, uint32_t u0)
{
    RdCmd c;
    memset(&c, 0, sizeof(c));
    c.type = t;
    c.b[0] = b0;
    c.u[0] = u0;
    rd__fog_ro_scan_step(&w->s, &c, &w->st, rd__cmd_is_state(t) != 0, w->ord, l);
    w->ord++;
}

static void draw(Walk *w, int l)
{
    cmd(w, l, RDC_MESH, 0, 0);
}

static void fog(Walk *w, int l)
{
    cmd(w, l, RDC_POST_STUB, RD_POST_FOG, 0);
}

/* the frame's shape: list 0 draws the scene (Z written), list 4 begins a
 * pass on SCENE (ord 2) with a sprite, then the fog; then what follows */
static void head(Walk *w)
{
    walkBegin(w);
    draw(w, 0); /* 0: the scene, Z written */
    draw(w, 0); /* 1 */
    w->st.ds.zwrite = RD_ZWRITE_OFF;
    draw(w, 4); /* 2: list 4's pass begins here */
    fog(w, 4);  /* 3 */
}

int main(void)
{
    {
        /* the plain frame: list 5's draws on SCENE without a Z write, then
         * the present's draw on another target ends the pass; a Z write
         * after that is the next pass's */
        Walk w;
        head(&w);
        CHECK(w.s.fog && w.s.fogOrd == 3u && w.s.lastStencil == 0u);
        draw(&w, 5);
        cmd(&w, 5, RDC_NOP, 0, 0);                /* a culled draw */
        cmd(&w, 5, RDC_CLEAR, 0, WATER);          /* another target's clear */
        cmd(&w, 5, RDC_ZWRITE, RD_ZWRITE_OFF, 0); /* a state command */
        w.st.color = AA1;
        w.st.depth = 0;
        draw(&w, 6);
        CHECK(w.s.closed);
        w.st.color = SCENE;
        w.st.depth = SCENE;
        w.st.ds.zwrite = RD_ZWRITE_ON;
        draw(&w, 6);
        cmd(&w, 6, RDC_SHADOW_RESET, 0, 0);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_OK);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 3) == RD_FRO_OK); /* the here form at the fog */
    }
    {
        /* SCENE's colour without its depth ends the pass too */
        Walk w;
        head(&w);
        w.st.depth = 0;
        draw(&w, 5);
        CHECK(w.s.closed);
        w.st.depth = SCENE;
        w.st.ds.zwrite = RD_ZWRITE_ON;
        draw(&w, 5);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_OK);
    }
    {
        /* a Z write on SCENE's depth after the fog, before the pass ends */
        Walk w;
        head(&w);
        draw(&w, 5);
        w.st.ds.zwrite = RD_ZWRITE_ON;
        draw(&w, 5); /* 5 */
        draw(&w, 5);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_DEPTH);
        CHECK(w.s.whyOrd == 5u && w.s.whyList == 5);
    }
    {
        /* a Z write on another target's depth (the colour SCENE's): the
         * pass on SCENE's depth ends there, nothing refused */
        Walk w;
        head(&w);
        w.st.depth = WATER;
        w.st.ds.zwrite = RD_ZWRITE_ON;
        draw(&w, 5);
        CHECK(w.s.closed && rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_OK);
    }
    {
        /* DATE, then PRIM.AA1, on SCENE after the fog: the stencil */
        Walk w;
        head(&w);
        w.st.ds.test.date = 1;
        draw(&w, 5);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_STENCIL && w.s.whyOrd == 4u);
        Walk v;
        head(&v);
        v.st.aa1 = 1;
        cmd(&v, 5, RDC_SCREEN, 0, 0);
        CHECK(rd__fog_ro_scan_verdict(&v.s, 2) == RD_FRO_STENCIL);
    }
    {
        /* each shadow command after the fog: the stencil */
        const uint8_t kinds[3] = {RDC_SHADOW_RESET, RDC_SHADOW_STRIP, RDC_SHADOW_RESOLVE};
        for (int k = 0; k < 3; k++) {
            Walk w;
            head(&w);
            cmd(&w, 5, kinds[k], 0, 0);
            CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_STENCIL);
        }
    }
    {
        /* a clear of SCENE, a copy, an exact blend, an unknown command */
        const uint8_t kinds[3] = {RDC_COPY, RDC_EXACT_BLEND, RDC_UPSCALE_POINT};
        Walk w;
        head(&w);
        cmd(&w, 5, RDC_CLEAR, 0, SCENE);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_OTHER && w.s.whyOrd == 4u);
        for (int k = 0; k < 3; k++) {
            Walk v;
            head(&v);
            cmd(&v, 5, kinds[k], 0, 0);
            /* the upscale too, though the walk counts it with the state */
            CHECK(rd__fog_ro_scan_verdict(&v.s, 2) == RD_FRO_OTHER);
        }
    }
    {
        /* the first refusal is kept */
        Walk w;
        head(&w);
        cmd(&w, 5, RDC_SHADOW_RESET, 0, 0); /* 4 */
        w.st.ds.zwrite = RD_ZWRITE_ON;
        draw(&w, 5);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_STENCIL && w.s.whyOrd == 4u);
    }
    {
        /* a stencil write before the fog: a pass begun at or before it
         * refused, one begun after it not */
        Walk w;
        walkBegin(&w);
        draw(&w, 0);                          /* 0 */
        cmd(&w, 3, RDC_SHADOW_STRIP, 0, 0);   /* 1 */
        cmd(&w, 3, RDC_SHADOW_RESOLVE, 0, 0); /* 2 */
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        w.st.ds.test.date = 1;
        draw(&w, 4); /* 3: DATE on SCENE */
        w.st.ds.test.date = 0;
        draw(&w, 4); /* 4 */
        fog(&w, 4);  /* 5 */
        draw(&w, 5);
        CHECK(w.s.lastStencil == 4u);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 1) == RD_FRO_STENCIL);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 3) == RD_FRO_STENCIL);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 4) == RD_FRO_OK);
        /* DATE on another depth before the fog: not SCENE's stencil */
        Walk v;
        walkBegin(&v);
        v.st.depth = WATER;
        v.st.ds.test.date = 1;
        draw(&v, 2);
        v.st.depth = SCENE;
        v.st.ds.test.date = 0;
        fog(&v, 4);
        CHECK(v.s.lastStencil == 0u && rd__fog_ro_scan_verdict(&v.s, 0) == RD_FRO_OK);
    }
    {
        /* the narrowed DATE (the boat's stage 42: the shadow composites'
         * DATE after the pass's begin, before the fog): where the profile's
         * DATE path is the R8 snapshot or the uber read (dateStencil off)
         * DATE writes no stencil, before the fog or after it; PRIM.AA1
         * still does; with dateStencil on (the reset's) it refuses */
        Walk w;
        walkBegin(&w);
        w.s.dateStencil = false;
        draw(&w, 0); /* 0 */
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        draw(&w, 3); /* 1: the pass begins */
        w.st.ds.test.date = 1;
        cmd(&w, 3, RDC_SCREEN, 0, 0); /* 2: a composite, DATE */
        w.st.ds.test.date = 0;
        fog(&w, 4); /* 3 */
        w.st.ds.test.date = 1;
        draw(&w, 5); /* 4: DATE after the fog */
        CHECK(w.s.lastStencil == 0u && rd__fog_ro_scan_verdict(&w.s, 1) == RD_FRO_OK);
        w.st.aa1 = 1;
        draw(&w, 5); /* 5: PRIM.AA1 */
        CHECK(rd__fog_ro_scan_verdict(&w.s, 1) == RD_FRO_STENCIL && w.s.whyOrd == 5u);
        Walk v;
        walkBegin(&v);
        draw(&v, 0);
        v.st.ds.zwrite = RD_ZWRITE_OFF;
        draw(&v, 3);
        v.st.ds.test.date = 1;
        cmd(&v, 3, RDC_SCREEN, 0, 0);
        v.st.ds.test.date = 0;
        fog(&v, 4);
        CHECK(v.s.lastStencil == 3u && rd__fog_ro_scan_verdict(&v.s, 1) == RD_FRO_STENCIL);
        /* the narrowed plan's pass end before the fog (the puddle: list 4
         * draws its water into targets of its own between the composites
         * and the fog): a pass begun before it refused, one at or after it
         * not; DATE draws in a row share their snapshot, a DATE draw after
         * another draw may end the pass */
        Walk e;
        walkBegin(&e);
        e.s.dateStencil = false;
        e.s.ends = true;
        draw(&e, 0); /* 0 */
        e.st.ds.zwrite = RD_ZWRITE_OFF;
        e.st.ds.test.date = 1;
        cmd(&e, 3, RDC_SCREEN, 0, 0); /* 1: a composite (its snapshot before the pass) */
        cmd(&e, 3, RDC_SCREEN, 0, 0); /* 2: the next composite */
        e.st.ds.test.date = 0;
        CHECK(e.s.lastEnd == 1u);
        e.st.color = WATER;
        e.st.depth = WATER;
        draw(&e, 4); /* 3: the water */
        e.st.color = SCENE;
        e.st.depth = SCENE;
        draw(&e, 4); /* 4 */
        e.st.ds.test.date = 1;
        cmd(&e, 4, RDC_SCREEN, 0, 0); /* 5: DATE after a plain draw */
        e.st.ds.test.date = 0;
        cmd(&e, 4, RDC_CLEAR, 0, WATER); /* 6: another target's clear */
        fog(&e, 4);                      /* 7 */
        CHECK(e.s.lastEnd == 5u);
        CHECK(rd__fog_ro_scan_verdict(&e.s, 1) == RD_FRO_ENDS);
        CHECK(rd__fog_ro_scan_verdict(&e.s, 4) == RD_FRO_ENDS);
        CHECK(rd__fog_ro_scan_verdict(&e.s, 5) == RD_FRO_OK);
        CHECK(rd__fog_ro_scan_verdict(&e.s, 7) == RD_FRO_OK); /* the here form */
        CHECK(strcmp(rd__fog_ro_why_text(RD_FRO_ENDS), "?") != 0);
    }
    {
        /* the narrowed Z write (the boat's list 5: ZWRITE on, ATE GREATER
         * aref 96 or 128 with AFAIL FB_ONLY, every As at or under aref):
         * the alpha plan drops the passing pixels' pass, so no depth write;
         * the scan takes the drawn verdict */
        RdStateBlock st;
        memset(&st, 0, sizeof(st));
        st.color = SCENE;
        st.depth = SCENE;
        st.ds.zwrite = RD_ZWRITE_ON;
        st.ds.test.ate = 1;
        st.ds.test.atst = RD_ATST_GREATER;
        st.ds.test.aref = 96;
        st.ds.test.afail = RD_AFAIL_FB_ONLY;
        const RdAlphaRange under = {0, 96}, over = {0, 97};
        CHECK(rd__fog_ro_alpha_no_zw(&st, under, true));
        CHECK(!rd__fog_ro_alpha_no_zw(&st, over, true));
        CHECK(!rd__fog_ro_alpha_no_zw(&st, under, false)); /* no alpha plan: two passes */
        st.ds.test.afail = RD_AFAIL_RGB_ONLY;
        CHECK(rd__fog_ro_alpha_no_zw(&st, under, true));
        st.ds.test.afail = RD_AFAIL_KEEP;
        CHECK(rd__fog_ro_alpha_no_zw(&st, under, true));
        st.ds.test.afail = RD_AFAIL_ZB_ONLY; /* the failing pixels write Z */
        CHECK(!rd__fog_ro_alpha_no_zw(&st, under, true));
        st.ds.test.afail = RD_AFAIL_FB_ONLY;
        st.ds.test.date = 1; /* the plan leaves DATE draws alone */
        CHECK(!rd__fog_ro_alpha_no_zw(&st, under, true));
        st.ds.test.date = 0;
        st.aa1 = 1;
        CHECK(!rd__fog_ro_alpha_no_zw(&st, under, true));
        st.aa1 = 0;
        st.ds.test.ate = 0; /* no alpha test: every pixel writes Z */
        CHECK(!rd__fog_ro_alpha_no_zw(&st, under, true));
        st.ds.test.ate = 1;
        st.ds.test.atst = RD_ATST_LESS; /* LESS 96 over 96..200: fails everywhere */
        CHECK(rd__fog_ro_alpha_no_zw(&st, (RdAlphaRange){96, 200}, true));
        CHECK(!rd__fog_ro_alpha_no_zw(&st, (RdAlphaRange){95, 200}, true));
        st.ds.zwrite = RD_ZWRITE_OFF;
        CHECK(rd__fog_ro_alpha_no_zw(&st, over, false));
        /* the scan: a GS Z write drawn without it passes, with it refuses */
        Walk w;
        head(&w);
        w.st.ds.zwrite = RD_ZWRITE_ON;
        RdCmd c;
        memset(&c, 0, sizeof(c));
        c.type = RDC_MESH;
        rd__fog_ro_scan_step_zw(&w.s, &c, &w.st, false, 4, 5, false);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_OK);
        rd__fog_ro_scan_step_zw(&w.s, &c, &w.st, false, 5, 5, true);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 2) == RD_FRO_DEPTH && w.s.whyOrd == 5u);
    }
    {
        /* no fog, no plan; a second fog is one more draw */
        Walk w;
        walkBegin(&w);
        draw(&w, 0);
        CHECK(rd__fog_ro_scan_verdict(&w.s, 0) == RD_FRO_OTHER);
        RdFogRoScan z;
        rd__fog_ro_scan_reset(&z, 0);
        CHECK(rd__fog_ro_scan_verdict(&z, 0) == RD_FRO_OTHER);
        Walk v;
        head(&v);
        fog(&v, 5); /* ZWRITE off in the state: no refusal */
        CHECK(v.s.fogOrd == 3u && rd__fog_ro_scan_verdict(&v.s, 2) == RD_FRO_OK);
    }
    {
        /* the 10 s line */
        uint64_t why[RD_FRO_WHY_COUNT];
        memset(why, 0, sizeof(why));
        char line[1024];
        (void)rd__fog_ro_line_text(line, sizeof(line), 600, 0, 0, why);
        CHECK(strstr(line, "window: fog in place: 600 held, 0 here (600 depth copies and 600 "
                           "depth stores not made, 0 fog passes not drawn), 0 by today's path; "
                           "0 read-only passes ended by a write") != NULL);
        why[RD_FRO_DEPTH] = 3;
        why[RD_FRO_MET] = 1;
        (void)rd__fog_ro_line_text(line, sizeof(line), 10, 2, 1, why);
        CHECK(strstr(line, "10 held, 2 here (10 depth copies and 12 depth stores not made, 2 fog "
                           "passes not drawn), 4 by today's path (3 a draw after the fog writes "
                           "SCENE's depth in the pass, 1 the read-only pass ended before the "
                           "fog); 1 read-only passes ended by a write") != NULL);
    }
    {
        /* the reasons' words */
        for (int i = 0; i < RD_FRO_WHY_COUNT; i++) {
            CHECK(strcmp(rd__fog_ro_why_text(i), "?") != 0);
        }
        CHECK(strcmp(rd__fog_ro_why_text(RD_FRO_WHY_COUNT), "?") == 0);
        CHECK(strcmp(rd__fog_ro_why_text(-1), "?") == 0);
    }
    if (failures) {
        printf("rd_fog_ro_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_fog_ro_test: ok\n");
    return 0;
}
