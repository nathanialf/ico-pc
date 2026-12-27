/*
 * port/audio/voice_note.c
 *
 * The voices cut short and said again (voice_note.h).
 */
#include "voice_note.h"

#include <stdio.h>
#include <string.h>

#include "adpcm.h"
#include "audio_lock.h"
#include "mix_gain.h"
#include "spu2.h"
#include "spu2_sd.h"

#define SLOTS 48
#define PLAYS 16
#define RAM_BYTES 0x200000u
#define SCAN_BLOCKS 16384u /* a sample's end is looked for this far: 10 s at 44.1 kHz */

typedef struct Sound {
    int vab, prog, tone;
} Sound;

typedef enum NoteKind { NOTE_CUT, NOTE_LOOP, NOTE_AGAIN, NOTE_KINDS } NoteKind;

typedef struct Note {
    NoteKind kind;
    char what[128], by[128]; /* in words as it ended: a bank's number is given
                                to the next bank */
    const char *path;        /* the key-off's function, NULL: by another sound */
    double inS, lenS;        /* how far in of how long */
    double afterMs;          /* since its start (NOTE_AGAIN: since the time before) */
    unsigned afterVsyncs;
} Note;

typedef struct Begun {
    Sound s;
    int on;
    double at;
    unsigned vsync;
} Begun;

static IcoVoiceNoteHost s_host;
static int s_installed;
static Begun s_slot[SLOTS];
static Begun s_play[PLAYS]; /* the voice bank's last sounds */
static unsigned s_plays;
static Note s_note[VOICE_NOTE_LINES];
static unsigned s_count[NOTE_KINDS], s_kept;

void ico_voice_note_install(const IcoVoiceNoteHost *host)
{
    memset(s_slot, 0, sizeof s_slot);
    memset(s_play, 0, sizeof s_play);
    memset(s_count, 0, sizeof s_count);
    s_plays = s_kept = 0;
    s_installed = host != NULL;
    if (host != NULL) {
        s_host = *host;
    }
}

void ico_voice_note_state_loaded(void)
{
    /* the voices and the vsync count are another moment's now */
    memset(s_slot, 0, sizeof s_slot);
    memset(s_play, 0, sizeof s_play);
    s_plays = 0;
}

static void name(const Sound *s, char *buf, size_t size)
{
    char n[64];

    if (s_host.name != NULL && s_host.name(s->vab, s->prog, s->tone, n, sizeof n)) {
        snprintf(buf, size, "\"%s\" (bank %d, program %d, tone %d)", n, s->vab, s->prog, s->tone);
    } else {
        snprintf(buf, size, "bank %d, program %d, tone %d", s->vab, s->prog, s->tone);
    }
}

static void add(const Note *n, const Sound *what, const Sound *by)
{
    s_count[n->kind]++;
    if (s_kept < VOICE_NOTE_LINES) {
        Note *k = &s_note[s_kept++];

        *k = *n;
        name(what, k->what, sizeof k->what);
        if (by != NULL) {
            name(by, k->by, sizeof k->by);
        }
    }
}

/* What a slot's voice was playing as it ends: 0 nothing any more, 1 a sample
   with an end, 2 one that loops.  Its registers are read under the audio lock
   (the audio thread may be rendering); its sample's end is looked for
   without it: the bank does not change while it sounds. */
static int measure(int slot, double *inS, double *lenS)
{
    const uint16_t v = (uint16_t)SPU2_SD_VOICE(slot / 24, slot % 24);
    const uint8_t *ram = spu2_ram();
    uint32_t ssa, nax, env, at, blocks;
    double rate;

    ico_audio_lock();
    ssa = spu2_sd_get_addr((uint16_t)(SPU2_SD_VADDR_SSA | v));
    nax = spu2_sd_get_addr((uint16_t)(SPU2_SD_VADDR_NAX | v));
    env = spu2_sd_get_param((uint16_t)(SPU2_SD_VPARAM_ENVX | v));
    rate = (double)spu2_sd_get_param((uint16_t)(SPU2_SD_VPARAM_PITCH | v)) * 48000.0 / 4096.0;
    if ((spu2_voices_unstarted(slot / 24) >> (slot % 24) & 1u) != 0 ||
        (env == 0 && (spu2_voices_starting(slot / 24) >> (slot % 24) & 1u) != 0)) {
        env = 1;
        nax = ssa; /* keyed on, not rendered yet: the registers are the sound before's */
    }
    ico_audio_unlock();
    ssa &= ~15u;
    if (env == 0 || !(rate > 0.0)) {
        return 0;
    }
    for (blocks = 0, at = ssa; blocks < SCAN_BLOCKS && at < RAM_BYTES; at += 16u) {
        const uint8_t flags = ram[at + 1u];

        blocks++;
        if (flags & ADPCM_FLAG_LOOP_END) {
            if (flags & ADPCM_FLAG_LOOP_REPEAT) {
                return 2;
            }
            break;
        }
    }
    *lenS = blocks * 28.0 / rate;
    *inS = nax > ssa ? (nax - ssa) / 16u * 28.0 / rate : 0.0;
    /* the last block: it ended by itself, to the ear */
    return *inS + 28.0 / rate >= *lenS ? 0 : 1;
}

static void end(int slot, const char *path, const Sound *by)
{
    Begun *b = &s_slot[slot];
    Note n;
    int is;

    if (!b->on) {
        return;
    }
    b->on = 0;
    memset(&n, 0, sizeof n);
    if (path != NULL && ico_audio_se_category(b->s.vab) != ICO_AUDIO_CAT_VOICE) {
        return; /* an effect let go: how the game ends its loops */
    }
    is = measure(slot, &n.inS, &n.lenS);
    if (is == 2 ? path != NULL
                : is == 0 || ico_audio_se_category(b->s.vab) != ICO_AUDIO_CAT_VOICE) {
        return;
    }
    n.kind = is == 2 ? NOTE_LOOP : NOTE_CUT;
    n.path = path;
    n.afterMs = s_host.nowMs() - b->at;
    n.afterVsyncs = s_host.vsyncs() - b->vsync;
    add(&n, &b->s, by);
}

void ico_voice_note_play(int vab, int prog, int tone)
{
    const Sound s = {vab, prog, tone};
    Begun *b;

    if (!s_installed || ico_audio_se_category(vab) != ICO_AUDIO_CAT_VOICE) {
        return;
    }
    const double now = s_host.nowMs();
    const unsigned vs = s_host.vsyncs();

    for (unsigned k = 1; k <= PLAYS && k <= s_plays; k++) {
        b = &s_play[(s_plays - k) % PLAYS];
        if (memcmp(&b->s, &s, sizeof s) == 0) {
            if (now - b->at < VOICE_NOTE_AGAIN_MS) {
                Note n;

                memset(&n, 0, sizeof n);
                n.kind = NOTE_AGAIN;
                n.afterMs = now - b->at;
                n.afterVsyncs = vs - b->vsync;
                add(&n, &s, NULL);
            }
            break;
        }
    }
    b = &s_play[s_plays++ % PLAYS];
    *b = (Begun){s, 1, now, vs};
}

void ico_voice_note_start(int slot, int sounding, int vab, int prog, int tone)
{
    const Sound s = {vab, prog, tone};

    if (!s_installed || slot < 0 || slot >= SLOTS) {
        return;
    }
    if (sounding) {
        end(slot, NULL, &s);
    }
    s_slot[slot] = (Begun){s, 1, s_host.nowMs(), s_host.vsyncs()};
}

void ico_voice_note_keyoff(int slot, const char *path)
{
    if (s_installed && slot >= 0 && slot < SLOTS) {
        end(slot, path, NULL);
    }
}

static const char *path_words(const char *path)
{
    return strcmp(path, "SgSeStop") == 0      ? "stopped by the game"
           : strcmp(path, "_SgSeKeyOff") == 0 ? "let go by its own notes"
           : strcmp(path, "SgVabClose") == 0  ? "ended with its bank closed"
                                              : "ended with every sound";
}

size_t ico_voice_note_text(char *buf, size_t size)
{
    size_t at = 0;
    const unsigned all = s_count[NOTE_CUT] + s_count[NOTE_LOOP] + s_count[NOTE_AGAIN];

    buf[0] = '\0';
    if (all == 0) {
        return 0;
    }
    for (unsigned i = 0; i < s_kept && at + 1 < size; i++) {
        const Note *n = &s_note[i];
        const int hz = s_host.hz();
        const char *what = n->what, *by = n->by;
        char clock[96], line[640];

        snprintf(clock, sizeof clock, "(%u of the game's vsyncs: %.0f %% speed)", n->afterVsyncs,
                 n->afterMs > 0.0 && hz > 0 ? n->afterVsyncs * 1e5 / (hz * n->afterMs) : 0.0);
        if (n->kind == NOTE_AGAIN) {
            snprintf(line, sizeof line,
                     "audio: voice: %s called again %.2f s after the time before %s\n", what,
                     n->afterMs / 1e3, clock);
        } else if (n->kind == NOTE_LOOP) {
            snprintf(line, sizeof line,
                     "audio: voice: the loop %s lost its voice to %s %.2f s after its start %s\n",
                     what, by, n->afterMs / 1e3, clock);
        } else {
            snprintf(line, sizeof line,
                     "audio: voice: %s %s%s %.2f s into its %.2f s, %.2f s after its start %s\n",
                     what, n->path != NULL ? path_words(n->path) : "lost its voice to ",
                     n->path != NULL ? "" : by, n->inS, n->lenS, n->afterMs / 1e3, clock);
        }
        at += (size_t)snprintf(buf + at, size - at, "%s", line);
        at = at < size ? at : size - 1;
    }
    at +=
        (size_t)snprintf(buf + at, size - at,
                         "audio: voices: %u cut short, %u loops lost, %u called again within %.0f "
                         "s; %u not written\n",
                         s_count[NOTE_CUT], s_count[NOTE_LOOP], s_count[NOTE_AGAIN],
                         VOICE_NOTE_AGAIN_MS / 1e3, all - s_kept);
    at = at < size ? at : size - 1;
    memset(s_count, 0, sizeof s_count);
    s_kept = 0;
    return at;
}

void ico_voice_note_block(void)
{
    char text[2048];

    if (s_installed && ico_voice_note_text(text, sizeof text) > 0) {
        fputs(text, stderr);
    }
}
