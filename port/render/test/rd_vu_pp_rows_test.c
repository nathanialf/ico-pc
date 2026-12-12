/* rd_vu_pp_rows_test: the VU pre-pass records' content key and the unchanged count between two
 * pictures' keys (port/render/rd_vu_pp_rows.h), on synthetic entries; each with a sabotage twin
 * the checks must catch; the rows' words and names. */
#include <stdio.h>
#include <string.h>

#include "rd_vu_pp_rows.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* the sabotage twin of the key: the parts' bytes alone, no lengths */
static uint64_t keyNoLengths(const void *const *parts, const size_t *sizes, uint32_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (uint32_t k = 0; k < n; k++) {
        const unsigned char *p = parts[k];
        for (size_t i = 0; i < sizes[k]; i++) {
            h = (h ^ p[i]) * 1099511628211ull;
        }
    }
    return h;
}

/* the sabotage twin of the count: every key of cur found in prev counts, a key of prev matched
   more than once */
static uint32_t unchangedReusing(const uint64_t *prev, uint32_t np, const uint64_t *cur,
                                 uint32_t nc)
{
    uint32_t same = 0;
    for (uint32_t i = 0; i < nc; i++) {
        for (uint32_t j = 0; j < np; j++) {
            if (prev[j] == cur[i]) {
                same++;
                break;
            }
        }
    }
    return same;
}

/* a synthetic entry: its VuCB-like constants (a matrix and colours), its source and vertices */
typedef struct Entry {
    float mem[8][4];
    unsigned long long stream[3];
    unsigned vertices;
} Entry;

static uint64_t entryKey(const Entry *e)
{
    const void *const parts[3] = {e->mem, e->stream, &e->vertices};
    const size_t sizes[3] = {sizeof(e->mem), sizeof(e->stream), sizeof(e->vertices)};
    return rd__ppr_key(parts, sizes, 3);
}

int main(void)
{
    /* the key: equal inputs one key; one float of the matrix another; the stream's offset
       another; the vertex count another */
    Entry a, b;
    memset(&a, 0, sizeof(a));
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 4; j++) {
            a.mem[i][j] = (float)(i * 4 + j) * 0.25f;
        }
    }
    a.stream[0] = 7;
    a.stream[1] = 4096;
    a.stream[2] = 1536;
    a.vertices = 96;
    b = a;
    CHECK(entryKey(&a) == entryKey(&b));
    b.mem[3][1] += 1.0f / 1024.0f; /* the camera moved a little */
    CHECK(entryKey(&a) != entryKey(&b));
    b = a;
    b.stream[1] += 16; /* the mesh at another place in the arena */
    CHECK(entryKey(&a) != entryKey(&b));
    b = a;
    b.vertices = 95;
    CHECK(entryKey(&a) != entryKey(&b));
    /* a byte moved from one part to the next: the key differs; the twin without the lengths
       collides (the check catches it) */
    const char ab[2] = {'a', 'b'}, c1[1] = {'c'}, a1[1] = {'a'}, bc[2] = {'b', 'c'};
    const void *const p1[2] = {ab, c1}, *const p2[2] = {a1, bc};
    const size_t s1[2] = {2, 1}, s2[2] = {1, 2};
    CHECK(rd__ppr_key(p1, s1, 2) != rd__ppr_key(p2, s2, 2));
    CHECK(keyNoLengths(p1, s1, 2) == keyNoLengths(p2, s2, 2)); /* the twin's collision */
    /* an empty part (no bones) and a missing part are not the same key */
    const void *const q1[2] = {ab, NULL}, *const q2[1] = {ab};
    const size_t z1[2] = {2, 0}, z2[1] = {2};
    CHECK(rd__ppr_key(q1, z1, 2) != rd__ppr_key(q2, z2, 1));

    /* the unchanged count: picture 1's entries 10, 20, 20, 30 against picture 2's 20, 20, 20, 40
       (one entry recorded three times, e.g. the same lamp drawn in three lists): two of picture
       2's 20s are unchanged (picture 1 had two), not three; their vertices summed */
    const uint64_t prev[4] = {10, 20, 20, 30}, cur[4] = {20, 40, 20, 20};
    const uint32_t vc[4] = {100, 7, 50, 25};
    uint64_t verts = 0;
    CHECK(rd__ppr_unchanged(prev, 4, cur, vc, 4, &verts) == 2);
    CHECK(verts == 150);
    CHECK(unchangedReusing(prev, 4, cur, 4) == 3); /* the twin counts too many: caught */
    CHECK(rd__ppr_unchanged(prev, 0, cur, vc, 4, &verts) == 0 && verts == 0);
    CHECK(rd__ppr_unchanged(prev, 4, cur, NULL, 4, &verts) == 2 && verts == 0);
    /* a still picture: every entry unchanged; a moved camera (every matrix changed): none */
    Entry pic[3];
    uint64_t k1[3], k2[3], k3[3];
    for (int i = 0; i < 3; i++) {
        pic[i] = a;
        pic[i].stream[1] = 4096u * (unsigned)(i + 1);
        k1[i] = entryKey(&pic[i]);
    }
    for (int i = 0; i < 3; i++) {
        k2[i] = entryKey(&pic[i]);
        pic[i].mem[0][3] += 0.5f; /* the view moved */
        k3[i] = entryKey(&pic[i]);
    }
    CHECK(rd__ppr_unchanged(k1, 3, k2, NULL, 3, &verts) == 3);
    CHECK(rd__ppr_unchanged(k1, 3, k3, NULL, 3, &verts) == 0);

    /* the rows' words and names */
    CHECK(strcmp(rd__ppr_word(RD_PPR_OFF), "off") == 0);
    CHECK(strcmp(rd__ppr_word(RD_PPR_COMPUTE), "compute") == 0);
    CHECK(strcmp(rd__ppr_word(RD_PPR_COUNT), "?") == 0);
    CHECK(strcmp(rd__ppr_word(RD_PPR_SKIN), "skin") == 0);
    for (int k = 0; k < RD_PPR_COUNT; k++) {
        CHECK(strcmp(rd__ppr_word(k), "?") != 0); /* every row has its word */
        CHECK(strncmp(rd__ppr_name(k), "the VU pre-pass", 15) == 0);
        for (int j = 0; j < k; j++) {
            CHECK(strcmp(rd__ppr_name(k), rd__ppr_name(j)) != 0);
        }
    }
    CHECK(rd__ppr_name(RD_PPR_COUNT)[0] == '\0');
    /* the default sweep (ROWS not naming the family): every row but the record's other buffered
       way (a mode the run's start-up self-test never judged); nothing past the table */
    for (int k = 0; k < RD_PPR_COUNT; k++) {
        CHECK(rd__ppr_default_offer(k) == (k != RD_PPR_COMPUTE && k != RD_PPR_STORES));
    }
    CHECK(!rd__ppr_default_offer(RD_PPR_NONE));
    CHECK(!rd__ppr_default_offer(RD_PPR_COUNT));
    /* no device: no row can run, none forced */
    CHECK(!rd__ppr_can(RD_PPR_ON));
    CHECK(rd__ppr_row() == RD_PPR_NONE);
    if (s_fail) {
        printf("rd_vu_pp_rows_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_vu_pp_rows_test: ok\n");
    return 0;
}
