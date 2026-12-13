/*
 * port/data/test/early_disc_test.c
 *
 * The one mount the start-up screen's readers share (port/data/early_disc.h)
 * through fakes of the mount, the unmount and the game's own mount: no disc,
 * no file.
 *
 *   desktop   the game's own mount of the disc named: both readers get it,
 *             nothing mounted or unmounted
 *   android   named before the game's mount: the first reader mounts once,
 *             the second shares it; both given back (any order) and a third
 *             reader before the game's mount still shares it, never a second
 *             mount; the game's mount of the same disc lets it go once, and a
 *             reader after that gets the game's mount
 *   order     the game's mount while both hold it: let go at the last
 *             release only, once, whichever reader gives it back last
 *   failure   the early mount failing: NULL for both readers, the mount tried
 *             once, nothing let go
 *   none      no disc named: NULL, row -1, nothing mounted
 *   other     the game mounting another disc: the early mount let go, a
 *             later reader gets nothing (no second mount, not the other disc)
 *   end       the run's end: a mount nobody holds let go then, one held let
 *             go at its last release
 *
 * Exit status 0 when every check passes.  Well under 0.1 s.
 */
#include <stdio.h>
#include <string.h>

#include "early_disc.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            failures++;                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
        }                                                                                          \
    } while (0)

#define DISC_A "/data/user/0/app/files/PAL/ico.o2r"
#define DISC_B "/data/user/0/app/files/USA/ico.o2r"

/* the fakes: a mount is the address of one of these, never dereferenced */
static char s_early, s_gameA, s_gameB;
static int s_mounts, s_unmounts, s_failMount;
static IcoVfs *s_game; /* the game's own mount now (NULL: not yet) */
static char s_lastMounted[256];
static IcoVfs *s_lastUnmounted;

static IcoVfs *fake_mount(const char *location)
{
    s_mounts++;
    snprintf(s_lastMounted, sizeof(s_lastMounted), "%s", location);
    return s_failMount ? NULL : (IcoVfs *)(void *)&s_early;
}

static void fake_unmount(IcoVfs *vfs)
{
    s_unmounts++;
    s_lastUnmounted = vfs;
}

static IcoVfs *fake_game(void)
{
    return s_game;
}

static const char *fake_location(const IcoVfs *vfs)
{
    if (vfs == (const IcoVfs *)(const void *)&s_gameA ||
        vfs == (const IcoVfs *)(const void *)&s_early) {
        return DISC_A;
    }
    if (vfs == (const IcoVfs *)(const void *)&s_gameB) {
        return DISC_B;
    }
    return NULL;
}

static const IcoEarlyDiscOps k_fakes = {fake_mount, fake_unmount, fake_game, fake_location};

#define EARLY ((IcoVfs *)(void *)&s_early)
#define GAME_A ((IcoVfs *)(void *)&s_gameA)
#define GAME_B ((IcoVfs *)(void *)&s_gameB)

static void fresh(void)
{
    ico_early_disc_reset();
    ico_early_disc_set_ops(&k_fakes);
    s_mounts = s_unmounts = s_failMount = 0;
    s_game = NULL;
    s_lastMounted[0] = '\0';
    s_lastUnmounted = NULL;
}

static IcoEarlyDiscStats stats(void)
{
    IcoEarlyDiscStats st;

    ico_early_disc_stats(&st);
    return st;
}

static void test_desktop(void)
{
    IcoVfs *letters, *music;
    double ms = 0.0;
    int row = -1;

    fresh();
    s_game = GAME_A; /* the game mounts before the window */
    ico_early_disc_set(DISC_A, 0);
    letters = ico_early_disc_acquire(&row, &ms);
    CHECK(letters == GAME_A && row == 0 && ms < 0.0);
    music = ico_early_disc_acquire(&row, &ms);
    CHECK(music == GAME_A && ms < 0.0);
    ico_early_disc_release(music);
    ico_early_disc_release(letters);
    CHECK(s_mounts == 0 && s_unmounts == 0);
    CHECK(stats().gameShares == 2 && stats().mounts == 0 && stats().holds == 0);
}

static void test_android(void)
{
    IcoVfs *letters, *music, *again;
    double ms = -5.0;
    int row = -1;

    fresh();
    ico_early_disc_set(DISC_A, 3); /* before the window */
    letters = ico_early_disc_acquire(&row, &ms);
    CHECK(letters == EARLY && row == 3 && ms >= 0.0);
    CHECK(s_mounts == 1 && strcmp(s_lastMounted, DISC_A) == 0);
    music = ico_early_disc_acquire(&row, &ms); /* the screen's first draw */
    CHECK(music == EARLY && ms == 0.0 && s_mounts == 1 && stats().holds == 2);
    /* the letters done first, then the music: still up (the game has not
       mounted yet, a reader may still come) */
    ico_early_disc_release(letters);
    ico_early_disc_release(music);
    CHECK(s_unmounts == 0 && stats().holds == 0);
    /* the music on again: the same mount, not a second one */
    again = ico_early_disc_acquire(&row, &ms);
    CHECK(again == EARLY && s_mounts == 1);
    ico_early_disc_release(again);
    CHECK(s_unmounts == 0);
    /* the game's own mount of the same disc: the early one let go */
    s_game = GAME_A;
    ico_early_disc_set(DISC_A, 3);
    CHECK(s_unmounts == 1 && s_lastUnmounted == EARLY);
    /* a reader after it: the game's mount */
    again = ico_early_disc_acquire(&row, &ms);
    CHECK(again == GAME_A && ms < 0.0 && s_mounts == 1);
    ico_early_disc_release(again);
    CHECK(s_unmounts == 1 && stats().mounts == 1 && stats().unmounts == 1);
}

static void test_order(void)
{
    int pass;

    for (pass = 0; pass < 2; pass++) {
        IcoVfs *letters, *music;

        fresh();
        ico_early_disc_set(DISC_A, 0);
        letters = ico_early_disc_acquire(NULL, NULL);
        music = ico_early_disc_acquire(NULL, NULL);
        s_game = GAME_A;
        ico_early_disc_set(DISC_A, 0); /* both hold it: nothing let go */
        CHECK(s_unmounts == 0);
        ico_early_disc_release(pass ? letters : music);
        CHECK(s_unmounts == 0);
        ico_early_disc_release(pass ? music : letters);
        CHECK(s_unmounts == 1 && s_lastUnmounted == EARLY);
        /* a release too many changes nothing */
        ico_early_disc_release(letters);
        CHECK(s_unmounts == 1 && s_mounts == 1);
    }
}

static void test_failure(void)
{
    int row = -1;

    fresh();
    s_failMount = 1;
    ico_early_disc_set(DISC_A, 1);
    CHECK(ico_early_disc_acquire(&row, NULL) == NULL && row == 1);
    CHECK(ico_early_disc_acquire(&row, NULL) == NULL && row == 1);
    CHECK(s_mounts == 1 && s_unmounts == 0 && stats().holds == 0);
    ico_early_disc_release(NULL);
    CHECK(s_unmounts == 0);
}

static void test_none(void)
{
    int row = 7;

    fresh();
    CHECK(ico_early_disc_acquire(&row, NULL) == NULL && row == -1 && s_mounts == 0);
    ico_early_disc_set(NULL, 0);
    ico_early_disc_set(DISC_A, -1);
    CHECK(ico_early_disc_row() == -1);
    CHECK(ico_early_disc_acquire(&row, NULL) == NULL && s_mounts == 0);
}

static void test_other(void)
{
    IcoVfs *letters;

    fresh();
    ico_early_disc_set(DISC_A, 0);
    letters = ico_early_disc_acquire(NULL, NULL);
    ico_early_disc_release(letters);
    s_game = GAME_B; /* the game plays another disc */
    ico_early_disc_set(DISC_B, 1);
    CHECK(ico_early_disc_row() == 0); /* the first named kept */
    CHECK(s_unmounts == 1);
    CHECK(ico_early_disc_acquire(NULL, NULL) == NULL && s_mounts == 1);
}

static void test_end(void)
{
    IcoVfs *music;

    fresh();
    ico_early_disc_set(DISC_A, 0);
    ico_early_disc_release(ico_early_disc_acquire(NULL, NULL));
    CHECK(s_unmounts == 0);
    ico_early_disc_shutdown();
    CHECK(s_unmounts == 1 && ico_early_disc_row() == -1);

    fresh();
    ico_early_disc_set(DISC_A, 0);
    music = ico_early_disc_acquire(NULL, NULL);
    ico_early_disc_shutdown();
    CHECK(s_unmounts == 0);
    ico_early_disc_release(music);
    CHECK(s_unmounts == 1);
}

int main(void)
{
    test_desktop();
    test_android();
    test_order();
    test_failure();
    test_none();
    test_other();
    test_end();
    ico_early_disc_set_ops(NULL);
    if (failures) {
        printf("early_disc_test: %d failures\n", failures);
        return 1;
    }
    printf("early_disc_test: ok (the game's mount shared, one early mount for two readers, let "
           "go once at the last release after the game's mount, a failure tried once)\n");
    return 0;
}
