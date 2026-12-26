/* gl_upload.h: where the texture uploads take their bytes from on OpenGL
 * and OpenGL ES, chosen by timing (gl_upload.c; docs/port/BACKENDS.md, "The
 * texture uploads' form").  The rules alone here, no GL call, so the tests
 * give them made-up times (port/rhi/test/rhi_gl_upload_test.c). */
#ifndef PORT_RHI_GL_GL_UPLOAD_H
#define PORT_RHI_GL_GL_UPLOAD_H

#include <stdbool.h>
#include <stdint.h>

/* What the uploads of a picture must cost before their form matters, and a
 * call of the start's test before it is a wait.  Below it nothing changes */
#define GL_UP_FLOOR_NS 1000000u

/* client memory is worth taking: under half the other's */
static inline bool gl_upload_half(uint64_t bufferNs, uint64_t clientNs)
{
    return clientNs * 2u < bufferNs;
}

/* the start's test: that, and the upload buffer's calls wait at all.  On the
 * least call of each form: a call held up by something else (a preemption)
 * says nothing.  It finds a driver that waits at every call; one that waits
 * for the work queued before a call shows nothing here, where nothing is
 * queued (Mesa's virgl: 0.005 against 0.004 ms), and is found in play */
static inline bool gl_upload_start_client(uint64_t bufferNs, uint64_t clientNs)
{
    return bufferNs >= GL_UP_FLOOR_NS && gl_upload_half(bufferNs, clientNs);
}

/* Whether an upload may leave the unpack buffer at all.  plain: one call of
 * whole texels (no block format, a row pitch of whole texels), what the
 * trials time.  OpenGL ES moves those alone, whatever form is kept;
 * desktop OpenGL's choice holds for the others too */
static inline bool gl_upload_may_move(bool es, bool plain)
{
    return !es || plain;
}

/* The start's test: rounds of one call a form, the first not counted (the
 * driver's first use of the objects), the ones after GL_UP_START_LEAST
 * counted begun only within GL_UP_START_BUDGET_NS */
#define GL_UP_START_ROUNDS 5u
#define GL_UP_START_LEAST 3u
#define GL_UP_START_BUDGET_NS 250000000u

static inline bool gl_upload_start_more(uint32_t roundsMade, uint64_t elapsedNs)
{
    return roundsMade < 1u + GL_UP_START_LEAST ||
           (roundsMade < GL_UP_START_ROUNDS && elapsedNs < GL_UP_START_BUDGET_NS);
}

/* each form's least counted call of the rounds made (ns[form][round]) */
static inline void gl_upload_start_least(uint64_t ns[2][GL_UP_START_ROUNDS], uint32_t rounds,
                                         uint64_t least[2])
{
    for (int k = 0; k < 2; k++) {
        least[k] = rounds > 1u ? ns[k][1] : 0u;
        for (uint32_t r = 2; r < rounds; r++) {
            least[k] = ns[k][r] < least[k] ? ns[k][r] : least[k];
        }
    }
}

/* ------------------------------------------------------------- in play
 * The uploads of the pictures the game draws, timed all through the run, on
 * OpenGL ES and on desktop OpenGL without buffer storage (gl_upload.c).
 *
 * One form is kept (the upload buffer at first) and costs nothing to watch.
 * A trial begins when the kept form costs a picture GL_UP_FLOOR_NS or more,
 * its uploads since the last trial took GL_UP_AGAIN times what that trial's
 * did, whatever the reason (so all trials but the last take a tenth of the
 * uploads' time at most), and
 *   - the other form is not known yet, or a call costs over twice what the
 *     other's did when last seen, GL_UP_WAITING samples in a row; or
 *   - what the other form cost is old.  A trial whose pictures were not like
 *     the ones after it (a full queue, a driver busy with something else:
 *     14.1 against 17.0 ms a call on a Chromebook whose uploads from client
 *     memory took 0.167 at the next start) says nothing about them, and
 *     without this its figure would hold every later trial off.  Each trial
 *     in a row that changes nothing doubles the wait for this reason, up to
 *     2^GL_UP_AGAIN_MOST.  A change of form begins it again; from the third
 *     change on it begins doubled, once more each time, so two forms that
 *     take turns at being the better one are not chased.
 * In a trial the forms take turns inside each picture and GL_UP_SAMPLES
 * samples are taken.  The other form is kept where all its samples together
 * cost under half of the kept form's without its dearest one, and those are
 * worth the floor.  So one call held up by something else causes no change
 * whichever form it hits, and a form that is quick in most pictures and waits
 * long in some is judged by what it costs, not by its usual call: it is not
 * taken when one such wait was seen, and left when two were.  What a trial
 * did not see the next one may.  Else the kept form stays, and the watch goes
 * on.
 *
 * OpenGL ES's first trial needs no reason and no floor (GlUploadWatch.first):
 * it had one trial a run, whatever its uploads cost, and phones take client
 * memory by it at a load (0.45 against 0.09 ms a call on the Adreno 640,
 * under the floor in play).  It leaves out the other form's dearest sample
 * too: a call held up there would keep a wrong form for ten times that call's
 * time in uploads, and a form that waits now and then is found out in play.
 *
 * The renderer's start-up checks are left out (gl_upload_forget): the
 * driver compiles and its queue is full there.
 *
 * A sample is the calls of one picture, or GL_UP_SAMPLE_CALLS of them where a
 * picture makes many (an area change's 60 to 120 textures are then enough to
 * decide), or of as many pictures as it takes to see both forms.  It holds
 * the MEAN call of each form: a driver that waits for the work queued before
 * an upload makes the first call of a picture pay for the ones after it, so
 * the least call, or the middle one, is a quick one.
 *
 * Which form begins alternates from picture to picture: where the first
 * upload of a picture waits whatever its form (a texture still in use), each
 * form takes that wait in turn, and nothing moves. */
#define GL_UP_SAMPLE_CALLS 8u
#define GL_UP_SAMPLE_EACH 3u
#define GL_UP_SAMPLES 7u
#define GL_UP_WAITING 2u
#define GL_UP_SIZES 16u
#define GL_UP_AGAIN 10u
#define GL_UP_AGAIN_MOST 4u

/* why a trial began */
typedef enum GlUploadWhy {
    GL_UPLOAD_UNKNOWN, /* the other form was not timed yet */
    GL_UPLOAD_DEAR,    /* over twice what the other form last cost */
    GL_UPLOAD_OLD      /* what the other form cost is old */
} GlUploadWhy;

typedef struct GlUploadWatch {
    int kept;          /* the form in use outside a trial: 0 the unpack buffer, 1 client memory */
    bool trial, first; /* first: the trial in hand is OpenGL ES's first */
    uint64_t other;    /* what a call of the form not kept cost, ns; 0 not known */
    uint64_t start;    /* the same from the device's start, while its form is kept (0 none) */
    /* the sample in hand */
    uint32_t n[2], pictures;
    uint64_t ns[2];
    /* the picture in hand: which form begins, its sizes and their calls */
    uint64_t picture;
    uint32_t begins, sizes, calls;

    struct {
        uint64_t bytes;
        uint32_t calls;
    } size[GL_UP_SIZES];

    /* outside a trial: samples in a row that waited; in one: its samples */
    uint32_t waiting, samples, count[2];
    /* the kept form's time since the last trial, that trial's own (0: none
       yet), the doublings of the wait for an old figure */
    uint64_t spent, trialNs;
    uint32_t again, changes; /* changes of form so far */
    GlUploadWhy why;
    /* the trial's samples: each form's mean call, a picture's in the kept one */
    uint64_t call[2][GL_UP_SAMPLES], cost[GL_UP_SAMPLES];
} GlUploadWatch;

typedef enum GlUploadNews {
    GL_UPLOAD_NOTHING,
    GL_UPLOAD_OPENED, /* a trial begins: figures[kept] a call of the last sample */
    GL_UPLOAD_DECIDED /* figures: each form's mean over the samples; w->kept is new or the same */
} GlUploadNews;

/* the samples' sum, and without the dearest */
static inline uint64_t gl_upload_sum(const uint64_t v[GL_UP_SAMPLES], uint64_t *without)
{
    uint64_t all = 0, most = 0;
    for (uint32_t i = 0; i < GL_UP_SAMPLES; i++) {
        all += v[i];
        most = v[i] > most ? v[i] : most;
    }
    *without = all - most;
    return all;
}

/* what a picture's uploads cost at `call` ns each */
static inline uint64_t gl_upload_picture(const GlUploadWatch *w, uint64_t call)
{
    return call * (w->n[0] + w->n[1]) / (w->pictures ? w->pictures : 1u);
}

/* the trial's samples are all taken: each form's mean, the form kept from here */
static inline void gl_upload_decide(GlUploadWatch *w, uint64_t figures[2])
{
    const int k = w->kept;
    uint64_t sum[2], less[2], cost;
    for (int f = 0; f < 2; f++) {
        sum[f] = gl_upload_sum(w->call[f], &less[f]);
        figures[f] = sum[f] / GL_UP_SAMPLES;
    }
    (void)gl_upload_sum(w->cost, &cost);
    if ((w->first || cost >= (uint64_t)GL_UP_FLOOR_NS * (GL_UP_SAMPLES - 1u)) &&
        gl_upload_half(less[k], w->first ? less[!k] : sum[!k])) {
        w->kept = !k;
        w->again = w->changes < GL_UP_AGAIN_MOST ? w->changes : GL_UP_AGAIN_MOST;
        w->changes++;
        w->start = 0;
    } else if (w->again < GL_UP_AGAIN_MOST) {
        w->again++;
    }
    w->other = figures[!w->kept];
    w->spent = 0;
    w->trial = w->first = false;
    w->samples = 0;
}

/* the sample in hand is over */
static inline GlUploadNews gl_upload_sample(GlUploadWatch *w, uint64_t figures[2])
{
    GlUploadNews news = GL_UPLOAD_NOTHING;
    const int k = w->kept;
    uint64_t call[2];
    for (int f = 0; f < 2; f++) {
        call[f] = w->n[f] ? w->ns[f] / w->n[f] : 0u;
    }
    const bool costs = gl_upload_picture(w, call[k]) >= GL_UP_FLOOR_NS;
    if (!w->trial) {
        w->waiting = costs && gl_upload_half(call[k], w->other) ? w->waiting + 1u : 0u;
        w->spent += costs ? w->ns[k] : 0u;
        const uint64_t due = w->trialNs * GL_UP_AGAIN;
        const bool old = costs && due && w->spent >= due << (w->again ? w->again - 1u : 0u);
        if ((w->waiting >= GL_UP_WAITING && w->spent >= due) || old) {
            w->why = w->waiting < GL_UP_WAITING ? GL_UPLOAD_OLD
                     : w->other                 ? GL_UPLOAD_DEAR
                                                : GL_UPLOAD_UNKNOWN;
            w->trial = true;
            w->waiting = w->samples = w->count[0] = w->count[1] = 0;
            w->trialNs = 0;
            figures[k] = call[k];
            figures[!k] = w->other;
            news = GL_UPLOAD_OPENED;
        }
    } else {
        w->cost[w->samples] = gl_upload_picture(w, call[k]);
        for (int f = 0; f < 2; f++) {
            w->call[f][w->samples] = call[f];
            w->count[f] += w->n[f];
            w->trialNs += w->ns[f];
        }
        if (++w->samples == GL_UP_SAMPLES) {
            gl_upload_decide(w, figures);
            news = GL_UPLOAD_DECIDED;
        }
    }
    w->n[0] = w->n[1] = 0;
    w->ns[0] = w->ns[1] = 0;
    w->pictures = 0;
    return news;
}

/* the figures and the samples in hand forgotten, the kept form and the start's
 * figure not: they were taken around the renderer's start-up checks (a trial
 * in hand begins again) */
static inline void gl_upload_forget(GlUploadWatch *w)
{
    const GlUploadWatch was = *w;
    *w = (GlUploadWatch){.kept = was.kept,
                         .trial = was.trial,
                         .first = was.first,
                         .other = was.start,
                         .start = was.start};
    w->begins = was.begins;
}

/* An upload of `bytes` in picture `picture` (any number that changes from one
 * to the next) begins: *form it takes.  The picture before may have ended a
 * sample: the news. */
static inline GlUploadNews gl_upload_next(GlUploadWatch *w, uint64_t picture, uint64_t bytes,
                                          int *form, uint64_t figures[2])
{
    GlUploadNews news = GL_UPLOAD_NOTHING;
    if (!w->calls || picture != w->picture) {
        if (w->trial ? w->n[0] && w->n[1] : w->n[w->kept] != 0u) {
            news = gl_upload_sample(w, figures);
        }
        w->picture = picture;
        w->pictures++;
        w->begins ^= 1u;
        w->sizes = w->calls = 0;
    } else if (!w->pictures) {
        w->pictures = 1; /* a sample that begins inside the picture */
    }
    /* like against like: a size's calls take turns among themselves */
    uint32_t i = 0;
    while (i < w->sizes && w->size[i].bytes != bytes) {
        i++;
    }
    uint32_t turn = w->calls++;
    if (i < GL_UP_SIZES) {
        if (i == w->sizes) {
            w->size[i].bytes = bytes;
            w->size[i].calls = i; /* and sizes seen once take turns too */
            w->sizes++;
        }
        turn = w->size[i].calls++;
    }
    *form = w->trial ? (int)((turn + w->begins) & 1u) : w->kept;
    return news;
}

/* it took `took` ns in that form */
static inline GlUploadNews gl_upload_took(GlUploadWatch *w, int form, uint64_t took,
                                          uint64_t figures[2])
{
    w->n[form]++;
    w->ns[form] += took;
    if (w->n[0] + w->n[1] < GL_UP_SAMPLE_CALLS ||
        (w->trial && (w->n[0] < GL_UP_SAMPLE_EACH || w->n[1] < GL_UP_SAMPLE_EACH))) {
        return GL_UPLOAD_NOTHING;
    }
    return gl_upload_sample(w, figures);
}

#endif /* PORT_RHI_GL_GL_UPLOAD_H */
