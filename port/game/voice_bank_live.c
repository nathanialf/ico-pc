/*
 * port/game/voice_bank_live.c
 *
 * Voice volume's sound effects: which of the sequencer's vabs is the
 * characters' voice bank, the test installed into the gains
 * (port/audio/mix_gain.h ico_audio_set_voice_vab_test).  Built with the
 * game's include path and record layout, into the program (and into
 * voice_bank_test with the game stubbed).  It reads the game's tables and
 * calls nothing that changes them; no game function changes.
 *
 * The bank.  seFile names every effect bank by its .hd file; the voice
 * bank is the one whose file is com_v.hd (sound/ICO_SE/com_v.hd, a common
 * bank of COMMON.DF: the music gallery's Voice group, port/ui/gallery.c).
 * It is found by that name in the running disc's own table, every row that
 * names it, so no row number is written here.  The European, Japanese,
 * Korean, Asian and North American discs and the August 2001 preview carry
 * the same seFile bytes (port/data/gen/<slug>/table_desc.c, the sefile row:
 * hash 0x6BB3FFCE on each); the June 2001 demo's differ (0x6E0DF6BE), and
 * its rows are read by name like the others.  A disc with no such file
 * logs it and leaves every effect to Effects volume.
 *
 * The vab.  The pack loader puts a bank in the sound data area under the
 * key (seFile row, bank 11) and opens its vab there (ReadSoundHdFile,
 * soundHDDataSet: SqEntry.vab); _soundSeDefPlay plays an effect with
 * SgSePlay(e->vab, prog, tone), which keeps the vab's id in the sequence
 * (sce/libsndn2/sound.c, +0x18) that _SgSeqSeVolume hands to
 * ico_audio_se_category.  A vab is the voice bank's when a voice row's
 * entry is resident with that id.  The look-up runs on the game's thread,
 * where the loader and the sequencer run.
 */
#include <stdio.h>
#include <string.h>

#include "typedef.h"
#include "s_init.h"
#include "adpcm_init.h"
#include "../core/region.h" /* ico_region_cur */
#include "../audio/mix_gain.h"
#include "../audio/stream_watch.h"
#include "voice_bank.h"

#define SE_BANK 11       /* SqEntry.bank of an effect bank */
#define STREAM_BANK 0x11 /* and of a disc stream (adpcm_init.c adpcmDataSet) */
#define MAX_ROWS 8       /* rows naming the voice bank's file kept */
#define VOICE_FILE "com_v.hd"

static const IcoRegionInfo *s_region; /* the disc the rows were read for */
static int s_rows[MAX_ROWS];
static int s_nrows = -1;

/* whether a seFile header path names the voice bank's file (its last
   part, case-insensitive) */
int ico_voice_bank_file(const char *path, size_t n)
{
    size_t start = 0, len, i;

    for (i = 0; i < n && path[i] != '\0'; i++) {
        if (path[i] == '/' || path[i] == '\\') {
            start = i + 1;
        }
    }
    len = i - start;
    if (len != sizeof(VOICE_FILE) - 1) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        char c = path[start + i];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c != VOICE_FILE[i]) {
            return 0;
        }
    }
    return 1;
}

int ico_voice_bank_rows(int *rows, int max)
{
    const IcoRegionInfo *r = ico_region_cur();
    int b;

    if (s_nrows < 0 || r != s_region) {
        s_region = r;
        s_nrows = 0;
        for (b = 1; r != NULL && b < r->n_sefile && s_nrows < MAX_ROWS; b++) {
            if (ico_voice_bank_file(seFile[b].hdPath, sizeof(seFile[b].hdPath))) {
                s_rows[s_nrows++] = b;
            }
        }
        if (s_nrows == 0) {
            fprintf(stderr,
                    "audio: no sound bank named %s on this disc: Voice volume sets Yorda's "
                    "hint voice only\n",
                    VOICE_FILE);
        } else {
            fprintf(stderr,
                    "audio: the characters' voice bank is %.48s (seFile row %d, %d row(s)): "
                    "set by Voice volume\n",
                    seFile[s_rows[0]].hdPath, s_rows[0], s_nrows);
        }
    }
    for (b = 0; b < s_nrows && b < max; b++) {
        rows[b] = s_rows[b];
    }
    return s_nrows;
}

int ico_voice_bank_is_vab(int vabid)
{
    int rows[MAX_ROWS];
    int n = ico_voice_bank_rows(rows, MAX_ROWS);
    int i;

    for (i = 0; i < n; i++) {
        int key = (rows[i] & 0xFFFF) | SE_BANK << 16;
        SqEntry *e = soundDataAreaSearch(&key);

        if (e != NULL && e->mode == 0 && e->vab >= 0 && (e->vab & 0x7F) == vabid) {
            return 1;
        }
    }
    return 0;
}

int ico_voice_plays_once(int no)
{
    const IcoRegionInfo *r = ico_region_cur();
    int key = (no & 0xFFFF) | STREAM_BANK << 16;
    const SqEntry *e = soundDataAreaSearch(&key);

    if (e == NULL || e->stream == NULL || e->stream->used == 0 || e->stream->loopNum == 0) {
        return 0;
    }
    return r == NULL || no < r->stream_voice_first || no > r->stream_voice_last;
}

int ico_voice_streams_open(IcoAudioStreamOpen *out, int max)
{
    const IcoRegionInfo *r = ico_region_cur();
    int n = 0;

    for (int no = 1; r != NULL && no < r->n_adpcm && n < max; no++) {
        int key = (no & 0xFFFF) | STREAM_BANK << 16;
        const SqEntry *e = soundDataAreaSearch(&key);

        if (e == NULL || e->mode != 2 || e->stream == NULL || e->stream->used == 0) {
            continue;
        }
        memset(&out[n], 0, sizeof out[n]);
        out[n].no = no;
        /* the record names two voices, as many as any stream of the discs has */
        out[n].n = e->stream->n < 2 ? e->stream->n : 2;
        for (int k = 0; k < out[n].n; k++) {
            out[n].voices[k] = e->stream->ch[k];
        }
        n++;
    }
    return n;
}

void ico_voice_bank_install(void)
{
    ico_audio_set_voice_vab_test(ico_voice_bank_is_vab);
    ico_audio_stream_open_source(ico_voice_streams_open);
}
