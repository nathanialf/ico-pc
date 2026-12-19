/*
 * port/platform/start_music_wire.c
 *
 * The start-up screen's music wired to the program (start_music_host.h
 * start_music_wire_install): the track (Heal, the save screen's music)
 * and the finish sound (the menus' "decide" effect, the save screen's low
 * gong) from the disc named early (port/data/early_disc.h) through the one
 * mount the start-up screen's readers share (the game's own once it has
 * mounted the same disc, else the early mount the title letters share;
 * taken and given back on the main thread: vfs.h), the setting and the
 * volume's step in config.toml, the volumes and device the environment
 * carries from [audio] (host_config.c ico_ini_export), as audio_host.c
 * reads them; the game's output paused for a change of graphics
 * (ico_audio_sdl_pause_for, as the Android lifecycle pauses it).
 *
 * The finish sound's place on a disc, from the disc's own tables in its
 * boot ELF: the region's seDef row (port/core/region.h menu_decide_se,
 * which must be named "decide") gives the effect's kind; the seList row of
 * that kind in a common bank (the banks every stage has loaded, 1 to 6;
 * the last of them that lists it, as the game's soundSeKindBuild leaves
 * it) gives the bank, the program and the tone; the seFile row gives the
 * bank's two files, members of a pack in DATA.DF (COMMON.DF on the seven
 * discs: sound/ICO_SE/com_sys.hd and .bd).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/region.h" /* save_music, menu_decide_se */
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

/* --- the finish sound's bank ------------------------------------------------------ */

/* the common banks: loaded on every stage (port/ui/gallery.c
   FIRST_COMMON_BANK, LAST_COMMON_BANK) */
#define GONG_FIRST_COMMON_BANK 1
#define GONG_LAST_COMMON_BANK 6

/* a record's integer field by its name (the EE is little-endian): 0 with
   *v, or -1 when the record type has no such field of 1, 2 or 4 bytes */
static int rec_int(const IcoTableRecord *rec, const uint8_t *b, const char *name, uint32_t *v)
{
    const IcoTableField *f = ico_tables_field(rec, name);
    uint32_t i;

    if (f == NULL || (f->ee_size != 1 && f->ee_size != 2 && f->ee_size != 4)) {
        return -1;
    }
    *v = 0;
    for (i = 0; i < f->ee_size; i++) {
        *v |= (uint32_t)b[f->ee_offset + i] << (8 * i);
    }
    return 0;
}

/* a record's text field (its bytes up to a 0) into out */
static int rec_text(const IcoTableRecord *rec, const uint8_t *b, const char *name, char *out,
                    size_t size)
{
    const IcoTableField *f = ico_tables_field(rec, name);
    size_t n;

    if (f == NULL || size == 0) {
        return -1;
    }
    n = (size_t)f->ee_size * (f->count > 0 ? f->count : 1);
    if (n >= size) {
        n = size - 1;
    }
    memcpy(out, b + f->ee_offset, n);
    out[n] = '\0';
    return 0;
}

/* the records a table has on this disc (0: no such table) */
static uint32_t table_count(const IcoTableSet *set, IcoTableId id)
{
    uint32_t i;

    for (i = 0; i < set->row_count; i++) {
        if (set->rows[i].id == (uint32_t)id && set->rows[i].record != NULL) {
            return set->rows[i].count;
        }
    }
    return 0;
}

/* a pack member's bytes (made with malloc) through the index: 0, or -1 */
static int member_bytes(IcoDfIndex *idx, const char *name, uint8_t **out, size_t *size)
{
    IcoDfMember mem;

    *out = NULL;
    *size = 0;
    if (ico_df_index_find(idx, name, &mem) != 0 || mem.size == 0) {
        return -1;
    }
    *out = malloc(mem.size);
    if (*out == NULL || ico_df_index_read_member(idx, &mem, *out) != 0) {
        free(*out);
        *out = NULL;
        return -1;
    }
    *size = mem.size;
    return 0;
}

/* on the worker: the bank and the place of the menus' "decide" effect on
   this disc, by the disc's own tables (this file's header) */
static int disc_gong(void *mounted, StartGongBank *bank, char *why, size_t whysize)
{
    const DiscMount *m = mounted;
    const IcoTableSet *set;
    const IcoTableRecord *rec = NULL;
    const uint8_t *b;
    IcoVfsFile f;
    IcoDfIndex *idx;
    uint8_t *elf = NULL;
    char err[256], name[40], hdPath[52], bdPath[52];
    uint32_t size, kind = 0, rows, j, num = 0, prog = 0, tone = 0, at = 0, found = 0;
    int se, rc = -1;

    if (m == NULL || m->row < 0 || m->row >= ICO_TABLE_SET_COUNT || m->vfs == NULL) {
        snprintf(why, whysize, "no disc to read");
        return -1;
    }
    set = ico_table_sets[m->row];
    se = ico_region_at(m->row)->menu_decide_se;
    snprintf(bank->from, sizeof(bank->from), "seDef row %d of %s", se, ico_discs[m->row].id);
    if (ico_vfs_open(m->vfs, set->boot_elf, &f) != 0) {
        snprintf(why, whysize, "the disc has no %s", set->boot_elf);
        return -1;
    }
    size = ico_vfs_size(&f);
    elf = malloc(size ? size : 1);
    if (elf == NULL || ico_vfs_read(&f, 0, elf, size) != (int64_t)size) {
        snprintf(why, whysize, "cannot read %s from the disc", set->boot_elf);
        free(elf);
        return -1;
    }
    hdPath[0] = bdPath[0] = name[0] = '\0';
    /* the effect: its name checked, its kind taken */
    b = ico_tables_peek(set, elf, size, ICO_TID_seDef, (uint32_t)se, &rec, err, sizeof(err));
    if (b == NULL) {
        snprintf(why, whysize, "%s", err);
    } else if (rec_text(rec, b, "name", name, sizeof(name)) != 0 ||
               rec_int(rec, b, "kind", &kind) != 0) {
        snprintf(why, whysize, "this disc's effect table has no name or kind");
    } else if (strcmp(name, "decide") != 0) {
        snprintf(why, whysize, "the row is \"%s\", not the menus' \"decide\"", name);
    } else {
        /* the kind's row in a common bank: the last bank that lists it,
           its first row there */
        rows = table_count(set, ICO_TID_seList);
        b = rows > 0 ? ico_tables_peek(set, elf, size, ICO_TID_seList, 0, &rec, err, sizeof(err))
                     : NULL;
        for (j = 0; b != NULL && j < rows; j++) {
            const uint8_t *r = b + (size_t)j * rec->ee_size;
            uint32_t n = 0, idxv = 0, p = 0, t = 0;

            if (rec_int(rec, r, "num", &n) != 0 || rec_int(rec, r, "idx", &idxv) != 0 ||
                rec_int(rec, r, "prog", &p) != 0 || rec_int(rec, r, "tone", &t) != 0) {
                break;
            }
            if (idxv == kind && n >= GONG_FIRST_COMMON_BANK && n <= GONG_LAST_COMMON_BANK &&
                (!found || n > num)) {
                found = 1;
                num = n;
                prog = p;
                tone = t;
                at = j;
            }
        }
        if (!found) {
            snprintf(why, whysize, "no common bank lists the effect's kind %u", (unsigned)kind);
        } else if ((b = ico_tables_peek(set, elf, size, ICO_TID_seFile, num, &rec, err,
                                        sizeof(err))) == NULL) {
            snprintf(why, whysize, "%s", err);
        } else if (rec_text(rec, b, "hdPath", hdPath, sizeof(hdPath)) != 0 ||
                   rec_text(rec, b, "bdPath", bdPath, sizeof(bdPath)) != 0) {
            snprintf(why, whysize, "this disc's bank table has no file names");
        } else {
            rc = 0;
        }
    }
    free(elf);
    if (rc != 0) {
        return -1;
    }
    snprintf(bank->from, sizeof(bank->from),
             "seDef row %d \"decide\" of %s: bank %u %s, program %u tone %u (seList row %u)", se,
             ico_discs[m->row].id, (unsigned)num, hdPath, (unsigned)prog, (unsigned)tone,
             (unsigned)at);
    /* the bank's two files: members of a pack, through an index of this
       reader's own (df_pack.h) */
    idx = ico_df_index_open(m->vfs);
    if (idx == NULL) {
        snprintf(why, whysize, "DATA.DF's packs could not be read");
        return -1;
    }
    if (member_bytes(idx, hdPath, &bank->hd, &bank->hdSize) != 0) {
        snprintf(why, whysize, "no pack holds %s", hdPath);
        rc = -1;
    } else if (member_bytes(idx, bdPath, &bank->bd, &bank->bdSize) != 0) {
        snprintf(why, whysize, "no pack holds %s", bdPath);
        free(bank->hd);
        bank->hd = NULL;
        bank->hdSize = 0;
        rc = -1;
    }
    ico_df_index_close(idx);
    bank->prog = (int)prog;
    bank->tone = (int)tone;
    return rc;
}

static const StartMusicSource k_disc_source = {disc_mount, disc_unmount, disc_open, disc_close,
                                               disc_gong};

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

/* [audio] start_music_volume (main thread): the step, a value outside
   1..START_MUSIC_VOLUME_STEPS held to the nearest, logged once */
static int volume(void)
{
    static int s_badLogged;
    const long long v = ico_config_get_int(START_MUSIC_VOLUME_KEY, START_MUSIC_VOLUME_DEFAULT);
    const int step = start_music_volume_clamp(v);

    if ((long long)step != v && !s_badLogged) {
        s_badLogged = 1;
        fprintf(stderr, "audio: [audio] start_music_volume = %lld is outside 1 to %d: %d\n", v,
                START_MUSIC_VOLUME_STEPS, step);
    }
    return step;
}

static void set_volume(int step)
{
    if (ico_config_set_int(START_MUSIC_VOLUME_KEY, start_music_volume_clamp(step)) != 0 ||
        ico_config_save() != 0) {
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
    wiring.volume = volume;
    wiring.set_volume = set_volume;
    wiring.pause_game = pause_game_for_change;
    /* [audio] enabled = false (audio=0): no device at all, so no music and
       no symbol */
    wiring.possible = !(enable != NULL && strcmp(enable, "0") == 0);
    wiring.master = env_gain("ICO_AUDIO_VOLUME");
    wiring.music = env_gain("ICO_AUDIO_MUSIC");
    wiring.device = dev != NULL ? dev : "";
    start_music_host_install(w, &wiring);
}
