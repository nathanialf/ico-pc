/*
 * port/platform/test/pic_log_race_test.c
 *
 * The per-picture ring read while it is written (pic_log.h: one writer,
 * readers on other threads take each row by its sequence number and skip
 * one being written or overwritten).  A writer thread laps the ring as fast
 * as it can, every field of row k made from k; the reader formats the whole
 * table 200 times meanwhile (pic_log_text, as the dump worker and a crash
 * handler do) and checks every row line it prints: its replay number k, and
 * its frame, triangles, draws, CPU time and GPU time all k's, so a row torn
 * between two writes (a field of one lap, another of the next) fails.  At
 * least some rows printed and some left out and counted (the reader really
 * ran beside the writer).  Bounded: the reader stops after 200 passes or
 * once it has printed 20000 rows, whichever comes first (with the two
 * threads time-sliced on one CPU a pass prints most of the table, and 200
 * such passes took 1.4 s of the writer's slices; beside a free CPU a pass
 * prints a few rows and all 200 run), and the writer stops when the reader
 * is done or after 400 million rows.  CPU only, no sleep.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"
#include "pic_log.h"

static PicLog s_log;
static int s_done;       /* __atomic: the reader finished */
static uint32_t s_wrote; /* __atomic: rows the writer made */

static void fill(PicRow *r, uint32_t k)
{
    memset(r, 0, sizeof(*r));
    r->tMs = 1000.0 + (double)(k % 100000u);
    r->replay = k;
    r->frame = k * 3u;
    r->tris = k * 7u;
    r->draws = k & 1023u;
    r->kind = PIC_KIND_PRESENTED;
    r->picture = 1;
    r->stage = (int16_t)(k % 50u);
    r->scene = 0;
    r->onGpu = (uint8_t)(1u + k % 3u);
    for (int i = 0; i < PIC_CPU_PARTS; i++) {
        r->cpuMs[i] = (float)(k % 1000u) / 4.0f; /* exact in float, printed exactly */
    }
    r->gpuMs = (float)(k % 512u) / 2.0f;
    r->intervalMs = -1.0f;
}

static void writerMain(void *u)
{
    (void)u;
    PicRow r;
    for (uint32_t k = 1; k < 400000000u && !__atomic_load_n(&s_done, __ATOMIC_ACQUIRE); k++) {
        fill(&r, k);
        pic_log_add(&s_log, &r);
        __atomic_store_n(&s_wrote, k, __ATOMIC_RELEASE);
    }
}

/* the column index of name in the columns line (-1 none) */
static int column(const char *cols, const char *name)
{
    const size_t n = strlen(name);
    int i = 0;
    for (const char *p = cols; *p != '\0' && *p != '\n';) {
        while (*p == ' ') {
            p++;
        }
        const size_t k = strcspn(p, " \n");
        if (k == n && strncmp(p, name, n) == 0) {
            return i;
        }
        p += k;
        i++;
    }
    return -1;
}

int main(void)
{
    /* the dump worker's size (pic_log_live.h PIC_LOG_TEXT_MAX) */
    static char text[(size_t)PIC_LOG_ROWS * 256u + 16384u];
    int fails = 0;
    unsigned long long rows = 0, torn = 0, skipped = 0;
    unsigned passes = 0;
    pic_log_reset(&s_log, 0.0);
    IcoThread *w = ico_thread_create(writerMain, NULL);
    if (w == NULL) {
        printf("pic_log_race_test: no thread\n");
        return 1;
    }
    /* the writer under way before the first read */
    while (__atomic_load_n(&s_wrote, __ATOMIC_ACQUIRE) < PIC_LOG_ROWS) {}
    int cReplay = -1, cFrame = -1, cTris = -1, cDraws = -1, cCpu = -1, cGpu = -1;
    for (passes = 0; passes < 200u && rows < 20000u; passes++) {
        const size_t len = pic_log_text(&s_log, text, sizeof(text));
        text[len < sizeof(text) ? len : sizeof(text) - 1] = '\0';
        for (char *line = text; *line != '\0';) {
            char *end = strchr(line, '\n');
            if (end == NULL) {
                break;
            }
            *end = '\0';
            unsigned endRows = 0, endSkipped = 0;
            if (sscanf(line, "# end: %u rows, %u left out", &endRows, &endSkipped) == 2) {
                skipped += endSkipped;
            } else if (strncmp(line, "# columns: ", 11) == 0) {
                cReplay = column(line + 11, "replay");
                cFrame = column(line + 11, "frame");
                cTris = column(line + 11, "vu_tris");
                cDraws = column(line + 11, "draws");
                cCpu = column(line + 11, "cpu_ms");
                cGpu = column(line + 11, "gpu_ms");
            } else if (line[0] >= '0' && line[0] <= '9' && cReplay >= 0) {
                /* a row: split on spaces */
                char *f[64];
                int nf = 0;
                for (char *t = strtok(line, " "); t != NULL && nf < 64; t = strtok(NULL, " ")) {
                    f[nf++] = t;
                }
                if (nf <= cGpu || nf <= cDraws) {
                    fails++;
                    continue;
                }
                const uint32_t k = (uint32_t)strtoul(f[cReplay], NULL, 10);
                PicRow want;
                fill(&want, k);
                char cpu[32], gpu[32];
                snprintf(cpu, sizeof cpu, "%.2f", (double)want.cpuMs[0]);
                snprintf(gpu, sizeof gpu, "%.2f", (double)want.gpuMs);
                const bool ok = (uint32_t)strtoul(f[cFrame], NULL, 10) == want.frame &&
                                (uint32_t)strtoul(f[cTris], NULL, 10) == want.tris &&
                                (uint32_t)strtoul(f[cDraws], NULL, 10) == want.draws &&
                                strcmp(f[cCpu], cpu) == 0 && strcmp(f[cGpu], gpu) == 0;
                rows++;
                if (!ok) {
                    torn++;
                    if (torn <= 5) {
                        printf("FAIL a torn row: replay %u: frame %s tris %s draws %s cpu %s gpu "
                               "%s\n",
                               k, f[cFrame], f[cTris], f[cDraws], f[cCpu], f[cGpu]);
                    }
                }
            }
            line = end + 1;
        }
    }
    __atomic_store_n(&s_done, 1, __ATOMIC_RELEASE);
    ico_thread_join(w);
    const uint32_t wrote = __atomic_load_n(&s_wrote, __ATOMIC_ACQUIRE);
    printf("pic_log_race_test: %u passes over the table beside a writer of %u rows: %llu rows "
           "printed, %llu torn, %llu left out as being written\n",
           passes, wrote, rows, torn, skipped);
    if (cReplay < 0 || cFrame < 0 || cTris < 0 || cDraws < 0 || cCpu < 0 || cGpu < 0) {
        printf("FAIL the columns line not found\n");
        fails++;
    }
    if (torn != 0 || rows == 0 || skipped == 0 || wrote <= PIC_LOG_ROWS) {
        fails++;
    }
    if (fails) {
        printf("pic_log_race_test: %d failures\n", fails);
        return 1;
    }
    printf("pic_log_race_test: ok\n");
    return 0;
}
