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
 *   - open (on the thread that makes the queue, which SDL attached to Java)
 *     finds the class through the activity's own class loader (a thread
 *     SDL started cannot FindClass the app's classes) and keeps it, its
 *     methods and fields, and the JavaVM;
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void *android_open(char *why, size_t n)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject act = env != NULL ? (jobject)SDL_GetAndroidActivity() : NULL;
    AndroidNet *A;
    jclass cls;

    if (env == NULL || act == NULL) {
        snprintf(why, n, "no Java environment or activity");
        return NULL;
    }
    cls = load_class(env, act);
    (*env)->DeleteLocalRef(env, act);
    if (cls == NULL) {
        snprintf(why, n, "this app has no %s class", NA_CLASS);
        return NULL;
    }
    A = (AndroidNet *)calloc(1, sizeof(*A));
    if (A == NULL) {
        (*env)->DeleteLocalRef(env, cls);
        snprintf(why, n, "out of memory");
        return NULL;
    }
    A->start =
        (*env)->GetStaticMethodID(env, cls, "start",
                                  "(Ljava/lang/String;[BLjava/lang/String;Ljava/lang/String;III)L"
                                  "com/defnf/icopc/IcoNet;");
    clear_exc(env);
    A->await_ = (*env)->GetMethodID(env, cls, "await", "(I)Z");
    clear_exc(env);
    A->cancel = (*env)->GetMethodID(env, cls, "cancel", "()V");
    clear_exc(env);
    A->kind = (*env)->GetFieldID(env, cls, "kind", "I");
    clear_exc(env);
    A->status = (*env)->GetFieldID(env, cls, "status", "I");
    clear_exc(env);
    A->body = (*env)->GetFieldID(env, cls, "body", "[B");
    clear_exc(env);
    A->msg = (*env)->GetFieldID(env, cls, "msg", "Ljava/lang/String;");
    clear_exc(env);
    if (A->start == NULL || A->await_ == NULL || A->cancel == NULL || A->kind == NULL ||
        A->status == NULL || A->body == NULL || A->msg == NULL ||
        (*env)->GetJavaVM(env, &A->vm) != JNI_OK) {
        (*env)->DeleteLocalRef(env, cls);
        free(A);
        snprintf(why, n, "%s lacks a method or field the port needs", NA_CLASS);
        return NULL;
    }
    A->cls = (jclass)(*env)->NewGlobalRef(env, cls);
    (*env)->DeleteLocalRef(env, cls);
    if (A->cls == NULL) {
        clear_exc(env);
        free(A);
        snprintf(why, n, "out of memory");
        return NULL;
    }
    return A;
}

static void android_close(void *ctx)
{
    AndroidNet *A = (AndroidNet *)ctx;
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();

    if (A == NULL) {
        return;
    }
    if (env != NULL && A->cls != NULL) {
        (*env)->DeleteGlobalRef(env, A->cls);
    }
    free(A);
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
