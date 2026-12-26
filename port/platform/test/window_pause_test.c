/* window_pause_test.c: what the renderer is told of each frame of the
 * game's as it closes (port/platform/window_pause.c): paused, and in play,
 * the rule of window_scene.h's SCENE_PLAY.  The game's words, the region and
 * the renderer's two setters are the test's own. */
#include <stdio.h>
#include <string.h>

#include "photo_mode.h"
#include "rd.h"
#include "rd_present_parts.h"
#include "region.h"
#include "window_pause.h"
#include "window_scene.h"

int systemStatus[12];
int current_layout_id;
int mpegPlay;

static int s_photo;
static IcoRegionInfo s_region;
static int (*s_paused)(void), (*s_play)(void);
static int failures;

int ico_photo_active(void)
{
    return s_photo;
}

const IcoRegionInfo *ico_region_cur(void)
{
    return &s_region;
}

void rd_set_paused_source(int (*fn)(void))
{
    s_paused = fn;
}

void rd_set_play_source(int (*fn)(void))
{
    s_play = fn;
}

static void expect(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

int main(void)
{
    s_region.layout_play = 54;
    s_region.layout_scene = 55;
    s_region.layout_pause = 57;
    window_pause_hook();
    expect(s_paused == window_paused, "the paused rule handed over");
    expect(s_play == window_in_play, "the play rule handed over");
    if (s_paused == NULL || s_play == NULL) {
        return 1;
    }
    SceneIds ids;
    memset(&ids, 0, sizeof ids);
    ids.play = s_region.layout_play;
    ids.scene = s_region.layout_scene;
    ids.pause = s_region.layout_pause;
    for (int layout = 0; layout < 60; layout++) {
        for (mpegPlay = 0; mpegPlay < 2; mpegPlay++) {
            current_layout_id = layout;
            const int play = window_scene_kind(&ids, layout, mpegPlay) == SCENE_PLAY;
            expect((s_play() != 0) == play, "in play as the perf lines' scene has it");
        }
    }
    systemStatus[5] = 1;
    expect(s_paused() != 0, "paused");
    s_photo = 1;
    expect(s_paused() == 0, "photo mode is not a pause");
    printf("window_pause_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
