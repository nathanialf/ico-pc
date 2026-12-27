/*
 * port/platform/test/window_pictures_test.c
 *
 * F12 and Settings' picture for a bug report (window_pictures.c frame_dump),
 * the real file with the real zip, PNG and worker code and a made-up frame:
 * the press returns while the zip is still being made, on another thread;
 * the zip holds the same entries in the same order with the frame's bytes,
 * the PNG is the one rd_write_png makes; one dump a press; what comes later
 * (the blended present's frame, the presented picture) goes into the zip
 * after it; the notice after both; the frame too large to copy; a zip that
 * cannot be written keeps the frame.
 */
#include "window_pictures.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dump_zip.h"
#include "gpu_access_linux.h"
#include "host_config.h"
#include "host_fs.h"
#include "miniz.h"
#include "photo_mode.h"
#include "rd.h"
#include "rd_png.h"
#include "rd_read_site.h"
#include "shot_work.h"
#include "shot_write.h"
#include "upscale_pictures.h"
#include "window_present.h"
#include "window_shot_note.h"

#define W 64u
#define H 48u

static int s_fails;
static char s_root[ICO_PATH_MAX - 200], s_log[ICO_PATH_MAX];
static SDL_ThreadID s_main;
static SDL_Semaphore *s_gate, *s_there;
static int s_gated, s_zipOnMain, s_notices, s_tooLarge, s_prevTooLarge;
static unsigned s_vsync = 100;
static unsigned char s_frame[300000], s_prev[200000], s_px[W * H * 4];
static char s_armed[ICO_PATH_MAX], s_blended[ICO_PATH_MAX + 16];
static int s_pictureDue;

static void ok(bool cond, const char *what)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", what);
        s_fails++;
    }
}

/* the renderer, the host and the menus as frame_dump and photo_pump see them */
WindowPres g_windowPres;

static bool put(const char *path, const void *data, size_t n)
{
    FILE *f = ico_fopen(path, "wb");
    const bool good = f != NULL && fwrite(data, 1, n, f) == n;

    return f != NULL && fclose(f) == 0 && good;
}

static bool copy(const void *data, size_t n, void **buf, size_t *len)
{
    if (s_tooLarge || (*buf = malloc(n)) == NULL) {
        return false;
    }
    memcpy(*buf, data, n);
    *len = n;
    return true;
}

void rd_dump_on_demand_log(void) {}

uint64_t rd_thread_drain(void)
{
    return 0;
}

bool rd_dump_frame(const char *p)
{
    return put(p, s_frame, sizeof s_frame);
}

bool rd_dump_prev_frame(const char *p)
{
    return put(p, s_prev, sizeof s_prev);
}

bool rd_dump_frame_mem(void **b, size_t *n)
{
    return copy(s_frame, sizeof s_frame, b, n);
}

bool rd_dump_prev_frame_mem(void **b, size_t *n)
{
    return !s_prevTooLarge && copy(s_prev, sizeof s_prev, b, n);
}

bool rd_read_display_at(RdReadSite site, void *dst, uint32_t *w, uint32_t *h)
{
    (void)site;
    *w = W;
    *h = H;
    if (dst != NULL) {
        memcpy(dst, s_px, sizeof s_px);
    }
    return true;
}

uint32_t rd_frame_number(void)
{
    return 7;
}

bool rd_last_present_info(RdPresentInfo *out)
{
    memset(out, 0, sizeof *out);
    return false;
}

bool rd_capture_presented_max(const char *png, uint32_t maxW)
{
    (void)maxW;
    snprintf(s_armed, sizeof s_armed, "%s", png);
    return true;
}

bool rd_capture_presented(const char *png)
{
    return rd_capture_presented_max(png, 0);
}

int rd_capture_result(char *path, uint32_t size)
{
    if (!s_pictureDue || s_armed[0] == '\0') {
        return 0;
    }
    snprintf(path, size, "%s", s_armed);
    s_armed[0] = '\0';
    return put(path, "presented", 9) ? 1 : -1;
}

bool rd_dump_blended_arm(const char *path)
{
    snprintf(s_blended, sizeof s_blended, "%s", path != NULL ? path : "");
    return path != NULL;
}

int rd_dump_blended_result(uint32_t *frame, float *alpha)
{
    *frame = 7;
    *alpha = 0.5f;
    if (!s_pictureDue) {
        return -2;
    }
    return put(s_blended, "between", 7) ? 1 : -1;
}

int ico_path_join(char *out, size_t size, const char *dir, const char *name)
{
    const int n = snprintf(out, size, "%s/%s", dir, name);

    return n > 0 && (size_t)n < size ? 0 : -1;
}

int ico_make_dir(const char *path)
{
    SDL_PathInfo info;

    return SDL_CreateDirectory(path) || SDL_GetPathInfo(path, &info) ? 0 : -1;
}

int ico_host_pref_dir(char *out, size_t size)
{
    snprintf(out, size, "%s", s_root);
    return 0;
}

void ico_host_log_flush(void) {}

const char *ico_diag_log_path(void)
{
    return s_log;
}

unsigned int ico_host_vsync_count(void)
{
    return s_vsync;
}

unsigned int ico_host_main_ticks(void)
{
    return 50;
}

void ico_state_anchor_write(const char *why)
{
    (void)why;
}

void ico_input_record_flush(void) {}

int ico_state_wants_thumbnail(void)
{
    return 0;
}

void ico_state_thumbnail(const unsigned char *rgba, int w, int h)
{
    (void)rgba, (void)w, (void)h;
}

void ui_fps_gap(void) {}

void ui_settings_dumps_saved(void)
{
    s_notices++;
}

void ui_settings_set_dumps_folder(const char *path, int hidden)
{
    (void)path, (void)hidden;
}

void ui_photo_capture_done(int good, const char *name)
{
    (void)good, (void)name;
}

int ico_photo_active(void)
{
    return 0;
}

int ico_photo_take_capture(void)
{
    return 0;
}

const char *ico_photo_png_dir(void)
{
    return "p";
}

void ico_photo_file_name(char *buf, unsigned size, int year, int mon, int day, int hour, int min,
                         int sec, int n)
{
    snprintf(buf, size, "%d%d%d%d%d%d%d", year, mon, day, hour, min, sec, n);
}
#if ICO_GPU_ACCESS_BUILD
const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    return NULL;
}

int ico_gpu_access_files_hidden(const IcoGpuAccessFacts *f, const char *path)
{
    (void)f, (void)path;
    return 0;
}
#endif
void ico_upscale_pictures_arm(const char *png, int forReport)
{
    (void)png, (void)forReport;
}

void ico_upscale_pictures_pump(void) {}

int ico_upscale_pictures_outcome(void)
{
    return ICO_UPSCALE_OUTCOME_NONE;
}

char *window_shot_note_take(size_t *len)
{
    char *t = malloc(6);

    *len = 5;
    if (t != NULL) {
        memcpy(t, "scene", 6);
    }
    return t;
}

/* asked for by the zip as it is made: on which thread, and held there until
   the test opens the gate */
static size_t ledger(char *out, size_t cap)
{
    if (SDL_GetCurrentThreadID() == s_main) {
        s_zipOnMain++;
    } else if (s_gated) {
        SDL_SignalSemaphore(s_there);
        SDL_WaitSemaphore(s_gate);
    }
    return (size_t)snprintf(out, cap, "ledger");
}

typedef struct Want {
    const char *end; /* the entry's name ends so */
    const void *data;
    size_t len;
} Want;

static void zip_is(const char *zip, const Want *want, unsigned n, const char *what)
{
    mz_zip_archive z;

    memset(&z, 0, sizeof z);
    if (!mz_zip_reader_init_file(&z, zip, 0)) {
        fprintf(stderr, "FAIL: %s: no zip %s\n", what, zip);
        s_fails++;
        return;
    }
    if (mz_zip_reader_get_num_files(&z) != n) {
        fprintf(stderr, "FAIL: %s: %u entries, not %u\n", what, mz_zip_reader_get_num_files(&z), n);
        s_fails++;
    }
    for (unsigned i = 0; i < n && i < mz_zip_reader_get_num_files(&z); i++) {
        char name[256];
        size_t len = 0;
        void *p = mz_zip_reader_extract_to_heap(&z, i, &len, 0);
        size_t nl;

        mz_zip_reader_get_filename(&z, i, name, sizeof name);
        nl = strlen(name);
        if (p == NULL || len != want[i].len || memcmp(p, want[i].data, len) != 0 ||
            nl < strlen(want[i].end) || strcmp(name + nl - strlen(want[i].end), want[i].end) != 0) {
            fprintf(stderr, "FAIL: %s: entry %u is %s of %zu bytes, not *%s as it was made\n", what,
                    i, name, len, want[i].end);
            s_fails++;
        }
        mz_free(p);
    }
    mz_zip_reader_end(&z);
}

static void *slurp(const char *path, size_t *len)
{
    FILE *f = ico_fopen(path, "rb");
    unsigned char *p = malloc(1u << 20);

    *len = f != NULL && p != NULL ? fread(p, 1, 1u << 20, f) : 0;
    if (f != NULL) {
        fclose(f);
    }
    return p;
}

/* the files of the last press, from the presented picture's name's stamp
   and the vsync count */
static void path_of(const char *end, char *out, size_t cap)
{
    const char *cut = strstr(g_windowPres.presentPng, "-present.png");

    snprintf(out, cap, "%.*s-v%u%s", (int)(cut - g_windowPres.presentPng), g_windowPres.presentPng,
             s_vsync, end);
}

int main(int argc, char **argv)
{
    char zip[ICO_PATH_MAX], zip2[ICO_PATH_MAX], png[ICO_PATH_MAX], loose[ICO_PATH_MAX];
    const Want want[] = {{".rddump", s_frame, sizeof s_frame},
                         {"-prev.rddump", s_prev, sizeof s_prev},
                         {"run.log", "the log", 7},
                         {"scene-ledger.txt", "ledger", 6},
                         {"scene.txt", "scene", 5},
                         {"-blended.rddump", "between", 7},
                         {"-present.png", "presented", 9}};
    uint32_t r = 1;

    snprintf(s_root, sizeof s_root, "%s", argc > 1 ? argv[1] : "window_pictures_out");
    (void)ico_make_dir(s_root);
    (void)ico_path_join(s_log, sizeof s_log, s_root, "run.log");
    ok(put(s_log, "the log", 7), "the test's own log");
    for (size_t i = 0; i < sizeof s_frame; i++) {
        r = r * 1664525u + 1013904223u;
        s_frame[i] = (unsigned char)(i % 3 == 0 ? r >> 24 : 0);
        s_prev[i % sizeof s_prev] = (unsigned char)(r >> 16);
        s_px[i % sizeof s_px] = (unsigned char)(r >> 20);
    }
    s_main = SDL_GetCurrentThreadID();
    s_gate = SDL_CreateSemaphore(0);
    s_there = SDL_CreateSemaphore(0);
    ico_dump_zip_set_ledger(ledger);

    /* the press, the zip held where its texts are asked for */
    s_gated = 1;
    frame_dump(0);
    ok(s_zipOnMain == 0, "the press returns before the zip is made (another thread makes it)");
    path_of(".zip", zip, sizeof zip);
    path_of(".png", png, sizeof png);
    path_of(".rddump", loose, sizeof loose);
    if (s_zipOnMain == 0) {
        SDL_WaitSemaphore(s_there);
        ok(shot_work_busy() != 0, "the zip is being made while the game goes on");
        s_pictureDue = 1;
        photo_pump(); /* the next present's pictures came first */
        ok(s_notices == 0, "no notice before the files are there");
        SDL_SignalSemaphore(s_gate);
    } else {
        s_pictureDue = 1;
        photo_pump();
    }
    s_gated = 0;
    shot_work_wait();
    photo_pump();
    photo_pump();
    ok(s_notices == 1, "the notice once, after them");
    zip_is(zip, want, 6, "F12's zip");
    {
        size_t a = 0, b = 0;
        void *got = slurp(png, &a);
        uint8_t *exp = NULL;

        ok(rd_write_png_mem(s_px, W, H, W * 4, 0, &exp, &b) && a == b && memcmp(got, exp, a) == 0,
           "the PNG is the DISPLAY frame's");
        free(got);
        free(exp);
        got = slurp(loose, &a);
        ok(a == 0, "no loose .rddump beside a zip");
        free(got);
    }

    /* a second press at once: its own dump, the first's untouched */
    s_pictureDue = 0;
    s_vsync++;
    frame_dump(0);
    path_of(".zip", zip2, sizeof zip2);
    shot_work_wait();
    zip_is(zip2, want, 5, "the second press's zip");
    zip_is(zip, want, 6, "the first's after it");
    s_pictureDue = 1;
    photo_pump();
    shot_work_wait();
    s_pictureDue = 0;

    /* Settings' picture: the presented one goes in too, last */
    s_vsync++;
    frame_dump(1);
    path_of(".zip", zip, sizeof zip);
    s_pictureDue = 1;
    photo_pump();
    s_pictureDue = 0;
    shot_work_wait();
    zip_is(zip, want, 7, "the bug report's zip");

    /* a frame past the copy's bound goes through a file, the zip the same */
    s_vsync++;
    s_tooLarge = 1;
    frame_dump(0);
    s_tooLarge = 0;
    path_of(".zip", zip, sizeof zip);
    shot_work_wait();
    zip_is(zip, want, 5, "a frame too large to copy");

    /* the tick before alone cannot be copied: through its file, still in */
    s_vsync++;
    s_prevTooLarge = 1;
    frame_dump(0);
    s_prevTooLarge = 0;
    path_of(".zip", zip, sizeof zip);
    shot_work_wait();
    zip_is(zip, want, 5, "a tick before that cannot be copied");

    {
        /* a zip that cannot be written: the frame is kept loose, whole */
        ShotWrite *w = calloc(1, sizeof *w);
        size_t a = 0;
        void *got;

        if (w != NULL && (w->frame = malloc(sizeof s_frame)) != NULL) {
            memcpy(w->frame, s_frame, sizeof s_frame);
            w->frameLen = sizeof s_frame;
            snprintf(w->zip, sizeof w->zip, "%s/none/x.zip", s_root);
            (void)ico_path_join(w->dump, sizeof w->dump, s_root, "kept.rddump");
            snprintf(loose, sizeof loose, "%s", w->dump);
            shot_write_run(w);
            got = slurp(loose, &a);
            ok(a == sizeof s_frame && memcmp(got, s_frame, a) == 0, "the frame kept when it fails");
            free(got);
            ok(!shot_write_ok(), "and no notice then");
        }
    }
    shot_work_stop();
    SDL_DestroySemaphore(s_gate);
    SDL_DestroySemaphore(s_there);
    fprintf(stderr, "window_pictures_test: %s\n", s_fails == 0 ? "passed" : "FAILED");
    return s_fails == 0 ? 0 : 1;
}
