/* rd_ledger_block_test.c: a 10 s block's models out of the scene ledger's
 * counts (rd_ledger_block.h), and the camera's eye and direction from its
 * matrices (rd_view_dir.h).  Made-up counts, no device. */
#include "rd_ledger_block.h"
#include "rd_view_dir.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int s_fails;

static void ok(int cond, const char *what)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", what);
        s_fails++;
    }
}

static RdLedgerTable s_cur, s_rep;
static uint64_t s_out[RD_LEDGER_SLOTS];

static void draw(const char *name, uint32_t draws, uint32_t tris)
{
    const int k = rd_ledger_slot(&s_cur, name);

    s_cur.e[k].draws += draws;
    s_cur.e[k].tris += tris;
}

static void out(const char *name, uint32_t draws, uint32_t tris)
{
    const int k = rd_ledger_slot(&s_rep, name);

    s_rep.e[k].drops[RD_LEDGER_FRUSTUM] += draws;
    s_out[k] += tris;
}

static int near(double a, double b)
{
    return fabs(a - b) < 1e-6;
}

int main(void)
{
    static RdLedgerMark mark;
    static RdLedgerBlock b;
    char name[RD_LEDGER_NAME];

    rd_ledger_table_reset(&s_cur);
    rd_ledger_table_reset(&s_rep);
    draw("old", 1000, 900000);
    rd_ledger_block_diff(&mark, 5, 100, 200, &s_cur, &s_rep, s_out, &b);
    ok(!b.valid, "a stage's first block is not valid");

    /* 10 ticks, 20 pictures (two a tick) */
    draw("fall", 20, 10000);
    draw("wall", 10, 20000);
    draw("behind", 10, 50000);
    out("wall", 10, 20000);    /* seen in half the pictures */
    out("behind", 20, 100000); /* in none */
    rd_ledger_block_diff(&mark, 5, 110, 220, &s_cur, &s_rep, s_out, &b);
    ok(b.valid && b.ticks == 10 && b.pictures == 20, "the block's ticks and pictures");
    ok(b.models == 2 && b.n == 2, "neither the block before's model nor the unseen one");
    ok(strcmp(b.top[0].name, "fall") == 0 && near(b.top[0].tris, 1000.0) &&
           near(b.top[0].draws, 2.0),
       "the most triangles first, a picture's");
    ok(strcmp(b.top[1].name, "wall") == 0 && near(b.top[1].tris, 1000.0) &&
           near(b.top[1].outDraws, 0.5) && near(b.top[1].draws, 0.5),
       "the triangles left out taken off");
    ok(near(b.tris, 2000.0), "the block's triangles");

    rd_ledger_block_diff(&mark, 5, 110, 220, &s_cur, &s_rep, s_out, &b);
    ok(b.valid && b.models == 0 && b.n == 0, "nothing drawn since: nothing");

    for (uint32_t i = 0; i < 20; i++) {
        snprintf(name, sizeof name, "m%u", i);
        draw(name, 1, 100 * (i + 1));
    }
    rd_ledger_block_diff(&mark, 5, 111, 221, &s_cur, &s_rep, s_out, &b);
    ok(b.models == 20 && b.n == RD_LEDGER_BLOCK_TOP && strcmp(b.top[0].name, "m19") == 0 &&
           strcmp(b.top[RD_LEDGER_BLOCK_TOP - 1].name, "m14") == 0,
       "the largest kept of many, in order");
    rd_ledger_block_diff(&mark, 6, 5, 9, &s_cur, &s_rep, s_out, &b);
    ok(!b.valid, "another stage: not valid");

    {
        /* turned a quarter about y and moved: x' = z - 30, y' = y + 20,
           z' = -x + 100 (columns), so the eye is (100, -20, 30) */
        const float view[16] = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, -30, 20, 100, 1};
        float proj[16] = {0}, eye[3], dir[3];

        proj[11] = 1.0f;
        ok(rd_view_dir_of(view, proj, eye, dir) && near(eye[0], 100.0) && near(eye[1], -20.0) &&
               near(eye[2], 30.0),
           "the eye");
        ok(near(dir[0], -1.0) && near(dir[1], 0.0) && near(dir[2], 0.0), "w = z: along +z'");
        proj[11] = -1.0f;
        ok(rd_view_dir_of(view, proj, eye, dir) && near(dir[0], 1.0), "w = -z: along -z'");
        memset(proj, 0, sizeof proj);
        ok(!rd_view_dir_of(proj, proj, eye, dir), "no inverse: no camera");
    }
    fprintf(stderr, "rd_ledger_block_test: %s\n", s_fails == 0 ? "passed" : "FAILED");
    return s_fails == 0 ? 0 : 1;
}
