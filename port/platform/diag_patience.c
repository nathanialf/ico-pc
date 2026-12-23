/* port/platform/diag_patience.c: an OpenGL driver that is slow and alive, in
   the watchdog (diag_patience.h). */
#include "diag_patience.h"

#include <stddef.h>

#include "diag_host.h"

static double (*volatile give_fn)(double hang_s);
static void (*volatile back_fn)(double s);
static unsigned long long (*volatile call_fn)(void);
static unsigned long long (*volatile returns_fn)(void);

void ico_diag_set_driver_patience(const IcoDiagPatience *p)
{
    give_fn = p != NULL ? p->give : NULL;
    back_fn = p != NULL ? p->back : NULL;
    call_fn = p != NULL ? p->call : NULL;
    returns_fn = p != NULL ? p->returns : NULL;
}

static double given(double hang_s)
{
    double (*give)(double) = give_fn;
    const double s = give != NULL ? give(hang_s) : 0.0;
    return s > hang_s ? s : 0.0;
}

double diag_patience_limit(DiagPatience *p, double hang_s, int picture_open)
{
    p->hang_s = hang_s;
    p->give_s = given(hang_s);
    p->open = picture_open;
    return p->give_s > 0.0 ? p->give_s : hang_s;
}

double diag_patience_step(DiagPatience *p, double counted_s, double limit_s, unsigned long long seq,
                          int hung, void (*note)(int on))
{
    void (*back)(double) = back_fn;
    double back_s;
    int due;
    if (!(p->give_s > 0.0) && !p->provisional) {
        p->w.last_s = counted_s; /* the hang limit's own watch */
        p->w.said = 0;
        return 0.0;
    }
    due = ico_patience_step(&p->w, counted_s, p->hang_s, &back_s);
    if (due && !hung) {
        ico_diag_log("ico_pc: watchdog: the graphics driver has been inside picture %llu for %.0f "
                     "s; this driver is known to be slow and alive (it compiles a program at its "
                     "first draw), so the time alone is no hang; waiting (until %.0f s)",
                     seq, counted_s, limit_s);
        if (!p->provisional && note != NULL) {
            p->provisional = 1;
            note(1);
        }
    }
    if (back_s > 0.0) {
        if (back != NULL) {
            back(back_s);
        }
        ico_diag_log("ico_pc: watchdog: the graphics driver came back after %.1f s in one "
                     "picture; the game goes on",
                     back_s);
    }
    if (p->provisional && counted_s < p->hang_s && !hung) {
        p->provisional = 0;
        if (note != NULL) {
            note(0);
        }
    }
    return back_s;
}

unsigned diag_patience_mark(DiagPatience *p, unsigned long long seq, int *moved)
{
    unsigned long long (*returns)(void) = returns_fn;
    const unsigned long long n = returns != NULL ? returns() : 0;
    *moved = seq != 0 && seq == p->returns_seq && n != p->returns;
    p->returns = n;
    p->returns_seq = seq;
    return (unsigned)n;
}

double diag_patience_tick_limit(const DiagPatience *p, unsigned int limit_s)
{
    return ico_patience_tick_limit_s((double)limit_s, p->give_s, p->hang_s, p->open);
}

double diag_patience_call(DiagPatience *p, double hang_s, double dt_s, int counted, int *inside)
{
    unsigned long long (*call)(void) = call_fn;
    const unsigned long long id = call != NULL ? call() : 0;
    const double s = given(hang_s);
    /* the call's own fence wait gives up at the driver's time, in order; this
       is for a call that does not return at all */
    const double limit = hang_s > 0.0 ? (s > 0.0 ? s : hang_s) + hang_s : 0.0;
    *inside = id != 0;
    return ico_gpu_hang_step(&p->call, limit, id, id != 0 ? id - 1 : 0, dt_s, counted)
               ? p->call.counted_s
               : 0.0;
}
