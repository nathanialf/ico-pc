/*
 * port/input/test/press_count_test.c
 *
 * What became of the presses (press_count.h), through the pad host's real
 * reads (scePadRead over a live pad):
 *   - a controller's button pressed and let go within one pump, never in the
 *     sampled pad: lost; the same tap held for one read (what key_hold.h does
 *     for keys): taken, and then nothing is lost and the game took them all;
 *   - one held over reads: taken once; one read past while a menu holds the
 *     pad; a controller's button twice between two reads, given one after the
 *     other: both taken; a lost key pressed again at once: one lost, one taken;
 *   - two controllers' same button apart, player 2's not judged;
 *   - which of player 1's buttons a key or button is bound to;
 *   - the longest wait, the line word for word, a press held over the block's
 *     end told in the next, a quiet block, more held than there is room for.
 */
#include "press_count.h"

#include <stdio.h>
#include <string.h>

#include "pad_script.h"
#include <libpad.h>

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static IcoPressCount c;
static char t[640];

/* the pump's sample, then the game's read */
static void read_pad(unsigned buttons)
{
    unsigned char d[32];
    IcoVirtualPad v;

    memset(&v, 0, sizeof v);
    v.buttons = v.menu_buttons = buttons;
    ico_input_set_vpad(&v);
    CHECK(scePadRead(0, 0, d) == 32);
}

static void press(int pad, unsigned dev, unsigned code, int down, unsigned buttons, double waitMs)
{
    const IcoPressEvent e = {pad, dev, code, down, buttons, waitMs};

    ico_press_count_event(&c, &e, ico_input_pad_reads(0), ico_input_pad_seen());
}

static const char *block(void)
{
    t[0] = '\0';
    CHECK(ico_press_count_block(&c, ico_input_pad_reads(0), ico_input_pad_seen(), t, sizeof t) ==
          (int)strlen(t));
    return t;
}

static void want(const char *text)
{
    if (strcmp(block(), text) != 0) {
        printf("FAIL got:  %s\n     want: %s\n", t, text);
        failures++;
    }
}

static void test_ends(void)
{
    /* ten taps of a controller's Cross within a pump, none sampled */
    for (int i = 0; i < 10; i++) {
        press(1, 3, 0, 1, ICO_PAD_CROSS, 34.4);
        press(1, 3, 0, 0, ICO_PAD_CROSS, -1.0);
        read_pad(0);
        read_pad(0);
    }
    want("10 presses arrived (keyboard 0, controllers 10); of 10 on player 1's buttons the game "
         "took 0, 0 of them let go before its next read; lost between two reads: 10 on a "
         "controller, 0 keys; read past (a menu or a shortcut had them): 0; longest from the "
         "press to the program 34 ms; the controllers' hold: 0 left out behind others, 0 dropped");
    /* the same taps, each kept down for the game's next read: all taken */
    for (int i = 0; i < 10; i++) {
        press(1, 3, 0, 1, ICO_PAD_CROSS, 1.0);
        press(1, 3, 0, 0, ICO_PAD_CROSS, -1.0);
        read_pad(ICO_PAD_CROSS);
        read_pad(0);
    }
    want("10 presses arrived (keyboard 0, controllers 10); of 10 on player 1's buttons the game "
         "took 10, 10 of them let go before its next read; lost between two reads: 0 on a "
         "controller, 0 keys; read past (a menu or a shortcut had them): 0; longest from the "
         "press to the program 1 ms; the controllers' hold: 0 left out behind others, 0 dropped");
    /* a key held over reads; one held while a menu has the pad; a lost key */
    press(0, 0, 30, 1, ICO_PAD_START, 0.0);
    read_pad(ICO_PAD_START);
    read_pad(ICO_PAD_START);
    press(0, 0, 30, 0, 0, 0.0);
    press(0, 0, 31, 1, ICO_PAD_SQUARE, 0.0);
    read_pad(0);
    read_pad(0);
    press(0, 0, 31, 0, 0, 0.0);
    press(0, 0, 32, 1, ICO_PAD_CIRCLE, 0.0);
    press(0, 0, 32, 0, 0, 0.0);
    read_pad(0);
    read_pad(0);
    ico_press_count_hold(&c, 0, 2);
    want("3 presses arrived (keyboard 3, controllers 0); of 3 on player 1's buttons the game took "
         "1, 0 of them let go before its next read; lost between two reads: 0 on a controller, 1 "
         "keys; read past (a menu or a shortcut had them): 1; longest from the press to the "
         "program 0 ms; the controllers' hold: 0 left out behind others, 2 dropped");
    CHECK(block()[0] == '\0');
    ico_press_count_hold(&c, 3, 0); /* a block with nothing else in it */
    CHECK(strstr(block(), "0 presses arrived") == t && strstr(t, "3 left out") != NULL);
    /* a controller's button twice between two reads, given one after the other
       (pad_hold.h): two taken; the first alone given: the second lost */
    press(1, 3, 0, 1, ICO_PAD_CROSS, 0.0);
    press(1, 3, 0, 0, 0, 0.0);
    press(1, 3, 0, 1, ICO_PAD_CROSS, 0.0);
    read_pad(ICO_PAD_CROSS);
    ico_press_count_sample(&c, ico_input_pad_reads(0), ico_input_pad_seen());
    read_pad(0);
    ico_press_count_sample(&c, ico_input_pad_reads(0), ico_input_pad_seen());
    read_pad(ICO_PAD_CROSS);
    CHECK(strstr(block(), "of 2 on player 1's buttons the game took 2, 1 of them") != NULL);
    press(1, 3, 0, 0, 0, 0.0);
    read_pad(0);
    press(1, 3, 0, 1, ICO_PAD_CROSS, 0.0);
    press(1, 3, 0, 0, 0, 0.0);
    press(1, 3, 0, 1, ICO_PAD_CROSS, 0.0);
    press(1, 3, 0, 0, 0, 0.0);
    read_pad(ICO_PAD_CROSS);
    ico_press_count_sample(&c, ico_input_pad_reads(0), ico_input_pad_seen());
    read_pad(0);
    read_pad(0);
    CHECK(strstr(block(), "of 2 on player 1's buttons the game took 1, 1 of them") != NULL);
    CHECK(strstr(t, "lost between two reads: 1 on a controller") != NULL);
    /* a key's: lost, and the same key again at once: the second is not the first's */
    press(0, 0, 30, 1, ICO_PAD_CROSS, 0.0);
    press(0, 0, 30, 0, 0, 0.0);
    press(0, 0, 30, 1, ICO_PAD_CROSS, 0.0);
    read_pad(ICO_PAD_CROSS);
    CHECK(strstr(block(), "of 2 on player 1's buttons the game took 1, 0 of them") != NULL);
    CHECK(strstr(t, "0 on a controller, 1 keys") != NULL);
    press(0, 0, 30, 0, 0, 0.0);
    CHECK(block()[0] == '\0'); /* taken already: told once */
}

static void test_more(void)
{
    /* another player's controller, and a button bound to nothing */
    press(1, 4, 0, 1, 0, 0.0);
    press(1, 3, 9, 1, 0, 0.0);
    read_pad(0);
    press(1, 4, 0, 0, 0, 0.0);
    CHECK(strstr(block(), "2 presses arrived (keyboard 0, controllers 2); of 0 on") == t);
    /* let go in the next block: told there, though none arrived in it */
    press(1, 3, 1, 1, ICO_PAD_CIRCLE, 0.0);
    CHECK(strstr(block(), "1 presses arrived (keyboard 0, controllers 1); of 0 on") == t);
    press(1, 3, 1, 0, 0, 0.0);
    read_pad(0);
    read_pad(0);
    CHECK(strstr(block(), "0 presses arrived (keyboard 0, controllers 0); of 1 on") == t);
    /* past the room: arrived, not followed */
    for (unsigned k = 1; k <= ICO_PRESS_OPEN + 5u; k++) {
        press(0, 0, k, 1, ICO_PAD_UP, 0.0);
    }
    for (unsigned k = 1; k <= ICO_PRESS_OPEN + 5u; k++) {
        press(0, 0, k, 0, 0, 0.0);
    }
    read_pad(0);
    read_pad(0);
    CHECK(strstr(block(), "37 presses arrived (keyboard 37, controllers 0); of 32 on") == t);
    CHECK(strstr(t, "0 on a controller, 32 keys") != NULL);
}

static void test_buttons(void)
{
    static IcoBindings b;

    b.keyboard = b.gamepad = 1;
    b.gp[ICO_T_CROSS][0] = ICO_GP_SOUTH;
    b.gp[ICO_T_L1][2] = ICO_GP_SOUTH;
    b.gp[ICO_T_HINT][0] = ICO_GP_EAST; /* an action, no button */
    b.kb[ICO_T_START][1] = 40;
    CHECK(ico_press_count_buttons(&b, 1, ICO_GP_SOUTH) == (ICO_PAD_CROSS | ICO_PAD_L1));
    CHECK(ico_press_count_buttons(&b, 1, ICO_GP_EAST) == 0);
    CHECK(ico_press_count_buttons(&b, 1, 0) == 0);
    CHECK(ico_press_count_buttons(&b, 0, 40) == ICO_PAD_START);
    b.kb2[ICO_T_CROSS][0] = 40; /* player 2's too: hers while the switch is on */
    CHECK(ico_press_count_buttons(&b, 0, 40) == ICO_PAD_START);
    b.keyboard_p2 = 1;
    CHECK(ico_press_count_buttons(&b, 0, 40) == 0);
    b.gamepad = 0;
    CHECK(ico_press_count_buttons(&b, 1, ICO_GP_SOUTH) == 0);
}

int main(void)
{
    static unsigned char dma[256] __attribute__((aligned(64)));

    CHECK(scePadInit(0) == 1);
    CHECK(scePadPortOpen(0, 0, dma) == 1);
    ico_input_set_live(1);
    read_pad(0);
    test_ends();
    test_more();
    test_buttons();
    printf("press_count_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
