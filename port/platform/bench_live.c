/*
 * port/platform/bench_live.c
 *
 * The live picture check's pure parts (bench_live.h).
 */
#include "bench_live.h"

#include <stdio.h>
#include <string.h>

int ico_live_due(double sinceStageMs, double sinceArmMs, int held, int stageHeld)
{
    if (held >= ICO_LIVE_HELD || stageHeld >= ICO_LIVE_PER_STAGE ||
        sinceStageMs < ICO_LIVE_FIRST_MS) {
        return 0;
    }
    const double every =
        sinceStageMs < ICO_LIVE_EARLY_MS ? ICO_LIVE_EARLY_EVERY_MS : ICO_LIVE_EVERY_MS;
    return sinceArmMs < 0.0 || sinceArmMs >= every;
}

int ico_live_due_scene(double sinceSceneMs, double sinceArmMs, int held, int sceneHeld)
{
    if (held >= ICO_LIVE_HELD || sceneHeld >= ICO_LIVE_PER_SCENE ||
        sinceSceneMs < ICO_LIVE_FIRST_MS) {
        return 0;
    }
    return sinceArmMs < 0.0 || sinceArmMs >= ICO_LIVE_SCENE_EVERY_MS;
}

static const char *beforeWords(int b)
{
    switch (b) {
    case 1:
        return "finished";
    case 2:
        return "running on the GPU";
    case 3:
        return "not yet handed to the GPU";
    case 4:
        return "not known";
    default:
        return "none";
    }
}

/* one kind's clause into out at *at */
static void kindText(char *out, size_t size, size_t *at, const char *name, unsigned writes,
                     unsigned over, uint64_t bytes, double gapMs)
{
    if (*at >= size) {
        return;
    }
    int n;
    if (writes == 0) {
        n = snprintf(out + *at, size - *at, "%s 0", name);
    } else if (over == 0) {
        n = snprintf(out + *at, size - *at, "%s %u, %llu KB", name, writes,
                     (unsigned long long)(bytes / 1024u));
    } else if (gapMs >= 0.0) {
        n = snprintf(out + *at, size - *at,
                     "%s %u, %llu KB, over a running reader, its end %.2f ms after the write's "
                     "submission",
                     name, writes, (unsigned long long)(bytes / 1024u), gapMs);
    } else {
        n = snprintf(out + *at, size - *at,
                     "%s %u, %llu KB, over a running reader (its end not seen)", name, writes,
                     (unsigned long long)(bytes / 1024u));
    }
    if (n > 0) {
        *at += (size_t)n;
    }
}

int ico_live_flight_text(char *out, size_t size, const IcoLiveFlight *f)
{
    size_t at = 0;
    int n;
    if (!f->known) {
        n = snprintf(out, size,
                     "the gap figures not known (its replay was not followed any more); uploads "
                     "%llu KB; the barrier scopes %s",
                     (unsigned long long)f->uploadKB, f->wideScopes ? "wide" : "narrow");
        return n;
    }
    n = snprintf(out, size,
                 "the picture before %s at its record and %s at its hand-over; uploads "
                 "%llu KB (",
                 beforeWords(f->beforeAtRecord), beforeWords(f->beforeAtSubmit),
                 (unsigned long long)f->uploadKB);
    at = n > 0 ? (size_t)n : 0;
    kindText(out, size, &at, "mesh ranges again", f->writes[0], f->over[0], f->bytes[0],
             f->gapMs[0]);
    if (at < size) {
        n = snprintf(out + at, size - at, "; ");
        at += n > 0 ? (size_t)n : 0;
    }
    kindText(out, size, &at, "textures in place", f->writes[1], f->over[1], f->bytes[1],
             f->gapMs[1]);
    if (at < size) {
        n = snprintf(out + at, size - at, "; the VU record %s); the barrier scopes %s",
                     f->writes[2] == 0 ? "not written"
                     : f->over[2] == 0 ? "written"
                     : f->gapMs[2] >= 0.0
                         ? "written over a running reader of its slot"
                         : "written over a running reader of its slot (its end not seen)",
                     f->wideScopes ? "wide" : "narrow");
        at += n > 0 ? (size_t)n : 0;
    }
    return (int)at;
}

int ico_live_verdict_line(char *out, size_t size, int i, int n, uint32_t number, int stage,
                          uint32_t replay, uint32_t w, uint32_t h, int verdict,
                          const IcoBenchPicDiff *d, uint32_t quietW, uint32_t quietH,
                          const char *flight)
{
    char where[64], what[320];
    if (stage >= 0) {
        snprintf(where, sizeof(where), "stage %d, ", stage);
    } else {
        where[0] = '\0';
    }
    switch (verdict) {
    case ICO_LIVE_SAME:
        snprintf(what, sizeof(what), "the same bytes as its quiet redraw");
        break;
    case ICO_LIVE_DIFFERS:
        snprintf(what, sizeof(what), "differs from its quiet redraw: box %u,%u-%u,%u, %llu pixels",
                 d ? d->x0 : 0u, d ? d->y0 : 0u, d ? d->x1 : 0u, d ? d->y1 : 0u,
                 (unsigned long long)(d ? d->pixels : 0u));
        break;
    case ICO_LIVE_CARRIED:
        snprintf(what, sizeof(what),
                 "not compared: its picture depends on the picture before (its first quiet "
                 "redraw after another frame differs from the next: a feedback effect or a target "
                 "carried from the picture before)");
        break;
    case ICO_LIVE_UNSTEADY:
        snprintf(what, sizeof(what),
                 "not compared: its quiet redraws differ from each other (the frame does not "
                 "reproduce its own picture)");
        break;
    case ICO_LIVE_SIZE:
        snprintf(what, sizeof(what),
                 "not compared: the quiet redraw is %ux%u, the live picture is not", quietW,
                 quietH);
        break;
    case ICO_LIVE_NOT_LOADED:
        snprintf(what, sizeof(what), "not compared: its frame could not be loaded again");
        break;
    default:
        snprintf(what, sizeof(what), "not compared: DISPLAY could not be read back");
        break;
    }
    return snprintf(out, size,
                    "bench: live %d of %d: frame %u (%sreplay %u, %ux%u): %s; in flight: %s", i, n,
                    number, where, replay, w, h, what, flight ? flight : "not known");
}
