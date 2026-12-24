/* rd_shot_draws_test.c: the character draws of a capture in words
 * (rd_shot_draws.h), on frames made here: a draw with its bones against the
 * tick before's, one not drawn the tick before, bones that are not finite, a
 * payload that does not hold them, other draws left out, the rows' limit, a
 * short buffer, no frame.  CPU only. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_shot_draws.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define HEAD (sizeof(RdVuPayload) + sizeof(RdVuBlock))

static const char *name(const RdCmd *c)
{
    return c->u[0] == 1u ? "ico" : "yorda";
}

static RdFrame f, p;
static RdCmd fc[80], pc[4];
static uint8_t fb[4096], pb[4096];
static char t[16384];

/* a skinned draw of two bone rows at `at` */
static void draw(RdFrame *fr, RdCmd *c, uint32_t mesh, uint32_t key, uint32_t at, float v)
{
    const RdVuPayload pl = {.code = 5, .clip = 1, .firstBatch = 2, .batchCount = 9, .boneQw = 2};
    const float row[8] = {1.0f, v, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};

    memset(c, 0, sizeof *c);
    c->type = RDC_SKINNED;
    c->u[0] = mesh;
    c->keyLo = key;
    c->u[1] = at;
    c->u[2] = (uint32_t)(HEAD + sizeof row);
    memcpy(fr->payload + at, &pl, sizeof pl);
    memcpy(fr->payload + at + HEAD, row, sizeof row);
}

int main(void)
{
    f.payload = fb;
    p.payload = pb;
    f.payloadSize = p.payloadSize = sizeof fb;
    f.number = 812;
    f.lists[3].cmds = fc;
    p.lists[3].cmds = pc;
    CHECK(sizeof fb >= 3u * (HEAD + 32u));
    draw(&f, &fc[0], 1, 77, 0, 250.0f);
    fc[1].type = RDC_MESH;
    draw(&f, &fc[2], 2, 78, (uint32_t)HEAD + 32u, NAN);
    f.lists[3].count = 3;
    draw(&p, &pc[0], 1, 77, 0, 249.5f);
    p.lists[3].count = 1;
    CHECK(rd__shot_draws(&f, &p, name, t, sizeof t) == strlen(t));
    if (strcmp(t, "character: list 3 draw 0 \"ico\" program 5, clip 1, batches 9 from 2, bones 2 "
                  "rows (largest 250, not finite 0), the tick before: moved 0.5 at most\n"
                  "character: list 3 draw 2 \"yorda\" program 5, clip 1, batches 9 from 2, bones 2 "
                  "rows (largest 1, not finite 1), the tick before: not drawn\n"
                  "characters: 2 skinned draws in frame 812\n") != 0) {
        printf("FAIL got:\n%s", t);
        failures++;
    }
    /* a command past its payload: no bones read */
    fc[0].u[1] = (uint32_t)sizeof fb - 8u;
    (void)rd__shot_draws(&f, &p, name, t, sizeof t);
    CHECK(strstr(t, "bones 0 rows (largest 0, not finite 0), the tick before: other bones") !=
          NULL);
    /* the limit */
    for (int i = 0; i < 80; i++) {
        draw(&f, &fc[i], 1, 77, 0, 1.0f);
    }
    f.lists[3].count = 80;
    (void)rd__shot_draws(&f, NULL, name, t, sizeof t);
    CHECK(strstr(t, "draw 63 ") && !strstr(t, "draw 64 ") &&
          strstr(t, "characters: 80 skinned draws in frame 812 (the first 64 listed)\n"));
    CHECK(rd__shot_draws(&f, &p, name, t, 40) == 39u && strlen(t) == 39u);
    (void)rd__shot_draws(NULL, NULL, name, t, sizeof t);
    CHECK(strcmp(t, "characters: no frame\n") == 0);
    printf("rd_shot_draws_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
