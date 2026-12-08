/*
 * port/platform/remote_status.c
 *
 * A release candidate's remote: the status, the manifest and their atomic
 * writes (remote_status.h).
 */
#include "remote_status.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_fs.h" /* ico_fopen, ico_remove, ico_rename_replace */

#define REMOTE_PATH_MAX 1024

/* appends to out at *at (cut to cap, *at kept at most cap - 1) */
static void put(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
    va_list ap;
    int w;

    if (*at >= cap) {
        return;
    }
    va_start(ap, fmt);
    w = vsnprintf(out + *at, cap - *at, fmt, ap);
    va_end(ap);
    if (w > 0) {
        *at = *at + (size_t)w < cap ? *at + (size_t)w : cap - 1;
    }
}

/* a value with no line break in it (a line break or a tab becomes a space) */
static const char *one_line(const char *v, char *buf, size_t n)
{
    size_t i = 0;

    for (; v != NULL && v[i] != '\0' && i + 1 < n; i++) {
        buf[i] = v[i] == '\n' || v[i] == '\r' || v[i] == '\t' ? ' ' : v[i];
    }
    buf[i] = '\0';
    return buf;
}

size_t ico_remote_status_text(const IcoRemoteStatus *s, char *out, size_t cap)
{
    char a[512];
    size_t at = 0;

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    put(out, cap, &at, "seq=%llu\n", (unsigned long long)s->seq);
    put(out, cap, &at, "version=%s\n", one_line(s->version, a, sizeof(a)));
    put(out, cap, &at, "commit=%s\n", one_line(s->commit, a, sizeof(a)));
    put(out, cap, &at, "run=%s\n", one_line(s->run, a, sizeof(a)));
    put(out, cap, &at, "uptime=%.1f\n", s->uptime);
    put(out, cap, &at, "stage=%s\n", s->stage);
    put(out, cap, &at, "stage_no=%d\n", s->stageNo);
    put(out, cap, &at, "screen=%d\n", s->layout);
    put(out, cap, &at, "control=%d\n", s->control);
    put(out, cap, &at, "first_room=%d\n", s->firstRoom);
    put(out, cap, &at, "pause_menu=%d\n", s->pauseMenu);
    put(out, cap, &at, "scene=%d\n", s->scene);
    put(out, cap, &at, "movie=%d\n", s->movie);
    put(out, cap, &at, "main_tick=%u\n", s->mainTick);
    put(out, cap, &at, "vsync=%u\n", s->vsync);
    put(out, cap, &at, "pictures=%llu\n", (unsigned long long)s->pictures);
    put(out, cap, &at, "fps=%.1f\n", s->fps);
    if (s->gpuMs >= 0.0) {
        put(out, cap, &at, "gpu_ms=%.2f\n", s->gpuMs);
    } else {
        put(out, cap, &at, "gpu_ms=none\n");
    }
    put(out, cap, &at, "thermal=%d\n", s->thermal);
    if (s->headroom >= 0.0) {
        put(out, cap, &at, "headroom=%.2f\n", s->headroom);
    } else {
        put(out, cap, &at, "headroom=none\n");
    }
    if (s->batteryC > -100.0) {
        put(out, cap, &at, "battery_c=%.1f\n", s->batteryC);
    } else {
        put(out, cap, &at, "battery_c=none (%s)\n", one_line(s->batteryWhy, a, sizeof(a)));
    }
    for (int i = 0; i < s->nPaths && i < ICO_REMOTE_PATHS; i++) {
        put(out, cap, &at, "path.%s=%s\n", s->path[i].name,
            one_line(s->path[i].state, a, sizeof(a)));
    }
    put(out, cap, &at, "bench=%s\n", s->bench);
    put(out, cap, &at, "bench_phase=%s\n", s->benchPhase);
    put(out, cap, &at, "bench_frame=%d\n", s->benchFrame);
    put(out, cap, &at, "bench_frames=%d\n", s->benchFrames);
    put(out, cap, &at, "bench_percent=%d\n", s->benchPercent);
    put(out, cap, &at, "bench_round=%d\n", s->benchRound);
    put(out, cap, &at, "bench_rounds=%d\n", s->benchRounds);
    put(out, cap, &at, "bench_text=%s\n", one_line(s->benchText, a, sizeof(a)));
    put(out, cap, &at, "bench_kept=%d\n", s->benchKept);
    put(out, cap, &at, "bench_held=%d\n", s->benchHeld);
    put(out, cap, &at, "bench_list=%s\n", one_line(s->benchList, a, sizeof(a)));
    put(out, cap, &at, "bench_runs=%d\n", s->benchRuns);
    put(out, cap, &at, "bench_ended=%s\n", one_line(s->benchEnded, a, sizeof(a)));
    put(out, cap, &at, "pad=%s\n", s->padRemote ? "remote" : "live");
    if (s->touchDevice) {
        put(out, cap, &at, "touch=fingers:%d remote:%d shown:%d acts:%d editor:%d holds:%s\n",
            s->touchFingers, s->touchRemote, s->touchShown, s->touchActs, s->touchEditor,
            s->touchHolds[0] ? one_line(s->touchHolds, a, sizeof(a)) : "none");
    } else {
        put(out, cap, &at, "touch=none\n");
    }
    put(out, cap, &at, "cam_stick=%u,%u\n", s->camRx, s->camRy);
    put(out, cap, &at, "cam_stick_pushed=%u,%u\n", s->camPushedRx, s->camPushedRy);
    put(out, cap, &at, "cam_stick_from=%s\n",
        s->camFrom == 1   ? "live"
        : s->camFrom == 2 ? "script"
                          : "none");
    put(out, cap, &at, "cam_stick_turn=%s%s%s%s\n", (s->camTurned & 1u) ? "x" : "",
        (s->camTurned & 3u) == 3u ? "+" : "", (s->camTurned & 2u) ? "y" : "",
        (s->camTurned & 3u) == 0u ? "none" : "");
    put(out, cap, &at, "cam_stick_mirror=%d\n", s->camMirror);
    put(out, cap, &at, "cam_stick_reads=%lu\n", s->camReads);
    put(out, cap, &at, "cmd_seen=%u\n", s->cmdSeen);
    put(out, cap, &at, "cmd_queued=%d\n", s->cmdQueued);
    put(out, cap, &at, "cmd_running=%u\n", s->cmdRun);
    put(out, cap, &at, "cmd_running_verb=%s\n", s->cmdRunVerb);
    put(out, cap, &at, "cmd_last=%u\n", s->cmdLast);
    put(out, cap, &at, "cmd_last_verb=%s\n", s->cmdLastVerb);
    put(out, cap, &at, "cmd_last_state=%s\n", s->cmdLastState);
    put(out, cap, &at, "cmd_last_result=%s\n", one_line(s->cmdLastResult, a, sizeof(a)));
    put(out, cap, &at, "load=%s\n", one_line(s->load, a, sizeof(a)));
    put(out, cap, &at, "load_tick=%u\n", s->loadTick);
    put(out, cap, &at, "ready=%d\n", s->ready);
    put(out, cap, &at, "held_mode=%s\n", s->heldMode[0] ? s->heldMode : "off");
    put(out, cap, &at, "held_frames=%d\n", s->heldFrames);
    put(out, cap, &at, "held_mb=%u\n", s->heldMb);
    put(out, cap, &at, "held_worst=%s\n", one_line(s->heldWorst, a, sizeof(a)));
    put(out, cap, &at, "held_at=%s\n", one_line(s->heldAt, a, sizeof(a)));
    put(out, cap, &at, "trial=%s\n", s->trial[0] ? s->trial : "none");
    put(out, cap, &at, "end=1\n");
    return at;
}

int ico_remote_status_changed(const IcoRemoteStatus *a, const IcoRemoteStatus *b)
{
    if (strcmp(a->stage, b->stage) != 0 || a->stageNo != b->stageNo || a->layout != b->layout ||
        a->control != b->control || a->firstRoom != b->firstRoom ||
        strcmp(a->benchList, b->benchList) != 0 || a->pauseMenu != b->pauseMenu ||
        a->scene != b->scene || a->movie != b->movie || strcmp(a->bench, b->bench) != 0 ||
        a->benchFrame != b->benchFrame || a->benchFrames != b->benchFrames ||
        strcmp(a->benchPhase, b->benchPhase) != 0 || a->benchRound != b->benchRound ||
        a->benchKept != b->benchKept || a->benchHeld != b->benchHeld ||
        a->benchRuns != b->benchRuns || a->nPaths != b->nPaths || a->padRemote != b->padRemote ||
        a->touchDevice != b->touchDevice || a->touchFingers != b->touchFingers ||
        a->touchRemote != b->touchRemote || a->touchShown != b->touchShown ||
        a->touchActs != b->touchActs || a->touchEditor != b->touchEditor ||
        a->cmdSeen != b->cmdSeen || a->cmdQueued != b->cmdQueued || a->cmdRun != b->cmdRun ||
        a->cmdLast != b->cmdLast || strcmp(a->cmdLastState, b->cmdLastState) != 0 ||
        a->ready != b->ready || strcmp(a->load, b->load) != 0 || a->loadTick != b->loadTick ||
        strcmp(a->heldMode, b->heldMode) != 0 || strcmp(a->heldWorst, b->heldWorst) != 0 ||
        strcmp(a->heldAt, b->heldAt) != 0 || a->heldFrames != b->heldFrames ||
        strcmp(a->trial, b->trial) != 0) {
        return 1;
    }
    for (int i = 0; i < a->nPaths && i < ICO_REMOTE_PATHS; i++) {
        if (strcmp(a->path[i].name, b->path[i].name) != 0 ||
            strcmp(a->path[i].state, b->path[i].state) != 0) {
            return 1;
        }
    }
    return 0;
}

size_t ico_remote_status_line(const IcoRemoteStatus *s, char *out, size_t cap)
{
    size_t at = 0;

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    put(out, cap, &at,
        "seq=%llu stage=%s stage_no=%d screen=%d control=%d first_room=%d pause_menu=%d "
        "scene=%d movie=%d main_tick=%u fps=%.1f bench=%s bench_frame=%d/%d bench_runs=%d "
        "bench_held=%d cmd_seen=%u cmd_last=%u cmd_last_state=%s load_tick=%u ready=%d",
        (unsigned long long)s->seq, s->stage, s->stageNo, s->layout, s->control, s->firstRoom,
        s->pauseMenu, s->scene, s->movie, s->mainTick, s->fps, s->bench, s->benchFrame,
        s->benchFrames, s->benchRuns, s->benchHeld, s->cmdSeen, s->cmdLast,
        s->cmdLastState[0] ? s->cmdLastState : "none", s->loadTick, s->ready);
    return at;
}

int ico_remote_write_atomic(const char *dir, const char *name, const char *text, size_t len,
                            char *why, size_t n)
{
    char path[REMOTE_PATH_MAX], tmp[REMOTE_PATH_MAX], tname[128];
    FILE *f;
    size_t put_n;
    int bad, a, b;

    snprintf(tname, sizeof(tname), "%s.tmp", name);
    a = snprintf(path, sizeof(path), "%s/%s", dir, name);
    b = snprintf(tmp, sizeof(tmp), "%s/%s", dir, tname);
    if (a < 0 || b < 0 || (size_t)a >= sizeof(path) || (size_t)b >= sizeof(tmp)) {
        snprintf(why, n, "the path is too long");
        return -1;
    }
    if ((f = ico_fopen(tmp, "wb")) == NULL) {
        snprintf(why, n, "%s could not be made (errno %d)", tname, errno);
        return -1;
    }
    put_n = len > 0 ? fwrite(text, 1, len, f) : 0;
    bad = put_n != len;
    if (fclose(f) != 0) {
        bad = 1;
    }
    if (bad) {
        snprintf(why, n, "%s could not be written (errno %d)", tname, errno);
        (void)ico_remove(tmp);
        return -1;
    }
#ifdef _WIN32
    if (ico_rename_replace(tmp, path) != 0) {
#else
    /* rename(2) replaces the old name in one step; the folder is not synced
       (a power cut may keep the older status, which says less, never half) */
    if (rename(tmp, path) != 0) {
#endif
        snprintf(why, n, "%s could not be renamed to %s (errno %d)", tname, name, errno);
        (void)ico_remove(tmp);
        return -1;
    }
    return 0;
}

size_t ico_remote_manifest_text(const IcoRemoteManifest *m, char *out, size_t cap)
{
    char a[512];
    size_t at = 0;

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    put(out, cap, &at, "run=%s\n", one_line(m->run, a, sizeof(a)));
    put(out, cap, &at, "bench_run=%d\n", m->benchRun);
    put(out, cap, &at, "where=%s\n", one_line(m->where, a, sizeof(a)));
    put(out, cap, &at, "ended=%s\n", one_line(m->ended, a, sizeof(a)));
    put(out, cap, &at, "frames=%d\n", m->frames);
    put(out, cap, &at, "frames_timed=%d\n", m->framesRun);
    put(out, cap, &at, "rows=%d\n", m->rows);
    put(out, cap, &at, "variants=%d\n", m->variants);
    put(out, cap, &at, "variants_timed=%d\n", m->ran);
    put(out, cap, &at, "pictures_compared=%d\n", m->picCompared);
    put(out, cap, &at, "pictures_differing=%d\n", m->picDiffering);
    put(out, cap, &at, "seconds=%.1f\n", m->seconds);
    put(out, cap, &at, "held=%d\n", m->held);
    put(out, cap, &at, "list=%s\n", one_line(m->list, a, sizeof(a)));
    put(out, cap, &at, "files=%d\n", m->nFiles);
    for (int i = 0; i < m->nFiles && i < ICO_REMOTE_FILES; i++) {
        put(out, cap, &at, "file=%s\n", one_line(m->file[i], a, sizeof(a)));
    }
    put(out, cap, &at, "end=1\n");
    return at;
}

/* the number after `key` in text (the first), -1 none */
static int after(const char *text, const char *key)
{
    const char *p = strstr(text, key);

    if (p == NULL) {
        return -1;
    }
    p += strlen(key);
    if (*p < '0' || *p > '9') {
        return -1;
    }
    return (int)strtol(p, NULL, 10);
}

int ico_remote_bench_words(const char *text, IcoRemoteStatus *s)
{
    const int frame = after(text, "frame ");
    const char *of = strstr(text, "frame ");
    int frames = -1;

    if (frame < 0 || of == NULL) {
        return 0;
    }
    frames = after(of, " of ");
    if (frames < 0) {
        return 0;
    }
    s->benchFrame = frame;
    s->benchFrames = frames;
    s->benchPercent = -1;
    s->benchRound = s->benchRounds = 0;
    if (strncmp(text, "Checking the pictures", 21) == 0) {
        const char *r = strstr(text, "round ");
        snprintf(s->benchPhase, sizeof(s->benchPhase), "checking");
        if (r != NULL) {
            s->benchRound = after(r, "round ");
            s->benchRounds = after(r + 6, " of ");
            if (s->benchRound < 0 || s->benchRounds < 0) {
                s->benchRound = s->benchRounds = 0;
            }
        }
    } else if (strstr(text, "getting ready") != NULL) {
        snprintf(s->benchPhase, sizeof(s->benchPhase), "ready");
    } else {
        const char *comma = strstr(of, ", ");
        snprintf(s->benchPhase, sizeof(s->benchPhase), "timing");
        if (comma != NULL && comma[2] >= '0' && comma[2] <= '9') {
            s->benchPercent = (int)strtol(comma + 2, NULL, 10);
        }
    }
    return 1;
}
