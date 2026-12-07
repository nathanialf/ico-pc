/*
 * port/net/net_stub.c
 *
 * Android, macOS and iOS: no HTTPS backend yet (docs/port/RA.md, "The
 * network layer").  Every request is answered ICO_NET_E_UNAVAILABLE by the
 * queue, so every target links and RetroAchievements reports itself
 * unavailable there.
 */
#include "net_backend.h"

#include <stdio.h>

static void *stub_open(char *why, size_t n)
{
    snprintf(why, n, "this build has no HTTPS backend yet");
    return NULL;
}

static void stub_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                         IcoNetResult *out)
{
    (void)ctx;
    (void)job;
    (void)stop;
    (void)stop_arg;
    ico_net_fail(out, ICO_NET_E_UNAVAILABLE, "no HTTPS on this system");
}

static void stub_close(void *ctx)
{
    (void)ctx;
}

static const IcoNetBackend k_stub = {"none", 0, stub_open, stub_perform, stub_close};

const IcoNetBackend *ico_net_platform_backend(void)
{
    return &k_stub;
}
