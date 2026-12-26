/*
 * port/platform/test/window_cutscene_test.c
 *
 * window_cutscene.c: a stage with two cutscenes, a pause inside the second,
 * their subtitles, the blocks' clauses, and the next stage.  CPU only.
 */
#include <stdio.h>
#include <string.h>

#include "window_cutscene.h"

static int failures;
static CutsceneNote s_n;

static void steps(SceneKind kind, int stage, int subtitle, int n)
{
    for (int i = 0; i < n; i++) {
        window_cutscene_step(&s_n, kind, stage, subtitle);
    }
}

static void block(const char *want)
{
    char got[160];
    const size_t n = window_cutscene_text(&s_n, got, sizeof got);
    if (strcmp(got, want) != 0 || n != strlen(want)) {
        printf("FAIL: \"%s\", not \"%s\"\n", got, want);
        failures++;
    }
}

int main(void)
{
    steps(SCENE_PLAY, 3, -1, 200);
    block("");
    steps(SCENE_SCENE, 3, -1, 100);
    block("; the scene: the stage's cutscene 1, from its tick 100");
    block("");                   /* none in the next one */
    steps(SCENE_PLAY, 3, 7, 60); /* a subtitle in play is no cutscene's */
    steps(SCENE_SCENE, 3, 14, 40);
    steps(SCENE_PAUSE, 3, -1, 40); /* the same one goes on after it */
    steps(SCENE_SCENE, 3, 15, 1);
    block("; the scene: the stage's cutscene 2, from its tick 180, subtitles 14 to 15");
    steps(SCENE_SCENE, 3, -1, 1);
    steps(SCENE_PLAY, 3, -1, 10);
    block("; the scene: the stage's cutscene 2, from its tick 180, subtitles 14 to 15");
    steps(SCENE_SCENE, 4, 30, 5);
    block("; the scene: the stage's cutscene 1, from its tick 0, subtitle 30");
    printf("window_cutscene_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
