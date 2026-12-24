/*
 * port/platform/test/shot_note_test.c
 *
 * A capture's scene.txt (window_shot_note.h) word for word: a zoomed picture
 * between the ticks, one the game's step made, a held screen, a picture not
 * known, a short buffer.
 */
#include "window_shot_note.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void is(const ShotNote *n, const char *want)
{
    char t[1024];

    if (shot_note_text(n, t, sizeof t) != strlen(t) || strcmp(t, want) != 0) {
        printf("FAIL got:\n%swant:\n%s", t, want);
        failures++;
    }
}

int main(void)
{
    ShotNote n = {.stage = 8,
                  .stageName = "st05a",
                  .vsync = 5120,
                  .tick = 2560,
                  .zoom = 250,
                  .zoomType = "Toggle",
                  .presents = 41.26,
                  .game = 28.5,
                  .gameFull = 60.0,
                  .prepass = 1,
                  .api = "OpenGL",
                  .present = 1,
                  .frame = 812,
                  .alpha = 0.375};
    char t[24];

    is(&n, "place: stage 8 \"st05a\", vsync 5120, Main tick 2560\n"
           "zoom: 250 % (100: none), Zoom type Toggle\n"
           "rates: 41.3 pictures and 28.5 of the game's frames a second (its vsyncs 60 a second at "
           "full speed), over the stats block so far\n"
           "picture: between the ticks, 0.375 of the way to frame 812\n"
           "drawing: OpenGL, the vertex pre-pass on\n");
    n.zoom = 100;
    n.zoomType = "Hold";
    n.alpha = 1.0;
    n.keep = 1;
    n.paused = 1;
    n.prepass = 0;
    is(&n, "place: stage 8 \"st05a\", vsync 5120, Main tick 2560, paused\n"
           "zoom: 100 % (100: none), Zoom type Hold\n"
           "rates: 41.3 pictures and 28.5 of the game's frames a second (its vsyncs 60 a second at "
           "full speed), over the stats block so far\n"
           "picture: frame 812 as the game's step made it, a held screen\n"
           "drawing: OpenGL, the vertex pre-pass off\n");
    n.present = 0;
    {
        char all[1024];

        (void)shot_note_text(&n, all, sizeof all);
        if (!strstr(all, "\npicture: not known\n")) {
            printf("FAIL not known: %s", all);
            failures++;
        }
    }
    if (shot_note_text(&n, t, sizeof t) != sizeof t - 1u || strlen(t) != sizeof t - 1u) {
        printf("FAIL a short buffer\n");
        failures++;
    }
    printf("shot_note_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
