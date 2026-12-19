/*
 * port/platform/start_music_wire.c
 *
 * The start-up screen's music wired to the program (start_music_host.h
 * start_music_wire_install): the sound chosen ([audio] start_sound: Heal,
 * the save screen's music, or the ambience, the title stage's own
 * environment sounds; Heal in place of an ambience the disc has none of,
 * the reason logged), the track from the disc named early
 * (port/data/early_disc.h) through the one mount the start-up screen's
 * readers share (the game's own once it has mounted the same disc, else the
 * early mount the title letters share; taken and given back on the main
 * thread: vfs.h), the setting in
 * config.toml, the volumes and device the environment carries from
 * [audio] (host_config.c ico_ini_export), as audio_host.c reads them; the
 * game's output paused for a change of graphics (ico_audio_sdl_pause, as
 * the Android lifecycle pauses it).
 *
 * The ambience.  The game plays a stage's environment sounds from its
 * stageData row's seEnvFirst..seEnvLast (ico2/fumi/sound/s_init.c
 * soundSeEnvPlay).  The title's stage (region.h stage_title, 1) has none on
 * any of the seven discs (tools/title_ambience.py lists them: rows 0..0 on
 * the logo and title stages), so the ambience is read from the disc's own
 * row here and, when it has none, Heal plays with that reason in the log.
 * A disc whose title stage had rows would get Heal too: the start-up screen
 * has no player for a stage's environment rows.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/region.h" /* save_music, stage_title */
#include "audio_host.h"     /* ico_audio_sdl_pause_for */
#include "pause_hold.h"     /* ICO_AUDIO_PAUSE_CHANGE */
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

/* on the worker: the title stage's environment rows on this disc
   (stageData[stage_title] seEnvLast - seEnvFirst, from the boot ELF checked
   against the manifest), or -1 with the reason in why */
static int title_env_rows(const DiscMount *m, char *why, size_t whysize)
{
    const IcoTableSet *set = ico_table_sets[m->row];
    const IcoTableRecord *rec = NULL;
    const IcoTableField *f0, *f1;
    uint8_t *b;
    char err[256];
    int32_t first, last;
    uint32_t i;
    int n;

    for (i = 0; i < set->row_count && rec == NULL; i++) {
        if (set->rows[i].id == (uint32_t)ICO_TID_stageData) {
            rec = set->rows[i].record;
        }
    }
    f0 = rec != NULL ? ico_tables_field(rec, "seEnvFirst") : NULL;
    f1 = rec != NULL ? ico_tables_field(rec, "seEnvLast") : NULL;
    if (f0 == NULL || f1 == NULL || f0->ee_size != 4 || f1->ee_size != 4) {
        snprintf(why, whysize, "this disc's stage table has no environment rows' fields");
        return -1;
    }
    b = malloc(rec->ee_size);
    if (b == NULL) {
        snprintf(why, whysize, "out of memory");
        return -1;
    }
    n = ico_tables_ee_record_vfs(m->vfs, set, ICO_TID_stageData,
                                 (uint32_t)ico_region_at(m->row)->stage_title, b, rec->ee_size, err,
                                 sizeof(err));
    if (n != (int)rec->ee_size) {
        snprintf(why, whysize, "%s", n < 0 ? err : "the stage table's records are not its size");
        free(b);
        return -1;
    }
    memcpy(&first, b + f0->ee_offset, 4); /* the EE is little-endian, as the host */
    memcpy(&last, b + f1->ee_offset, 4);
    free(b);
    return last > first ? (int)(last - first) : 0;
}

/* on the worker: the ambience asked for; Heal in its place, with the
   reason, whenever the title stage gives nothing the screen can play */
static void ambience_or_heal(const DiscMount *m, StartMusicPick *pick)
{
    const int stage = ico_region_at(m->row)->stage_title;
    char err[160];
    int rows;

    pick->used = START_SOUND_HEAL;
    rows = title_env_rows(m, err, sizeof(err));
    if (rows < 0) {
        snprintf(pick->why, sizeof(pick->why), "the title stage could not be read: %s", err);
    } else if (rows == 0) {
        snprintf(pick->why, sizeof(pick->why),
                 "the title's stage (stageData row %d) has no environment sounds on %s", stage,
                 ico_discs[m->row].id);
    } else {
        snprintf(pick->why, sizeof(pick->why),
                 "the title's stage (stageData row %d) has %d environment sound%s on %s, which "
                 "the start-up screen cannot play",
                 stage, rows, rows == 1 ? "" : "s", ico_discs[m->row].id);
    }
}

/* on the worker: the region's save music row's record from the boot ELF
   (checked against the manifest), its file in DATA.DF's directory */
static int disc_open(void *mounted, StartMusicPick *pick, StartMusicTrack *t,
                     StartMusicReadFn *read, void **user, const char **what, char *why,
                     size_t whysize)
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
    if (pick->want == START_SOUND_AMBIENCE) {
        ambience_or_heal(m, pick);
    }
    pick->used = START_SOUND_HEAL;
    music = ico_region_at(m->row)->save_music;
    snprintf(pick->from, sizeof(pick->from), "adpcmFile row %d, the save screen's music", music);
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

/* [audio] start_sound (main thread): another word is Heal, logged once */
static int sound(void)
{
    static int s_badLogged;
    const char *v = ico_config_get_string(START_SOUND_KEY, NULL);
    const int s = start_sound_parse(v);

    if (s >= 0) {
        return s;
    }
    if (!s_badLogged) {
        s_badLogged = 1;
        fprintf(stderr, "audio: [audio] start_sound = \"%s\" is not heal or ambience: heal\n", v);
    }
    return START_SOUND_DEFAULT;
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

/* the game's output held paused for a change of graphics, as a holder of
   its own (pause_hold.h): on Android the app coming back from the
   background inside the change gives the lifecycle's hold back and the
   game's sound stays paused until the change ends, and a change that ends
   while the app is in the background leaves it paused until the return */
static void pause_game_for_change(int paused)
{
    ico_audio_sdl_pause_for(ICO_AUDIO_PAUSE_CHANGE, paused);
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
    wiring.sound = sound;
    wiring.pause_game = pause_game_for_change;
    /* [audio] enabled = false (audio=0): no device at all, so no music and
       no symbol */
    wiring.possible = !(enable != NULL && strcmp(enable, "0") == 0);
    wiring.master = env_gain("ICO_AUDIO_VOLUME");
    wiring.music = env_gain("ICO_AUDIO_MUSIC");
    wiring.device = dev != NULL ? dev : "";
    start_music_host_install(w, &wiring);
}
