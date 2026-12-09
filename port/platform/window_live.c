/*
 * port/platform/window_live.c
 *
 * A release candidate's live picture check, the window's side
 * (window_live.h).  Nothing here is compiled unless ICO_RC_TOOLS is on and
 * the target is Android.
 */
#include "window_live.h"

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bench_live.h"
#include "diag_host.h" /* the phone's free memory: the held bytes' bound */
#include "rd.h"
#include "rd_bench_live.h"
#include "rd_live_flick.h"
#include "rd_live_pic.h"
#include "../render/rd_png.h" /* the cut watch's kept pictures */
#include "dump_zip.h"         /* their zip */
#include "host_config.h"      /* the logs folder */
#include <time.h>

#ifndef WINDOW_BENCH_DEFAULT
#define WINDOW_BENCH_DEFAULT 1 /* window_bench.c's */
#endif

typedef struct LiveKept {
    void *frame;
    size_t frameLen;
    RdLivePic pic;
    char flight[512];
    /* a flicker jump's picture (IcoLiveSlot.flick): 1 inside its event's
       jump, and the event's words (rd_live_flick_words) */
    int flickIn;
    char flick[2048];
    /* a cut's picture: its number (0 none), saved into the cut watch's zip
       at the next check */
    uint32_t cutNo;
} LiveKept;

/* the kept set (bench_live.h ico_live_place: the used places first) */
static LiveKept s_kept[ICO_LIVE_HELD];
static IcoLiveSlot s_slot[ICO_LIVE_HELD];
static int s_n;
static size_t s_bytes;
static uint32_t s_seq;
static IcoLiveCover s_cover; /* the stages seen in play since the last run */
static int s_stage = -1, s_stageTaken, s_scene, s_sceneTaken, s_coverStage = -1;
/* a picture armed and not yet taken (an armed picture passed over stays
   armed for the next one, rd_live_pic.h) */
static int s_armed;
static Uint64 s_stageSince, s_lastArm, s_sceneSince;
static unsigned s_notKept;
/* the flicker watch (rd_live_flick.h): tried once in play, its 10 s line's
   clock and counts, the events at the last run, the event lines said */
static int s_flickTried, s_flickOn;
static Uint64 s_flickSince;
static IcoFlickCounts s_flickLast;
static uint64_t s_flickRunEvents;
static unsigned s_flickSaid;
/* the event lines said a run in full (then every 100th); the rest are in
   their stage visit's summary line */
#define FLICK_SAY 32

/* a stage visit's events, summed for its line (flickStageSay) */
typedef struct FlickStage {
    int stage, n, kept, letGo, shortEv, notArmed, lapsed;
    int jMin, jMax, lMin, lMax, tMax, mMax;
    int at[3]; /* ICO_FLICK_AT_* of their jumps */
} FlickStage;

static FlickStage s_fst = {.stage = -1};

/* the cut watch (rd_live_flick.h): its windows' lines said (every one with
   an event, the first 32 then every 100th; the first few quiet ones), the
   counts at the stage visit's start */
#define CUT_SAY_QUIET 4u
static unsigned s_cutSaid, s_cutQuiet;
static IcoCutCounts s_cutVisit;
static int s_cutVisitStage = -1;

static void cutNames(const char *names[ICO_CUTW_SWITCHES])
{
    for (int i = 0; i < ICO_CUTW_SWITCHES; i++) {
        names[i] = rd_live_cut_switch_words(i);
    }
}

/* the cut watch's counts since `then` in a line (what: the stage visit's
   words, or the run's) */
static void cutCountsSay(const char *what, const IcoCutCounts *then)
{
    IcoCutCounts c, d;
    rd_live_cut_counts(&c);
    ico_cutw_counts_diff(&c, then, &d);
    if (d.windows == 0) {
        return;
    }
    const char *names[ICO_CUTW_SWITCHES];
    cutNames(names);
    static char line[2048];
    (void)ico_cutw_counts_text(line, sizeof(line), &d, names);
    uint32_t startNo = 0;
    const int bs = rd_live_cut_bisect_state(&startNo);
    char state[160];
    if (bs == 1) {
        snprintf(state, sizeof(state),
                 "the bisect not started: no event under play's own settings yet");
    } else if (bs == 2 && startNo != 0u) {
        snprintf(state, sizeof(state), "the bisect started after cut %u's event under none",
                 startNo);
    } else if (bs == 2) {
        snprintf(state, sizeof(state), "the bisect started by the tests' word");
    } else {
        snprintf(state, sizeof(state), "the bisect off");
    }
    fprintf(stderr, "window: cut watch: %s: %s; %s\n", what, line, state);
}

/* the windows with an event: their tile means appended to
   logs/cut-watch-tiles.txt (tools/cut_watch_read.py; the share report takes
   it), the file begun anew at the run's first */
static int s_tilesBegun;

static void cutTilesSave(void)
{
    static IcoCutTiles t;
    IcoCutWindow w;
    uint32_t no = 0;
    while (rd_live_cut_tiles_take(&t, &w, &no)) {
        char logs[ICO_PATH_MAX], path[ICO_PATH_MAX];
        if (ico_host_logs_dir(logs, sizeof(logs)) != 0 ||
            ico_path_join(path, sizeof(path), logs, "cut-watch-tiles.txt") != 0) {
            continue;
        }
        FILE *fp = fopen(path, s_tilesBegun ? "ab" : "wb");
        int rc = fp != NULL ? ico_cutw_tiles_write(fp, no, &w, &t) : -1;
        if (fp != NULL && fclose(fp) != 0) {
            rc = -1;
        }
        s_tilesBegun = 1;
        fprintf(stderr,
                "window: cut watch: cut %u's tile means (%d pictures of %dx%d tiles) %s "
                "cut-watch-tiles.txt\n",
                no, t.pictures, t.gx, t.gy, rc == 0 ? "written into" : "NOT written into");
    }
}

/* the cuts' kept pictures into logs/cut-watch-<date>.zip (PNG each, and a
   note naming their cut, frame and whether a keep frame's), at the check
   (the share report takes the newest); before their quiet redraws */
static void cutPicturesSave(void)
{
    IcoZipMem e[ICO_LIVE_HELD + 1];
    uint8_t *png[ICO_LIVE_HELD];
    char names[ICO_LIVE_HELD][48];
    static char note[4096];
    int n = 0, at = 0;
    note[0] = '\0';
    for (int i = 0; i < s_n && n < ICO_LIVE_HELD; i++) {
        const LiveKept *k = &s_kept[i];
        size_t len = 0;
        png[n] = NULL;
        if (k->cutNo == 0u || k->pic.px == NULL ||
            !rd_write_png_mem(k->pic.px, k->pic.w, k->pic.h, k->pic.w * 4u, 0, &png[n], &len)) {
            continue;
        }
        snprintf(names[n], sizeof(names[n]), "cut-%u-frame-%u.png", k->cutNo, k->pic.frame);
        e[n].name = names[n];
        e[n].data = png[n];
        e[n].size = len;
        const int w = snprintf(note + at, sizeof(note) - (size_t)at,
                               "%s: cut %u, frame %u, replay %u, %ux%u, %s; its window: %s\n",
                               names[n], k->cutNo, k->pic.frame, k->pic.replay, k->pic.w, k->pic.h,
                               k->pic.keep ? "a keep frame's (not drawn again: its dump does not "
                                             "hold the picture it was drawn over)"
                                           : "drawn again at this check",
                               k->flick);
        at = w > 0 && (size_t)(at + w) < sizeof(note) ? at + w : at;
        n++;
    }
    if (n == 0) {
        return;
    }
    e[n].name = "note.txt";
    e[n].data = note;
    e[n].size = strlen(note);
    char logs[ICO_PATH_MAX], path[ICO_PATH_MAX], name[64], stamp[32], why[160] = "";
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);
    if (tm == NULL || strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm) == 0) {
        snprintf(stamp, sizeof(stamp), "unknown");
    }
    snprintf(name, sizeof(name), "cut-watch-%s.zip", stamp);
    const int rc = ico_host_logs_dir(logs, sizeof(logs)) == 0 &&
                           ico_path_join(path, sizeof(path), logs, name) == 0
                       ? ico_zip_mem_files(path, e, n + 1, NULL, 0, why, sizeof(why))
                       : -1;
    fprintf(stderr, "window: cut watch: %d kept picture%s of cuts %s %s\n", n, n == 1 ? "" : "s",
            rc >= 0 ? "saved in" : "NOT saved:", rc >= 0 ? name : why);
    for (int i = 0; i < n; i++) {
        free(png[i]);
    }
}

/* a stage visit ended: its cuts' line */
static void cutVisitSay(int next)
{
    if (s_cutVisitStage >= 0) {
        char what[64];
        snprintf(what, sizeof(what), "stage %d's visit", s_cutVisitStage);
        cutCountsSay(what, &s_cutVisit);
    }
    rd_live_cut_counts(&s_cutVisit);
    s_cutVisitStage = next;
}

/* the stage visit's events in one line, then a new visit */
static void flickStageSay(int next)
{
    const FlickStage *t = &s_fst;
    if (t->n > 0) {
        fprintf(stderr,
                "window: flicker watch: stage %d's visit: %d event%s: jumps of %d to %d levels, "
                "%d tile%s at most, back after %d to %d pictures, their own motion at most %d "
                "levels a picture; their jumps at a tick's first picture %d, half way between "
                "ticks %d, inside one tick pair %d; their pictures: %d kept in the jump, %d let "
                "go (%d of the events shorter than %d pictures), %d not armed, %d armed and not "
                "taken\n",
                t->stage, t->n, t->n == 1 ? "" : "s", t->jMin, t->jMax, t->tMax,
                t->tMax == 1 ? "" : "s", t->lMin, t->lMax, t->mMax, t->at[ICO_FLICK_AT_TICK],
                t->at[ICO_FLICK_AT_HALF], t->at[ICO_FLICK_AT_PAIR], t->kept, t->letGo, t->shortEv,
                ICO_FLICK_REACH, t->notArmed, t->lapsed);
    }
    memset(&s_fst, 0, sizeof(s_fst));
    s_fst.stage = next;
}

static void flickStageAdd(const RdFlickRec *r)
{
    if (r->ev.stage != s_fst.stage) {
        flickStageSay(r->ev.stage);
    }
    FlickStage *t = &s_fst;
    const IcoFlickEvent *e = &r->ev;
    t->jMin = t->n == 0 || e->jump < t->jMin ? e->jump : t->jMin;
    t->jMax = e->jump > t->jMax ? e->jump : t->jMax;
    t->lMin = t->n == 0 || e->pictures < t->lMin ? e->pictures : t->lMin;
    t->lMax = e->pictures > t->lMax ? e->pictures : t->lMax;
    t->tMax = e->tiles > t->tMax ? e->tiles : t->tMax;
    t->mMax = e->motion > t->mMax ? e->motion : t->mMax;
    t->at[e->at >= 0 && e->at < 3 ? e->at : 0]++;
    t->n++;
    t->shortEv += e->pictures < ICO_FLICK_REACH;
    if (r->claimed && rd_live_flick_in_jump(r)) {
        t->kept++;
    } else if (r->claimed) {
        t->letGo++;
    } else if (r->armed) {
        t->lapsed++;
    } else {
        t->notArmed++;
    }
}

void window_live_start(void)
{
    if (!WINDOW_BENCH_DEFAULT) {
        return;
    }
    fprintf(stderr,
            "window: bench: live check: on (a release candidate): in play a picture (a tick's own, "
            "or one between ticks with the blended frame it drew) is read back as play drew it, "
            "its DISPLAY target (the picture the present scales: this build cannot read the "
            "screen's image), copied in its present's list and read at its frame slot's recycle "
            "with no wait, and its frame kept; at the next title or pause each is drawn again "
            "quietly (the threads idle, the GPU drained) and the two compared, and where the "
            "native draw is on drawn once more with it held (the reference path) and held to the "
            "native draw's gate. One every %.0f s in a stage's first %.0f s (not in its first "
            "%.0f s), every %.0f s after, at most %d taken a stage visit; in a cutscene one every "
            "%.0f s, at most %d a cutscene; %d held, their bytes at most %u MB and at most %.0f "
            "%% of the phone's free memory at the keep; when full, a picture of a stage holding "
            "none takes a place (the stage holding the most gives one up; when each holds one, "
            "the stage kept longest ago), and within a stage a picture with a mesh range written "
            "again or in a cutscene takes the place of one ranked lower; the run checks each "
            "stage's best first, the newest stage first, in at most %.0f s; each costs play the "
            "frame's copy (a tick's on the game thread, the bench's keep: 16 to 27 ms in the "
            "PowerVR phone's logs; a blended frame's on the render thread), the picture's copy "
            "out of the readback on the render thread and one copy on the GPU, each logged\n",
            ICO_LIVE_EARLY_EVERY_MS / 1000.0, ICO_LIVE_EARLY_MS / 1000.0,
            ICO_LIVE_FIRST_MS / 1000.0, ICO_LIVE_EVERY_MS / 1000.0, ICO_LIVE_PER_STAGE,
            ICO_LIVE_SCENE_EVERY_MS / 1000.0, ICO_LIVE_PER_SCENE, ICO_LIVE_HELD,
            ICO_LIVE_HELD_BYTES >> 20, ICO_LIVE_MEM_SHARE * 100.0, ICO_LIVE_CAP_MS / 1000.0);
}

int window_live_held(void)
{
    return s_n;
}

size_t window_live_held_bytes(void)
{
    return s_bytes;
}

void window_live_cancel(void)
{
    rd_live_pic_cancel();
    s_armed = 0;
}

static void notKept(uint32_t frame, const char *why)
{
    if (s_notKept++ < 8u || s_notKept % 100u == 0) {
        fprintf(stderr,
                "window: bench: live check: the picture of frame %u not kept: %s (%u so "
                "far)\n",
                frame, why, s_notKept);
    }
}

/* the held bytes' bound now: ICO_LIVE_HELD_BYTES, and ICO_LIVE_MEM_SHARE of
   the phone's free memory (ICO_LIVE_HELD_BYTES_UNREAD where it is not
   read); *availMb the free memory read (-1 not read) */
static size_t heldBound(long *availMb)
{
    long avail = 0, total = 0;
    *availMb = -1;
    if (ico_diag_device_memory(&avail, &total) != 0 || avail <= 0) {
        return ICO_LIVE_HELD_BYTES_UNREAD;
    }
    *availMb = avail / 1024;
    const double share = (double)avail * 1024.0 * ICO_LIVE_MEM_SHARE;
    return share < (double)ICO_LIVE_HELD_BYTES ? (size_t)share : (size_t)ICO_LIVE_HELD_BYTES;
}

/* the picture read: its frame's dump bytes copied while the renderer still
   holds it (the bench's keep), both held, at the place the kept set's rule
   gives it (bench_live.h ico_live_place) */
/* the held picture at at let go (the places stay contiguous) */
static void dropAt(int at)
{
    const int stage = s_slot[at].stage;
    s_bytes -= s_kept[at].frameLen + (size_t)s_kept[at].pic.w * s_kept[at].pic.h * 4u +
               s_kept[at].pic.held.len;
    free(s_kept[at].frame);
    free(s_kept[at].pic.px);
    free(s_kept[at].pic.held.bytes);
    s_n--;
    if (at != s_n) {
        s_kept[at] = s_kept[s_n];
        s_slot[at] = s_slot[s_n];
    }
    memset(&s_kept[s_n], 0, sizeof(s_kept[s_n]));
    memset(&s_slot[s_n], 0, sizeof(s_slot[s_n]));
    if (ico_live_count(s_slot, ICO_LIVE_HELD, stage) == 0) {
        ico_live_cover_lost(&s_cover, stage, ICO_LIVE_LOST_LET_GO);
    }
}

static void keep(RdLivePic *p, int stage, int scene, uint32_t flick)
{
    void *buf = NULL;
    size_t len = 0;
    uint32_t dumped = 0;
    const Uint64 t0 = SDL_GetTicksNS();
    /* the picture and the held targets' bytes it read (rd_live_held.h) */
    const size_t pic = (size_t)p->w * p->h * 4u + p->held.len;

    if (p->keep) {
        /* a keep frame's (a cut's arm): its picture alone; its frame's dump
           does not hold the picture held from the ticks before, so it is
           saved, not drawn again (window_live_run) */
        free(p->frameBytes);
        p->frameBytes = NULL;
        dumped = p->frame;
    } else if (p->frameBytes != NULL) {
        /* a picture between ticks: its blended frame, copied at its record */
        buf = p->frameBytes;
        len = p->frameLen;
        dumped = p->frame;
        p->frameBytes = NULL;
    } else if (!rd_frame_retained(p->frame) ||
               !rd_dump_retained_frame_mem(p->frame, &buf, &len, &dumped) || buf == NULL) {
        notKept(p->frame, "the renderer has let its frame go or could not copy it");
        if (ico_live_count(s_slot, ICO_LIVE_HELD, stage) == 0) {
            ico_live_cover_lost(&s_cover, stage, ICO_LIVE_LOST_FRAME);
        }
        free(p->px);
        free(p->held.bytes);
        return;
    }
    IcoLiveSlot cand;
    memset(&cand, 0, sizeof(cand));
    cand.used = 1;
    cand.stage = stage;
    cand.scene = scene;
    cand.again = p->overlapKnown ? p->ov.writes[0] : 0u;
    cand.againOver = p->overlapKnown ? p->ov.over[0] : 0u;
    cand.seq = ++s_seq;
    cand.flick = flick;
    long availMb = -1;
    const size_t bound = heldBound(&availMb);
    const int room = s_n < ICO_LIVE_HELD && s_bytes + len + pic <= bound;
    int how = ICO_LIVE_PLACE_NONE;
    const int at = ico_live_place(s_slot, ICO_LIVE_HELD, room, &cand, &how);
    size_t give = 0; /* the bytes of the picture it replaces */
    if (at >= 0 && at < s_n) {
        give = s_kept[at].frameLen + (size_t)s_kept[at].pic.w * s_kept[at].pic.h * 4u +
               s_kept[at].pic.held.len;
    }
    if (at < 0 || s_bytes - give + len + pic > bound) {
        const int none = ico_live_count(s_slot, ICO_LIVE_HELD, stage) == 0;
        notKept(p->frame, none || at >= 0
                              ? "over the held bytes' bound"
                              : "its stage's pictures held rank as high and the places are full");
        if (none) {
            ico_live_cover_lost(&s_cover, stage, ICO_LIVE_LOST_BYTES);
        }
        free(buf);
        free(p->px);
        free(p->held.bytes);
        return;
    }
    char instead[320] = "";
    if (at < s_n) {
        const IcoLiveSlot old = s_slot[at];
        snprintf(instead, sizeof(instead), ", in place of frame %u's (stage %d, rank %d): %s",
                 s_kept[at].pic.frame, old.stage, ico_live_rank(&old), ico_live_place_words(how));
        free(s_kept[at].frame);
        free(s_kept[at].pic.px);
        free(s_kept[at].pic.held.bytes);
        s_bytes -= give;
        s_slot[at].used = 0;
        if (ico_live_count(s_slot, ICO_LIVE_HELD, old.stage) == 0) {
            ico_live_cover_lost(&s_cover, old.stage, ICO_LIVE_LOST_GAVE_WAY);
        }
    } else {
        s_n++;
    }
    LiveKept *k = &s_kept[at];
    memset(k, 0, sizeof(*k));
    k->frame = buf;
    k->frameLen = len;
    k->pic = *p;
    k->cutNo = (flick & RD_FLICK_CUT_ID) && !(flick & 0x80000000u) ? flick & 0xFFFFFFu : 0u;
    if (flick != 0u) {
        snprintf(k->flick, sizeof(k->flick), "%s",
                 (flick & RD_FLICK_CUT_ID) && !(flick & 0x80000000u)
                     ? "its cut's picture, its window not yet closed"
                     : "its jump's picture, its return not yet seen");
    }
    s_slot[at] = cand;
    s_bytes += len + pic;
    ico_live_cover_lost(&s_cover, stage, ICO_LIVE_LOST_NONE); /* it holds one */
    IcoLiveFlight fl;
    memset(&fl, 0, sizeof(fl));
    fl.known = p->overlapKnown;
    fl.beforeAtRecord = p->ov.beforeAtRecord;
    fl.beforeAtSubmit = p->ov.beforeAtSubmit;
    for (int i = 0; i < 3; i++) {
        fl.writes[i] = p->ov.writes[i];
        fl.over[i] = p->ov.over[i];
        fl.bytes[i] = p->ov.bytes[i];
        fl.gapMs[i] = p->ov.gapMs[i];
    }
    fl.uploadKB = p->uploadBytes / 1024u;
    fl.wideScopes = p->wideScopes;
    (void)ico_live_flight_text(k->flight, sizeof(k->flight), &fl);
    char between[128] = "";
    if (p->between) {
        snprintf(between, sizeof(between),
                 ", between ticks at alpha %.4f (its blended frame copied on the render thread in "
                 "%.1f ms)",
                 (double)p->alpha, p->dumpMs);
    }
    char heldWords[192];
    if (p->held.why != NULL) {
        snprintf(heldWords, sizeof(heldWords), "; its held targets' bytes not kept: %s",
                 p->held.why);
    } else if (p->held.n > 0) {
        snprintf(heldWords, sizeof(heldWords),
                 "; %d held target%s bytes kept with it (%s first, %zu KB, %.2f ms copying them "
                 "out)",
                 p->held.n, p->held.n == 1 ? "'s" : "s'", rd_live_held_name(p->held.e[0].slot),
                 p->held.len >> 10, p->held.copyMs);
    } else {
        heldWords[0] = '\0';
    }
    char freeWords[64];
    if (availMb >= 0) {
        snprintf(freeWords, sizeof(freeWords), "the phone's free memory %ld MB", availMb);
    } else {
        snprintf(freeWords, sizeof(freeWords), "the phone's free memory not read");
    }
    fprintf(stderr,
            "window: bench: live check: kept picture %d of at most %d: frame %u (stage %d%s%s, "
            "replay %u%s), %ux%u, read %u pictures later (%.1f ms after its record); %.2f ms "
            "copying it out on a thread of its own, %.1f ms on the game thread for the frame's %zu "
            "bytes%s; rank %d%s; held %zu MB of at most %zu MB (%s); in flight: %s\n",
            s_n, ICO_LIVE_HELD, dumped, stage, scene ? ", a cutscene" : "",
            !flick                                                ? ""
            : (flick & RD_FLICK_CUT_ID) && !(flick & 0x80000000u) ? ", a cut's"
                                                                  : ", a flicker jump's",
            p->replay, between, p->w, p->h, p->recycles, p->afterMs, p->copyMs,
            (double)(SDL_GetTicksNS() - t0) / 1e6, len, heldWords, ico_live_rank(&cand), instead,
            s_bytes >> 20, bound >> 20, freeWords, k->flight);
}

/* a resolved flicker record: its kept picture confirmed or let go, an
   event's line (the first 8, then every 100th) */
static void flickResolved(const RdFlickRec *r)
{
    static char words[2048];
    int at = -1;
    for (int i = 0; i < s_n; i++) {
        if (s_slot[i].flick == r->id) {
            at = i;
        }
    }
    if (r->cut) {
        /* a cut's window (rd_live_flick.h, the cut watch) */
        const int len = rd_live_cut_words(words, sizeof(words), r);
        if (r->claimed && at < 0 && len > 0 && (size_t)len < sizeof(words)) {
            snprintf(words + len, sizeof(words) - (size_t)len,
                     ", not held by the live check (its keep line says why)");
        }
        const int say = r->win.events > 0 ? (s_cutSaid++ < FLICK_SAY || s_cutSaid % 100u == 0)
                                          : s_cutQuiet++ < CUT_SAY_QUIET;
        if (say) {
            fprintf(stderr, "window: cut watch: %s\n", words);
        }
        cutTilesSave(); /* an event's window's tile means into the report's file */
        if (at < 0) {
            return;
        }
        if (rd_live_flick_in_jump(r)) {
            s_kept[at].flickIn = 1;
            snprintf(s_kept[at].flick, sizeof(s_kept[at].flick), "%s", words);
        } else {
            notKept(s_kept[at].pic.frame, r->win.events > 0
                                              ? "taken for a cut, outside its event's pictures: "
                                                "let go"
                                              : "taken for a cut whose window shows no side of "
                                                "the picture wrong: let go");
            dropAt(at);
        }
        return;
    }
    if (r->evNo != 0) {
        const int len = rd_live_flick_words(words, sizeof(words), r);
        if (r->claimed && at < 0 && len > 0 && (size_t)len < sizeof(words)) {
            /* taken but not held: its keep line said why */
            snprintf(words + len, sizeof(words) - (size_t)len,
                     ", not held by the live check (its keep line says why)");
        }
        flickStageAdd(r);
        if (s_flickSaid++ < FLICK_SAY || s_flickSaid % 100u == 0) {
            fprintf(stderr, "window: flicker watch: %s (%u events said so far)\n", words,
                    s_flickSaid);
        }
    }
    if (at < 0) {
        return;
    }
    if (rd_live_flick_in_jump(r)) {
        s_kept[at].flickIn = 1;
        snprintf(s_kept[at].flick, sizeof(s_kept[at].flick), "%s", words);
    } else {
        notKept(s_kept[at].pic.frame, r->state == RD_FLICK_NO_RETURN
                                          ? "taken for a flicker jump that did not return: let go"
                                          : "taken for a flicker jump after its last picture: "
                                            "let go");
        dropAt(at);
    }
}

static void loneSay(Uint64 now, Uint64 since);

/* the flicker watch: on once in play, told the stage and the places left,
   its resolved records read, its 10 s line */
static void flickPump(int stage, int inMenu, int scene, Uint64 now)
{
    if (!s_flickTried && !inMenu) {
        s_flickTried = 1;
        s_flickOn = rd_live_flick_on();
        s_flickSince = now;
        memset(&s_flickLast, 0, sizeof(s_flickLast));
        if (s_flickOn) {
            int gx = 0, gy = 0;
            ico_flick_grid(2364u, 1080u, &gx, &gy);
            fprintf(stderr,
                    "window: flicker watch: on (a release candidate): every presented picture in "
                    "play read on the GPU into tile means in one pass (%d rows of square tiles, "
                    "%dx%d at 2364x1080, %d taps a tile: %zu texels read, %zu bytes stored and "
                    "read back a picture, at its frame slot's recycle, no wait); a tile's jump of "
                    "%d levels or more (twice its motion more, none where it or a neighbour "
                    "moves more than %d level a picture) that comes back to within %d levels of "
                    "where it was within %d pictures, steady between, while the rest of the "
                    "picture stays within %d levels, is an event; a jump arms the live check's "
                    "picture (rank 8, at most %d held, %d a stage visit, %.0f s apart; drawn %d "
                    "pictures after the jump's first), let go when it does not return or is "
                    "taken after it; the first %d events a line each, every stage visit's "
                    "events a line, the counts and the watch's own GPU time every 10 s\n",
                    ICO_FLICK_GY, gx, gy, ICO_FLICK_TAPS * ICO_FLICK_TAPS, ico_flick_texels(gx, gy),
                    ico_flick_bytes(gx, gy), ICO_FLICK_T, ICO_FLICK_STILL, ICO_FLICK_EXACT,
                    ICO_FLICK_K, ICO_FLICK_Q, ICO_FLICK_HELD, ICO_FLICK_PER_STAGE,
                    ICO_FLICK_ARM_EVERY_MS / 1000.0, ICO_FLICK_REACH - 1, FLICK_SAY);
            rd_live_cut_bisect(true);
            fprintf(stderr,
                    "window: cut watch: on (a release candidate): at each cut (the frame's cut or "
                    "fade snap against the frame before, or a stage change) the flicker watch's "
                    "tile means of the picture before it, its own and the next %d (%zu bytes "
                    "each) kept; a side of the picture (%d or more neighbouring tile columns, "
                    "under %d/%d of the width, at half the rows or more) that differs from the "
                    "picture before the run, the one after it settles and the window's last by "
                    "%d levels or more beyond their own motion, for 1 to %d pictures from the "
                    "cut's own to its picture %d, or holds the picture before the cut there, is "
                    "an event; the live check's picture armed at the cut's own (rank 8, %.0f s "
                    "apart, %d a stage visit, in the flicker watch's %d places), kept when an "
                    "event's pictures hold it, its quiet redraw and the native draw against the "
                    "reference at the next check; no GPU work of its own. The bisect: one switch "
                    "a window, in turn: %s, %s, %s, %s, %s (each a change of this release put "
                    "back, in play alone), each window counted under its switch; every window "
                    "with an event a line, every stage visit's counts a line\n",
                    ICO_CUTW_PICS - 2, ico_flick_bytes(gx, gy), ICO_CUTW_COLS, ICO_CUTW_WHOLE_NUM,
                    ICO_CUTW_WHOLE_DEN, ICO_CUTW_T, ICO_CUTW_RUN, ICO_CUTW_AFTER,
                    ICO_CUTW_ARM_EVERY_MS / 1000.0, ICO_CUTW_PER_STAGE, ICO_FLICK_HELD,
                    rd_live_cut_switch_words(0), rd_live_cut_switch_words(1),
                    rd_live_cut_switch_words(2), rd_live_cut_switch_words(3),
                    rd_live_cut_switch_words(4));
        }
    }
    if (!s_flickOn) {
        return;
    }
    rd_live_flick_play(stage, scene, !inMenu);
    if (stage != s_fst.stage && s_fst.n > 0) {
        flickStageSay(stage); /* a stage visit ended: its events' line */
    }
    if (stage != s_cutVisitStage) {
        cutVisitSay(stage); /* a stage visit ended: its cuts' line */
    }
    int held = 0;
    for (int i = 0; i < s_n; i++) {
        held += s_slot[i].flick != 0u;
    }
    rd_live_flick_room(ICO_FLICK_HELD - held);
    RdFlickRec r;
    while (rd_live_flick_poll(&r)) {
        flickResolved(&r);
    }
    loneSay(now, now - s_flickSince >= 10000000000ull ? s_flickSince : 0u);
    if (now - s_flickSince >= 10000000000ull) {
        IcoFlickCounts c, d;
        rd_live_flick_counts(&c);
        d = c;
        d.pictures -= s_flickLast.pictures;
        d.gaps -= s_flickLast.gaps;
        d.jumps -= s_flickLast.jumps;
        d.events -= s_flickLast.events;
        d.whole -= s_flickLast.whole;
        d.moved -= s_flickLast.moved;
        d.expired -= s_flickLast.expired;
        d.armed -= s_flickLast.armed;
        d.overBound -= s_flickLast.overBound;
        d.kept -= s_flickLast.kept;
        d.letGo -= s_flickLast.letGo;
        d.cpuMs -= s_flickLast.cpuMs;
        d.moving -= s_flickLast.moving;
        d.inexact -= s_flickLast.inexact;
        d.shortEv -= s_flickLast.shortEv;
        d.gpuMs -= s_flickLast.gpuMs;
        d.beforeMs -= s_flickLast.beforeMs;
        d.gpuN -= s_flickLast.gpuN;
        d.passStore -= s_flickLast.passStore;
        d.passLoad -= s_flickLast.passLoad;
        d.passClear -= s_flickLast.passClear;
        d.passes -= s_flickLast.passes;
        d.draws -= s_flickLast.draws;
        d.texels -= s_flickLast.texels;
        d.fromDisplay -= s_flickLast.fromDisplay;
        d.fromScene -= s_flickLast.fromScene;
        if (d.pictures > 0 || d.jumps > 0) {
            static char line[1280];
            (void)ico_flick_ten_text(line, sizeof(line), &d, (double)(now - s_flickSince) / 1e9);
            fprintf(stderr, "window: %s\n", line);
        }
        s_flickLast = c;
        s_flickSince = now;
    }
}

void window_live_pump(int stage, int inMenu, int scene)
{
    if (!WINDOW_BENCH_DEFAULT) {
        return;
    }
    const Uint64 now = SDL_GetTicksNS();
    RdLivePic p;
    if (rd_live_pic_take(&p) == 1) {
        s_armed = 0;
        RdFlickRec fr;
        const uint32_t flick = rd_live_flick_claim(p.replay, &fr) ? fr.id : 0u;
        keep(&p, s_stage, s_scene, flick); /* drawn a few pictures ago: the stage then */
    }
    flickPump(stage, inMenu, scene, now);
    if (stage != s_stage) {
        if (s_armed && s_stage >= 0 && ico_live_count(s_slot, ICO_LIVE_HELD, s_stage) == 0) {
            /* left with its armed picture passed over every time (it stays
               armed for the next stage's) */
            ico_live_cover_lost(&s_cover, s_stage, ICO_LIVE_LOST_PASSED);
        }
        s_stage = stage;
        s_stageSince = now;
        s_stageTaken = 0;
        s_lastArm = 0;
    }
    scene = scene != 0;
    if (scene != s_scene) {
        s_scene = scene;
        s_sceneSince = now;
        s_sceneTaken = 0;
        s_lastArm = 0;
    }
    if (inMenu) {
        return;
    }
    if (stage != s_coverStage) {
        s_coverStage = stage;
        (void)ico_live_cover_seen(&s_cover, stage); /* a stage seen in play */
    }
    if (rd_live_pic_busy()) {
        return;
    }
    const double sinceStage = (double)(now - s_stageSince) / 1e6;
    const double sinceScene = (double)(now - s_sceneSince) / 1e6;
    const double sinceArm = s_lastArm ? (double)(now - s_lastArm) / 1e6 : -1.0;
    const int due = s_scene ? ico_live_due_scene(sinceScene, sinceArm, s_sceneTaken)
                            : ico_live_due(sinceStage, sinceArm, s_stageTaken);
    if (due && rd_live_pic_arm()) {
        s_lastArm = now;
        s_armed = 1;
        /* the takes' bounds count arms: the hitch is paid at the take,
           kept or not */
        s_stageTaken++;
        s_sceneTaken += s_scene;
    }
}

void window_live_run(const char *tmpPath, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb)
{
    RdBenchLiveSample smp[ICO_LIVE_HELD];
    int order[ICO_LIVE_HELD];
    RdBenchLiveOut out;

    rd_live_pic_cancel();
    s_armed = 0;
    if (s_flickOn && s_fst.n > 0) {
        flickStageSay(s_fst.stage); /* the visit's events so far, before the check */
    }
    if (s_flickOn) {
        /* the cut watch's counts since the watch went on: the bisect's
           tally (one log names the switch under which the events came) */
        static const IcoCutCounts none;
        cutCountsSay("the run so far", &none);
        cutTilesSave();
        cutPicturesSave();
    }
    if (s_n == 0) {
        return;
    }
    /* each stage's best first, the newest stage first (ico_live_order): the
       check's time bound cuts the stages' second pictures first */
    const int all = ico_live_order(s_slot, s_n, order);
    int n = 0;
    for (int o = 0; o < all && cfg != NULL; o++) {
        const LiveKept *k = &s_kept[order[o]];
        if (k->pic.keep) {
            fprintf(stderr,
                    "window: bench: live check: the picture of frame %u (cut %u) not drawn "
                    "again: a keep frame's, drawn over the picture held from the ticks before, "
                    "which its dump does not hold (saved in the cut watch's zip)\n",
                    k->pic.frame, k->cutNo);
            continue;
        }
        const int j = n++;
        order[j] = order[o];
        memset(&smp[j], 0, sizeof(smp[j]));
        smp[j].frameBytes = k->frame;
        smp[j].frameLen = k->frameLen;
        smp[j].number = k->pic.frame;
        smp[j].replay = k->pic.replay;
        smp[j].stage = s_slot[order[j]].stage;
        smp[j].px = k->pic.px;
        smp[j].w = k->pic.w;
        smp[j].h = k->pic.h;
        smp[j].flight = k->flight;
        smp[j].between = k->pic.between;
        smp[j].alpha = k->pic.alpha;
        smp[j].next = k->pic.nextKnown ? &k->pic.next : NULL;
        smp[j].held = &k->pic.held;
        smp[j].flick = s_slot[order[j]].flick != 0u ? k->flick : NULL;
    }
    if (cfg != NULL) {
        if (s_flickOn) {
            /* the events seen in play since the last run, and those whose
               picture is held inside their jump */
            IcoFlickCounts c;
            rd_live_flick_counts(&c);
            int kept = 0;
            for (int i = 0; i < s_n; i++) {
                kept += s_slot[i].flick != 0u && s_kept[i].flickIn;
            }
            rd_bench_live_flick((int)(c.events - s_flickRunEvents), kept);
            s_flickRunEvents = c.events;
        }
        (void)rd_bench_live_run(smp, n, tmpPath, NULL, &s_cover, cfg, cb, &out);
    } else {
        fprintf(stderr,
                "window: bench: live check: %d picture%s held not compared: the bench "
                "stopped before them\n",
                s_n, s_n == 1 ? "" : "s");
    }
    for (int i = 0; i < s_n; i++) {
        free(s_kept[i].frame);
        free(s_kept[i].pic.px);
        free(s_kept[i].pic.held.bytes);
        memset(&s_kept[i], 0, sizeof(s_kept[i]));
        memset(&s_slot[i], 0, sizeof(s_slot[i]));
    }
    s_n = 0;
    s_bytes = 0;
    s_seq = 0;
    s_stageTaken = 0; /* a stage's takes anew after a run */
    s_sceneTaken = 0;
    ico_live_cover_reset(&s_cover);
    s_coverStage = -1; /* the stage play goes on in is seen again */
}

/* the flicker watch's lone pictures (flick_watch.h's lone picture's rule):
   each of the first ones a line as it is read, and the counts of the 10 s
   since `since` (0: not this pump) where any picture was looked at */
static void loneSay(Uint64 now, Uint64 since)
{
    static IcoFlickLoneCounts s_last;
    char line[256];
    while (rd_live_flick_lone_poll(line, sizeof(line))) {
        fprintf(stderr, "window: flicker watch: %s\n", line);
    }
    if (since == 0u) {
        return;
    }
    IcoFlickLoneCounts c, d;
    rd_live_flick_lone_counts(&c);
    d = c;
    d.looked -= s_last.looked;
    d.lone -= s_last.lone;
    for (int k = 0; k < ICO_FLICK_SHAPE_COUNT; k++) {
        d.shape[k] -= s_last.shape[k];
    }
    if (d.looked > 0) {
        char ten[512];
        (void)ico_flick_lone_ten_text(ten, sizeof(ten), &d, (double)(now - since) / 1e9);
        fprintf(stderr, "window: %s\n", ten);
    }
    s_last = c;
}
#endif
