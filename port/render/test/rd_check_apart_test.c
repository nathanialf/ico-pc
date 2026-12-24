/* rd_check_apart_test: the words of a failed self-test's two pictures
 * (rd_check_apart.h): the counts by channel and by level, the first texels,
 * the exact blend of the source and its distance from a tie (the texel a
 * Mali-G31 gave: source 73 4B 57 1A over 20 30 40, G 53.484), pictures the
 * same, and a short buffer cut.  No device. */
#include <math.h>
#include <string.h>

#include "rd_check_apart.h"
#include "../../test/ico_check.h"

int main(void)
{
    static uint8_t want[8 * 4 * 4], got[8 * 4 * 4], src[8 * 4 * 4];
    static const uint8_t dst[4] = {0x20, 0x30, 0x40, 0x80};
    memset(want, 0x40, sizeof(want));
    memcpy(got, want, sizeof(got));
    memset(src, 0x10, sizeof(src));
    RdCheckApart a;
    char t[1024];
    (void)rd_check_apart_text(got, want, src, dst, 8, 4, 0, 8, &a, t, sizeof(t));
    CHECK(a.texels == 0 && a.largest == 0 && strstr(t, "0 texels, at most 0 levels") == t, "%s", t);
    CHECK(strstr(t, "the first") == NULL, "%s", t);

    double tie = 0.0;
    const double v = rd_check_lerp(0x4B, 0x1A, 0x30, &tie);
    CHECK(fabs(v - 53.484375) < 1e-9 && fabs(tie - 0.015625) < 1e-9, "%f %f", v, tie);

    /* (3, 1): G by one; (5, 2): R by two and A by nine, outside the cell */
    const size_t i = (1u * 8u + 3u) * 4u, j = (2u * 8u + 5u) * 4u;
    static const uint8_t w0[4] = {0x31, 0x35, 0x45, 0x1A}, g0[4] = {0x31, 0x36, 0x45, 0x1A},
                         s0[4] = {0x73, 0x4B, 0x57, 0x1A};
    memcpy(want + i, w0, 4);
    memcpy(got + i, g0, 4);
    memcpy(src + i, s0, 4);
    got[j] = 0x42;
    got[j + 3] = 0x49;
    const size_t n = rd_check_apart_text(got, want, src, dst, 8, 4, 0, 5, &a, t, sizeof(t));
    CHECK(n == strlen(t), "%zu for %zu", n, strlen(t));
    CHECK(strcmp(t, "2 texels, at most 9 levels; channels R 1 G 1 B 0 A 1; by 1 level 1, by 2 1, "
                    "by 3 to 8 0, by more 1; the first: (3, 1) 3136451A for 3135451A [source "
                    "734B571A, exact 48.859 53.484 68.672], (5, 2) 42404049 for 40404040; of the 1 "
                    "colour channels apart 1 lie within 1/64 level of the middle between two "
                    "levels, 1 within 1/8") == 0,
          "%s", t);
    (void)rd_check_apart_text(got, want, NULL, dst, 8, 4, 0, 8, &a, t, sizeof(t));
    CHECK(a.known == 0 && strstr(t, "source") == NULL, "%s", t);
    char s[10];
    CHECK(rd_check_apart_text(got, want, src, dst, 8, 4, 0, 8, &a, s, sizeof(s)) == 9 &&
              strlen(s) == 9,
          "%s", s);
    return ico_check_summary("rd_check_apart_test");
}
