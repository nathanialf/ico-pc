/*
 * port/platform/bench_live.c
 *
 * The live picture check's pure parts (bench_live.h).
 */
#include "bench_live.h"

#include <stdio.h>
#include <string.h>

int ico_live_due(double sinceStageMs, double sinceArmMs, int stageTaken)
{
    if (stageTaken >= ICO_LIVE_PER_STAGE || sinceStageMs < ICO_LIVE_FIRST_MS) {
        return 0;
    }
    const double every =
        sinceStageMs < ICO_LIVE_EARLY_MS ? ICO_LIVE_EARLY_EVERY_MS : ICO_LIVE_EVERY_MS;
    return sinceArmMs < 0.0 || sinceArmMs >= every;
}

int ico_live_due_scene(double sinceSceneMs, double sinceArmMs, int sceneTaken)
{
    if (sceneTaken >= ICO_LIVE_PER_SCENE || sinceSceneMs < ICO_LIVE_FIRST_MS) {
        return 0;
    }
    return sinceArmMs < 0.0 || sinceArmMs >= ICO_LIVE_SCENE_EVERY_MS;
}

/* ------------------------------------------------------- the kept set */

int ico_live_rank(const IcoLiveSlot *s)
{
    return (s->flick != 0u ? 8 : 0) + (s->againOver > 0u ? 4 : 0) + (s->again > 0u ? 2 : 0) +
           (s->scene ? 1 : 0);
}

int ico_live_count(const IcoLiveSlot *slots, int cap, int stage)
{
    int n = 0;
    for (int i = 0; i < cap; i++) {
        n += slots[i].used && slots[i].stage == stage;
    }
    return n;
}

/* the used slot of stage (any stage: anyStage) that gives way first: the
   lowest rank, then the oldest; -1 none */
static int lowestOf(const IcoLiveSlot *slots, int cap, int stage, int anyStage)
{
    int at = -1;
    for (int i = 0; i < cap; i++) {
        if (!slots[i].used || (!anyStage && slots[i].stage != stage)) {
            continue;
        }
        if (at < 0) {
            at = i;
            continue;
        }
        const int r = ico_live_rank(&slots[i]), ra = ico_live_rank(&slots[at]);
        if (r < ra || (r == ra && slots[i].seq < slots[at].seq)) {
            at = i;
        }
    }
    return at;
}

/* the stage other than skip holding the most pictures (ties: the one taken
   longest ago, by its newest picture); *count its count (0 none) */
static int mostOf(const IcoLiveSlot *slots, int cap, int skip, int *count)
{
    int best = 0, bestStage = 0;
    uint32_t bestSeq = 0;
    *count = 0;
    for (int i = 0; i < cap; i++) {
        if (!slots[i].used || slots[i].stage == skip) {
            continue;
        }
        const int st = slots[i].stage;
        int k = 0;
        uint32_t newest = 0;
        for (int j = 0; j < cap; j++) {
            if (slots[j].used && slots[j].stage == st) {
                k++;
                newest = slots[j].seq > newest ? slots[j].seq : newest;
            }
        }
        if (k > best || (k == best && newest < bestSeq)) {
            best = k;
            bestStage = st;
            bestSeq = newest;
        }
    }
    *count = best;
    return bestStage;
}

int ico_live_place(const IcoLiveSlot *slots, int cap, int room, const IcoLiveSlot *cand, int *how)
{
    *how = ICO_LIVE_PLACE_NONE;
    if (room) {
        for (int i = 0; i < cap; i++) {
            if (!slots[i].used) {
                *how = ICO_LIVE_PLACE_FREE;
                return i;
            }
        }
    }
    const int c = ico_live_count(slots, cap, cand->stage);
    int most = 0;
    const int mostStage = mostOf(slots, cap, cand->stage, &most);
    if (c == 0) {
        if (most == 0) {
            return -1; /* nothing held to give way (the bytes' bound alone) */
        }
        int at;
        if (most >= 2) {
            at = lowestOf(slots, cap, mostStage, 0);
        } else {
            /* each stage holds one: the stage kept longest ago gives way */
            at = -1;
            for (int i = 0; i < cap; i++) {
                if (slots[i].used && (at < 0 || slots[i].seq < slots[at].seq)) {
                    at = i;
                }
            }
        }
        *how = ICO_LIVE_PLACE_STAGE;
        return at;
    }
    if (most >= c + 2) {
        *how = ICO_LIVE_PLACE_SHARE;
        return lowestOf(slots, cap, mostStage, 0);
    }
    const int low = lowestOf(slots, cap, cand->stage, 0);
    if (low >= 0 && ico_live_rank(cand) > ico_live_rank(&slots[low])) {
        *how = ICO_LIVE_PLACE_BETTER;
        return low;
    }
    return -1;
}

const char *ico_live_place_words(int how)
{
    switch (how) {
    case ICO_LIVE_PLACE_STAGE:
        return "its stage held none, so a picture of the stage holding the most gave way (when "
               "each holds one, the stage kept longest ago)";
    case ICO_LIVE_PLACE_SHARE:
        return "a stage holding two more pictures than its stage gave one up";
    case ICO_LIVE_PLACE_BETTER:
        return "it ranks above its stage's lowest-ranked picture";
    default:
        return "";
    }
}

int ico_live_order(const IcoLiveSlot *slots, int n, int *order)
{
    unsigned char done[ICO_LIVE_HELD > 64 ? ICO_LIVE_HELD : 64];
    int k = 0;
    if (n > (int)sizeof(done)) {
        n = (int)sizeof(done);
    }
    memset(done, 0, sizeof(done));
    /* each stage's best, the stage taken most recently first */
    for (;;) {
        int pick = -1;
        uint32_t pickNewest = 0;
        for (int i = 0; i < n; i++) {
            if (done[i] || !slots[i].used) {
                continue;
            }
            int covered = 0;
            for (int j = 0; j < k && !covered; j++) {
                covered = slots[order[j]].stage == slots[i].stage;
            }
            if (covered) {
                continue;
            }
            uint32_t newest = 0;
            for (int j = 0; j < n; j++) {
                if (slots[j].used && slots[j].stage == slots[i].stage && slots[j].seq > newest) {
                    newest = slots[j].seq;
                }
            }
            const int better = pick < 0 || newest > pickNewest ||
                               (newest == pickNewest &&
                                (ico_live_rank(&slots[i]) > ico_live_rank(&slots[pick]) ||
                                 (ico_live_rank(&slots[i]) == ico_live_rank(&slots[pick]) &&
                                  slots[i].seq > slots[pick].seq)));
            if (better) {
                pick = i;
                pickNewest = newest;
            }
        }
        if (pick < 0) {
            break;
        }
        done[pick] = 1;
        order[k++] = pick;
    }
    /* the rest: by rank, then newest */
    for (;;) {
        int pick = -1;
        for (int i = 0; i < n; i++) {
            if (done[i] || !slots[i].used) {
                continue;
            }
            if (pick < 0 || ico_live_rank(&slots[i]) > ico_live_rank(&slots[pick]) ||
                (ico_live_rank(&slots[i]) == ico_live_rank(&slots[pick]) &&
                 slots[i].seq > slots[pick].seq)) {
                pick = i;
            }
        }
        if (pick < 0) {
            break;
        }
        done[pick] = 1;
        order[k++] = pick;
    }
    return k;
}

/* --------------------------------------------------- the stages seen */

void ico_live_cover_reset(IcoLiveCover *c)
{
    memset(c, 0, sizeof(*c));
}

int ico_live_cover_seen(IcoLiveCover *c, int stage)
{
    for (int i = 0; i < c->n; i++) {
        if (c->stage[i] == stage) {
            return i;
        }
    }
    if (c->n >= ICO_LIVE_STAGES) {
        c->past++;
        return -1;
    }
    c->stage[c->n] = stage;
    c->lost[c->n] = ICO_LIVE_LOST_NONE;
    return c->n++;
}

void ico_live_cover_lost(IcoLiveCover *c, int stage, int lost)
{
    const int i = ico_live_cover_seen(c, stage);
    if (i >= 0) {
        c->lost[i] = (unsigned char)lost;
    }
}

static const char *lostWords(int lost)
{
    switch (lost) {
    case ICO_LIVE_LOST_PASSED:
        return "its armed picture was passed over";
    case ICO_LIVE_LOST_FRAME:
        return "its picture was taken but the renderer had let its frame go";
    case ICO_LIVE_LOST_BYTES:
        return "its picture was over the held bytes' bound";
    case ICO_LIVE_LOST_GAVE_WAY:
        return "its picture gave way to a later stage's";
    case ICO_LIVE_LOST_LET_GO:
        return "its picture, taken for a flicker jump, was let go (the jump did not return, or the "
               "picture came after its return)";
    default:
        return "no picture taken there: under 1 s of play in it, or none could be armed";
    }
}

/* text at at, as snprintf, held under size */
#define PUT(...)                                                                                   \
    do {                                                                                           \
        if (at < size) {                                                                           \
            const int w_ = snprintf(out + at, size - at, __VA_ARGS__);                             \
            if (w_ > 0) {                                                                          \
                at += (size_t)w_;                                                                  \
            }                                                                                      \
        }                                                                                          \
    } while (0)

int ico_live_cover_text(char *out, size_t size, const IcoLiveCover *c, const int *stage, int n,
                        int checked, int cap, const char *stopWords)
{
    size_t at = 0;
    int k = 0, none = 0;
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    /* the stages checked, in the run's order, each once */
    for (int i = 0; i < n && i < checked; i++) {
        int before = 0;
        for (int j = 0; j < i && !before; j++) {
            before = stage[j] == stage[i];
        }
        if (!before) {
            if (k) {
                PUT(", %d", stage[i]);
            } else {
                PUT("; stages with a picture checked: %d", stage[i]);
            }
            k++;
        }
    }
    if (k == 0) {
        PUT("; stages with a picture checked: none");
    }
    /* the stages seen (and those held but not reached) with none checked */
    for (int s = 0; s < c->n; s++) {
        int done = 0, held = 0;
        for (int i = 0; i < n; i++) {
            if (stage[i] == c->stage[s]) {
                held = 1;
                done |= i < checked;
            }
        }
        if (done) {
            continue;
        }
        char why[160];
        if (held) {
            snprintf(why, sizeof(why), "its pictures not reached before the check's end: %s",
                     stopWords ? stopWords : "stopped");
        } else if (c->lost[s] == ICO_LIVE_LOST_GAVE_WAY) {
            snprintf(why, sizeof(why), "%s: more stages than the %d places", lostWords(c->lost[s]),
                     cap);
        } else {
            snprintf(why, sizeof(why), "%s", lostWords(c->lost[s]));
        }
        if (none) {
            PUT(", %d (%s)", c->stage[s], why);
        } else {
            PUT("; seen with none: %d (%s)", c->stage[s], why);
        }
        none++;
    }
    if (none == 0) {
        PUT("; seen with none: none");
    }
    if (c->past > 0) {
        PUT("; %d stage%s seen past the table's %d not followed", c->past, c->past == 1 ? "" : "s",
            ICO_LIVE_STAGES);
    }
    return (int)at;
}

#undef PUT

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
    case ICO_LIVE_FROM_HELD:
        snprintf(what, sizeof(what),
                 "not compared: it starts from a target its tick's first picture held for it "
                 "(the aura's feedback, the motion blur's old frame or the held glow), whose "
                 "bytes its dump does not carry: its quiet redraws read whatever that target "
                 "holds now");
        break;
    default:
        snprintf(what, sizeof(what), "not compared: DISPLAY could not be read back");
        break;
    }
    return snprintf(out, size,
                    "bench: live %d of %d: frame %u (%sreplay %u, %ux%u): %s; in flight: %s", i, n,
                    number, where, replay, w, h, what, flight ? flight : "not known");
}

static const char *flickNotWords(int verdict)
{
    switch (verdict) {
    case ICO_LIVE_CARRIED:
        return "it depends on the picture before";
    case ICO_LIVE_UNSTEADY:
        return "its quiet redraws differ from each other";
    case ICO_LIVE_SIZE:
        return "the quiet redraw is another size";
    case ICO_LIVE_NOT_LOADED:
        return "its frame could not be loaded again";
    case ICO_LIVE_NOT_READ:
        return "DISPLAY could not be read back";
    case ICO_LIVE_FROM_HELD:
        return "it starts from a held target whose bytes were not written back";
    default:
        return "not compared";
    }
}

static const char *flickNativeWords(int native)
{
    switch (native) {
    case ICO_LIVE_NATIVE_NOT_READ:
        return "not compared (its reference redraw could not be read)";
    case ICO_LIVE_NATIVE_INSIDE:
        return "inside the gate";
    case ICO_LIVE_NATIVE_LIVE_ONLY:
        return "OUTSIDE the gate in the live picture alone (its quiet redraw holds it: the "
               "difference needs play's timing)";
    case ICO_LIVE_NATIVE_QUIET:
        return "OUTSIDE the gate in its quiet redraw too, no single command found";
    case ICO_LIVE_NATIVE_FOUND:
        return "OUTSIDE the gate in its quiet redraw too";
    default:
        return "not compared (the native draw off or held)";
    }
}

int ico_live_flick_verdict_line(char *out, size_t size, int i, const char *eventWords, int verdict,
                                const IcoBenchPicDiff *d, int native, const char *cmd)
{
    char pic[192];
    if (verdict == ICO_LIVE_SAME) {
        snprintf(pic, sizeof(pic), "the same bytes (the frame draws it so)");
    } else if (verdict == ICO_LIVE_DIFFERS && d != NULL) {
        snprintf(pic, sizeof(pic), "differs: box %u,%u-%u,%u, %llu pixels (play's timing drew it)",
                 d->x0, d->y0, d->x1, d->y1, (unsigned long long)d->pixels);
    } else {
        snprintf(pic, sizeof(pic), "not compared (%s)", flickNotWords(verdict));
    }
    const int found = (native == ICO_LIVE_NATIVE_FOUND || native == ICO_LIVE_NATIVE_QUIET) &&
                      cmd != NULL && cmd[0] != '\0';
    return snprintf(out, size,
                    "bench: live %d | flicker event: %s; its picture against its quiet redraw: "
                    "%s; the native draw against the reference path: %s%s%s%s",
                    i, eventWords ? eventWords : "?", pic, flickNativeWords(native),
                    found ? (native == ICO_LIVE_NATIVE_FOUND ? ": the command: " : " (") : "",
                    found ? cmd : "", found && native == ICO_LIVE_NATIVE_QUIET ? ")" : "");
}

int ico_live_flick_done_text(char *out, size_t size, int seen, int kept, int verdicts)
{
    return snprintf(out, size,
                    "; flicker events: %d seen in play, %d with a picture kept, %d with a verdict",
                    seen, kept, verdicts);
}
