/*
 * port/platform/window_blended.c
 *
 * F12's blended present's frame into its zip (window_blended.h).
 */
#include "window_blended.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dump_zip.h"
#include "host_config.h"
#include "host_fs.h"
#include "rd.h"
#include "shot_work.h"

static char s_dump[ICO_PATH_MAX + 16], s_zip[ICO_PATH_MAX];
static int s_pending;

int window_blended_arm(const char *dump, const char *zip)
{
    window_blended_pump();
    s_pending = 0;
    if (dump == NULL || zip == NULL) {
        (void)rd_dump_blended_arm(NULL);
        return 0;
    }
    const size_t n = strlen(dump);
    const size_t stem = n > 7 ? n - 7 : 0;

    snprintf(s_dump, sizeof(s_dump), "%.*s-blended.rddump", (int)stem, dump);
    snprintf(s_zip, sizeof(s_zip), "%s", zip);
    s_pending = rd_dump_blended_arm(s_dump);
    return s_pending;
}

/* the written frame into its zip, on the pictures' worker, which has the
   zip before it (shot_work.h) */
typedef struct BlendedMove {
    char dump[ICO_PATH_MAX + 16], zip[ICO_PATH_MAX];
    uint32_t frame;
    double alpha;
} BlendedMove;

static void blended_move_run(void *arg)
{
    BlendedMove *m = arg;
    char why[160] = "";
    const int added = ico_zip_move_file(m->zip, m->dump, why, sizeof(why), NULL) == 0;

    fprintf(stderr, "window: F12: the present of frame %u at alpha %.9g %s%s%s\n", m->frame,
            m->alpha,
            added ? "was drawn between the ticks: the zip holds the blended present's "
                    "frame (rd_replay_tool replays it as drawn), "
                  : "was drawn between the ticks; its frame is not in the zip: ",
            added ? m->dump : why, added ? "" : "; the .rddump is kept");
    free(m);
}

void window_blended_pump(void)
{
    if (!s_pending) {
        return;
    }
    uint32_t fr = 0;
    float a = 1.0f;
    const int r = rd_dump_blended_result(&fr, &a);

    if (r == 1) {
        BlendedMove *m = malloc(sizeof(*m));

        if (m != NULL) {
            snprintf(m->dump, sizeof(m->dump), "%s", s_dump);
            snprintf(m->zip, sizeof(m->zip), "%s", s_zip);
            m->frame = fr;
            m->alpha = (double)a;
            shot_work_post(blended_move_run, m, sizeof(*m));
        } else {
            fprintf(stderr, "window: F12: no memory to add %s to its zip\n", s_dump);
        }
    } else if (r == 0) {
        fprintf(stderr,
                "window: F12: the present of frame %u at alpha %.9g was the tick's own picture "
                "(the zip's frame)\n",
                fr, (double)a);
    } else if (r == -1) {
        ico_remove(s_dump);
        fprintf(stderr, "window: F12: the blended present of frame %u could not be written\n", fr);
    } else if (r == -3) {
        fprintf(stderr,
                "window: F12: no present between the ticks followed (frame %u): the zip "
                "holds the frame and the tick before, no blended present's frame\n",
                fr);
    }
    s_pending = r == -2;
}
