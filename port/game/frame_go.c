/*
 * port/game/frame_go.c
 *
 * The calls main.c's scheduler hands a closed frame's picture on through
 * (rd.h rd_frame_go: the next frame is open).  Each takes the place of a
 * call the scheduler made before, with the same arguments: the scheduler is
 * a thread's own function, so every save state holds a frame of it, and an
 * Android state resumes exactly only where its code is the saving
 * version's (port/state_legacy/README.md).
 */
#include "GsBase.h"
#include "Matrix.h"
#ifdef ICO_RD
#include "rd.h"
#endif

void ico_frame_go_pop(void);
void ico_frame_go_update(int n);

static void frame_go(void)
{
#ifdef ICO_RD
    rd_frame_go();
#endif
}

/* scheduler: after gsb_UpdateGSSystem, the VU0 registers back */
void ico_frame_go_pop(void)
{
    _PopVu0Registers();
    frame_go();
}

/* scheduler_jun26, which keeps no VU0 registers */
void ico_frame_go_update(int n)
{
    gsb_UpdateGSSystem(n);
    frame_go();
}
