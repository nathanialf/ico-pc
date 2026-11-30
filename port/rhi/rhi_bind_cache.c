/* rhi_bind_cache.c: the bind cache's off switch and the sets bound
 * together (rhi_bind_cache.h). */
#include "rhi_bind_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* -1 unread; the first read is the backend's start-up line, before any
 * command list, so the later reads (one per bind or state set) see one
 * value for the run */
static int s_enabled = -1;

bool rhi_bind_cache_enabled(void)
{
    if (s_enabled < 0) {
        const char *v = getenv("ICO_RHI_BIND_CACHE");
        const bool off = v && (strcmp(v, "0") == 0 || strcmp(v, "false") == 0 ||
                               strcmp(v, "off") == 0 || strcmp(v, "no") == 0);
        s_enabled = off ? 0 : 1;
    }
    return s_enabled != 0;
}

const char *rhi_bind_cache_words(void)
{
    return rhi_bind_cache_enabled() ? "on" : "off ([dev] bind_cache = false, ICO_RHI_BIND_CACHE=0)";
}

/* the driver's recording time's hold (rhi_bind_cache.h): set by one thread,
 * read at each slot's choice by the recording thread */
static int s_drvHold;

int rhi_drv_time_hold(int hold)
{
    return __atomic_exchange_n(&s_drvHold, hold > 0 ? 1 : 0, __ATOMIC_RELAXED);
}

bool rhi_drv_time_held(void)
{
    return __atomic_load_n(&s_drvHold, __ATOMIC_RELAXED) != 0;
}

/* the sets bound together: -1 unread, else the start's choice (0 or 1);
 * s_joinForce -1 none, else the bench's; s_joinWhy the start's words */
static int s_join = -1, s_joinForce = -1;
static bool s_joinSabotage;
static char s_joinWhy[256];

static void joinRead(void)
{
    if (s_join >= 0) {
        return;
    }
    const char *v = getenv("ICO_RHI_BIND_JOIN");
    const char *row = getenv("ICO_LOSS_ROW");
    const long lost = row != NULL ? strtol(row, NULL, 10) : 0;
    const bool off = v && (strcmp(v, "0") == 0 || strcmp(v, "false") == 0 ||
                           strcmp(v, "off") == 0 || strcmp(v, "no") == 0);
    if (off) {
        s_join = 0;
        snprintf(s_joinWhy, sizeof(s_joinWhy), "off (ICO_RHI_BIND_JOIN=0: one call a set)");
    } else if (lost > 0) {
        s_join = 0;
        snprintf(s_joinWhy, sizeof(s_joinWhy),
                 "off for this start (the loss ladder: %ld start%s in a row before this one "
                 "lost the graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing "
                 "written to the settings)",
                 lost, lost == 1 ? "" : "s", lost);
    } else {
        s_join = 1;
        s_joinSabotage = v && strcmp(v, "sabotage") == 0;
        snprintf(s_joinWhy, sizeof(s_joinWhy), "%s",
                 s_joinSabotage ? "on with the tests' sabotage (ICO_RHI_BIND_JOIN=sabotage: a "
                                  "draw's call of two sets or more from slot 0 gives slot 0's "
                                  "dynamic offsets as 0)"
                                : "on (consecutive changed sets in one call)");
    }
}

bool rhi_bind_join_enabled(void)
{
    joinRead();
    return s_joinForce >= 0 ? s_joinForce != 0 : s_join != 0;
}

bool rhi_bind_join_sabotage(void)
{
    joinRead();
    return s_joinSabotage && rhi_bind_join_enabled();
}

int rhi_bind_join_force(int on)
{
    const int was = rhi_bind_join_enabled() ? 1 : 0;
    s_joinForce = on < 0 ? -1 : (on ? 1 : 0);
    return was;
}

const char *rhi_bind_join_words(void)
{
    joinRead();
    return s_joinWhy;
}
