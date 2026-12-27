/* state_shot_test.c: a save's picture and the pause picture
 * (../state_shot.inc, the code state_host.c includes) over a renderer of the
 * test's: the present's answer comes when the test hands it.  CPU only.
 *
 * A save made while the pause picture is still asked for (rd_shot_late.h:
 * its read may take as long as the graphics device's answer): the save's
 * step returns with the picture owed, the slot gets the next presented
 * frame, and the pause picture that comes later goes to pause.png alone;
 * the next save in the same pause copies it.  The same with the pause
 * picture dropped, and with the game back in play before it came.
 *
 * Quick save does not wait for the picture and the game goes on at once: over
 * a writer that takes as long as the test wants, the slot still gets the
 * frame before the menu, not one of play or of a pause opened since; a second
 * save and a load wait for it; the save that fails and the program that
 * closes leave no picture of another state. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/region.h"
#include "../../test/ico_check.h"
#include "host_config.h"
#include "host_fs.h"
#include "ico_thread.h"
#include "rd.h"
#include "rd_png.h"
#include "state_file.h"
#include "state_rules.h"

#define PLAY 1
#define PAUSE 2

static int current_layout_id = PLAY;
static int s_on = 1;
static unsigned s_list_gen;
static char s_dir[512];

const char *ico_state_dir(void)
{
    return s_dir;
}

int ico_state_wants_thumbnail(void);
void ico_state_thumbnail(const unsigned char *rgba, int w, int h);

/* the region's two layouts */
static IcoRegionInfo s_region = {.layout_play = PLAY, .layout_pause = PAUSE};
#define ico_region_cur() ((const IcoRegionInfo *)&s_region)

#include "../state_shot.inc"

/* the renderer: asked, and the answer the test puts there */
static int s_asked, s_cancelled;

static struct {
    int ready;
    uint8_t *px;
    uint32_t w, h;
} s_answer;

bool rd_capture_shot_arm(void)
{
    s_asked++;
    return true;
}

int rd_capture_shot_take(uint8_t **rgba, uint32_t *w, uint32_t *h)
{
    if (!s_answer.ready) {
        return 0;
    }
    *rgba = s_answer.px;
    *w = s_answer.w;
    *h = s_answer.h;
    memset(&s_answer, 0, sizeof s_answer);
    return 1;
}

void rd_capture_shot_cancel(void)
{
    s_cancelled++;
}

bool rd_present_box_size(uint32_t *w, uint32_t *h)
{
    *w = 4;
    *h = 3;
    return true;
}

void rd_png_prepare(void) {}

/* the picture's writer stands here while the test wants (__atomic) */
static int s_slow;

/* the first texel and the size stand for the picture */
bool rd_write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t pitch,
                  int withAlpha)
{
    while (__atomic_load_n(&s_slow, __ATOMIC_ACQUIRE)) {}
    FILE *f = fopen(path, "wb");
    (void)pitch;
    (void)withAlpha;
    if (f == NULL) {
        return false;
    }
    fprintf(f, "%u %ux%u", rgba[0], w, h);
    return fclose(f) == 0;
}

enum { W = 64, H = 48 };

static uint8_t *picture(uint8_t v)
{
    uint8_t *p = malloc(W * H * 4);
    if (p != NULL) {
        memset(p, v, W * H * 4);
    }
    return p;
}

/* the first texel of the picture in the file, -1 none */
static int texel(const char *name)
{
    char path[700];
    int v = -1;
    snprintf(path, sizeof path, "%s/%s", s_dir, name);
    FILE *f = fopen(path, "rb");
    if (f != NULL) {
        if (fscanf(f, "%d", &v) != 1) {
            v = -2;
        }
        fclose(f);
    }
    return v;
}

static const char *name(const char *file)
{
    static char path[700];
    snprintf(path, sizeof path, "%s/%s", s_dir, file);
    return path;
}

static void step(void)
{
    thumb_poll();
    shot_poll();
}

/* the steps until the writers are done */
static void settle(void)
{
    const double t0 = ico_thread_now_ms();
    do {
        step();
    } while ((s_thumb.th != NULL || s_shot.th != NULL) && ico_thread_now_ms() - t0 < 60000.0);
}

/* state_host.c's save, its picture's part */
static void save(int slot)
{
    s_thumb.slot = slot;
    s_thumb.polls = 0;
    shot_to_slot(slot, 0);
}

/* Quick save's, and play again with it */
static void quick(int slot)
{
    s_thumb.slot = slot;
    s_thumb.polls = 0;
    shot_to_slot(slot, 1);
    current_layout_id = PLAY;
}

static void answer(uint8_t *px)
{
    s_answer.ready = 1;
    s_answer.px = px;
    s_answer.w = px ? W : 0;
    s_answer.h = px ? H : 0;
}

/* the window's part after a step (window_pictures.c) */
static void frameShown(uint8_t v)
{
    uint8_t *px = picture(v);
    if (ico_state_wants_thumbnail()) {
        ico_state_thumbnail(px, W, H);
    }
    free(px);
}

static void clean(void)
{
    static const char *const names[] = {"pause.png", "slot1.png", "slot2.png", "slot3.png"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        char path[700];
        snprintf(path, sizeof path, "%s/%s", s_dir, names[i]);
        (void)ico_remove(path);
    }
}

static void pauseAsked(void)
{
    current_layout_id = PLAY;
    step();
    current_layout_id = PAUSE;
    const int before = s_asked;
    step();
    CHECK(s_asked == before + 1 && s_shot.state == SHOT_ARMED, "the pause asks for its picture");
}

static void slow(int on)
{
    __atomic_store_n(&s_slow, on, __ATOMIC_RELEASE);
}

/* n steps of play, each with its frame (v) shown */
static void plays(int n, uint8_t v)
{
    for (int i = 0; i < n; i++) {
        step();
        frameShown(v);
    }
}

static void testQuick(void)
{
    /* the read answers late, the write is slow, and play goes on */
    clean();
    pauseAsked();
    const int cancels = s_cancelled, asked = s_asked;
    quick(1);
    CHECK(thumb_quick_pending(), "a load waits from the save on");
    plays(5, 90);
    CHECK(s_shot.state == SHOT_ARMED && s_cancelled == cancels && s_thumb.slot == 1,
          "play does not drop the picture the slot is owed");
    slow(1);
    answer(picture(40));
    plays(2 * THUMB_POLLS_OWED, 90);
    CHECK(s_shot.state == SHOT_WRITING && s_thumb.slot == 1 && thumb_quick_pending() &&
              texel("slot1.png") == -1,
          "being written, no frame of play in its place (%d)", texel("slot1.png"));
    slow(0);
    settle();
    CHECK(texel("slot1.png") == 40 && s_thumb.slot == 0 && !thumb_quick_pending(),
          "the slot has the game before the menu (%d)", texel("slot1.png"));
    CHECK(s_shot.state == SHOT_NONE && s_asked == asked, "then dropped, as play drops it");

    /* the player pauses while it is still being written: the pause has the
       same picture, and nothing of the menu gets into either */
    clean();
    pauseAsked();
    const int once = s_asked;
    quick(1);
    step();
    slow(1);
    answer(picture(41));
    step();
    current_layout_id = PAUSE;
    plays(5, 99);
    CHECK(s_asked == once && s_shot.state == SHOT_WRITING && !s_shot.stale, "not asked again");
    slow(0);
    settle();
    CHECK(texel("slot1.png") == 41 && s_shot.state == SHOT_READY, "the slot's (%d)",
          texel("slot1.png"));
    save(2);
    settle();
    CHECK(texel("slot2.png") == 41, "a save in that pause has it (%d)", texel("slot2.png"));

    /* none came: the next frame of play, and not a menu's */
    clean();
    pauseAsked();
    quick(1);
    answer(NULL);
    step();
    CHECK(!thumb_quick_pending(), "a load does not wait for a frame");
    current_layout_id = PAUSE;
    plays(3, 99);
    CHECK(s_thumb.slot == 1 && texel("slot1.png") == -1, "no picture of the menu (%d)",
          texel("slot1.png"));
    current_layout_id = PLAY;
    plays(2, 91);
    settle();
    CHECK(texel("slot1.png") == 91, "the frame of play (%d)", texel("slot1.png"));

    /* it never answers: the slot goes without, and a load waits no longer */
    clean();
    pauseAsked();
    quick(1);
    plays(THUMB_POLLS_OWED + 1, 90);
    CHECK(s_thumb.slot == 0 && !thumb_quick_pending() && s_shot.state == SHOT_NONE,
          "given up after %d steps", THUMB_POLLS_OWED);

    /* the save failed (state_host.c save_finished): the old state is still in
       the slot, and the picture that comes is not its */
    clean();
    pauseAsked();
    quick(1);
    step();
    slow(1);
    answer(picture(42));
    step();
    s_thumb.slot = s_thumb.copy = 0;
    slow(0);
    plays(3, 90);
    settle();
    shot_join();
    CHECK(texel("slot1.png") == -1, "no picture beside the old state (%d)", texel("slot1.png"));
    step();

    /* the program closes while it is being written */
    clean();
    pauseAsked();
    quick(1);
    step();
    slow(1);
    answer(picture(43));
    step();
    slow(0);
    thumb_owed_end();
    CHECK(texel("slot1.png") == 43, "written at the close (%d)", texel("slot1.png"));
    s_thumb.slot = 0;
    settle();
    /* and while it is still asked for: none, and none later */
    clean();
    pauseAsked();
    quick(1);
    step();
    thumb_owed_end();
    CHECK(texel("slot1.png") == -1, "none asked for longer");
    s_thumb.slot = 0;
    plays(2, 90);
    clean();
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof s_dir, "%s", argc > 1 ? argv[1] : ".");
    clean();

    /* saved while it is asked for */
    pauseAsked();
    save(1);
    CHECK(s_shot.state == SHOT_ARMED && s_thumb.slot == 1 && !s_thumb.copy && s_thumb.th == NULL,
          "the save goes on with its picture owed");
    CHECK(!ico_state_wants_thumbnail(), "not the frame of the save's own step");
    step();
    CHECK(ico_state_wants_thumbnail(), "the next frame is wanted");
    frameShown(90);
    settle();
    CHECK(texel("slot1.png") == 90 && s_thumb.slot == 0,
          "the slot has the frame after the save (%d)", texel("slot1.png"));
    CHECK(s_shot.state == SHOT_ARMED && texel("pause.png") == -1, "the pause picture still owed");
    answer(picture(40));
    settle();
    CHECK(s_shot.state == SHOT_READY && texel("pause.png") == 40 && texel("slot1.png") == 90,
          "come later, it is the pause picture (%d) and the slot keeps its own (%d)",
          texel("pause.png"), texel("slot1.png"));
    save(2);
    settle();
    CHECK(texel("slot2.png") == 40, "the next save in the pause copies it (%d)",
          texel("slot2.png"));

    /* saved while it is asked for, and the device then has none */
    clean();
    pauseAsked();
    save(3);
    answer(NULL);
    step();
    CHECK(s_shot.state == SHOT_NONE && ico_state_wants_thumbnail(),
          "none came: the slot still waits for its frame");
    frameShown(91);
    settle();
    CHECK(texel("slot3.png") == 91 && texel("pause.png") == -1, "the slot has it (%d)",
          texel("slot3.png"));

    /* back in play before it came */
    pauseAsked();
    const int cancels = s_cancelled;
    current_layout_id = PLAY;
    step();
    CHECK(s_shot.state == SHOT_NONE && s_cancelled == cancels + 1,
          "back in play: not asked any more");
    shot_from_slot(1); /* a load with no picture in its slot */
    settle();
    shot_join();
    CHECK(s_shot.state == SHOT_NONE, "a loaded slot without a picture: none");

    /* a state loaded in play comes up on the pause menu: that is no pause
       the player opened, so no picture of the menu is taken */
    clean();
    current_layout_id = PLAY;
    step();
    current_layout_id = PAUSE;
    const int asked = s_asked;
    static const uint8_t loaded[4] = {77, 0, 0, 0};
    CHECK(rd_write_png(name("slot1.png"), loaded, W, H, 0, 0), "the slot's own picture");
    shot_from_slot(1);
    settle();
    CHECK(s_shot.state == SHOT_READY && texel("pause.png") == 77,
          "loaded in play: the slot's picture is the pause picture (%d)", texel("pause.png"));
    CHECK(s_asked == asked, "a load in play asks for no picture of the menu (%d)", s_asked - asked);

    /* the pause picture beside the moment a load replaces, and back */
    clean();
    pauseAsked();
    answer(picture(44));
    settle();
    CHECK(shot_move(name("undo.png")) && texel("undo.png") == 44 && texel("pause.png") == -1,
          "moved beside the moment (%d)", texel("undo.png"));
    CHECK(!shot_move(name("undo.png")) && texel("undo.png") == -1,
          "none: nothing, and not an older one");
    current_layout_id = PLAY;
    step();
    current_layout_id = PAUSE;
    shot_none("back at a moment");
    step();
    CHECK(s_asked == asked + 1 && s_shot.state == SHOT_NONE, "none, and none asked for");
    clean();
    testQuick();
    return ico_check_summary("state_shot");
}
