/*
 * port/platform/start_music_wire.c
 *
 * The start-up screen's music wired to the program (start_music_host.h
 * start_music_wire_install): the track from the disc named early
 * (port/data/early_disc.h) through the one mount the start-up screen's
 * readers share (the game's own once it has mounted the same disc, else the
 * early mount the title letters share; taken and given back on the main
 * thread: vfs.h), the setting in
 * config.toml, the volumes and device the environment carries from
 * [audio] (host_config.c ico_ini_export), as audio_host.c reads them.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/region.h" /* save_music */
#include "archive.h"        /* ico_discs */
#include "config.h"
#include "df_pack.h"
#include "early_disc.h"
#include "start_music_host.h"
#include "tables.h"

typedef struct DiscReader {
    IcoVfsFile df;
    uint64_t off; /* the stream's bytes in DATA.DF */
    uint32_t size;
} DiscReader;

/* the mount: taken and given back on the main thread (early_disc.h) */
typedef struct DiscMount {
    IcoVfs *vfs;
    int row;
} DiscMount;

static void *disc_mount(void)
{
    DiscMount *m = calloc(1, sizeof(*m));

    if (m != NULL) {
        m->row = -1;
        m->vfs = ico_early_disc_acquire(&m->row, NULL);
    }
    return m;
}

static void disc_unmount(void *mounted)
{
    DiscMount *m = mounted;

    if (m != NULL) {
        ico_early_disc_release(m->vfs);
        free(m);
    }
}

static int disc_read(void *user, uint64_t off, void *dst, size_t n)
{
    DiscReader *r = user;

    if (off + n > r->size) {
        return -1;
    }
    return ico_vfs_read(&r->df, r->off + off, dst, n) == (int64_t)n ? 0 : -1;
}

static void disc_close(void *user)
{
    free(user);
}

/* on the worker: the region's save music row's record from the boot ELF
   (checked against the manifest), its file in DATA.DF's directory */
static int disc_open(void *mounted, StartMusicTrack *t, StartMusicReadFn *read, void **user,
                     const char **what, char *why, size_t whysize)
{
    const DiscMount *m = mounted;
    uint8_t rec[START_MUSIC_RECORD_BYTES];
    char err[256];
    DiscReader *r;
    int n, music;

    if (m == NULL || m->row < 0 || m->row >= ICO_TABLE_SET_COUNT) {
        snprintf(why, whysize, "no disc to read");
        return -1;
    }
    if (m->vfs == NULL) {
        snprintf(why, whysize, "the disc could not be mounted");
        return -1;
    }
    *what = ico_discs[m->row].id;
    music = ico_region_at(m->row)->save_music;
    n = ico_tables_ee_record_vfs(m->vfs, ico_table_sets[m->row], ICO_TID_adpcmFile, (uint32_t)music,
                                 rec, sizeof(rec), err, sizeof(err));
    if (n != START_MUSIC_RECORD_BYTES) {
        snprintf(why, whysize, "%s", n < 0 ? err : "the stream table's records are not 64 bytes");
        return -1;
    }
    if (start_music_track_parse(rec, music, t, why, whysize) != 0) {
        return -1;
    }
    r = calloc(1, sizeof(*r));
    if (r == NULL) {
        snprintf(why, whysize, "out of memory");
        return -1;
    }
    if (ico_df_loose_open(m->vfs, t->name, &r->df, &r->off, &r->size) != 0) {
        snprintf(why, whysize, "DATA.DF has no %s (%s)", t->name, t->path);
        free(r);
        return -1;
    }
    if (r->size < t->pass) {
        snprintf(why, whysize, "%s is %u bytes, shorter than its pass of %u", t->path,
                 (unsigned)r->size, (unsigned)t->pass);
        free(r);
        return -1;
    }
    *read = disc_read;
    *user = r;
    return 0;
}

static const StartMusicSource k_disc_source = {disc_mount, disc_unmount, disc_open, disc_close};

static int disc_known(void)
{
    return ico_early_disc_row() >= 0;
}

static int setting(void)
{
    return ico_config_get_bool(START_MUSIC_KEY, START_MUSIC_DEFAULT);
}

static void set_setting(int on)
{
    if (ico_config_set_bool(START_MUSIC_KEY, on) != 0 || ico_config_save() != 0) {
        fprintf(stderr, "audio: start-up music: cannot write config.toml\n");
    }
}

/* an [audio] gain the environment carries (0..1), 1 when absent */
static double env_gain(const char *name)
{
    const char *v = getenv(name);
    double g;

    if (v == NULL || v[0] == '\0') {
        return 1.0;
    }
    g = strtod(v, NULL);
    return g < 0.0 ? 0.0 : g > 1.0 ? 1.0 : g;
}

void start_music_wire_install(struct SDL_Window *w)
{
    StartMusicWiring wiring;
    const char *enable = getenv("ICO_AUDIO");
    const char *dev = getenv("ICO_AUDIO_DEVICE");

    memset(&wiring, 0, sizeof(wiring));
    wiring.source = &k_disc_source;
    wiring.disc_known = disc_known;
    wiring.setting = setting;
    wiring.set_setting = set_setting;
    /* [audio] enabled = false (audio=0): no device at all, so no music and
       no symbol */
    wiring.possible = !(enable != NULL && strcmp(enable, "0") == 0);
    wiring.master = env_gain("ICO_AUDIO_VOLUME");
    wiring.music = env_gain("ICO_AUDIO_MUSIC");
    wiring.device = dev != NULL ? dev : "";
    start_music_host_install(w, &wiring);
}
