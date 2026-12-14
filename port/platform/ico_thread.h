/* ico_thread: the port's one small OS thread, mutex and condition wrapper
   for code that must not depend on SDL (the achievements file writer, the
   texture decode pool, the headless tests). pthreads on POSIX, the Win32 thread, critical section and
   condition variable on Windows. Not for the game's own threads (those are
   fibers, sched.h). Its own library (ico_thread): the renderer's texture
   decode pool uses it too (port/render/rd_tex_decode.c). */
#ifndef ICO_THREAD_H
#define ICO_THREAD_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct IcoThread IcoThread;
typedef struct IcoMutex IcoMutex;
typedef struct IcoCond IcoCond;

/* A thread running fn(arg); NULL when the OS could not make one. */
IcoThread *ico_thread_create(void (*fn)(void *arg), void *arg);
/* Waits for the thread to return, then frees it. */
void ico_thread_join(IcoThread *t);

IcoMutex *ico_mutex_create(void);
void ico_mutex_destroy(IcoMutex *m);
void ico_mutex_lock(IcoMutex *m);
void ico_mutex_unlock(IcoMutex *m);

IcoCond *ico_cond_create(void);
void ico_cond_destroy(IcoCond *c);
/* The mutex must be held; it is released while waiting and held again on return. */
void ico_cond_wait(IcoCond *c, IcoMutex *m);
void ico_cond_broadcast(IcoCond *c);

/* A monotonic clock in milliseconds (the origin is arbitrary). */
double ico_thread_now_ms(void);

/* Tests only (NULL: none, the program's state): what the threads of this
   layer do that a test's simulated clock must know, so it can tell when
   every thread is waiting and only then move its time on.  thread(1) in the
   creating thread before a thread is made (thread(0) there when it could
   not be), thread(0) in a thread as it ends; wait(c, 1) in a thread about
   to wait on c (its mutex held), wait(c, 0) when it is back (the mutex held
   again); broadcast(c) before c's waiters are woken.  Set before the first
   thread is made and left set; a hook must not call this layer's waits on
   the condition it is told about. */
typedef struct IcoThreadTestHooks {
    void (*thread)(int begin);
    void (*wait)(IcoCond *c, int begin);
    void (*broadcast)(IcoCond *c);
} IcoThreadTestHooks;

void ico_thread_test_hooks(const IcoThreadTestHooks *hooks);

/* The hardware threads the system runs this process on (logical
   processors), at least 1. */
int ico_thread_cpu_count(void);

#ifdef __cplusplus
}
#endif

#endif
