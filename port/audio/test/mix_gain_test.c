/*
 * port/audio/test/mix_gain_test.c
 *
 * The music, effects, voice and film gains (mix_gain.h): every fixed-mode
 * volume word unchanged at 100 % (so the sndn2 and spu2_render_crc goldens
 * hold), the scaling of the signed 15-bit level, sweep words passed
 * through, the stream numbers' categories (the hint voice is voice), the
 * SE category with and without a voice bank test, the cache written to the
 * SPU2's registers and re-issued on a gain change (a voice gain change
 * re-issues the voice slots only), and the save state blocks: a voice slot
 * stored as effects with its mark in the cache word (what an earlier
 * version reads stays in its three gains), the mark put back by
 * ico_audio_gain_loaded, a stored tag outside the categories played and
 * re-issued as effects.  Exit status 0 when every check passes.
 */
#include <stdio.h>
#include <string.h>

#include "../mix_gain.h"
#include "../spu2.h"
#include "../spu2_sd.h"

static int failures;

static void check_eq(long got, long want, const char *what)
{
    if (got != want) {
        failures++;
        printf("FAIL: %s: got %ld (0x%lX), want %ld (0x%lX)\n", what, got, (unsigned long)got, want,
               (unsigned long)want);
    }
}

/* a voice bank test: vab 5 is the voice bank */
static int vab5(int vabid)
{
    return vabid == 5;
}

/* the register as written: the SPU2 applies writes as timed events */
static uint16_t voll(int slot)
{
    spu2_apply_pending();
    return spu2_sd_get_param((uint16_t)(SPU2_SD_VPARAM_VOLL | SPU2_SD_VOICE(slot / 24, slot % 24)));
}

static uint16_t volr(int slot)
{
    spu2_apply_pending();
    return spu2_sd_get_param((uint16_t)(SPU2_SD_VPARAM_VOLR | SPU2_SD_VOICE(slot / 24, slot % 24)));
}

int main(void)
{
    unsigned v;
    int bad = 0;
    int slot;

    ico_audio_gain_reset();
    spu2_reset();

    /* the identity: every fixed word, and every word through an untagged,
       music and effects slot at the default gains */
    for (v = 0; v < 0x8000u; v++) {
        if (ico_audio_gain_scale((uint16_t)v, ICO_AUDIO_GAIN_ONE) != v) {
            bad++;
        }
    }
    check_eq(bad, 0, "scale at 4096 is the identity over 0..0x7FFF");
    ico_audio_tag_slot(3, ICO_AUDIO_CAT_MUSIC);
    ico_audio_tag_slot(4, ICO_AUDIO_CAT_EFFECTS);
    ico_audio_tag_slot(5, ICO_AUDIO_CAT_VOICE);
    bad = 0;
    for (v = 0; v < 0x10000u; v++) {
        if (ico_audio_gain_apply(2, (uint16_t)v) != v ||
            ico_audio_gain_apply(3, (uint16_t)v) != v ||
            ico_audio_gain_apply(4, (uint16_t)v) != v ||
            ico_audio_gain_apply(5, (uint16_t)v) != v) {
            bad++;
        }
    }
    check_eq(bad, 0, "apply at the default gains is the identity over 0..0xFFFF");
    check_eq((long)ico_audio_gain_pcm(0x7FFFu), 0x7FFF, "film at 100 %");
    check_eq((long)ico_audio_gain_pcm(0xFFFFFFFFu), (long)0xFFFFFFFFu, "film word at 100 %");

    /* scaling: the low 15 bits as a signed level, rounded */
    check_eq(ico_audio_gain_scale(0x3FFF, 2048), 0x2000, "0x3FFF at 50 %");
    check_eq(ico_audio_gain_scale(0x1000, 2048), 0x0800, "0x1000 at 50 %");
    check_eq(ico_audio_gain_scale(0x0001, 2048), 0x0001, "1 at 50 % rounds up");
    check_eq(ico_audio_gain_scale(0x3FFF, 0), 0, "at 0 %");
    check_eq(ico_audio_gain_scale(0x7000, 2048), 0x7800, "-0x1000 at 50 % is -0x800");
    check_eq(ico_audio_gain_scale(0x4000, 2048), 0x6000, "-0x4000 at 50 % is -0x2000");
    check_eq(ico_audio_gain_scale(0x7FFF, 2048), 0x0000, "-1 at 50 % rounds to 0");
    check_eq(ico_audio_gain_scale(0x2000, 410), 0x0334, "0x2000 at 10 % (410/4096)");
    check_eq(ico_audio_gain_scale(0x3FFF, 9999), 0x3FFF, "q above 4096 clamps");
    /* sweep words (bit 15) pass through at any gain */
    check_eq(ico_audio_gain_scale(0x8000, 2048), 0x8000, "sweep 0x8000 at 50 %");
    check_eq(ico_audio_gain_scale(0xC07F, 0), 0xC07F, "sweep 0xC07F at 0 %");

    /* the stream numbers: 101..104 are the hint voice */
    ico_audio_tag_stream(10, 1);
    ico_audio_tag_stream(11, 100);
    ico_audio_tag_stream(12, 101);
    ico_audio_tag_stream(13, 104);
    ico_audio_tag_stream(14, 105);
    check_eq(ico_audio_slot_tag(10), ICO_AUDIO_CAT_MUSIC, "stream 1 music");
    check_eq(ico_audio_slot_tag(11), ICO_AUDIO_CAT_MUSIC, "stream 100 music");
    check_eq(ico_audio_slot_tag(12), ICO_AUDIO_CAT_VOICE, "stream 101 voice");
    check_eq(ico_audio_slot_tag(13), ICO_AUDIO_CAT_VOICE, "stream 104 voice");
    check_eq(ico_audio_slot_tag(14), ICO_AUDIO_CAT_MUSIC, "stream 105 music");
    check_eq(ico_audio_slot_tag(47), ICO_AUDIO_CAT_NONE, "untagged");
    /* the sequencer's SE category: effects without a voice bank test;
       with one, voice for its vab only */
    check_eq(ico_audio_se_category(5), ICO_AUDIO_CAT_EFFECTS, "no test: effects");
    ico_audio_set_voice_vab_test(vab5);
    check_eq(ico_audio_se_category(5), ICO_AUDIO_CAT_VOICE, "the voice bank's vab: voice");
    check_eq(ico_audio_se_category(6), ICO_AUDIO_CAT_EFFECTS, "another vab: effects");
    ico_audio_set_voice_vab_test(NULL);
    check_eq(ico_audio_se_category(5), ICO_AUDIO_CAT_EFFECTS, "test removed: effects");
    ico_audio_tag_slot(48, ICO_AUDIO_CAT_MUSIC);
    check_eq(ico_audio_slot_tag(48), ICO_AUDIO_CAT_NONE, "slot 48 out of range");

    /* the cache: written raw at 100 %, re-issued scaled on a change */
    ico_audio_gain_voice(3, 0x3FFF, 0x1000);  /* music */
    ico_audio_gain_voice(4, 0x2000, 0x2000);  /* effects */
    ico_audio_gain_voice(30, 0x3000, 0x0800); /* untagged, core 1 */
    check_eq(voll(3), 0x3FFF, "music VOLL raw at 100 %");
    check_eq(volr(3), 0x1000, "music VOLR raw at 100 %");
    check_eq(ico_audio_gain_reapply(), 3, "reapply re-issues the three cached slots");
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 0.5);
    check_eq(ico_audio_gain_q12(ICO_AUDIO_CAT_MUSIC), 2048, "music 0.5 is 2048");
    check_eq(voll(3), 0x2000, "music VOLL at 50 %, at once");
    check_eq(volr(3), 0x0800, "music VOLR at 50 %, at once");
    check_eq(voll(4), 0x2000, "effects unchanged");
    check_eq(voll(30), 0x3000, "untagged unchanged");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 0.0);
    check_eq(voll(4), 0, "effects at 0 %");
    check_eq(voll(3), 0x2000, "music unchanged by the effects gain");
    ico_audio_gain_voice(3, 0x1000, 0x1000); /* a new packet while at 50 % */
    check_eq(voll(3), 0x0800, "a new music packet at 50 %");
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 1.0);
    check_eq(voll(3), 0x1000, "back to the raw word at 100 %");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 7.0);
    check_eq(ico_audio_gain_q12(ICO_AUDIO_CAT_EFFECTS), 4096, "above 1 clamps");
    check_eq(voll(4), 0x2000, "effects back to raw");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, -1.0);
    check_eq(ico_audio_gain_q12(ICO_AUDIO_CAT_EFFECTS), 0, "below 0 clamps");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 1.0);
    /* a sweep word through a slot at 50 %: written unchanged (logged once) */
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 0.5);
    ico_audio_gain_voice(3, 0xC07F, 0x3FFF);
    check_eq(voll(3), 0xC07F, "sweep VOLL unscaled");
    check_eq(volr(3), 0x2000, "fixed VOLR scaled beside it");
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 1.0);
    /* forgotten volumes are not re-issued */
    ico_audio_gain_forget();
    check_eq(ico_audio_gain_reapply(), 0, "nothing cached after forget");
    /* retagging moves a slot between gains */
    ico_audio_gain_voice(3, 0x2000, 0x2000);
    ico_audio_tag_slot(3, ICO_AUDIO_CAT_EFFECTS);
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 0.5);
    check_eq(voll(3), 0x2000, "retagged slot: not the music gain");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 0.5);
    check_eq(voll(3), 0x1000, "retagged slot: the effects gain");
    ico_audio_set_gain(ICO_AUDIO_CAT_MUSIC, 1.0);
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 1.0);

    /* voice: raw at 100 %, then a voice gain change re-issues the voice
       slots only (a music, an effects and an untagged slot beside it) */
    ico_audio_gain_forget();
    ico_audio_tag_slot(3, ICO_AUDIO_CAT_MUSIC);
    ico_audio_tag_slot(4, ICO_AUDIO_CAT_EFFECTS);
    ico_audio_tag_slot(5, ICO_AUDIO_CAT_VOICE);
    ico_audio_tag_slot(29, ICO_AUDIO_CAT_VOICE); /* core 1 */
    ico_audio_gain_voice(3, 0x3FFF, 0x3FFF);
    ico_audio_gain_voice(4, 0x3FFF, 0x3FFF);
    ico_audio_gain_voice(5, 0x3FFF, 0x1000);
    ico_audio_gain_voice(29, 0x2000, 0x2000);
    ico_audio_gain_voice(30, 0x3000, 0x3000);
    check_eq(voll(5), 0x3FFF, "voice VOLL raw at 100 %");
    check_eq(volr(5), 0x1000, "voice VOLR raw at 100 %");
    /* the other slots' registers overwritten behind the cache's back: a
       re-issue of them would show */
    spu2_sd_set_param((uint16_t)(SPU2_SD_VPARAM_VOLL | SPU2_SD_VOICE(0, 3)), 0x0111);
    spu2_sd_set_param((uint16_t)(SPU2_SD_VPARAM_VOLL | SPU2_SD_VOICE(0, 4)), 0x0222);
    spu2_sd_set_param((uint16_t)(SPU2_SD_VPARAM_VOLL | SPU2_SD_VOICE(1, 6)), 0x0333);
    ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 0.5);
    check_eq(ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE), 2048, "voice 0.5 is 2048");
    check_eq(voll(5), 0x2000, "voice VOLL at 50 %, at once");
    check_eq(volr(5), 0x0800, "voice VOLR at 50 %, at once");
    check_eq(voll(29), 0x1000, "the core 1 voice slot at 50 %");
    check_eq(voll(3), 0x0111, "music slot not re-issued");
    check_eq(voll(4), 0x0222, "effects slot not re-issued");
    check_eq(voll(30), 0x0333, "untagged slot not re-issued");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 0.0);
    check_eq(voll(5), 0x2000, "voice unchanged by the effects gain");
    ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 1.0);
    ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 0.0);
    check_eq(voll(5), 0, "voice at 0 %");
    ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 1.0);
    check_eq(voll(5), 0x3FFF, "voice back to the raw word at 100 %");

    /* save states: what the blocks hold for a voice slot, and the load */
    {
        signed char *tags;
        int *flags; /* the cache's first word per 8-byte slot record */
        signed char saved_tags[ICO_AUDIO_GAIN_SLOTS];
        unsigned char saved_cache[ICO_AUDIO_GAIN_SLOTS * 8];
        size_t n0, n1;
        int earlier_in_range = 1;
        int i;

        ico_audio_gain_reset();
        tags = (signed char *)ico_audio_gain_state_block(0, &n0);
        flags = (int *)ico_audio_gain_state_block(1, &n1);
        check_eq((long)n0, ICO_AUDIO_GAIN_SLOTS, "tag block: one byte a slot");
        check_eq((long)n1, ICO_AUDIO_GAIN_SLOTS * 8, "cache block: eight bytes a slot");
        ico_audio_tag_slot(5, ICO_AUDIO_CAT_VOICE); /* a voice bank SE */
        ico_audio_tag_stream(12, 101);              /* the hint voice */
        ico_audio_tag_slot(4, ICO_AUDIO_CAT_EFFECTS);
        ico_audio_tag_slot(3, ICO_AUDIO_CAT_MUSIC);
        ico_audio_gain_voice(5, 0x3FFF, 0x3FFF);
        ico_audio_gain_voice(12, 0x3FFF, 0x3FFF);
        ico_audio_gain_voice(4, 0x3FFF, 0x3FFF);
        ico_audio_gain_voice(3, 0x3FFF, 0x3FFF);
        check_eq(ico_audio_slot_tag(5), ICO_AUDIO_CAT_VOICE, "voice SE plays as voice");
        check_eq(ico_audio_slot_tag(12), ICO_AUDIO_CAT_VOICE, "hint stream plays as voice");
        check_eq(tags[5], ICO_AUDIO_CAT_EFFECTS, "voice SE stored as effects");
        check_eq(tags[12], ICO_AUDIO_CAT_EFFECTS, "hint stream stored as effects");
        check_eq(tags[4], ICO_AUDIO_CAT_EFFECTS, "effects stored as effects");
        check_eq(tags[3], ICO_AUDIO_CAT_MUSIC, "music stored as music");
        /* an earlier version indexes three gains by any tag but -1 and reads
           the cache word as zero or not zero */
        for (i = 0; i < ICO_AUDIO_GAIN_SLOTS; i++) {
            if (tags[i] != ICO_AUDIO_CAT_NONE && (tags[i] < 0 || tags[i] > 2)) {
                earlier_in_range = 0;
            }
        }
        check_eq(earlier_in_range, 1, "every stored tag is in an earlier version's three gains");
        check_eq(flags[5 * 2] != 0, 1, "voice SE cached for an earlier version");
        check_eq(flags[5 * 2] != flags[4 * 2], 1, "voice SE's cache word carries the mark");
        check_eq(flags[4 * 2], 1, "effects cache word as an earlier version wrote it");
        /* save, play on, load: the voice slots come back as voice */
        memcpy(saved_tags, tags, sizeof saved_tags);
        memcpy(saved_cache, flags, sizeof saved_cache);
        ico_audio_tag_slot(5, ICO_AUDIO_CAT_MUSIC);
        ico_audio_tag_slot(4, ICO_AUDIO_CAT_VOICE);
        memcpy(tags, saved_tags, sizeof saved_tags);
        memcpy(flags, saved_cache, sizeof saved_cache);
        check_eq(ico_audio_gain_loaded(), 4, "load re-issues the four cached slots");
        check_eq(ico_audio_slot_tag(5), ICO_AUDIO_CAT_VOICE, "load: voice SE is voice again");
        check_eq(ico_audio_slot_tag(12), ICO_AUDIO_CAT_VOICE, "load: hint stream is voice again");
        check_eq(ico_audio_slot_tag(4), ICO_AUDIO_CAT_EFFECTS, "load: effects not voice");
        check_eq(ico_audio_slot_tag(3), ICO_AUDIO_CAT_MUSIC, "load: music");
        ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 0.5);
        check_eq(voll(5), 0x2000, "load: voice SE at the voice gain");
        check_eq(voll(12), 0x2000, "load: hint stream at the voice gain");
        check_eq(voll(4), 0x3FFF, "load: effects not at the voice gain");
        ico_audio_set_gain(ICO_AUDIO_CAT_VOICE, 1.0);
        /* an earlier version's state: cache word 1, tag effects: effects */
        flags[5 * 2] = 1;
        tags[5] = ICO_AUDIO_CAT_EFFECTS;
        (void)ico_audio_gain_loaded();
        check_eq(ico_audio_slot_tag(5), ICO_AUDIO_CAT_EFFECTS, "earlier state: effects");
        /* a state that stored the voice tag itself (a build before this
           layout): voice, and stored as effects from then on */
        tags[6] = ICO_AUDIO_CAT_VOICE;
        flags[6 * 2] = 1;
        (void)ico_audio_gain_loaded();
        check_eq(ico_audio_slot_tag(6), ICO_AUDIO_CAT_VOICE, "stored voice tag: voice");
        check_eq(tags[6], ICO_AUDIO_CAT_EFFECTS, "stored voice tag: now stored as effects");
        /* a later build's category, before and after the load: the effects
           gain, never an index past the gains (asan presets) */
        tags[7] = ICO_AUDIO_CAT_COUNT;
        tags[8] = 100;
        tags[9] = -5;
        ico_audio_gain_voice(7, 0x3FFF, 0x3FFF);
        ico_audio_gain_voice(8, 0x3FFF, 0x3FFF);
        ico_audio_gain_voice(9, 0x3FFF, 0x3FFF);
        check_eq(ico_audio_slot_tag(7), ICO_AUDIO_CAT_EFFECTS, "tag 4 reads as effects");
        check_eq(ico_audio_slot_tag(8), ICO_AUDIO_CAT_EFFECTS, "tag 100 reads as effects");
        check_eq(ico_audio_slot_tag(9), ICO_AUDIO_CAT_EFFECTS, "tag -5 reads as effects");
        ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 0.5);
        check_eq(voll(7), 0x2000, "tag 4 re-issued at the effects gain");
        check_eq(voll(8), 0x2000, "tag 100 re-issued at the effects gain");
        check_eq(voll(9), 0x2000, "tag -5 re-issued at the effects gain");
        check_eq(ico_audio_gain_apply(7, 0x1000), 0x0800, "tag 4 applied at the effects gain");
        (void)ico_audio_gain_loaded();
        check_eq(tags[7], ICO_AUDIO_CAT_EFFECTS, "load: tag 4 stored as effects");
        check_eq(tags[8], ICO_AUDIO_CAT_EFFECTS, "load: tag 100 stored as effects");
        check_eq(tags[9], ICO_AUDIO_CAT_EFFECTS, "load: tag -5 stored as effects");
        ico_audio_set_gain(ICO_AUDIO_CAT_EFFECTS, 1.0);
        /* a forgotten slot's word stays zero, voice or not */
        ico_audio_gain_forget();
        ico_audio_tag_slot(10, ICO_AUDIO_CAT_VOICE);
        check_eq(flags[10 * 2], 0, "uncached voice slot: word zero");
        check_eq(ico_audio_slot_tag(10), ICO_AUDIO_CAT_VOICE, "uncached voice slot plays as voice");
    }

    /* film: the PCM mixer's 32-bit words */
    ico_audio_set_gain(ICO_AUDIO_CAT_FILM, 0.5);
    check_eq((long)ico_audio_gain_pcm(0x7FFFu), 0x4000, "film 0x7FFF at 50 %");
    check_eq((long)ico_audio_gain_pcm(0), 0, "film 0 at 50 %");

    ico_audio_gain_reset();
    check_eq(ico_audio_gain_q12(ICO_AUDIO_CAT_MUSIC), 4096, "reset: music 100 %");
    check_eq(ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE), 4096, "reset: voice 100 %");
    check_eq(ico_audio_slot_tag(3), ICO_AUDIO_CAT_NONE, "reset: no tags");
    for (slot = 0; slot < ICO_AUDIO_GAIN_SLOTS; slot++) {
        if (ico_audio_slot_tag(slot) != ICO_AUDIO_CAT_NONE) {
            failures++;
        }
    }

    if (failures) {
        printf("mix_gain_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("mix_gain_test: ok\n");
    return 0;
}
