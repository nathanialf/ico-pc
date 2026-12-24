/*
 * port/game/state_ready.c
 *
 * The next save state's buffers, made ahead (state_ready.h).
 */
#include "state_ready.h"

#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"

static struct {
    IcoThread *th; /* its thread, until collected */
    int done;      /* set by the thread (__atomic) */
    int unwanted;  /* dropped while being made: freed once it is done */
    int ready;
    int count;
    size_t n[ICO_STATE_READY_MAX];
    void *p[ICO_STATE_READY_MAX];
} s;

static void free_all(void)
{
    int i;

    for (i = 0; i < ICO_STATE_READY_MAX; i++) {
        free(s.p[i]);
        s.p[i] = NULL;
    }
    s.ready = 0;
}

static void make(void *arg)
{
    int i;

    (void)arg;
    for (i = 0; i < s.count; i++) {
        if (s.n[i] != 0 && (s.p[i] = malloc(s.n[i])) != NULL) {
            /* every page touched; not with 0, which a compiler may turn
               into a calloc that touches none */
            memset(s.p[i], 0x5A, s.n[i]);
        }
    }
    __atomic_store_n(&s.done, 1, __ATOMIC_RELEASE);
}

/* a finished thread collected; 1 while one still runs */
static int running(void)
{
    if (s.th == NULL) {
        return 0;
    }
    if (!__atomic_load_n(&s.done, __ATOMIC_ACQUIRE)) {
        return 1;
    }
    ico_thread_join(s.th);
    s.th = NULL;
    s.ready = 1;
    if (s.unwanted) {
        free_all();
    }
    return 0;
}

void ico_state_ready_begin(const size_t *n, int count)
{
    int i;

    if (count > ICO_STATE_READY_MAX) {
        return;
    }
    if (running()) {
        s.unwanted = 0; /* wanted again */
        return;
    }
    if (s.ready) {
        return;
    }
    for (i = 0; i < count; i++) {
        s.n[i] = n[i];
    }
    s.count = count;
    s.unwanted = 0;
    s.done = 0;
    s.th = ico_thread_create(make, NULL); /* NULL: the save makes its own */
}

int ico_state_ready_take(void **p, uint64_t *cap, int count)
{
    int i;

    if (running() || !s.ready || count < s.count) {
        return 0;
    }
    for (i = 0; i < s.count; i++) {
        p[i] = s.p[i];
        cap[i] = s.p[i] != NULL ? (uint64_t)s.n[i] : 0;
        s.p[i] = NULL;
    }
    s.ready = 0;
    return 1;
}

void ico_state_ready_drop(void)
{
    if (running()) {
        s.unwanted = 1;
        return;
    }
    if (s.ready) {
        free_all();
    }
}

void ico_state_ready_end(void)
{
    if (s.th != NULL) {
        ico_thread_join(s.th);
        s.th = NULL;
    }
    free_all();
}

uint64_t ico_state_ready_bytes(void)
{
    uint64_t t = 0;
    int i;

    if (running() || !s.ready) {
        return 0;
    }
    for (i = 0; i < s.count; i++) {
        t += s.p[i] != NULL ? s.n[i] : 0;
    }
    return t;
}
