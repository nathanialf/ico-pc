/*
 * port/game/test/voice_bank_test.c
 *
 * ctest voice_bank (CPU): Voice volume's sound effects (voice_bank.h),
 * voice_bank_live.c compiled in with the game stubbed (a synthetic seFile
 * and sound data area) over the real gains (port/audio/mix_gain.c) and the
 * region tables (port/core):
 *   - the voice bank's file is told by its last part, com_v.hd, in any
 *     folder and case, and by nothing else (com_v.bd, xcom_v.hd, a longer
 *     name, a 48-byte path with no end);
 *   - the rows of seFile that name it: one row, two rows (a shared file),
 *     none (logged); read again for another disc only;
 *   - a vab is the voice bank's only while a voice row's effect bank entry
 *     is resident with that id (not another id, not a closed vab, not a
 *     sequence entry, not another row, not a BGM key);
 *   - installed, the sequencer's SE category (ico_audio_se_category, what
 *     _SgSeqSeVolume tags) is voice for the bank's vab and effects for any
 *     other; not installed, effects; Voice volume then scales the tagged
 *     slot and re-issues it, and only it;
 *   - a sound's label for the log (ico_sound_name): by the bank its row
 *     names being resident at the vab, its program and tone; none for
 *     another vab, tone or a bank that is not resident;
 *   - the hint voice's streams per disc: on every disc of the region
 *     tables, every adpcmFile row a stream can be opened from is voice
 *     exactly when it is one of that disc's hint voices
 *     (stream_voice_first..last), else music;
 *   - which disc streams play to their end once (ico_voice_plays_once), on
 *     every disc: open, no loop, no hint voice;
 *   - the disc streams open now (ico_voice_streams_open), on every disc, and
 *     that the install hands them to the stream watches.
 */
#include <stdio.h>
#include <string.h>

#include "typedef.h"
/* the table is the game's writable one, as port/data/gen/table_defs.c
   defines it under the header's const declaration */
#define seFile seFile_header_decl
#define seList seList_header_decl
#include "s_init.h"
#include "adpcm_init.h"
#undef seFile
#undef seList
#include "../../core/region.h"
#include "../../audio/mix_gain.h"
#include "../../audio/spu2.h"
#include "../../audio/spu2_sd.h"
#include "../../audio/stream_watch.h"
#include "voice_bank.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            failures++;                                                                            \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

/* --- the game, stubbed ------------------------------------------------------- */

SeBank seFile[104];
SeKind seList[4096];
SeDef seDef[2048];

static SqEntry area[16];

/* the stream watches' (port/audio/stream_watch.c, not linked here) */
static IcoAudioStreamsOpen s_source;

void ico_audio_stream_open_source(IcoAudioStreamsOpen fn)
{
    s_source = fn;
}

SqEntry *soundDataAreaSearch(int *pk)
{
    for (int i = 0; i < 16; i++) {
        if (*(int *)&area[i] == *pk) {
            return &area[i];
        }
    }
    return NULL;
}

static void setFiles(const char *voice, int row, int row2)
{
    memset(seFile, 0, sizeof(seFile));
    for (int b = 1; b < 104; b++) {
        snprintf(seFile[b].hdPath, sizeof(seFile[b].hdPath), "sound/ICO_SE/bank%02d.hd", b);
    }
    if (voice != NULL) {
        snprintf(seFile[row].hdPath, sizeof(seFile[row].hdPath), "%s", voice);
        if (row2 > 0) {
            snprintf(seFile[row2].hdPath, sizeof(seFile[row2].hdPath), "%s", voice);
        }
    }
}

static void setEntry(int i, int num, int bank, int mode, int vab)
{
    memset(&area[i], 0, sizeof(area[i]));
    area[i].num = (unsigned short)num;
    area[i].bank = (unsigned short)bank;
    area[i].mode = (unsigned short)mode;
    area[i].vab = vab;
}

/* --- checks ---------------------------------------------------------------------- */

static void testFile(void)
{
    char full[48];

    CHECK(ico_voice_bank_file("sound/ICO_SE/com_v.hd", 48), "the disc's path");
    CHECK(ico_voice_bank_file("SOUND/ICO_SE/COM_V.HD", 48), "any case");
    CHECK(ico_voice_bank_file("com_v.hd", 48), "no folder");
    CHECK(ico_voice_bank_file("a\\b\\com_v.hd", 48), "a backslash folder");
    CHECK(!ico_voice_bank_file("sound/ICO_SE/com_v.bd", 48), "the body is not the header");
    CHECK(!ico_voice_bank_file("sound/ICO_SE/xcom_v.hd", 48), "a longer name");
    CHECK(!ico_voice_bank_file("sound/ICO_SE/com_v.hd2", 48), "a longer extension");
    CHECK(!ico_voice_bank_file("sound/ICO_SE/com_a.hd", 48), "another common bank");
    CHECK(!ico_voice_bank_file("", 48), "empty");
    /* no end inside the field: read to its size only */
    memset(full, 'a', sizeof(full));
    memcpy(full + sizeof(full) - 9, "/com_v.hd", 9);
    CHECK(ico_voice_bank_file(full, sizeof(full)), "a full 48-byte field");
    CHECK(!ico_voice_bank_file(full, sizeof(full) - 1), "cut one short");
}

static void testRows(void)
{
    int rows[8];

    /* the European disc's table: one row */
    CHECK(ico_region_select("pal") == 0, "select pal");
    setFiles("sound/ICO_SE/com_v.hd", 5, 0);
    CHECK(ico_voice_bank_rows(rows, 8) == 1 && rows[0] == 5, "pal: row 5");
    /* read once a disc: a change to the table alone is not seen */
    setFiles("sound/ICO_SE/com_v.hd", 9, 40);
    CHECK(ico_voice_bank_rows(rows, 8) == 1 && rows[0] == 5, "pal: kept");
    /* another disc: read again, every row naming the file */
    CHECK(ico_region_select("jun26") == 0, "select jun26");
    CHECK(ico_voice_bank_rows(rows, 8) == 2 && rows[0] == 9 && rows[1] == 40, "jun26: 9 and 40");
    CHECK(ico_voice_bank_rows(rows, 1) == 2 && rows[0] == 9, "max 1: the first, the count");
    /* a disc with no such file */
    CHECK(ico_region_select("ntsc") == 0, "select ntsc");
    setFiles(NULL, 0, 0);
    CHECK(ico_voice_bank_rows(rows, 8) == 0, "ntsc: none");
    setEntry(0, 5, 11, 0, 3);
    CHECK(!ico_voice_bank_is_vab(3), "no voice row: no vab is the voice bank's");
}

static void testVab(void)
{
    CHECK(ico_region_select("pal") == 0, "select pal");
    setFiles("sound/ICO_SE/com_v.hd", 5, 0);
    memset(area, 0, sizeof(area));
    setEntry(0, 1, 11, 0, 1); /* another common bank */
    setEntry(3, 5, 11, 0, 3); /* the voice bank, vab 3 */
    CHECK(ico_voice_bank_is_vab(3), "the voice bank's vab");
    CHECK(!ico_voice_bank_is_vab(1), "another bank's vab");
    CHECK(!ico_voice_bank_is_vab(4), "an id nothing has");
    setEntry(3, 5, 11, 0, -1);
    CHECK(!ico_voice_bank_is_vab(0x7F), "a closed vab (-1) is no id");
    setEntry(3, 5, 11, 1, 3);
    CHECK(!ico_voice_bank_is_vab(3), "a sequence entry is not the bank");
    setEntry(3, 5, 10, 0, 3);
    CHECK(!ico_voice_bank_is_vab(3), "a BGM key is not the bank");
    setEntry(3, 6, 11, 0, 3);
    CHECK(!ico_voice_bank_is_vab(3), "another row's entry");
    setEntry(3, 5, 11, 0, 0x8003);
    CHECK(ico_voice_bank_is_vab(3), "the vab's id is its low 7 bits, as SgSePlay takes it");
    setEntry(3, 5, 11, 0, 3);
}

/* the register as written: the SPU2 applies writes as timed events */
static uint16_t voll(int slot)
{
    spu2_apply_pending();
    return spu2_sd_get_param((uint16_t)(SPU2_SD_VPARAM_VOLL | SPU2_SD_VOICE(slot / 24, slot % 24)));
}

static void testCategory(void)
{
    ico_audio_gain_reset();
    spu2_reset();
    /* not installed: every SE is effects */
    ico_audio_set_voice_vab_test(NULL);
    CHECK(ico_audio_se_category(3) == ICO_AUDIO_CAT_EFFECTS, "uninstalled: effects");
    ico_voice_bank_install();
    CHECK(ico_audio_se_category(3) == ICO_AUDIO_CAT_VOICE, "the voice bank's vab: voice");
    CHECK(ico_audio_se_category(1) == ICO_AUDIO_CAT_EFFECTS, "another vab: effects");
    /* what _SgSeqSeVolume does with it, then the gains */
    ico_audio_tag_slot(7, ico_audio_se_category(3));
    ico_audio_tag_slot(8, ico_audio_se_category(1));
    ico_audio_tag_stream(9, 47);
    ico_audio_gain_voice(7, 0x3FFF, 0x3FFF);
    ico_audio_gain_voice(8, 0x3FFF, 0x3FFF);
    ico_audio_gain_voice(9, 0x3FFF, 0x3FFF);
    CHECK(voll(7) == 0x3FFF && voll(8) == 0x3FFF && voll(9) == 0x3FFF, "raw at 100 %%");
    ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 0.5);
    CHECK(voll(7) == 0x2000, "voice slot at 50 %%, at once (0x%04X)", voll(7));
    CHECK(voll(8) == 0x3FFF && voll(9) == 0x3FFF, "effects and music unchanged");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 0.0);
    CHECK(voll(7) == 0x2000 && voll(8) == 0, "the effects gain leaves the voice slot");
    ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 1.0);
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 1.0);
    CHECK(voll(7) == 0x3FFF && voll(8) == 0x3FFF, "back to raw");
    ico_audio_set_voice_vab_test(NULL);
    CHECK(ico_audio_se_category(3) == ICO_AUDIO_CAT_EFFECTS, "uninstalled again: effects");
    ico_audio_gain_reset();
}

static void testHintPerDisc(void)
{
    for (int i = 0; i < ico_region_count(); i++) {
        const IcoRegionInfo *r = ico_region_at(i);
        int voice = 0, music = 0;

        CHECK(r != NULL, "region row %d", i);
        if (r == NULL) {
            continue;
        }
        ico_audio_gain_reset();
        for (int no = 1; no < r->n_adpcm; no++) {
            int hint = no >= r->stream_voice_first && no <= r->stream_voice_last;
            int want = hint ? ICO_AUDIO_CAT_VOICE : ICO_AUDIO_CAT_MUSIC;

            ico_audio_tag_stream(0, no);
            CHECK(ico_audio_slot_tag(0) == want, "%s: stream %d is %s", r->slug, no,
                  hint ? "voice" : "music");
            voice += hint;
            music += !hint;
        }
        /* the European, Japanese, Korean and Asian discs have the four hint
           voices; the North American disc and the 2001 previews none */
        CHECK(voice == (r->stream_voice_last >= r->stream_voice_first
                            ? r->stream_voice_last - r->stream_voice_first + 1
                            : 0),
              "%s: %d hint voice streams", r->slug, voice);
        CHECK(music > 0, "%s: music streams", r->slug);
        printf("voice_bank_test: %s: %d music streams, %d hint voice streams\n", r->slug, music,
               voice);
    }
    ico_audio_gain_reset();
}

static void testName(void)
{
    char n[40] = "";

    CHECK(ico_region_select("pal") == 0, "select pal");
    memset(area, 0, sizeof(area));
    setEntry(0, 5, 11, 0, 3);
    setEntry(1, 6, 11, 0, 4);
    seList[10] = (SeKind){6, 1, 2, 77}; /* the same program and tone in another bank */
    seList[11] = (SeKind){5, 1, 2, 78};
    seList[12] = (SeKind){7, 1, 3, 79}; /* its bank not resident */
    seDef[20].kind = 77;
    seDef[21].kind = 78;
    seDef[22].kind = 79;
    snprintf(seDef[20].name, sizeof(seDef[20].name), "other");
    memset(seDef[21].name, 'y', sizeof(seDef[21].name)); /* no end inside the field */
    CHECK(ico_sound_name(3, 1, 2, n, sizeof(n)) == 1 && strlen(n) == 32 && n[0] == 'y', "%s", n);
    CHECK(ico_sound_name(4, 1, 2, n, sizeof(n)) == 1 && strcmp(n, "other") == 0, "%s", n);
    CHECK(ico_sound_name(5, 1, 2, n, sizeof(n)) == 0, "a vab no entry has");
    CHECK(ico_sound_name(3, 1, 3, n, sizeof(n)) == 0, "a bank that is not resident");
    memset(area, 0, sizeof(area));
}

/* a disc stream played to its end once: Game speed waits for it */
static void testPlaysOnce(void)
{
    for (int i = 0; i < ico_region_count(); i++) {
        const IcoRegionInfo *r = ico_region_at(i);
        AdpcmStream st;

        CHECK(r != NULL && ico_region_select(r->slug) == 0, "region row %d", i);
        memset(area, 0, sizeof(area));
        memset(&st, 0, sizeof(st));
        setEntry(2, 36, 0x11, 2, -1);
        CHECK(!ico_voice_plays_once(36), "%s: an entry without a stream", r->slug);
        area[2].stream = &st;
        st.loopNum = 1;
        CHECK(!ico_voice_plays_once(36), "%s: a closed stream", r->slug);
        st.used = 1;
        CHECK(ico_voice_plays_once(36), "%s: a one-time stream", r->slug);
        CHECK(!ico_voice_plays_once(37), "%s: one that is not open", r->slug);
        st.loopNum = 0;
        CHECK(!ico_voice_plays_once(36), "%s: a loop", r->slug);
        st.loopNum = 1;
        /* an effect bank of the same number is no stream */
        area[2].bank = 11;
        CHECK(!ico_voice_plays_once(36), "%s: another bank", r->slug);
        for (int no = r->stream_voice_first; no <= r->stream_voice_last; no++) {
            setEntry(2, no, 0x11, 2, -1);
            area[2].stream = &st;
            CHECK(!ico_voice_plays_once(no), "%s: hint voice %d", r->slug, no);
        }
    }
    memset(area, 0, sizeof(area));
    CHECK(ico_region_select("pal") == 0, "select pal");
}

static void testStreamsOpen(void)
{
    IcoAudioStreamOpen got[2];

    ico_voice_bank_install();
    CHECK(s_source == ico_voice_streams_open, "installed for the watches");
    ico_audio_set_voice_vab_test(NULL);
    for (int i = 0; i < ico_region_count(); i++) {
        const IcoRegionInfo *r = ico_region_at(i);
        AdpcmStream st[2];

        CHECK(r != NULL && ico_region_select(r->slug) == 0, "region row %d", i);
        memset(area, 0, sizeof(area));
        memset(st, 0, sizeof(st));
        CHECK(ico_voice_streams_open(got, 2) == 0, "%s: none", r->slug);
        setEntry(1, 36, 11, 0, 3); /* an effect bank of the same number */
        setEntry(4, 36, 0x11, 2, -1);
        CHECK(ico_voice_streams_open(got, 2) == 0, "%s: an entry without a stream", r->slug);
        area[4].stream = &st[0];
        st[0].n = 2;
        st[0].ch[0] = 2;
        st[0].ch[1] = 3;
        CHECK(ico_voice_streams_open(got, 2) == 0, "%s: a closed stream", r->slug);
        st[0].used = 1;
        CHECK(ico_voice_streams_open(got, 2) == 1 && got[0].no == 36 && got[0].n == 2 &&
                  got[0].voices[0] == 2 && got[0].voices[1] == 3,
              "%s: one", r->slug);
        /* the disc's last row, a mono one */
        setEntry(0, r->n_adpcm - 1, 0x11, 2, -1);
        area[0].stream = &st[1];
        st[1].used = 1;
        st[1].n = 1;
        CHECK(ico_voice_streams_open(got, 2) == 2 && got[1].no == r->n_adpcm - 1 && got[1].n == 1 &&
                  got[1].voices[0] == 0,
              "%s: two", r->slug);
        CHECK(ico_voice_streams_open(got, 1) == 1, "%s: no more than asked for", r->slug);
    }
    memset(area, 0, sizeof(area));
    CHECK(ico_region_select("pal") == 0, "select pal");
}

int main(void)
{
    testName();
    testPlaysOnce();
    testStreamsOpen();
    testFile();
    testRows();
    testVab();
    testCategory();
    testHintPerDisc();
    if (failures) {
        printf("voice_bank_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("voice_bank_test: ok\n");
    return 0;
}
