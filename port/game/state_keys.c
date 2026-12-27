/*
 * port/game/state_keys.c
 *
 * The Load state shortcut's way back (state_keys.h).
 */
#include "state_keys.h"

#include <stddef.h>

IcoStateKeyDoes ico_state_load_key_does(const IcoStateBack *b, int held, double now_ms)
{
    if (b->acted && now_ms - b->last_acted < ICO_STATE_KEY_GAP_MS) {
        return ICO_STATE_KEY_NOTHING;
    }
    return b->open && held ? ICO_STATE_KEY_GOES_BACK : ICO_STATE_KEY_LOADS;
}

void ico_state_back_opened(IcoStateBack *b, int checkpoint, int stage, double now_ms)
{
    b->open = 1;
    b->checkpoint = checkpoint;
    b->stage = checkpoint ? 0 : stage;
    b->switched = 0;
    b->since = now_ms;
    b->acted = 1;
    b->last_acted = now_ms;
}

void ico_state_back_taken(IcoStateBack *b, double now_ms)
{
    b->open = 0;
    b->acted = 1;
    b->last_acted = now_ms;
}

void ico_state_back_close(IcoStateBack *b)
{
    b->open = 0;
}

const char *ico_state_back_step(IcoStateBack *b, const IcoStateBackSeen *in)
{
    const char *why = NULL;

    if (!b->open) {
        return NULL;
    }
    if (!b->checkpoint) {
        if (!in->paused) {
            why = "the game went on from the load";
        } else if (in->stage != b->stage || in->stage_switch) {
            why = "the game left the loaded room";
        }
    } else if (b->stage == 0) {
        /* the checkpoint's room is still loading: it stands once its change
           was seen and is over, and a press there could go back */
        if (in->stage_switch) {
            b->switched = 1;
        }
        if (b->switched && !in->stage_switch && !in->refused && in->stage > in->stage_title) {
            b->stage = in->stage;
            b->since = in->now_ms;
        } else if (in->now_ms - b->since > ICO_STATE_BACK_ROOM_MS) {
            why = "the checkpoint's room did not come";
        }
    } else if (in->stage != b->stage || in->stage_switch) {
        why = "the game left the loaded room";
    } else if (in->now_ms - b->since > ICO_STATE_BACK_MS) {
        why = "its time ran out";
    }
    if (why != NULL) {
        b->open = 0;
    }
    return why;
}

IcoStateWay ico_state_back_way(const IcoStateBack *b, int refused)
{
    if (!b->open) {
        return ICO_STATE_WAY_NONE;
    }
    return refused || (b->checkpoint && b->stage == 0) ? ICO_STATE_WAY_COMING : ICO_STATE_WAY_OPEN;
}
