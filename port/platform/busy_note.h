/*
 * port/platform/busy_note.h
 *
 * What the program did since the last vsync that takes the processors for a
 * while on any machine, for the sound output's period (audio_host.h
 * ico_audio_host_set_busy): the start until the first stage is up, a stage's
 * load, graphics pipelines made.  From values the host loop has at hand.
 *
 * Header only: the rule is tested on its own (audio_follow_test).
 */
#ifndef PORT_PLATFORM_BUSY_NOTE_H
#define PORT_PLATFORM_BUSY_NOTE_H

#include "../audio/audio_host.h"

typedef struct IcoBusyNote {
    int up;    /* a stage has been up */
    int stage; /* at the last look */
    unsigned pipelines;
} IcoBusyNote;

/* stage: the game's stage_no (0: none yet); changing: its stage-change flag
   (systemStatus[6]: set as a stage is left, cleared once the next is up);
   pipelines: made so far (it starts again from 0 with a new renderer).
   The bits of this look. */
static inline unsigned ico_busy_note(IcoBusyNote *b, int stage, int changing, unsigned pipelines)
{
    unsigned what = 0;

    if (stage > 0 && !changing) {
        b->up = 1;
    }
    if (!b->up) {
        what |= ICO_AUDIO_BUSY_START;
    } else if (changing || stage != b->stage) {
        what |= ICO_AUDIO_BUSY_LOAD;
    }
    if (pipelines != b->pipelines) {
        what |= ICO_AUDIO_BUSY_PIPELINES;
    }
    b->stage = stage;
    b->pipelines = pipelines;
    return what;
}

#endif
