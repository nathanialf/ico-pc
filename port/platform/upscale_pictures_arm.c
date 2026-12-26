/* upscale_pictures_arm.c: F12's request for the upscaler's pictures
 * (upscale_pictures.h), the renderer's half; the rest of the module
 * (upscale_pictures.c) needs no renderer, for its test */
#include "upscale_pictures.h"

#include <stdlib.h>

#include "rd.h"
#include "host_config.h" /* ICO_PATH_MAX */
#include "shot_work.h"

void ico_upscale_pictures_arm(const char *present_png, int for_report)
{
    char stem[ICO_PATH_MAX];

    if (present_png == NULL || present_png[0] == '\0' ||
        ico_upscale_pictures_stem(present_png, stem, sizeof(stem)) != 0) {
        return;
    }
    (void)rd_capture_upscale(stem, for_report ? ICO_UPSCALE_PICTURE_MAX_W : 0u);
}

/* the renderer's outcome in the window's words (the same values) */
int ico_upscale_pictures_outcome(void)
{
    switch (rd_upscale_capture_state()) {
    case RD_UPSCALE_CAPTURE_PENDING:
        return ICO_UPSCALE_OUTCOME_PENDING;
    case RD_UPSCALE_CAPTURE_WRITTEN:
        return ICO_UPSCALE_OUTCOME_WRITTEN;
    case RD_UPSCALE_CAPTURE_FAILED:
        return ICO_UPSCALE_OUTCOME_FAILED;
    case RD_UPSCALE_CAPTURE_NO_UPSCALER:
        return ICO_UPSCALE_OUTCOME_NO_UPSCALER;
    case RD_UPSCALE_CAPTURE_EXPIRED:
        return ICO_UPSCALE_OUTCOME_EXPIRED;
    default:
        return ICO_UPSCALE_OUTCOME_NONE;
    }
}

static void upscale_step_run(void *job)
{
    const int came = *(const int *)job;

    free(job);
    (void)ico_upscale_pictures_step(came);
}

void ico_upscale_pictures_pump(void)
{
    int *job;

    /* what waits is the worker's to change: read while it has nothing to do */
    if (shot_work_busy() || !ico_upscale_pictures_waiting()) {
        return;
    }
    const int now = ico_upscale_pictures_outcome();

    if (now == ICO_UPSCALE_OUTCOME_PENDING || (job = malloc(sizeof(*job))) == NULL) {
        (void)ico_upscale_pictures_step(ICO_UPSCALE_OUTCOME_PENDING); /* the pumps counted */
        return;
    }
    *job = now;
    shot_work_post(upscale_step_run, job, sizeof(*job));
}
