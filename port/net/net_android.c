/*
 * port/net/net_android.c
 *
 * The Android backend of the network layer (net_backend.h): the platform's
 * own HTTPS, java.net HttpsURLConnection with the system's TLS and
 * certificate store, through the app's Java class
 * com.defnf.icopc.IcoNet (android/app/src/main/java/com/defnf/icopc/
 * IcoNet.java; docs/port/RA.md, "The network layer").  No library of its
 * own; the app needs android.permission.INTERNET (AndroidManifest.xml).
 *
 *   - ico_net_android_prepare (net.h), called at start on the program's
 *     main thread (ra_host_live.c, before the boot), finds the class
 *     through the activity's own class loader (a thread SDL started cannot
 *     FindClass the app's classes) and keeps it, its methods and fields and
 *     the JavaVM for the run.  open and close make no Java call: a sign-in
 *     from the Settings page makes the queue inside the game's Main fiber,
 *     whose stack Java refuses (on_thread_stack below);
 *   - perform (on the queue's worker) attaches the worker to Java for the
 *     request and detaches it after, starts IcoNet.start on a Java thread of
 *     its own, and waits on it in ICO_NET_STOP_POLL_MS slices, the stop and
 *     the whole request's ICO_NET_TIMEOUT_MS checked between them; a stop
 *     cancels the request (IcoNet.cancel never waits) and returns at once.
 *
 * The contract is the other backends': https only (the queue's URL rule,
 * and IcoNet refuses anything but https once more), no redirect followed
 * (setInstanceFollowRedirects(false)), no cookie and no cache (no
 * CookieHandler or ResponseCache is installed, setUseCaches(false)), the
 * User-Agent as given, the body kept up to ICO_NET_REPLY_MAX.
 */
#include "net_backend.h"

#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <unistd.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_system.h>

#include "ico_thread.h"

#define NA_CLASS "com.defnf.icopc.IcoNet"

typedef struct AndroidNet {
    JavaVM *vm;
    jclass cls; /* a global reference */
    jmethodID start, await_, cancel;
    jfieldID kind, status, body, msg;
} AndroidNet;

static int clear_exc(JNIEnv *env)
{
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return 1;
    }
    return 0;
}

/* the app's class through the activity's class loader (host_android.c does
   the same for its own classes); a local reference, or NULL */
static jclass load_class(JNIEnv *env, jobject act)
{
    jclass actCls = (*env)->GetObjectClass(env, act);
    jclass classCls = (*env)->FindClass(env, "java/lang/Class");
    jclass loaderCls = (*env)->FindClass(env, "java/lang/ClassLoader");
    jmethodID getLoader =
        classCls ? (*env)->GetMethodID(env, classCls, "getClassLoader", "()Ljava/lang/ClassLoader;")
                 : NULL;
    jmethodID load = loaderCls ? (*env)->GetMethodID(env, loaderCls, "loadClass",
                                                     "(Ljava/lang/String;)Ljava/lang/Class;")
                               : NULL;
    jobject loader = actCls && getLoader ? (*env)->CallObjectMethod(env, actCls, getLoader) : NULL;
    jstring name = (*env)->NewStringUTF(env, NA_CLASS);
    jclass cls =
        loader && load && name ? (jclass)(*env)->CallObjectMethod(env, loader, load, name) : NULL;
    jobject refs[5];
    size_t i;

    if (clear_exc(env)) {
        if (cls != NULL) {
            (*env)->DeleteLocalRef(env, cls);
        }
        cls = NULL;
    }
    refs[0] = actCls;
    refs[1] = classCls;
    refs[2] = loaderCls;
    refs[3] = loader;
    refs[4] = name;
    for (i = 0; i < sizeof(refs) / sizeof(refs[0]); i++) {
        if (refs[i] != NULL) {
            (*env)->DeleteLocalRef(env, refs[i]);
        }
    }
    return cls;
}

/* --- the Java side, found once ------------------------------------------------ */

/* The class, its methods and fields and the JavaVM, found once for the
   process by ico_net_android_prepare and kept (a global reference): open
   and close make no Java call, so the queue can be made and ended from a
   game fiber, where Java refuses every call (below). */
static AndroidNet s_java;
static int s_java_ready;
static char s_java_why[200]; /* why the last preparation failed */

/* the calling thread's id and name, for the failure texts */
static void thread_text(char *out, size_t n)
{
    char name[17];

    memset(name, 0, sizeof(name));
    if (prctl(PR_GET_NAME, (unsigned long)name, 0, 0, 0) != 0) {
        snprintf(name, sizeof(name), "?");
    }
    snprintf(out, n, "thread %d \"%s\"", (int)gettid(), name);
}

/* 1 when this call runs on the calling thread's own stack.  A game fiber
   (port/platform/fiber.c) runs on a stack of its own in the fiber pool,
   outside the thread's; Android's runtime refuses a Java call made from
   there: before it invokes a method it compares the frame's address with
   the thread's stack end and, below it, throws StackOverflowError and
   returns null (art/runtime/reflection.cc, InvokeWithVarArgs, from AOSP's
   source as remembered; a fixed device run confirms it).  That is
   how SDL_GetAndroidActivity returned NULL at a sign-in from the Settings
   page, whose layouts run in the game's Main fiber.  where says which
   stack. */
static int on_thread_stack(char *where, size_t n)
{
    pthread_attr_t attr;
    void *lo = NULL;
    size_t size = 0;
    const char *here = (const char *)__builtin_frame_address(0);
    int ok;

    if (pthread_getattr_np(pthread_self(), &attr) != 0) {
        snprintf(where, n, "the thread's stack could not be read");
        return 1; /* not known: let Java decide */
    }
    ok = pthread_attr_getstack(&attr, &lo, &size) == 0;
    pthread_attr_destroy(&attr);
    if (!ok) {
        snprintf(where, n, "the thread's stack could not be read");
        return 1;
    }
    if (here >= (const char *)lo && here < (const char *)lo + size) {
        snprintf(where, n, "on the thread's stack");
        return 1;
    }
    snprintf(where, n, "on a stack at %p outside the thread's %p..%p (a game fiber's)",
             (const void *)here, lo, (const void *)((const char *)lo + size));
    return 0;
}

int ico_net_android_prepare(void)
{
    char thr[64], where[160];
    JNIEnv *env;
    jobject act;
    jclass cls;
    AndroidNet A;

    if (s_java_ready) {
        return 0;
    }
    thread_text(thr, sizeof(thr));
    if (!on_thread_stack(where, sizeof(where))) {
        snprintf(s_java_why, sizeof(s_java_why), "asked on %s %s, where Java refuses calls", thr,
                 where);
        return -1;
    }
    env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (env == NULL) {
        snprintf(s_java_why, sizeof(s_java_why), "SDL_GetAndroidJNIEnv returned NULL on %s (%s)",
                 thr, SDL_GetError());
        return -1;
    }
    act = (jobject)SDL_GetAndroidActivity();
    if (act == NULL) {
        const int threw = clear_exc(env);

        snprintf(s_java_why, sizeof(s_java_why), "SDL_GetAndroidActivity returned NULL on %s %s%s",
                 thr, where, threw ? " (a Java exception, cleared)" : "");
        return -1;
    }
    cls = load_class(env, act);
    (*env)->DeleteLocalRef(env, act);
    if (cls == NULL) {
        snprintf(s_java_why, sizeof(s_java_why),
                 "the activity's class loader has no %s class (on %s)", NA_CLASS, thr);
        return -1;
    }
    memset(&A, 0, sizeof(A));
    A.start =
        (*env)->GetStaticMethodID(env, cls, "start",
                                  "(Ljava/lang/String;[BLjava/lang/String;Ljava/lang/String;III)L"
                                  "com/defnf/icopc/IcoNet;");
    clear_exc(env);
    A.await_ = (*env)->GetMethodID(env, cls, "await", "(I)Z");
    clear_exc(env);
    A.cancel = (*env)->GetMethodID(env, cls, "cancel", "()V");
    clear_exc(env);
    A.kind = (*env)->GetFieldID(env, cls, "kind", "I");
    clear_exc(env);
    A.status = (*env)->GetFieldID(env, cls, "status", "I");
    clear_exc(env);
    A.body = (*env)->GetFieldID(env, cls, "body", "[B");
    clear_exc(env);
    A.msg = (*env)->GetFieldID(env, cls, "msg", "Ljava/lang/String;");
    clear_exc(env);
    if (A.start == NULL || A.await_ == NULL || A.cancel == NULL || A.kind == NULL ||
        A.status == NULL || A.body == NULL || A.msg == NULL ||
        (*env)->GetJavaVM(env, &A.vm) != JNI_OK) {
        (*env)->DeleteLocalRef(env, cls);
        snprintf(s_java_why, sizeof(s_java_why), "%s lacks a method or field the port needs",
                 NA_CLASS);
        return -1;
    }
    A.cls = (jclass)(*env)->NewGlobalRef(env, cls);
    (*env)->DeleteLocalRef(env, cls);
    if (A.cls == NULL) {
        clear_exc(env);
        snprintf(s_java_why, sizeof(s_java_why), "no global reference for %s", NA_CLASS);
        return -1;
    }
    s_java = A;
    s_java_ready = 1;
    s_java_why[0] = '\0';
    fprintf(stderr, "net: %s found through the activity's class loader on %s; kept for the run\n",
            NA_CLASS, thr);
    return 0;
}

const char *ico_net_android_prepare_why(void)
{
    return s_java_ready ? "" : s_java_why;
}

/* No Java call unless the class is not found yet (then it is looked for
   here, when this is a thread's own stack): the queue is made where the
   sign-in is asked, which can be a game fiber. */
static void *android_open(char *why, size_t n)
{
    if (!s_java_ready && ico_net_android_prepare() != 0) {
        snprintf(why, n, "the app's Java side is not reachable: %s", s_java_why);
        return NULL;
    }
    return &s_java;
}

static void android_close(void *ctx)
{
    /* the class stays for the run (a global reference): nothing to end,
       and no Java call from whatever stack the queue ends on */
    (void)ctx;
}

/* the outcome IcoNet set, into out */
static void take_outcome(JNIEnv *env, AndroidNet *A, jobject req, IcoNetResult *out)
{
    jint kind = (*env)->GetIntField(env, req, A->kind);
    jint status = (*env)->GetIntField(env, req, A->status);
    jbyteArray body = (jbyteArray)(*env)->GetObjectField(env, req, A->body);
    jstring msg = (jstring)(*env)->GetObjectField(env, req, A->msg);
    char text[sizeof(out->msg)];

    text[0] = '\0';
    if (msg != NULL) {
        const char *s = (*env)->GetStringUTFChars(env, msg, NULL);

        if (s != NULL) {
            snprintf(text, sizeof(text), "%s", s);
            (*env)->ReleaseStringUTFChars(env, msg, s);
        }
    }
    clear_exc(env);
    if (kind == ICO_NET_OK) {
        jsize len = body != NULL ? (*env)->GetArrayLength(env, body) : 0;
        jsize at = 0;
        jbyte chunk[16384];

        out->error = ICO_NET_OK;
        out->status = (int)status;
        if (ico_net_body_append(out, "", 0) != 0) {
            return; /* out of memory: the helper said so */
        }
        while (at < len) {
            jsize k = len - at < (jsize)sizeof(chunk) ? len - at : (jsize)sizeof(chunk);

            (*env)->GetByteArrayRegion(env, body, at, k, chunk);
            if (clear_exc(env) || ico_net_body_append(out, chunk, (size_t)k) != 0) {
                if (out->error == ICO_NET_OK) {
                    ico_net_fail(out, ICO_NET_E_FAILED, "the reply could not be read");
                }
                return;
            }
            at += k;
        }
        if (out->error == ICO_NET_OK) {
            out->status = (int)status;
        }
    } else if (kind == ICO_NET_E_TRANSPORT || kind == ICO_NET_E_REFUSED ||
               kind == ICO_NET_E_TOO_LARGE || kind == ICO_NET_E_CLOSED) {
        ico_net_fail(out, (int)kind, "%s", text[0] != '\0' ? text : "no answer");
    } else {
        ico_net_fail(out, ICO_NET_E_FAILED, "%s", text[0] != '\0' ? text : "the request failed");
    }
}

static void android_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                            IcoNetResult *out)
{
    AndroidNet *A = (AndroidNet *)ctx;
    JNIEnv *env = NULL;
    int attached = 0;
    jstring jurl, jctype = NULL, jua;
    jbyteArray jpost = NULL;
    jobject req;
    double deadline = ico_thread_now_ms() + ICO_NET_TIMEOUT_MS;

    /* every string goes to Java as modified UTF-8: only printable ASCII is
       taken (the URL rule and the User-Agent's own make that so) */
    if (!ico_net_header_ok(job->url) || !ico_net_header_ok(job->user_agent) ||
        (job->post_data != NULL && !ico_net_header_ok(job->content_type))) {
        ico_net_fail(out, ICO_NET_E_FAILED, "a URL or header that is not printable ASCII");
        return;
    }
    if ((*A->vm)->GetEnv(A->vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
        if ((*A->vm)->AttachCurrentThread(A->vm, &env, NULL) != JNI_OK) {
            ico_net_fail(out, ICO_NET_E_FAILED, "the worker could not attach to Java");
            return;
        }
        attached = 1;
    }
    if ((*env)->PushLocalFrame(env, 16) != 0) {
        clear_exc(env);
        ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
        goto detach;
    }
    jurl = (*env)->NewStringUTF(env, job->url);
    jua = (*env)->NewStringUTF(env, job->user_agent);
    if (job->post_data != NULL) {
        jctype = (*env)->NewStringUTF(env, job->content_type);
        jpost = (*env)->NewByteArray(env, (jsize)job->post_len);
        if (jpost != NULL) {
            (*env)->SetByteArrayRegion(env, jpost, 0, (jsize)job->post_len,
                                       (const jbyte *)job->post_data);
        }
    }
    if (clear_exc(env) || jurl == NULL || jua == NULL ||
        (job->post_data != NULL && (jctype == NULL || jpost == NULL))) {
        ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
        goto pop;
    }
    req = (*env)->CallStaticObjectMethod(env, A->cls, A->start, jurl, jpost, jctype, jua,
                                         (jint)ICO_NET_CONNECT_TIMEOUT_MS, (jint)ICO_NET_TIMEOUT_MS,
                                         (jint)ICO_NET_REPLY_MAX);
    if (clear_exc(env) || req == NULL) {
        ico_net_fail(out, ICO_NET_E_FAILED, "the request could not start (no thread)");
        goto pop;
    }
    for (;;) {
        jboolean done = (*env)->CallBooleanMethod(env, req, A->await_, (jint)ICO_NET_STOP_POLL_MS);

        if (clear_exc(env)) {
            (*env)->CallVoidMethod(env, req, A->cancel);
            clear_exc(env);
            ico_net_fail(out, ICO_NET_E_FAILED, "the wait for the request failed");
            break;
        }
        if (done) {
            take_outcome(env, A, req, out);
            break;
        }
        if (stop(stop_arg)) {
            (*env)->CallVoidMethod(env, req, A->cancel);
            clear_exc(env);
            ico_net_fail(out, ICO_NET_E_CLOSED, "the network layer is shutting down");
            break;
        }
        if (ico_thread_now_ms() >= deadline) {
            (*env)->CallVoidMethod(env, req, A->cancel);
            clear_exc(env);
            ico_net_fail(out, ICO_NET_E_TRANSPORT, "no answer within %d ms", ICO_NET_TIMEOUT_MS);
            break;
        }
    }
pop:
    (*env)->PopLocalFrame(env, NULL);
detach:
    if (attached) {
        (*A->vm)->DetachCurrentThread(A->vm);
    }
}

static const IcoNetBackend k_android = {"HttpsURLConnection", ICO_NET_STOP_POLL_MS, android_open,
                                        android_perform, android_close};

const IcoNetBackend *ico_net_platform_backend(void)
{
    return &k_android;
}
