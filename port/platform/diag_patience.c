/* port/platform/diag_patience.c: an OpenGL driver's time for one picture, in
   the watchdog (diag_patience.h). */
#include "diag_patience.h"

#include <stddef.h>

#include "diag_host.h"

static double (*volatile give_fn)(double hang_s);
static void (*volatile back_fn)(double s);

void ico_diag_set_driver_patience(double (*give)(double hang_s), void (*back)(double s))
{
    give_fn = give;
    back_fn = back;
}

double diag_patience_limit(DiagPatience *p, double hang_s, int picture_open)
{
    double (*give)(double) = give_fn;
    p->hang_s = hang_s;
    p->give_s = give != NULL ? give(hang_s) : 0.0;
    p->open = picture_open;
    return p->give_s > hang_s ? p->give_s : hang_s;
}

double diag_patience_step(DiagPatience *p, double counted_s, double limit_s, unsigned long long seq,
                          int hung)
{
    void (*back)(double) = back_fn;
    double back_s;
    int due;
    if (!(p->give_s > 0.0)) {
        return 0.0;
    }
    due = ico_patience_step(&p->w, counted_s, p->hang_s, &back_s);
    if (due && !hung) {
        ico_diag_log("ico_pc: watchdog: the graphics driver has been inside picture %llu for %.0f "
                     "s; an OpenGL driver may be compiling a program at its first draw, so the "
                     "time alone is no hang; waiting (until %.0f s)",
                     seq, counted_s, limit_s);
    }
    if (back_s > 0.0) {
        double (*give)(double) = give_fn;
        if (back != NULL) {
            back(back_s);
        }
        ico_diag_log("ico_pc: watchdog: the graphics driver came back after %.1f s in one "
                     "picture; the game goes on (a picture may take %.0f s from here)",
                     back_s, give != NULL ? give(p->hang_s) : p->hang_s);
    }
    return back_s;
}

double diag_patience_tick_limit(const DiagPatience *p, unsigned int limit_s)
{
    return ico_patience_tick_limit_s((double)limit_s, p->give_s, p->hang_s, p->open);
}
