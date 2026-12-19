/*
 * port/audio/pause_hold.h
 *
 * Who holds the game's sound output paused (out_sdl.c
 * ico_audio_sdl_pause_for).  Two parts of the program pause it for
 * reasons of their own: the Android lifecycle while the app is in the
 * background (window_host.c lc_audio_pause), and a change of graphics
 * while its screen is up (start_music_host.c
 * start_music_host_change_begin, _end).  Each used to pause and resume the
 * device itself, so the one that ended first started the game's sound
 * under the other: back from the background in the middle of a change the
 * game's sound played over "Changing the graphics", and a change that
 * ended in the background played it there.  Now each holder has a bit;
 * the output is paused while any is set and resumed when the last is
 * given back.
 *
 * Header only, no SDL: the rule is tested on its own (audio_queue_test).
 */
#ifndef PORT_AUDIO_PAUSE_HOLD_H
#define PORT_AUDIO_PAUSE_HOLD_H

/* the holders (bits) */
#define ICO_AUDIO_PAUSE_APP 1u    /* the app's lifecycle, and every older caller */
#define ICO_AUDIO_PAUSE_CHANGE 2u /* a change of graphics */

/* what a call does to the device */
#define ICO_PAUSE_HOLD_PAUSE 1   /* pause it (again: pausing twice is harmless) */
#define ICO_PAUSE_HOLD_RESUME 0  /* resume it: no holder is left */
#define ICO_PAUSE_HOLD_KEPT (-1) /* a hold given back while another stands: nothing */

/* who takes (paused not 0) or gives back its hold in *holders; any thread.
   A hold given back that was never taken resumes too when none stands (a
   resume without a pause empties the queue, as before). */
static inline int ico_pause_hold_apply(volatile unsigned *holders, unsigned who, int paused)
{
    if (paused) {
        (void)__atomic_or_fetch(holders, who, __ATOMIC_ACQ_REL);
        return ICO_PAUSE_HOLD_PAUSE;
    }
    return __atomic_and_fetch(holders, ~who, __ATOMIC_ACQ_REL) == 0u ? ICO_PAUSE_HOLD_RESUME
                                                                     : ICO_PAUSE_HOLD_KEPT;
}

/* a holder set's words for the log */
static inline const char *ico_pause_hold_name(unsigned holders)
{
    return holders == ICO_AUDIO_PAUSE_APP      ? "the app in the background"
           : holders == ICO_AUDIO_PAUSE_CHANGE ? "the change of graphics"
           : holders == 0u                     ? "nothing"
                                               : "more than one holder";
}

#endif /* PORT_AUDIO_PAUSE_HOLD_H */
