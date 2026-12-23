/* port/platform/diag_patience.c: the render thread's picture and an OpenGL
   driver that is slow and alive, in the watchdog (diag_patience.h). */
#include "diag_patience.h"

#include <stddef.h>

#include "diag_host.h"

static const IcoDiagPatience *volatile fns;

void ico_diag_set_driver_patience(const IcoDiagPatience *p)
{
    fns = p;
}

/* the total for a picture, 0 without evidence of such a driver */
static double given(double hang_s)
{
    const IcoDiagPatience *f = fns;
    const double s = f != NULL && f->give != NULL ? f->give(hang_s) : 0.0;
    if (!(s > hang_s)) {
        return 0.0;
    }
    return s > ICO_PATIENCE_TOTAL * hang_s ? s : ICO_PATIENCE_TOTAL * hang_s;
}

static int device_lost(void)
{
    const IcoDiagPatience *f = fns;
    return f != NULL && f->lost != NULL && f->lost();
}

static void withdraw(DiagPatience *p, void (*note)(int on))
{
    if (!p->provisional) {
        return;
    }
    p->provisional = 0;
    if (device_lost()) {
        ico_diag_log("ico_pc: watchdog: the call into the graphics driver ended because the "
                     "graphics backend gave the device up: the loss noted stays");
    } else if (note != NULL) {
        note(0);
    }
}

/* the lines and the note, by the time no call has come back */
static double standing(DiagPatience *p, const DiagPicturePoll *in, int hung, void (*note)(int on))
{
    const IcoDiagPatience *f = fns;
    double back_s;
    const int due = ico_patience_step(&p->w, p->silent_s, p->hang_s, &back_s);
    if (due && !hung) {
        ico_diag_log("ico_pc: watchdog: the graphics driver has been inside one call of picture "
                     "%llu for %.0f s; %s, so the time alone is no hang; waiting (the picture has "
                     "until %.0f s)",
                     in->seq, p->silent_s,
                     f != NULL && f->late != NULL && f->late()
                         ? "this device compiles a program at its first draw"
                         : "a wait longer than the limit came back a short while ago",
                     p->give_s);
        if (!p->provisional && note != NULL) {
            p->provisional = 1;
            note(1);
        }
    }
    if (back_s > 0.0 && !device_lost()) {
        if (f != NULL && f->back != NULL) {
            f->back(back_s);
        }
        ico_diag_log("ico_pc: watchdog: the graphics driver came back after %.1f s in one call; "
                     "the game goes on",
                     back_s);
    }
    if (p->silent_s < p->hang_s && !hung) {
        withdraw(p, note);
    }
    return back_s;
}

DiagPictureSays diag_patience_picture(DiagPatience *p, const DiagPicturePoll *in,
                                      void (*note)(int on))
{
    const IcoDiagPatience *f = fns;
    const unsigned long long n = f != NULL && f->returns != NULL ? f->returns() : 0;
    const int same = in->seq != 0 && in->seq > in->done && in->seq == p->seq;
    const int came = n != p->returns;
    DiagPictureSays s = {0};
    p->hang_s = in->hang_s;
    p->give_s = in->hang_s > 0.0 ? given(in->hang_s) : 0.0;
    p->open = in->seq != 0;
    if (!same || came || in->mark != p->mark || in->creating) {
        p->silent_s = 0.0;
    } else if (in->counted && in->dt_s > 0.0) {
        p->silent_s += in->dt_s;
    }
    p->returns = n;
    p->seq = in->seq;
    p->mark = in->mark;
    s.limit_s = p->give_s > 0.0 ? p->give_s : in->hang_s;
    s.hung = ico_render_hang_step(&p->picture, s.limit_s, in->seq, in->done, in->mark, in->creating,
                                  in->dt_s, in->counted);
    s.counted_s = p->picture.w.counted_s;
    if (p->give_s > 0.0) {
        s.back_s = standing(p, in, s.hung, note);
        s.alive = same && came && !s.hung && s.counted_s < s.limit_s;
    } else {
        p->w.last_s = p->silent_s;
        p->w.said = 0;
        if (!s.hung && p->silent_s < p->hang_s) {
            withdraw(p, note);
        }
    }
    return s;
}

double diag_patience_tick_limit(const DiagPatience *p, unsigned int limit_s)
{
    return ico_patience_tick_limit_s((double)limit_s, p->give_s, p->hang_s, p->open);
}

double diag_patience_start(const DiagPatience *p, double start, double now, int moved)
{
    return moved && p->give_s > 0.0 ? now : start;
}

double diag_patience_call(DiagPatience *p, double hang_s, double dt_s, int counted, int *inside)
{
    const IcoDiagPatience *f = fns;
    const unsigned long long id = f != NULL && f->call != NULL ? f->call() : 0;
    const double s = given(hang_s);
    /* the call's own fence wait gives up at the driver's time, in order; this
       is for a call that does not return at all */
    const double limit = hang_s > 0.0 ? (s > 0.0 ? s : hang_s) + hang_s : 0.0;
    *inside = id != 0;
    return ico_gpu_hang_step(&p->call, limit, id, id != 0 ? id - 1 : 0, dt_s, counted)
               ? p->call.counted_s
               : 0.0;
}
