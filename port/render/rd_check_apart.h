/* rd_check_apart.h: how far apart two pictures of a start-up self-test are,
 * for the log line of one that failed (issue 253: a Mali-G31 whose picture
 * differed on 18 texels and whose log gave the first of them alone).  Pure:
 * no device, no renderer state (rd_check_apart_test). */
#ifndef RD_CHECK_APART_H
#define RD_CHECK_APART_H

#include <stddef.h>
#include <stdint.h>

#define RD_CAP_SHOWN 6 /* texels written out */

typedef struct RdCheckApart {
    uint64_t texels;     /* apart in any channel */
    uint64_t channel[4]; /* channels apart: R, G, B, A */
    uint64_t level[4];   /* channels apart by 1, by 2, by 3 to 8, by more */
    uint32_t largest;    /* levels */
    /* with the blend's source and destination known: the colour channels
       apart, those whose exact sum lies within 1/64 and within 1/8 of a
       level from the middle between two levels */
    uint64_t known, tie64, tie8;
} RdCheckApart;

/* got against want, both w x h RGBA8 */
void rd_check_apart(const uint8_t *got, const uint8_t *want, uint32_t w, uint32_t h,
                    RdCheckApart *out);

/* the exact (Cs - Cd) As / 128 + Cd in levels, and its distance from the
 * nearest middle between two levels (0 a tie, 0.5 a whole level) */
double rd_check_lerp(uint8_t cs, uint8_t as, uint8_t cd, double *fromTie);

/* The line's words into out: the counts, then the first RD_CAP_SHOWN texels
 * apart as "(x, y) got for want".  src the same frame with its blend off
 * (each texel the source the blend took; NULL not drawn) and dst the colour
 * under it: the texels between x0 and x1 then have their source, the exact
 * sum and its distance from a tie too.  The count written */
size_t rd_check_apart_text(const uint8_t *got, const uint8_t *want, const uint8_t *src,
                           const uint8_t dst[4], uint32_t w, uint32_t h, uint32_t x0, uint32_t x1,
                           RdCheckApart *a, char *out, size_t cap);

#endif
