/*
 * port/game/state_keys.h
 *
 * The Load state shortcut's way back: when a press loads and when it goes
 * back to the moment the last such load replaced.  Decisions only, no game
 * and no memory (state_kept.inc holds the moment; ctest state_keys).
 *
 * The rule: the way back is open from a load by the shortcut until the game
 * goes on from it.  A state comes back on the pause menu it was saved on, so
 * that is until the player leaves the pause: nobody who loads again to try a
 * hard part once more is still paused where the last load put them, so a
 * repeated load stays one press and never goes back by accident.  A state
 * that continues from its checkpoint instead comes back in play, after a
 * room change: the way back is open for ICO_STATE_BACK_MS from the first
 * moment the room stands and a load is not refused there (a load in play of such a state asks for the pause
 * first in any case).
 */
#ifndef ICO_GAME_STATE_KEYS_H
#define ICO_GAME_STATE_KEYS_H

#include "state.h" /* IcoStateWay */

#ifdef __cplusplus
extern "C" {
#endif

/* the way back after a load that continued from a checkpoint */
#define ICO_STATE_BACK_MS 10000.0
/* such a load whose room never stands */
#define ICO_STATE_BACK_ROOM_MS 60000.0
/* a second press sooner than this after a load or a way back is the first
   one's bounce: neither loads nor goes back */
#define ICO_STATE_KEY_GAP_MS 600.0

typedef struct IcoStateBack {
    int open;
    int checkpoint;    /* the load continued from its checkpoint */
    int stage;         /* the loaded room (0: not standing yet) */
    int switched;      /* a checkpoint's: its room change was seen under way */
    double since;      /* the load; then, of a checkpoint's, its room's first moment */
    int acted;         /* a load or a way back was made */
    double last_acted; /* when */
} IcoStateBack;

/* What a poll sees */
typedef struct IcoStateBackSeen {
    int paused;       /* systemStatus[5] */
    int stage;        /* stage_no */
    int stage_title;  /* the disc's title stage */
    int stage_switch; /* systemStatus[6] */
    int refused;      /* a load made now would be (state_rules.h ico_state_conditions) */
    double now_ms;
} IcoStateBackSeen;

typedef enum IcoStateKeyDoes {
    ICO_STATE_KEY_LOADS,
    ICO_STATE_KEY_GOES_BACK,
    ICO_STATE_KEY_NOTHING /* a bounce */
} IcoStateKeyDoes;

/* A press of the Load state shortcut now; held: the moment is in memory */
IcoStateKeyDoes ico_state_load_key_does(const IcoStateBack *b, int held, double now_ms);
/* A load by the shortcut (checkpoint: it continues from one) put the game in
   room stage: the way back opens */
void ico_state_back_opened(IcoStateBack *b, int checkpoint, int stage, double now_ms);
/* The way back was taken */
void ico_state_back_taken(IcoStateBack *b, double now_ms);
/* Any other end (another load): closed */
void ico_state_back_close(IcoStateBack *b);
/* Once a poll: NULL, or why the way back closed at this one */
const char *ico_state_back_step(IcoStateBack *b, const IcoStateBackSeen *in);
/* What a press does now, the moment being in memory: goes back, or cannot
   yet (refused: as IcoStateBackSeen's) */
IcoStateWay ico_state_back_way(const IcoStateBack *b, int refused);

#ifdef __cplusplus
}
#endif

#endif /* ICO_GAME_STATE_KEYS_H */
