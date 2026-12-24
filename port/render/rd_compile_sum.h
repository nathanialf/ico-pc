/* rd_compile_sum.h: where the pipelines' compile time of a run went, by
 * shader, and how many of the pipelines made were ever drawn with (issue
 * 253: a first start that compiled for 85 s of 147 s on a slow handheld;
 * the batches' lines name each batch's slowest alone).
 *
 * A pipeline is counted under the shader that sets its compile time: the
 * vertex shader of a VU pipeline, else the pixel shader.  The line is
 * written with the first 10 s line and then with the one after a minute, ten minutes
 * and an hour, and only where a pipeline was compiled for RD_CSUM_MIN_MS or
 * longer in all (a cache that answered everything says nothing). */
#ifndef RD_COMPILE_SUM_H
#define RD_COMPILE_SUM_H

#include <stddef.h>
#include <stdint.h>

#define RD_CSUM_NAMES 96      /* shaders kept; the rest under "others" */
#define RD_CSUM_SHOWN 10      /* named in the line */
#define RD_CSUM_MIN_MS 1000.0 /* less in all: no line */

/* one pipeline made in ms, counted under name */
void rd__csum_add(const char *name, double ms);
/* the cache's entry was drawn with (rd__get_pipeline's hit): any thread */
void rd__csum_drawn(uint32_t entry);
/* the totals forgotten (a renderer made again; the test) */
void rd__csum_reset(void);
/* the line's words, made the pipelines there are; 0 with too little to say */
size_t rd__csum_text(uint32_t made, char *out, size_t cap);
void rd__csum_line(uint32_t made); /* the 10 s line */

#endif
