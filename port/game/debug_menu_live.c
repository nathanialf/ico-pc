/*
 * port/game/debug_menu_live.c
 *
 * The Debug menu's lists checked against the disc (debug.c calls these),
 * and Way Test's group labels (way_tool.c, at the file's end).
 *
 * ADPCM TEST lists every stream of the disc's adpcmFile table; the stream
 * manager finds a stream by its file name in DATA.DF's directory
 * (fumi/ios/cdvd.c iosCdvdBackGroundMgrAdd: "DFDATAS/" and the name after
 * the last '/', looked up in the cache unifile_read_func fills from the
 * directory) and asserts when it is not there (getFileLsn, cdvd.c:749 of the
 * European source), which ends the run.  Every disc's table names streams
 * its DATA.DF does not hold: entries 2 to 5 (e3/e3_1.int to e3_4.int, the
 * 2001 show's) on six discs, 72 entries on the June 2001 demo
 * (docs/port/UNUSED_CONTENT_AUDIT.md, "Sound streams the table names that
 * are not on the disc").  ico_debug_adpcm_on_disc answers for an entry the
 * same way: its file name in DATA.DF's directory (port/data df_pack.h, the
 * music gallery's test, gallery_play.c onDisc).
 *
 * Stage Select lists every stageData row; a row's stage loads its pack
 * (access.c GetDataFileName: DFDATAS/<dataFile>.DF) or, for a movie row
 * (mpegNo), plays movieFile's film.  The game itself steps over the rows
 * whose dataFile names NOCD_ (debug.c debug_SelectStageMain); the others
 * whose pack the disc lacks (the 2001 show's STGONLYSAMPLE_ rows on every
 * disc but the June 2001 demo, whose DATA.DF holds them) load nothing and
 * die building their objects (main.c's start_stage note).
 * ico_debug_stage_on_disc: the pack, or the movie's file, in DATA.DF's
 * directory.
 *
 * Without the disc's directory (no volume, DATA.DF unreadable) both answer
 * 1: the game's own path runs as before.  The answers are kept for the last
 * entry asked (the lists ask each tick for the row under the cursor).
 * Logs: a refusal, once per press ("debug: ADPCM TEST: entry 2
 * (sound/ICO_ADPCM/e3/e3_1.int) is not on this disc ...").
 */
#include <stdio.h>
#include <string.h>

#include "df_pack.h" /* port/data: ico_df_has */
#include "vfs.h"     /* ico_vfs_disc */

#include "adpcm_init.h" /* adpcmFile */
#include "typedef.h"    /* stageData */

/* StageManager.c's film table: a 0x20-byte path per mpegNo */
extern char movieFile[];

int ico_debug_adpcm_on_disc(int no);
int ico_debug_adpcm_play_ok(int no);
int ico_debug_stage_on_disc(int stage);
int ico_debug_stage_switch_ok(int stage);

/* the name after the last '/' */
static const char *baseName(const char *path)
{
    const char *p = strrchr(path, '/');
    return p != NULL ? p + 1 : path;
}

/* 1 when DATA.DF's directory has name, or when it cannot be read */
static int dfHas(const char *name)
{
    IcoVfs *vfs = ico_vfs_disc();
    return vfs == NULL || ico_df_has(vfs, name) != 0;
}

static int s_adpcmNo = -1, s_adpcmHas;
static const void *s_adpcmVfs;

int ico_debug_adpcm_on_disc(int no)
{
    if (no <= 0) {
        return 1;
    }
    if (no != s_adpcmNo || s_adpcmVfs != (const void *)ico_vfs_disc()) {
        s_adpcmNo = no;
        s_adpcmVfs = ico_vfs_disc();
        s_adpcmHas = dfHas(baseName(adpcmFile[no].path));
    }
    return s_adpcmHas;
}

int ico_debug_adpcm_play_ok(int no)
{
    if (ico_debug_adpcm_on_disc(no)) {
        return 1;
    }
    fprintf(stderr,
            "debug: ADPCM TEST: entry %d (%s) is not on this disc (DATA.DF has no %s): not "
            "played; the stream reader would stop the game on it\n",
            no, adpcmFile[no].path, baseName(adpcmFile[no].path));
    return 0;
}

/* the file a stage row loads: its film's for a movie row, else its pack */
static void stageFile(int stage, char *out, size_t size)
{
    if (stageData[stage].mpegNo != 0) {
        snprintf(out, size, "%s", baseName(&movieFile[stageData[stage].mpegNo * 0x20]));
    } else {
        snprintf(out, size, "%.31s.DF", stageData[stage].dataFile);
    }
}

static int s_stageNo = -1, s_stageHas;
static const void *s_stageVfs;

int ico_debug_stage_on_disc(int stage)
{
    char name[48];

    if (stage <= 0) {
        return 1;
    }
    if (stage != s_stageNo || s_stageVfs != (const void *)ico_vfs_disc()) {
        s_stageNo = stage;
        s_stageVfs = ico_vfs_disc();
        stageFile(stage, name, sizeof(name));
        s_stageHas = dfHas(name);
    }
    return s_stageHas;
}

int ico_debug_stage_switch_ok(int stage)
{
    char name[48];

    if (ico_debug_stage_on_disc(stage)) {
        return 1;
    }
    stageFile(stage, name, sizeof(name));
    fprintf(stderr,
            "debug: Stage Select: stage %d (%s) is not on this disc (DATA.DF has no %s): not "
            "entered\n",
            stage, stageData[stage].name, name);
    return 0;
}

/* Way Test's group selector (way_tool.c relabel_way_groups, group_select):
   the PS2 rewrote each line's label, a string literal, in place; on the host
   the literal is read-only and the selector crashed at its first open.  Line
   n's label is written here instead, the same text (the game's own form
   "% 2d (% 2d) ", passed from way_tool.c so the text stays in the game's
   read-only data where an earlier version's save state may point, and "b"
   for a bridge), NULL past the table's 64 lines. */
char *ico_debug_way_label(const char *form, int n, int count, int bridge)
    __attribute__((format(printf, 1, 0)));
int ico_debug_way_lines(int count);

char *ico_debug_way_label(const char *form, int n, int count, int bridge)
{
    static char text[64][16];
    int len;

    if (n < 0 || n >= 64) {
        return NULL;
    }
    len = snprintf(text[n], sizeof(text[n]) - 1, form, n, count);
    if (len < 0) {
        len = 0;
    } else if (len > (int)sizeof(text[n]) - 2) {
        len = (int)sizeof(text[n]) - 2;
    }
    text[n][len] = bridge == 1 ? 'b' : '\0';
    text[n][len + 1] = '\0';
    return text[n];
}

/* the selector's line count: at most the table's 64 (the European disc has
   room for 94 groups); a stage with more is logged once a count */
int ico_debug_way_lines(int count)
{
    static int logged = -1;

    if (count <= 64) {
        return count;
    }
    if (logged != count) {
        fprintf(stderr, "way tool: %d way groups, the group selector lists the first 64\n", count);
        logged = count;
    }
    return 64;
}
