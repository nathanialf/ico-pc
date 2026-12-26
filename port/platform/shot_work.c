/*
 * port/platform/shot_work.c
 *
 * The worker of the pictures a player asks for (shot_work.h).
 */
#include "shot_work.h"

#include "ico_thread.h"

typedef struct Job {
    void (*run)(void *job);
    void *job;
    size_t bytes;
} Job;

static struct {
    IcoMutex *lock;
    IcoCond *cond;
    IcoThread *thread; /* the caller's */
    /* under lock: q[0..n), q[0] the one running once the worker took it */
    Job q[SHOT_WORK_JOBS];
    int n, stop;
    size_t bytes;
} s_w;

static void shot_worker(void *arg)
{
    (void)arg;
    ico_mutex_lock(s_w.lock);
    for (;;) {
        while (s_w.n == 0 && !s_w.stop) {
            ico_cond_wait(s_w.cond, s_w.lock);
        }
        if (s_w.n == 0) {
            break;
        }
        const Job j = s_w.q[0];

        ico_mutex_unlock(s_w.lock);
        j.run(j.job);
        ico_mutex_lock(s_w.lock);
        s_w.n--;
        s_w.bytes -= j.bytes;
        for (int i = 0; i < s_w.n; i++) {
            s_w.q[i] = s_w.q[i + 1];
        }
        ico_cond_broadcast(s_w.cond);
    }
    ico_mutex_unlock(s_w.lock);
}

static int shot_work_started(void)
{
    if (s_w.lock == NULL) {
        s_w.lock = ico_mutex_create();
    }
    if (s_w.cond == NULL) {
        s_w.cond = ico_cond_create();
    }
    if (s_w.lock == NULL || s_w.cond == NULL) {
        return 0;
    }
    if (s_w.thread == NULL) {
        s_w.stop = 0;
        s_w.thread = ico_thread_create(shot_worker, NULL);
    }
    return s_w.thread != NULL;
}

void shot_work_post(void (*run)(void *job), void *job, size_t bytes)
{
    if (!shot_work_started()) {
        run(job); /* no worker, so none before it waits either */
        return;
    }
    ico_mutex_lock(s_w.lock);
    while (s_w.n == SHOT_WORK_JOBS || (s_w.n > 0 && s_w.bytes + bytes > SHOT_WORK_BYTES)) {
        ico_cond_wait(s_w.cond, s_w.lock);
    }
    s_w.q[s_w.n].run = run;
    s_w.q[s_w.n].job = job;
    s_w.q[s_w.n++].bytes = bytes;
    s_w.bytes += bytes;
    ico_cond_broadcast(s_w.cond);
    ico_mutex_unlock(s_w.lock);
}

int shot_work_busy(void)
{
    int n;

    if (s_w.thread == NULL) {
        return 0;
    }
    ico_mutex_lock(s_w.lock);
    n = s_w.n;
    ico_mutex_unlock(s_w.lock);
    return n > 0;
}

void shot_work_wait(void)
{
    if (s_w.thread == NULL) {
        return;
    }
    ico_mutex_lock(s_w.lock);
    while (s_w.n > 0) {
        ico_cond_wait(s_w.cond, s_w.lock);
    }
    ico_mutex_unlock(s_w.lock);
}

void shot_work_stop(void)
{
    if (s_w.thread == NULL) {
        return;
    }
    ico_mutex_lock(s_w.lock);
    s_w.stop = 1;
    ico_cond_broadcast(s_w.cond);
    ico_mutex_unlock(s_w.lock);
    ico_thread_join(s_w.thread);
    s_w.thread = NULL;
}
