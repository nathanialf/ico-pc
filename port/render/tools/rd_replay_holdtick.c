/* rd_replay_holdtick.c: rd_replay_tool's ICO_RD_HOLD_FAKE_TICK=1 (a test fake; rd_hold_ab's
 * "tick" arm; docs/port/RENDER.md "The paused scene's hold").
 *
 * On a device the game thread goes on recording while the game is paused: at its next tick it
 * resets a frame slot (the tick before's temporaries freed with it), writes meshes and
 * textures.  Its calls wait for the render thread's reads of a picture handed over
 * (rd_thread.h, the hand-over).  The hold's self-test makes two pictures in one job (held,
 * then in full); the phone's first refusal (6.9 M of SCENE's 17.5 M bytes apart, the frame's
 * shadow count target and the start state's texture gone in the full one) came from the
 * game thread's tick falling between them.  This fake stands for that tick with
 * --render-thread on: a thread of its own (the game thread) writes new texels into every
 * image texture lists 0-10 read (up to 64), released by the hold between the self-test's two
 * pictures (rd__hold_selftest_between, at 0).  The replaying thread then waits for the write
 * to end or for 150 ms (the write takes microseconds, so 150 ms means it waits for the reads),
 * and says which:
 *   hold tick: the game thread's write ran between the self-test's two pictures
 *   hold tick: the game thread's write waited for the self-test's reads (150 ms)
 * After the full picture, before the self-test's second read-back (at 1), it waits again for
 * the write or 150 ms and says which:
 *   hold tick: the game thread's write ran before the self-test's second read-back
 *   hold tick: the game thread's write waited for the self-test's second read-back (150 ms)
 * (the first where the full picture's own reads end the hand-over: the tick then resets and
 * frees what the read-back's hooks read).  With the reads held across the whole self-test the
 * second of each; the full picture is then the held one's state and the self-test equal.  The
 * write lands after the self-test (later pictures see new texels: an "uploads" refusal). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"
#include "rd_hold.h"
#include "rd_replay_holdtick.h"

#define HT_MAX 64

static struct {
    IcoThread *th;
    IcoMutex *m;
    IcoCond *c;
    int go, quit;
    int attempting, done; /* __atomic */
    uint32_t tex[HT_MAX], n;
    uint8_t *px[HT_MAX];
} s_ht;

static void ticker(void *arg)
{
    (void)arg;
    ico_mutex_lock(s_ht.m);
    while (!s_ht.go && !s_ht.quit) {
        ico_cond_wait(s_ht.c, s_ht.m);
    }
    const int go = s_ht.go;
    ico_mutex_unlock(s_ht.m);
    if (!go) {
        return;
    }
    __atomic_store_n(&s_ht.attempting, 1, __ATOMIC_RELEASE);
    for (uint32_t k = 0; k < s_ht.n; k++) {
        rd_update_texture((RdTex){s_ht.tex[k]}, s_ht.px[k]); /* waits for the reads */
    }
    __atomic_store_n(&s_ht.done, 1, __ATOMIC_RELEASE);
}

static void between(int at)
{
    if (at == 1) {
        rd__hold_selftest_between(NULL); /* once */
        const double t0 = ico_thread_now_ms();
        while (__atomic_load_n(&s_ht.attempting, __ATOMIC_ACQUIRE) &&
               !__atomic_load_n(&s_ht.done, __ATOMIC_ACQUIRE) && ico_thread_now_ms() - t0 < 150.0) {
        }
        fprintf(stderr, "hold tick: the game thread's write %s\n",
                __atomic_load_n(&s_ht.done, __ATOMIC_ACQUIRE)
                    ? "ran before the self-test's second read-back"
                    : "waited for the self-test's second read-back (150 ms)");
        return;
    }
    ico_mutex_lock(s_ht.m);
    s_ht.go = 1;
    ico_cond_broadcast(s_ht.c);
    ico_mutex_unlock(s_ht.m);
    const double t0 = ico_thread_now_ms();
    while (!__atomic_load_n(&s_ht.attempting, __ATOMIC_ACQUIRE) &&
           ico_thread_now_ms() - t0 < 2000.0) {}
    const double t1 = ico_thread_now_ms();
    while (!__atomic_load_n(&s_ht.done, __ATOMIC_ACQUIRE) && ico_thread_now_ms() - t1 < 150.0) {}
    fprintf(stderr, "hold tick: the game thread's write %s\n",
            __atomic_load_n(&s_ht.done, __ATOMIC_ACQUIRE)
                ? "ran between the self-test's two pictures"
                : "waited for the self-test's reads (150 ms)");
}

void rd_replay_holdtick_arm(const RdFrame *f)
{
    const char *e = getenv("ICO_RD_HOLD_FAKE_TICK");
    if (!e || e[0] != '1' || s_ht.th) {
        return;
    }
    /* every image texture with texels lists 0-10 read (up to HT_MAX) */
    for (int l = 0; l < RD_HOLD_LIST; l++) {
        for (uint32_t i = 0; i < f->lists[l].count && s_ht.n < HT_MAX; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            const RdTexRec *t = c->type == RDC_TEXTURE ? rd__tex_rec(c->u[0]) : NULL;
            bool seen = false;
            for (uint32_t k = 0; k < s_ht.n; k++) {
                seen = seen || s_ht.tex[k] == c->u[0];
            }
            if (!t || seen || t->kind != RD_TEXKIND_IMAGE || !t->pixels) {
                continue;
            }
            const size_t bytes = (size_t)t->w * t->h * rd__texel_bytes(t->format);
            uint8_t *px = bytes ? malloc(bytes) : NULL;
            if (!px) {
                continue;
            }
            for (size_t b = 0; b < bytes; b++) {
                px[b] = (uint8_t)(t->pixels[b] ^ 0x5Au); /* every byte another */
            }
            s_ht.tex[s_ht.n] = c->u[0];
            s_ht.px[s_ht.n++] = px;
        }
    }
    if (!s_ht.n) {
        fprintf(stderr, "hold tick: no texture lists 0-10 read to write\n");
        return;
    }
    s_ht.m = ico_mutex_create();
    s_ht.c = ico_cond_create();
    s_ht.th = s_ht.m && s_ht.c ? ico_thread_create(ticker, NULL) : NULL;
    if (s_ht.th) {
        rd__hold_selftest_between(between);
        fprintf(stderr,
                "hold tick: armed: %u textures written by another thread between the "
                "self-test's two pictures\n",
                s_ht.n);
    }
}

void rd_replay_holdtick_end(void)
{
    if (!s_ht.th) {
        return;
    }
    rd__hold_selftest_between(NULL);
    ico_mutex_lock(s_ht.m);
    s_ht.quit = 1;
    ico_cond_broadcast(s_ht.c);
    ico_mutex_unlock(s_ht.m);
    ico_thread_join(s_ht.th);
    s_ht.th = NULL;
    ico_cond_destroy(s_ht.c);
    ico_mutex_destroy(s_ht.m);
    for (uint32_t k = 0; k < s_ht.n; k++) {
        free(s_ht.px[k]);
    }
    s_ht.n = 0;
}
