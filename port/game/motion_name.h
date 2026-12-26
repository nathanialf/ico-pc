/*
 * port/game/motion_name.h
 *
 * A motion's name for the screen and the log.  The game's table spells it in
 * the encoding of its makers' files, EUC-JP: ASCII but for a few full-width
 * signs typed among it ("GIRL RUN" with a full-width bracket, "BOY ATTACK"
 * with a full-width 3), which are no UTF-8.  Those are shown as the ASCII
 * signs they stand for; the table itself is not changed (the port looks
 * motions up in it by its own bytes).
 */
#ifndef ICO_GAME_MOTION_NAME_H
#define ICO_GAME_MOTION_NAME_H

#include <stddef.h>

/* name into out as ASCII: full-width digits, letters, brackets, space and
   the usual signs as their ASCII ones, a run of any other bytes as one
   space, none at either end.  Returns the length */
size_t motion_name_ascii(char *out, size_t cap, const char *name);

#endif
