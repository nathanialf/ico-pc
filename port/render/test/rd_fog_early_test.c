/* rd_fog_early_test.c: the pure parts of the fog inside SCENE's pass
 * (port/render/rd_fog_early.c, CPU only).
 *   rd__fog_early_scan_step / _scan_due: the last command that may write
 *     SCENE's depth before the first fog (a draw or post sprite on SCENE's
 *     depth with ZWRITE on, a clear of its depth, a copy or anything
 *     unknown), its list, the fog's place; a write on another target's depth
 *     and a state command left alone; a second fog left alone; a fog that
 *     reads another depth or draws into another target refused; the copy due
 *     only at a pass on SCENE's depth after that write, in a later list, not
 *     after the fog
 *   the 10 s line's text: the passes and megapixels not drawn, each reason
 *   rd__fog_early_keys_of: SCENE's depth bound, the test ALWAYS, no write
 *   the reasons' words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fog_early.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

enum { SCENE = 1, WATER = 23 };

typedef struct Walk {
    RdFogEarlyScan s;
    RdStateBlock st;
    uint32_t ord;
} Walk;

static void walkBegin(Walk *w)
{
    rd__fog_early_scan_reset(&w->s, SCENE);
    memset(&w->st, 0, sizeof(w->st));
    w->st.color = SCENE;
    w->st.depth = SCENE;
    w->st.ds.zwrite = RD_ZWRITE_ON;
    w->ord = 0;
}

/* one command of type t in list l with the walk's state; b4/u0 a clear's
   words, b0 a post stub's kind, view the fog's depth view target */
static void cmd(Walk *w, int l, uint8_t t, uint8_t b0, uint8_t b4, uint32_t u0, uint32_t view)
{
    RdCmd c;
    memset(&c, 0, sizeof(c));
    c.type = t;
    c.b[0] = b0;
    c.b[4] = b4;
    c.u[0] = u0;
    rd__fog_early_scan_step(&w->s, &c, &w->st, false, w->ord, l, view);
    w->ord++;
}

static void draw(Walk *w, int l, uint8_t t)
{
    cmd(w, l, t, 0, 0, 0, 0);
}

static void fog(Walk *w, int l)
{
    cmd(w, l, RDC_POST_STUB, RD_POST_FOG, 0, 0, 0);
}

int main(void)
{
    /* the frame's shape: list 0 meshes writing the depth, list 3 the shadow
       window and composites under ZWRITE off, list 4 meshes under ZWRITE
       off, then the fog */
    {
        Walk w;
        walkBegin(&w);
        draw(&w, 0, RDC_MESH);    /* 0: writes */
        draw(&w, 2, RDC_SKINNED); /* 1: writes */
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        draw(&w, 3, RDC_SHADOW_RESET);   /* 2 */
        draw(&w, 3, RDC_SHADOW_STRIP);   /* 3 */
        draw(&w, 3, RDC_SHADOW_RESOLVE); /* 4 */
        draw(&w, 3, RDC_SCREEN);         /* 5: a composite, no write */
        draw(&w, 4, RDC_MESH);           /* 6 */
        fog(&w, 4);                      /* 7 */
        draw(&w, 5, RDC_PARTICLES);      /* 8 */
        CHECK(w.s.done && w.s.ok);
        CHECK(w.s.lastWrite == 1u && w.s.lastList == 2);
        CHECK(w.s.fogOrd == 7u);
        CHECK(rd__fog_early_scan_due(&w.s, SCENE, 5, 3));  /* the composites' pass */
        CHECK(rd__fog_early_scan_due(&w.s, SCENE, 6, 4));  /* list 4's */
        CHECK(rd__fog_early_scan_due(&w.s, SCENE, 7, 4));  /* the fog's own pass */
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 1, 2)); /* the write's list */
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 0, 0)); /* before it */
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 8, 5)); /* after the fog */
        CHECK(!rd__fog_early_scan_due(&w.s, WATER, 5, 3)); /* another depth */
    }
    /* a write in list 4 before the fog: due only in a later list, never
       here (the fog's own list): the copy then waits for the fog */
    {
        Walk w;
        walkBegin(&w);
        draw(&w, 0, RDC_MESH); /* 0 */
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        draw(&w, 3, RDC_SCREEN); /* 1 */
        w.st.ds.zwrite = RD_ZWRITE_ON;
        draw(&w, 4, RDC_GRID); /* 2: writes */
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        draw(&w, 4, RDC_MESH); /* 3 */
        fog(&w, 4);            /* 4 */
        CHECK(w.s.done && w.s.ok && w.s.lastWrite == 2u && w.s.lastList == 4);
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 1, 3));
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 3, 4));
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 4, 4));
    }
    /* another target's depth written (the puddle's water target) and state
       commands: left alone */
    {
        Walk w;
        walkBegin(&w);
        draw(&w, 0, RDC_MESH); /* 0: writes SCENE's */
        w.st.color = WATER;
        w.st.depth = WATER;
        draw(&w, 4, RDC_MESH); /* 1: the water's own depth */
        RdCmd c;
        memset(&c, 0, sizeof(c));
        c.type = RDC_ZWRITE;
        rd__fog_early_scan_step(&w.s, &c, &w.st, true, w.ord++, 4, 0); /* 2: a state command */
        w.st.color = SCENE;
        w.st.depth = SCENE;
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        draw(&w, 4, RDC_SCREEN); /* 3 */
        fog(&w, 4);              /* 4 */
        CHECK(w.s.ok && w.s.lastWrite == 0u && w.s.lastList == 0);
        CHECK(rd__fog_early_scan_due(&w.s, SCENE, 3, 4));
    }
    /* a clear of SCENE's depth, a copy, an unknown command, a post sprite
       with the write on: each taken as a write; a clear of the colour alone
       is not */
    {
        Walk w;
        walkBegin(&w);
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        cmd(&w, 1, RDC_CLEAR, 0, 0, SCENE, 0); /* 0: the colour alone */
        CHECK(w.s.lastWrite == RD_FE_ORD_NONE && w.s.lastList == -1);
        cmd(&w, 1, RDC_CLEAR, 0, 1, SCENE, 0); /* 1: the depth */
        CHECK(w.s.lastWrite == 1u && w.s.lastList == 1);
        cmd(&w, 2, RDC_CLEAR, 0, 1, WATER, 0); /* 2: another target's */
        CHECK(w.s.lastWrite == 1u);
        draw(&w, 2, RDC_COPY); /* 3 */
        CHECK(w.s.lastWrite == 3u && w.s.lastList == 2);
        draw(&w, 3, RDC_EXACT_BLEND); /* 4 */
        CHECK(w.s.lastWrite == 4u && w.s.lastList == 3);
        w.st.ds.zwrite = RD_ZWRITE_ON;
        cmd(&w, 4, RDC_POST_STUB, RD_POST_MOTION_BLUR, 0, 0, 0); /* 5 */
        CHECK(w.s.lastWrite == 5u && w.s.lastList == 4);
        w.st.ds.zwrite = RD_ZWRITE_OFF;
        cmd(&w, 5, RDC_POST_STUB, RD_POST_MOTION_BLUR, 0, 0, 0); /* 6: no write */
        draw(&w, 5, RDC_NOP);                                    /* 7 */
        draw(&w, 5, RDC_OVERLAY_TEXT);                           /* 8 */
        CHECK(w.s.lastWrite == 5u);
        fog(&w, 6); /* 9 */
        CHECK(w.s.done && w.s.ok && w.s.fogOrd == 9u);
        CHECK(rd__fog_early_scan_due(&w.s, SCENE, 6, 5));
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 5, 4));
    }
    /* the fog reading another target's depth, or drawing into another
       target: refused; the second fog of a frame: left alone */
    {
        Walk w;
        walkBegin(&w);
        cmd(&w, 4, RDC_POST_STUB, RD_POST_FOG, 0, 0, WATER);
        CHECK(w.s.done && !w.s.ok);
        CHECK(!rd__fog_early_scan_due(&w.s, SCENE, 0, 5));
        Walk v;
        walkBegin(&v);
        v.st.color = WATER;
        fog(&v, 4);
        CHECK(v.s.done && !v.s.ok);
        Walk u;
        walkBegin(&u);
        u.st.ds.zwrite = RD_ZWRITE_OFF;
        fog(&u, 4); /* 0 */
        u.st.ds.zwrite = RD_ZWRITE_ON;
        draw(&u, 4, RDC_MESH);                               /* 1: after the fog */
        cmd(&u, 5, RDC_POST_STUB, RD_POST_FOG, 0, 0, WATER); /* 2: a second fog */
        CHECK(u.s.done && u.s.ok && u.s.fogOrd == 0u && u.s.lastWrite == RD_FE_ORD_NONE);
        /* no write at all before the fog: due at any pass on SCENE's depth up
           to it */
        CHECK(rd__fog_early_scan_due(&u.s, SCENE, 0, 4));
    }
    /* no fog: never due; no SCENE (a pass window): nothing */
    {
        Walk w;
        walkBegin(&w);
        draw(&w, 0, RDC_MESH);
        CHECK(!w.s.done && !rd__fog_early_scan_due(&w.s, SCENE, 0, 1));
        Walk v;
        walkBegin(&v);
        rd__fog_early_scan_reset(&v.s, 0);
        fog(&v, 4);
        CHECK(!v.s.done && !rd__fog_early_scan_due(&v.s, SCENE, 0, 4));
    }
    /* the 10 s line: 3 held, 1 here, 2 as before (off 1, the path 1) at
       3042 x 1440: 7 passes, 30.7 Mpx */
    {
        uint64_t why[RD_FE_WHY_COUNT];
        memset(why, 0, sizeof(why));
        why[RD_FE_WHY_OFF] = 1;
        why[RD_FE_WHY_PATH] = 1;
        char line[1024];
        const int n = rd__fog_early_line_text(line, sizeof(line), 3, 1, 2, why, 3042, 1440);
        CHECK(n > 0 && (size_t)n < sizeof(line));
        CHECK(strncmp(line, "window: fog early: 3 fogs in SCENE's open pass", 46) == 0);
        CHECK(strstr(line, "1 with the depth bound after its copy, 2 as before (1 off, 1 the fog "
                           "reads the depth in place") != NULL);
        CHECK(strstr(line, "of 6; at most 7 full-target passes fewer (30.7 Mpx of 3042x1440") !=
              NULL);
        printf("%s\n", line);
    }
    /* the keys: SCENE's depth bound, ALWAYS, no write */
    {
        RdDrawPass pl[2];
        memset(pl, 0, sizeof(pl));
        pl[0].key.gs.ztst = RD_ZTST_GEQUAL;
        pl[1].key.gs.zwrite = RD_ZWRITE_ON;
        rd__fog_early_keys_of(pl, 2);
        for (int i = 0; i < 2; i++) {
            CHECK(pl[i].key.depthFmt == RHI_FMT_D32F_S8);
            CHECK(pl[i].key.gs.ztst == RD_ZTST_ALWAYS);
            CHECK(pl[i].key.gs.zwrite == RD_ZWRITE_OFF);
        }
    }
    /* the reasons' words */
    for (int i = 0; i < RD_FE_WHY_COUNT; i++) {
        CHECK(rd__fog_early_why_text(i)[0] != '\0' && strcmp(rd__fog_early_why_text(i), "?") != 0);
    }
    CHECK(strcmp(rd__fog_early_why_text(RD_FE_WHY_COUNT), "?") == 0);
    if (failures) {
        printf("rd_fog_early: %d failures\n", failures);
        return 1;
    }
    printf("rd_fog_early: ok\n");
    return 0;
}
