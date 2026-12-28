/*
 * port/audio/test/voice_note_test.c
 *
 * The voices cut short and called again (voice_note.h) through the real
 * sequencer (sce/libsndn2/sound.c), driver and SPU2 over a synthetic bank
 * (se_fixture.h) whose one sound is a one-shot or a loop:
 *   - a one-shot of the voice bank stopped by the game half way: how far in,
 *     the time since its start and the game's speed, word for word; let to
 *     its end, or stopped after it: nothing;
 *   - the same sound called again within 5 s: a line; later: none;
 *   - a loop whose voice another sound takes is noted, by name; past four
 *     lines they are counted;
 *   - the names are the ones at the voice's end, not the block's: the bank's
 *     number is another bank's by then;
 *   - a save state loaded in between (the vsync count put back): no line for
 *     a sound begun before it, and right ones for those after;
 *   - the same bank as plain effects: a stop is not noted;
 *   - nothing before the install, nothing twice.
 */
#include <stdio.h>
#include <string.h>

#include <sifrpc.h>
#include <sound.h>

#include "mix_gain.h"
#include "sif_host.h"
#include "sndn2_host.h"
#include "voice_note.h"

#include "se_fixture.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static double s_ms;
static unsigned s_vsyncs;
static int s_voice;
static int s_group;                 /* the tone's group: 0 none, else its sounds share a voice */
static const char *s_name = "call"; /* the bank's sounds now */
static char s_text[4096];

static double now_ms(void)
{
    return s_ms;
}

static unsigned vsyncs(void)
{
    return s_vsyncs;
}

static int hz(void)
{
    return 60;
}

static int name(int vab, int prog, int tone, char *buf, size_t size)
{
    (void)vab;
    snprintf(buf, size, "%s%d%d", s_name, prog, tone);
    return 1;
}

static int is_voice(int vab)
{
    (void)vab;
    return s_voice;
}

static const IcoVoiceNoteHost host = {now_ms, vsyncs, hz, name};

/* n steps of the game at half speed: a vsync's sound and the driver's tick
   every 1/30 s, the sound at its own rate */
static void run(int n)
{
    static int16_t pcm[1600 * 2];

    for (int i = 0; i < n; i++) {
        SgCalledTickProc();
        spu2_render(pcm, 1600);
        s_ms += 1000.0 / 30.0;
        s_vsyncs++;
    }
}

/* a one-shot of `blocks` blocks, or the loop */
static void sample(int blocks)
{
    static uint8_t b[0x8000];

    if (blocks == 0) {
        se_fx_loop();
        return;
    }
    memset(b, 0x77, (size_t)blocks * 16u);
    for (int i = 0; i < blocks; i++) {
        b[i * 16] = 0x00;
        b[i * 16 + 1] = i == blocks - 1 ? ADPCM_FLAG_LOOP_END : 0;
    }
    spu2_dma_write(SE_FX_SAMPLE, b, (uint32_t)blocks * 16u);
}

static int open_bank(int blocks, int voice, int installed)
{
    static uint8_t hd[SE_FX_HD_BYTES] __attribute__((aligned(16)));
    int vab;

    ico_sif_host_reset();
    ico_sndn2_host_reset();
    CHECK(SgSndn2RemoteInit() == 0);
    SgInit();
    se_fx_hd(hd);
    hd[SE_FX_TONE] = (uint8_t)s_group;
    sample(blocks);
    vab = SgVabOpenFakeBody((int *)hd, SE_FX_BODY);
    CHECK(vab == 1);
    s_voice = voice;
    ico_audio_set_voice_vab_test(is_voice);
    ico_voice_note_install(installed ? &host : NULL);
    return vab;
}

static const char *text(void)
{
    (void)ico_voice_note_text(s_text, sizeof s_text);
    return s_text;
}

static void test_cut(void)
{
    /* 1575 blocks of 28 samples at 44.1 kHz: 1.00 s */
    int vab = open_bank(1575, 1, 1);
    int se = SgSePlay(vab, 0, 0);

    CHECK(se == 0);
    run(15); /* 0.5 s */
    SgSeStop(se | 0x8000);
    run(2);
    if (strcmp(text(), "audio: voice: \"call00\" (bank 1, program 0, tone 0) stopped by the game "
                       "0.50 s into its 1.00 s, 0.50 s after its start (15 of the game's vsyncs: "
                       "50 % speed)\naudio: voices: 1 cut short, 0 loops lost, 0 called again "
                       "within 5 s; 0 not written\n") != 0) {
        printf("FAIL got: %s", s_text);
        failures++;
    }
    CHECK(text()[0] == '\0'); /* once */
    /* again, 0.57 s after: said twice; and played out: not cut */
    se = SgSePlay(vab, 0, 0);
    run(45);
    SgSeStop(se | 0x8000);
    run(2);
    CHECK(strstr(text(),
                 "\"call00\" (bank 1, program 0, tone 0) called again 0.57 s after the time "
                 "before (17 of the game's vsyncs: 50 % speed)\naudio: voices: 0 cut "
                 "short, 0 loops lost, 1 called") != NULL);
    run(150); /* 5 s */
    (void)SgSePlay(vab, 0, 0);
    run(45);
    CHECK(text()[0] == '\0');
}

static void test_loop_lost(void)
{
    int vab;

    /* a bank of effects whose sounds share one voice: each takes the loop
       before it */
    s_group = 1;
    vab = open_bank(0, 0, 1);
    s_group = 0;
    for (int i = 0; i < 8; i++) {
        CHECK(SgSePlay(vab, 0, 0) >= 0);
        run(3);
    }
    text();
    CHECK(strstr(s_text,
                 "audio: voice: the loop \"call00\" (bank 1, program 0, tone 0) lost its voice to "
                 "\"call00\" (bank 1, program 0, tone 0) 0.10 s after its start (3 of the "
                 "game's vsyncs: 50 % speed)\n") == s_text);
    CHECK(strstr(s_text, "audio: voices: 0 cut short, 7 loops lost, 0 called again within 5 s; 3 "
                         "not written\n") != NULL);
}

/* A sound takes the voice of one that plays and is stopped before the output
   has rendered it: 0 s of it were heard, not the other's 0.50 s. */
static void test_stopped_unrendered(void)
{
    int vab, se;

    s_group = 1;
    vab = open_bank(1575, 1, 1);
    s_group = 0;
    (void)SgSePlay(vab, 0, 0);
    run(15);
    se = SgSePlay(vab, 0, 0);
    CHECK(se >= 0);
    SgCalledTickProc();
    SgSeStop(se | 0x8000);
    text();
    CHECK(strstr(s_text, "stopped by the game 0.00 s into its 1.00 s, 0.00 s after its start") !=
          NULL);
    run(2);
}

static void test_names_kept(void)
{
    int vab = open_bank(1575, 1, 1);
    int se = SgSePlay(vab, 0, 0);

    run(15);
    SgSeStop(se | 0x8000);
    run(2);
    s_name = "other"; /* the stage changed before the block's end */
    CHECK(strstr(text(), "audio: voice: \"call00\" (bank 1,") == s_text);
    CHECK(strstr(s_text, "other") == NULL);
    s_name = "call";
}

static void test_state_loaded(void)
{
    int vab = open_bank(1575, 1, 1);
    int se;

    s_vsyncs = 50000;
    se = SgSePlay(vab, 0, 0);
    run(5);
    s_vsyncs = 20000;
    ico_voice_note_state_loaded();
    SgSeStop(se | 0x8000);
    run(2);
    se = SgSePlay(vab, 0, 0); /* not "again" */
    run(15);
    CHECK(text()[0] == '\0');
    SgSeStop(se | 0x8000);
    run(2);
    CHECK(strstr(text(), "(15 of the game's vsyncs: 50 % speed)\naudio: voices: 1 cut short, 0 "
                         "loops lost, 0 called") != NULL);
}

static void test_not_noted(void)
{
    int vab = open_bank(1575, 0, 1); /* a plain effect */
    int se = SgSePlay(vab, 0, 0);

    run(15);
    SgSeStop(se | 0x8000);
    run(2);
    (void)SgSePlay(vab, 0, 0);
    run(2);
    CHECK(text()[0] == '\0');
    vab = open_bank(1575, 1, 0); /* not installed */
    se = SgSePlay(vab, 0, 0);
    run(15);
    SgSeStop(se | 0x8000);
    run(2);
    CHECK(text()[0] == '\0');
}

int main(void)
{
    test_cut();
    test_loop_lost();
    test_stopped_unrendered();
    test_names_kept();
    test_state_loaded();
    test_not_noted();
    ico_voice_note_install(NULL);
    ico_audio_set_voice_vab_test(NULL);
    printf("voice_note_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
