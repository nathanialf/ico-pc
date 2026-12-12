/* start_letters.c: the title letters' worker (start_letters.h, "the job"):
 * the cache, else the disc, then the picture offered to the start-up
 * screen and kept in the cache.  The window build (main_host.c starts it,
 * window_start.c ends the screen). */
#include "start_letters.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/region.h" /* ico_region_info: the disc id */
#include "app_icon.h"       /* ico_app_icon_write_atomic */
#include "archive.h"        /* ico_vfs_mount_archive */
#include "host_config.h"    /* ICO_PATH_MAX, ico_path_join */
#include "host_fs.h"        /* ico_fopen, ico_mkdir */
#include "ico_thread.h"
#include "start_screen.h" /* start_screen_offer_picture */
#include "vfs.h"

/* The title logo's reordered strips: the game's own table
   (ico2/seki/include/Packet.h, ico2/seki/src/Packet.c) */
int pac_HostStripOrder(const char *model, const short *index, int stride, int num, int i);

/* a cache file larger than this is not one (the header and the largest
   picture) */
#define LETTERS_CACHE_MAX                                                                          \
    (START_LETTERS_CACHE_HEAD + (size_t)START_LETTERS_MAX_W * START_LETTERS_MAX_H * 4u)

static int ends_with(const char *s, const char *tail)
{
    const size_t n = strlen(s), k = strlen(tail);

    return n >= k && strcmp(s + n - k, tail) == 0;
}

/* the cache file's bytes, malloc'd (NULL: none or unreadable) */
static uint8_t *read_file(const char *path, size_t *n)
{
    FILE *f = ico_fopen(path, "rb");
    uint8_t *b;
    size_t got;

    *n = 0;
    if (f == NULL) {
        return NULL;
    }
    b = malloc(LETTERS_CACHE_MAX + 1u);
    if (b == NULL) {
        fclose(f);
        return NULL;
    }
    got = fread(b, 1, LETTERS_CACHE_MAX + 1u, f);
    fclose(f);
    *n = got;
    return b;
}

/* the worker's state (the main thread writes it before the thread starts
   and after it is joined; over and done under lock) */
static struct {
    IcoThread *thread;
    IcoMutex *lock;
    volatile int cancel;
    int over, done, begun;
    IcoVfs *vfs; /* the worker's own mount, made and let go on the main thread */
    double mountMs;
    char userDir[ICO_PATH_MAX];
    int region;
} s_sl;

/* the picture handed to the screen, unless the screen is over */
static void offer(uint8_t *rgba, uint32_t w, uint32_t h)
{
    StartPicture *p = malloc(sizeof(*p));

    if (p == NULL) {
        free(rgba);
        return;
    }
    p->w = w;
    p->h = h;
    p->rgba = rgba;
    ico_mutex_lock(s_sl.lock);
    if (s_sl.over) {
        free(rgba);
        free(p);
    } else {
        start_screen_offer_picture(p);
    }
    ico_mutex_unlock(s_sl.lock);
}

/* the cache's picture offered: 1, or 0 with note saying why it was not used */
static int from_cache(const char *path, const char *discId, double t0, char *note, size_t size)
{
    size_t n;
    uint8_t *b = read_file(path, &n);
    const uint8_t *px = NULL;
    uint32_t w = 0, h = 0;
    char why[120];

    if (b == NULL) {
        return 0;
    }
    if (start_letters_cache_decode(b, n, discId, 0, 0, &w, &h, &px, why, sizeof(why)) == 0) {
        uint8_t *copy = malloc((size_t)w * h * 4u);

        if (copy != NULL) {
            memcpy(copy, px, (size_t)w * h * 4u);
            free(b);
            offer(copy, w, h);
            fprintf(stderr,
                    "window: start-up screen: the title letters from the cache (%ux%u, %s; %.0f "
                    "ms, the mount %.0f ms before on the main thread)\n",
                    (unsigned)w, (unsigned)h, path, ico_thread_now_ms() - t0, s_sl.mountMs);
            return 1;
        }
        snprintf(why, sizeof(why), "no memory");
    }
    snprintf(note, size, "; the cache file was ignored (%s) and is written again", why);
    free(b);
    return 0;
}

static void work_body(void)
{
    const double t0 = ico_thread_now_ms();
    const char *discId = ico_region_info[s_sl.region]->disc_id;
    char cachePath[ICO_PATH_MAX + 64];
    char cacheNote[200] = "";
    char pack[48];
    LettersReport rep;
    uint32_t w = 0, h = 0;
    uint8_t *pic;
    int haveCache;

    haveCache = start_letters_cache_path(cachePath, sizeof(cachePath), s_sl.userDir, discId) == 0;
    if (haveCache && from_cache(cachePath, discId, t0, cacheNote, sizeof(cacheNote))) {
        return;
    }
    memset(&rep, 0, sizeof(rep));
    pic = start_letters_title_pack(s_sl.vfs, s_sl.region, pack, sizeof(pack), &rep) == 0
              ? start_letters_read_disc(s_sl.vfs, pack, pac_HostStripOrder, &s_sl.cancel, &w, &h,
                                        &rep)
              : NULL;
    if (pic == NULL) {
        fprintf(stderr,
                "window: start-up screen: the title letters not drawn (step %s: %s%s); the word "
                "ICO stays\n",
                rep.step, rep.why, cacheNote);
        return;
    }
    {
        size_t n = 0;
        uint8_t *file = haveCache ? start_letters_cache_encode(discId, w, h, pic, &n) : NULL;
        char dir[ICO_PATH_MAX + 16];
        const char *kept = "not kept (no user folder)";

        /* the icon folder (app_icon.h), made here when the icon is not
           there yet */
        if (file != NULL && ico_path_join(dir, sizeof(dir), s_sl.userDir, "icon") == 0) {
            (void)ico_mkdir(dir);
            kept = ico_app_icon_write_atomic(cachePath, file, n) == 0 ? "kept for the next start"
                                                                      : "not kept (not written)";
        }
        free(file);
        fprintf(stderr,
                "window: start-up screen: the title letters from the disc (%ux%u, %u pixels "
                "lit; models in %s, the %s; %d of 3 placed by the title's animation, settled "
                "turn up to %.1f degrees not applied; %.0f ms, the mount %.0f ms before on the "
                "main thread; %s%s)\n",
                (unsigned)w, (unsigned)h, (unsigned)rep.coverage, rep.pack, rep.where, rep.placed,
                (double)rep.maxRot, ico_thread_now_ms() - t0, s_sl.mountMs, kept, cacheNote);
    }
    offer(pic, w, h);
}

static void work(void *arg)
{
    (void)arg;
    work_body();
    ico_mutex_lock(s_sl.lock);
    s_sl.done = 1;
    ico_mutex_unlock(s_sl.lock);
}

/* the worker joined and its mount let go (the main thread) */
static void join(void)
{
    if (s_sl.thread != NULL) {
        ico_thread_join(s_sl.thread);
        s_sl.thread = NULL;
    }
    if (s_sl.vfs != NULL) {
        ico_vfs_unmount(s_sl.vfs);
        s_sl.vfs = NULL;
    }
}

/* the worker on vfs (taken over), once a run */
static void begin(IcoVfs *vfs, double mountMs, int region, const char *userDir)
{
    s_sl.begun = 1;
    if (region < 0 || region >= ICO_REGION_COUNT) {
        fprintf(stderr, "window: start-up screen: the title letters not drawn (step disc: no "
                        "disc known); the word ICO stays\n");
        ico_vfs_unmount(vfs);
        return;
    }
    s_sl.lock = ico_mutex_create();
    s_sl.vfs = vfs;
    s_sl.mountMs = mountMs;
    s_sl.region = region;
    snprintf(s_sl.userDir, sizeof(s_sl.userDir), "%s", userDir != NULL ? userDir : "");
    s_sl.thread = s_sl.lock != NULL ? ico_thread_create(work, NULL) : NULL;
    if (s_sl.thread == NULL) {
        fprintf(stderr, "window: start-up screen: the title letters not drawn (step worker: no "
                        "thread); the word ICO stays\n");
        join();
    }
}

void start_letters_begin_path(const char *path, int region, const char *userDir)
{
    const double t0 = ico_thread_now_ms();
    IcoVfs *vfs;

    if (s_sl.begun || path == NULL) {
        return;
    }
    vfs = ends_with(path, ".o2r") ? ico_vfs_mount_archive(path)
                                  : ico_vfs_mount(&ico_vfs_iso9660, path);
    if (vfs == NULL) {
        s_sl.begun = 1;
        fprintf(stderr,
                "window: start-up screen: the title letters not drawn (step disc: %s "
                "could not be mounted); the word ICO stays\n",
                path);
        return;
    }
    begin(vfs, ico_thread_now_ms() - t0, region, userDir);
}

void start_letters_begin_vfs(const IcoVfs *vfs, int region, const char *userDir)
{
    const double t0 = ico_thread_now_ms();
    IcoVfs *own;

    if (s_sl.begun) {
        return;
    }
    own = vfs != NULL ? ico_vfs_reopen(vfs) : NULL;
    if (own == NULL) {
        s_sl.begun = 1;
        fprintf(stderr,
                "window: start-up screen: the title letters not drawn (step disc: %s); "
                "the word ICO stays\n",
                vfs != NULL ? "the disc could not be mounted again" : "no disc known");
        return;
    }
    begin(own, ico_thread_now_ms() - t0, region, userDir);
}

void start_letters_screen_over(void)
{
    int done;

    if (s_sl.lock == NULL) {
        s_sl.over = 1;
        return;
    }
    ico_mutex_lock(s_sl.lock);
    s_sl.over = 1;
    done = s_sl.done;
    ico_mutex_unlock(s_sl.lock);
    if (done) {
        join(); /* finished: its mount let go now, not at the run's end */
    }
}

void start_letters_shutdown(void)
{
    s_sl.cancel = 1;
    join();
}
