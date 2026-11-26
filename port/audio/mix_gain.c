/*
 * port/audio/mix_gain.c
 *
 * The music, effects and voice gains on the voices' volume registers
 * (mix_gain.h).
 */
#include "mix_gain.h"

#include <stdio.h>

#include "audio_lock.h"
#include "sndn2_internal.h"
#include "spu2_sd.h"

/* Each slot's category as a save state carries it: NONE, MUSIC, EFFECTS
   or FILM only.  A voice slot is stored as EFFECTS, which is what an
   earlier version tagged those sounds, so a state saved here indexes an
   earlier version's three gains in range; the voice mark lives in
   voice_now and, for a cached slot, in CACHE_VOICE of its cache word
   (mix_gain.h ico_audio_gain_loaded). */
static signed char tag[ICO_AUDIO_GAIN_SLOTS];
static unsigned char voice_now[ICO_AUDIO_GAIN_SLOTS]; /* not in a state */
static int gain_q12[ICO_AUDIO_CAT_COUNT] = {ICO_AUDIO_GAIN_ONE, ICO_AUDIO_GAIN_ONE,
                                            ICO_AUDIO_GAIN_ONE, ICO_AUDIO_GAIN_ONE};

/* valid: CACHE_SET when l and r are the slot's raw volumes, with
   CACHE_VOICE beside it when the slot is a voice slot.  An earlier version
   reads the word only as zero or not zero, so the extra bit is set only
   together with CACHE_SET. */
#define CACHE_SET 1
#define CACHE_VOICE 2

static struct {
    int valid;
    uint16_t l, r;
} cache[ICO_AUDIO_GAIN_SLOTS];

static int tags_ready;
static int logged_sweep;
/* the game build's voice bank test (mix_gain.h ico_audio_set_voice_vab_test)
   and whether the first voice SE has been logged */
static int (*voice_vab_test)(int vabid);
static int logged_voice_se;

void *ico_audio_gain_state_block(int which, size_t *bytes)
{
    void *const p[3] = {tag, cache, &tags_ready};
    const size_t n[3] = {sizeof tag, sizeof cache, sizeof tags_ready};

    if (which < 0 || which > 2) {
        *bytes = 0;
        return NULL;
    }
    *bytes = n[which];
    return p[which];
}

static void ensure_tags(void)
{
    int i;

    if (!tags_ready) {
        for (i = 0; i < ICO_AUDIO_GAIN_SLOTS; i++) {
            tag[i] = ICO_AUDIO_CAT_NONE;
            voice_now[i] = 0;
        }
        tags_ready = 1;
    }
}

/* the cache word's voice bit follows voice_now while the slot is cached */
static void mark_cache(int slot)
{
    if ((cache[slot].valid & CACHE_SET) != 0) {
        cache[slot].valid = CACHE_SET | (voice_now[slot] ? CACHE_VOICE : 0);
    }
}

void ico_audio_tag_slot(int slot, int cat)
{
    ensure_tags();
    if (slot >= 0 && slot < ICO_AUDIO_GAIN_SLOTS && cat >= ICO_AUDIO_CAT_NONE &&
        cat < ICO_AUDIO_CAT_COUNT) {
        voice_now[slot] = cat == ICO_AUDIO_CAT_VOICE;
        tag[slot] = (signed char)(cat == ICO_AUDIO_CAT_VOICE ? ICO_AUDIO_CAT_EFFECTS : cat);
        mark_cache(slot);
    }
}

/* the category a slot plays at: a stored tag outside the categories (a
   later build's state) is effects, never an index past the gains */
static int slot_cat(int slot)
{
    int c = tag[slot];

    if (c == ICO_AUDIO_CAT_EFFECTS && voice_now[slot]) {
        return ICO_AUDIO_CAT_VOICE;
    }
    if (c < ICO_AUDIO_CAT_NONE || c >= ICO_AUDIO_CAT_COUNT) {
        return ICO_AUDIO_CAT_EFFECTS;
    }
    return c;
}

int ico_audio_slot_tag(int slot)
{
    ensure_tags();
    return slot >= 0 && slot < ICO_AUDIO_GAIN_SLOTS ? slot_cat(slot) : ICO_AUDIO_CAT_NONE;
}

void ico_audio_tag_stream(int slot, int no)
{
    ico_audio_tag_slot(slot, no >= 101 && no <= 104 ? ICO_AUDIO_CAT_VOICE : ICO_AUDIO_CAT_MUSIC);
}

void ico_audio_set_voice_vab_test(int (*is_voice_vab)(int vabid))
{
    voice_vab_test = is_voice_vab;
}

int ico_audio_se_category(int vabid)
{
    if (voice_vab_test == NULL || !voice_vab_test(vabid)) {
        return ICO_AUDIO_CAT_EFFECTS;
    }
    if (!logged_voice_se) {
        logged_voice_se = 1;
        fprintf(stderr,
                "audio: the first sound from the voice bank (vab %d): set by Voice volume\n",
                vabid);
    }
    return ICO_AUDIO_CAT_VOICE;
}

/* floor(n / 4096) for either sign (no reliance on >> of a negative) */
static int64_t floor_q12(int64_t n)
{
    return n >= 0 ? n / 4096 : -((-n + 4095) / 4096);
}

uint16_t ico_audio_gain_scale(uint16_t vol, int q12)
{
    int32_t level;

    if ((vol & 0x8000u) != 0) {
        return vol;
    }
    q12 = q12 < 0 ? 0 : q12 > ICO_AUDIO_GAIN_ONE ? ICO_AUDIO_GAIN_ONE : q12;
    level = (int32_t)((vol & 0x7FFFu) ^ 0x4000u) - 0x4000; /* bits 0-14, signed */
    level = (int32_t)floor_q12((int64_t)level * q12 + 2048);
    return (uint16_t)((uint32_t)level & 0x7FFFu);
}

static int slot_q12(int slot)
{
    int c = ico_audio_slot_tag(slot);

    return c < 0 || c >= ICO_AUDIO_CAT_COUNT ? ICO_AUDIO_GAIN_ONE : gain_q12[c];
}

uint16_t ico_audio_gain_apply(int slot, uint16_t vol)
{
    int q = slot_q12(slot);

    if (q == ICO_AUDIO_GAIN_ONE) {
        return vol;
    }
    if ((vol & 0x8000u) != 0 && !logged_sweep) {
        logged_sweep = 1;
        fprintf(stderr,
                "audio: slot %d volume 0x%04X is a sweep: written unscaled by the music, effects "
                "or voice gain\n",
                slot, vol);
    }
    return ico_audio_gain_scale(vol, q);
}

static void write_slot(int slot)
{
    spu2_sd_set_param(vsel((uint32_t)slot, SPU2_SD_VPARAM_VOLL),
                      ico_audio_gain_apply(slot, cache[slot].l));
    spu2_sd_set_param(vsel((uint32_t)slot, SPU2_SD_VPARAM_VOLR),
                      ico_audio_gain_apply(slot, cache[slot].r));
}

void ico_audio_gain_voice(int slot, uint16_t voll, uint16_t volr)
{
    if (slot < 0 || slot >= ICO_AUDIO_GAIN_SLOTS) {
        return;
    }
    cache[slot].valid = CACHE_SET;
    mark_cache(slot);
    cache[slot].l = voll;
    cache[slot].r = volr;
    write_slot(slot);
}

static int reapply(int cat)
{
    int n = 0;
    int i;

    for (i = 0; i < ICO_AUDIO_GAIN_SLOTS; i++) {
        if ((cache[i].valid & CACHE_SET) != 0 &&
            (cat == ICO_AUDIO_CAT_COUNT || ico_audio_slot_tag(i) == cat)) {
            write_slot(i);
            n++;
        }
    }
    return n;
}

int ico_audio_gain_reapply(void)
{
    int n;

    ico_audio_lock(); /* the SPU2's voice volumes (audio_lock.h) */
    n = reapply(ICO_AUDIO_CAT_COUNT);
    ico_audio_unlock();
    return n;
}

int ico_audio_gain_loaded(void)
{
    int n;
    int i;

    ico_audio_lock();
    ensure_tags();
    for (i = 0; i < ICO_AUDIO_GAIN_SLOTS; i++) {
        int c = tag[i];

        if (c == ICO_AUDIO_CAT_VOICE) {
            /* a state from a build that stored the voice tag itself */
            tag[i] = ICO_AUDIO_CAT_EFFECTS;
            voice_now[i] = 1;
        } else if (c < ICO_AUDIO_CAT_NONE || c >= ICO_AUDIO_CAT_COUNT) {
            tag[i] = ICO_AUDIO_CAT_EFFECTS; /* a later build's category */
            voice_now[i] = 0;
        } else {
            voice_now[i] = c == ICO_AUDIO_CAT_EFFECTS && (cache[i].valid & CACHE_SET) != 0 &&
                           (cache[i].valid & CACHE_VOICE) != 0;
        }
        if (cache[i].valid != 0) {
            /* any word an earlier version wrote counts as cached, as it did there */
            cache[i].valid = CACHE_SET;
            mark_cache(i);
        }
    }
    n = reapply(ICO_AUDIO_CAT_COUNT);
    ico_audio_unlock();
    return n;
}

void ico_audio_gain_forget(void)
{
    int i;

    for (i = 0; i < ICO_AUDIO_GAIN_SLOTS; i++) {
        cache[i].valid = 0;
    }
}

void ico_audio_set_gain(int cat, double gain)
{
    int q;

    if (cat < 0 || cat >= ICO_AUDIO_CAT_COUNT) {
        return;
    }
    if (!(gain > 0.0)) { /* also NaN */
        q = 0;
    } else if (gain >= 1.0) {
        q = ICO_AUDIO_GAIN_ONE;
    } else {
        q = (int)(gain * ICO_AUDIO_GAIN_ONE + 0.5);
    }
    /* the gain and the voice volumes it re-issues are the driver's and the
       SPU2's (the PCM mixer reads the film gain in the render): under the
       lock (audio_lock.h); the Settings menu calls this on the main
       thread */
    ico_audio_lock();
    if (q != gain_q12[cat]) {
        gain_q12[cat] = q;
        if (cat != ICO_AUDIO_CAT_FILM) { /* the PCM mixer reads it per half */
            reapply(cat);
        }
    }
    ico_audio_unlock();
}

int ico_audio_gain_q12(int cat)
{
    return cat >= 0 && cat < ICO_AUDIO_CAT_COUNT ? gain_q12[cat] : ICO_AUDIO_GAIN_ONE;
}

uint32_t ico_audio_gain_pcm(uint32_t vol)
{
    int q = gain_q12[ICO_AUDIO_CAT_FILM];

    if (q == ICO_AUDIO_GAIN_ONE) {
        return vol;
    }
    return (uint32_t)floor_q12((int64_t)(int32_t)vol * q + 2048);
}

void ico_audio_gain_reset(void)
{
    int i;

    tags_ready = 0;
    ensure_tags();
    for (i = 0; i < ICO_AUDIO_CAT_COUNT; i++) {
        gain_q12[i] = ICO_AUDIO_GAIN_ONE;
    }
    ico_audio_gain_forget();
    logged_sweep = 0;
    logged_voice_se = 0;
}
