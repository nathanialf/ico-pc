/* diag_patience_test: the watchdog's judgement of a picture on a clock of the
 * test's own (diag_patience.h; issue 243), polls of half a second under the
 * hang limit of 15 s:
 *   - a driver without evidence of being slow (every phone and PC): the
 *     picture ends at 15 s, whether its calls come back or not;
 *   - with it: a burst of returning calls of 15.7 s, as a Chromebook sent 190
 *     textures, is no hang and keeps the main thread's limit away; an endless
 *     train of calls that each take 1.5 s and return ends at 60 s; so does
 *     one call that never returns, with the loss noted at 15 s; evidence of a
 *     longer wait stretches the total to its time;
 *   - a call that came back takes the note back, once, tells its length, and
 *     begins the count for the next; one that ended because the backend gave
 *     the device up keeps the note and is no evidence;
 *   - a note does not outlast the picture (another watch took over, the
 *     render thread's count gone);
 *   - several first draws in one picture are each progress, and pipelines
 *     finished before the first Main tick move its limit on;
 *   - a first draw's call that never returns ends at the driver's time and
 *     the hang limit together;
 *   - the lines name the evidence there is. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "diag_host.h"
#include "diag_patience.h"

static int fails;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static char logged[8192];

void ico_diag_log(const char *fmt, ...)
{
    va_list ap;
    const size_t n = strlen(logged);
    va_start(ap, fmt);
    vsnprintf(logged + n, sizeof logged - n, fmt, ap);
    va_end(ap);
}

static double f_give, f_back;
static unsigned long long f_call, f_returns;
static int f_lost, f_late, f_noted, f_taken;

static double give(double hang)
{
    (void)hang;
    return f_give;
}

static void back(double s)
{
    f_back = s;
}

static unsigned long long call(void)
{
    return f_call;
}

static unsigned long long returns(void)
{
    return f_returns;
}

static int lost(void)
{
    return f_lost;
}

static int late(void)
{
    return f_late;
}

static void note(int on)
{
    if (on) {
        f_noted++;
    } else {
        f_taken++;
    }
}

static DiagPatience p;
static const IcoDiagPatience k = {give, back, call, returns, lost, late};

static void fresh(double g)
{
    memset(&p, 0, sizeof p);
    f_give = g;
    f_back = 0.0;
    f_call = f_returns = 0;
    f_lost = f_noted = f_taken = 0;
    f_late = 1;
    logged[0] = '\0';
    ico_diag_set_driver_patience(&k);
}

static DiagPictureSays poll(unsigned long long seq, unsigned mark)
{
    const DiagPicturePoll in = {15.0, seq, seq != 0 ? seq - 1 : 9, mark, 0, 0.5, 1};
    return diag_patience_picture(&p, &in, note);
}

/* picture 5 with a call that returns every every_s (0: none), until it hangs
   or total_s are over: the time it hung at, 0 when it did not */
static double run(double every_s, double total_s, int *alive)
{
    double since = 0.0;
    int a = 0;
    for (double t = 0.0; t <= total_s; t += 0.5) {
        if (every_s > 0.0 && since >= every_s) {
            f_returns++;
            since = 0.0;
        }
        const DiagPictureSays s = poll(5, 1);
        a += s.alive;
        if (s.hung) {
            CHECK(fabs(s.limit_s - s.counted_s) < 0.6);
            return s.counted_s;
        }
        since += 0.5;
    }
    if (alive != NULL) {
        *alive = a;
    }
    return 0.0;
}

int main(void)
{
    int alive = 0;
    /* no evidence */
    fresh(0.0);
    CHECK(run(1.5, 300.0, NULL) == 15.0);
    CHECK(f_noted == 0 && logged[0] == '\0');
    fresh(0.0);
    CHECK(run(0.0, 300.0, NULL) == 15.0);
    fresh(0.0);
    ico_diag_set_driver_patience(NULL); /* the other graphics APIs' */
    CHECK(run(1.5, 300.0, NULL) == 15.0);
    /* with it: the burst, the endless train, the dead call */
    fresh(60.0);
    CHECK(run(0.5, 15.7, &alive) == 0.0 && alive > 20);
    CHECK(f_noted == 0 && f_back == 0.0);
    fresh(60.0);
    CHECK(run(1.5, 300.0, NULL) == 60.0 && f_noted == 0);
    fresh(60.0);
    CHECK(run(0.0, 300.0, NULL) == 60.0 && f_noted == 1 && f_taken == 0);
    CHECK(strstr(logged, "compiles a program at its first draw") != NULL);
    fresh(80.0);
    f_late = 0;
    CHECK(run(0.0, 300.0, NULL) == 80.0);
    CHECK(strstr(logged, "came back a short while ago") != NULL &&
          strstr(logged, "at its first draw") == NULL);
    /* a call of 22 s that comes back */
    fresh(60.0);
    CHECK(run(0.0, 22.0, NULL) == 0.0 && f_noted == 1);
    f_returns++;
    CHECK(poll(5, 1).back_s == 22.0 && f_taken == 1 && f_back == 22.0);
    CHECK(poll(5, 1).back_s == 0.0 && f_taken == 1);
    /* ... because the backend gave the device up */
    fresh(60.0);
    CHECK(run(0.0, 22.0, NULL) == 0.0 && f_noted == 1);
    f_lost = 1;
    f_returns++;
    (void)poll(5, 1);
    (void)poll(5, 1);
    CHECK(f_taken == 0 && f_back == 0.0);
    CHECK(strstr(logged, "the loss noted stays") != NULL &&
          strstr(logged, "the game goes on") == NULL);
    /* the render thread's count gone, and the evidence gone, mid-wait */
    fresh(60.0);
    CHECK(run(0.0, 22.0, NULL) == 0.0 && f_noted == 1);
    (void)poll(0, 1);
    CHECK(f_taken == 1);
    fresh(60.0);
    CHECK(run(0.0, 16.0, NULL) == 0.0 && f_noted == 1);
    f_give = 0.0;
    CHECK(poll(5, 1).hung && f_taken == 0);
    /* seven first draws of 20 s in one picture (its mark moves), and the
       first Main tick's limit */
    fresh(60.0);
    for (unsigned m = 2; m < 9; m++) {
        for (int i = 0; i < 40; i++) {
            CHECK(!poll(5, m).hung);
        }
    }
    CHECK(diag_patience_start(&p, 10.0, 90.0, 1) == 90.0);
    CHECK(diag_patience_start(&p, 10.0, 90.0, 0) == 10.0);
    CHECK(diag_patience_tick_limit(&p, 60) == 75.0);
    fresh(0.0);
    (void)poll(5, 1);
    CHECK(diag_patience_start(&p, 10.0, 90.0, 1) == 10.0);
    CHECK(diag_patience_tick_limit(&p, 60) == 60.0);
    /* a first draw's call */
    fresh(60.0);
    f_call = 1;
    {
        int inside = 0;
        double t = 0.0, s = 0.0;
        for (; t < 300.0 && s == 0.0; t += 0.5) {
            s = diag_patience_call(&p, 15.0, 0.5, 1, &inside);
            CHECK(inside);
        }
        CHECK(s == 75.0);
        f_call = 0;
        CHECK(diag_patience_call(&p, 15.0, 0.5, 1, &inside) == 0.0 && !inside);
    }
    if (fails) {
        printf("%s\n", logged);
        return 1;
    }
    printf("diag_patience_test: ok\n");
    return 0;
}
