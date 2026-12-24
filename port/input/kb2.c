/*
 * port/input/kb2.c
 *
 * The keyboard's second player (input.h, IcoBindings keyboard_p2, kb2,
 * walk2): Yorda's keys on the keyboard Ico's player uses. The game's own
 * two-player mode (Settings > Gameplay > Players 2) reads Yorda's pad from
 * libpad port 1; the device layer (input_sdl.c) fills that port from the
 * second controller and, with the switch on, from these keys too. Plain C,
 * no SDL, so the tests link it.
 *
 * Yorda's rows are the inputs the game reads from her pad (the list and the
 * game's sites are in docs/port/INPUT.md): the left stick, a walk key (the
 * stick at walk_scale, as Ico's walk key: the game walks a stick held under
 * 0.99, girl_act.c subGirlControl's walk timer), Cross, Circle, Triangle,
 * Square and R1. The table holds a row for every target (a hand-written
 * [input.kb2] line may name any), stepped as Ico's keyboard rows are.
 */
#include <stdio.h>
#include <string.h>
#include "input.h"
#include "trigger_stages.h" /* ico_trigger_stages_merge */

const int ico_kb2_rows[ICO_KB2_ROWS] = {
    ICO_T_LSTICK_UP, ICO_T_LSTICK_DOWN, ICO_T_LSTICK_LEFT, ICO_T_LSTICK_RIGHT, ICO_KB2_WALK,
    ICO_T_CROSS,     ICO_T_CIRCLE,      ICO_T_TRIANGLE,    ICO_T_SQUARE,       ICO_T_R1};

unsigned char *ico_kb2_row(IcoBindings *b, int row)
{
    if (row == ICO_KB2_WALK) {
        return b->walk2;
    }
    return row >= 0 && row < ICO_T_COUNT ? b->kb2[row] : NULL;
}

int ico_kb2_count(const IcoBindings *b)
{
    int t, i, n = 0;

    for (t = 0; t <= ICO_KB2_WALK; t++) {
        const unsigned char *row = ico_kb2_row((IcoBindings *)b, t);

        for (i = 0; i < ICO_BIND_MAX; i++) {
            n += row[i] != 0;
        }
    }
    return n;
}

int ico_kb2_assign(IcoBindings *b, int row, int kind, int code)
{
    unsigned char *dst = ico_kb2_row(b, row);

    if (dst == NULL || kind != ICO_SRC_KEY || code <= 0 || code >= ICO_KEY_COUNT) {
        return -1;
    }
    /* one key, one action among Yorda's rows (her table has no defaults to
       keep whole, so the row that held the key is left without it) */
    (void)ico_kb2_release(b, code);
    memset(dst, 0, ICO_BIND_MAX);
    dst[0] = (unsigned char)code;
    return 0;
}

int ico_kb2_row_read(int row)
{
    int i;

    if (row >= ICO_T_UP && row <= ICO_T_LEFT) {
        return 1;
    }
    for (i = 0; i < ICO_KB2_ROWS; i++) {
        if (ico_kb2_rows[i] == row) {
            return 1;
        }
    }
    return 0;
}

int ico_kb2_release(IcoBindings *b, int code)
{
    int t, i, o, n = 0;

    if (code <= 0 || code >= ICO_KEY_COUNT) {
        return 0;
    }
    for (t = 0; t <= ICO_KB2_WALK; t++) {
        unsigned char *r = ico_kb2_row(b, t);

        for (i = o = 0; i < ICO_BIND_MAX; i++) {
            if (r[i] == code) {
                n++;
            } else {
                r[o++] = r[i];
            }
        }
        while (o < ICO_BIND_MAX) {
            r[o++] = 0;
        }
    }
    return n;
}

void ico_kb2_clear(IcoBindings *b, int row)
{
    unsigned char *r = ico_kb2_row(b, row);

    if (r != NULL) {
        memset(r, 0, ICO_BIND_MAX);
    }
}

void ico_kb2_clear_all(IcoBindings *b)
{
    memset(b->kb2, 0, sizeof(b->kb2));
    memset(b->walk2, 0, sizeof(b->walk2));
}

void ico_kb2_mask(const IcoBindings *b, unsigned char *key)
{
    int t, i;

    if (!b->keyboard_p2) {
        return;
    }
    for (t = 0; t <= ICO_KB2_WALK; t++) {
        const unsigned char *row = ico_kb2_row((IcoBindings *)b, t);

        for (i = 0; i < ICO_BIND_MAX; i++) {
            if (row[i] != 0 && row[i] < ICO_KEY_COUNT) {
                key[row[i]] = 0;
            }
        }
    }
}

void ico_input_raw_merge_pad(IcoInputRaw *merged, const IcoInputRaw *pad)
{
    int j;

    merged->gamepads++;
    for (j = 1; j < ICO_GP_BUTTONS; j++) {
        if (pad->gp[j] > merged->gp[j]) {
            merged->gp[j] = pad->gp[j];
        }
    }
    for (j = 0; j < 4; j++) {
        if (pad->axis[j] * pad->axis[j] > merged->axis[j] * merged->axis[j]) {
            merged->axis[j] = pad->axis[j];
        }
    }
    ico_trigger_stages_merge(merged, pad);
    merged->dir |= pad->dir;
    merged->dir_set |= pad->dir_set;
}

void ico_kb2_player1_raw(const IcoBindings *b, const IcoInputRaw *merged, const IcoInputRaw *slot0,
                         IcoInputRaw *out)
{
    *out = *merged;
    ico_kb2_mask(b, out->key); /* Yorda's keys are hers while the switch is on */
    /* the first controller alone: its buttons, triggers, sticks and its
       triggers' stages; the other slots' reach the merged snapshot only */
    memcpy(out->gp, slot0->gp, sizeof(out->gp));
    memcpy(out->axis, slot0->axis, sizeof(out->axis));
    memcpy(out->stage, slot0->stage, sizeof(out->stage));
    out->dir = slot0->dir;
    out->dir_set = slot0->dir_set;
}

void ico_kb2_player2(const IcoBindings *b, const IcoInputRaw *pad, const unsigned char *key,
                     IcoVirtualPad *out)
{
    IcoBindings p2 = *b;
    IcoInputRaw raw;

    /* the second controller alone, through Ico's gamepad table (the device
       layer's player 2 before the switch: keyboard and mouse off) */
    memset(&raw, 0, sizeof(raw));
    memcpy(raw.gp, pad->gp, sizeof(raw.gp));
    memcpy(raw.axis, pad->axis, sizeof(raw.axis));
    memcpy(raw.stage, pad->stage, sizeof(raw.stage)); /* its triggers' stages */
    raw.dir = pad->dir;
    raw.dir_set = pad->dir_set;
    raw.gamepads = pad->gamepads;
    raw.dt = pad->dt;
    p2.keyboard = 0;
    p2.mouse_on = 0;
    ico_bindings_step(&p2, &raw, out);
    if (b->keyboard_p2 && key != NULL) {
        IcoVirtualPad kv;

        /* Yorda's keys as a keyboard's rows: no gamepad, no mouse, her walk
           keys at the shared walk_scale */
        p2 = *b;
        memcpy(p2.kb, b->kb2, sizeof(p2.kb));
        memcpy(p2.walk, b->walk2, sizeof(p2.walk));
        p2.keyboard = 1;
        p2.mouse_on = 0;
        p2.gamepad = 0;
        memset(&raw, 0, sizeof(raw));
        memcpy(raw.key, key, sizeof(raw.key));
        raw.dt = pad->dt;
        ico_bindings_step(&p2, &raw, &kv);
        ico_vpad_merge(out, &kv);
    }
}

static unsigned int s_changes;
static int s_was = -1; /* on | keys << 1 | present << 2 | pad << 3; -1 before the first */

int ico_kb2_port1_present(const IcoBindings *b, int second_pad)
{
    const int keys = ico_kb2_count(b);
    const int on = b->keyboard_p2 != 0;
    const int present = second_pad || (on && keys > 0);
    const int now = on | (keys > 0) << 1 | present << 2 | (second_pad != 0) << 3;

    if (now != s_was) {
        /* the first answer is logged only when the switch is on or a
           second controller is there: an ordinary start writes nothing */
        if (s_was >= 0 || on || second_pad) {
            char what[48];

            if (!on) {
                snprintf(what, sizeof(what), "off");
            } else if (keys > 0) {
                snprintf(what, sizeof(what), "on, %d key%s for Yorda", keys, keys == 1 ? "" : "s");
            } else {
                snprintf(what, sizeof(what), "on, no keys for Yorda");
            }
            fprintf(stderr, "input: keyboard for player 2: %s, port 1 %s%s\n", what,
                    present ? "connected" : "not connected",
                    !present     ? ""
                    : second_pad ? (on && keys > 0 ? " (second controller and keys)"
                                                   : " (second controller)")
                                 : " (keys)");
            s_changes++;
        }
        s_was = now;
    }
    return present;
}

unsigned int ico_kb2_changes(void)
{
    return s_changes;
}
