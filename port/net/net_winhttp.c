/*
 * port/net/net_winhttp.c
 *
 * Windows: WinHTTP, the system's HTTP library (winhttp.dll, in every
 * Windows; the import library is mingw-w64's libwinhttp.a, which both
 * toolchains in tools/toolchain carry).  TLS and the certificate check are
 * Schannel's, through WinHTTP's defaults; nothing here sets
 * WINHTTP_OPTION_SECURITY_FLAGS, so a certificate that does not check out
 * fails the request.  The system's proxy settings apply
 * (WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, Windows 8.1 and later).
 *
 * Asynchronous mode (WINHTTP_FLAG_ASYNC), so that quitting never waits on
 * the network.  Microsoft's WinHttpCloseHandle page
 * (https://learn.microsoft.com/en-us/windows/win32/api/winhttp/nf-winhttp-winhttpclosehandle,
 * Remarks): "An application can terminate an in-progress asynchronous
 * request by closing the HINTERNET request handle using
 * WinHttpCloseHandle"; "the application must still be prepared to receive
 * callbacks for the closed handle"; a context bound to the handle is kept
 * "until the callback function receives a
 * WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING notification", which needs
 * WINHTTP_CALLBACK_FLAG_HANDLES; and "An application should never call
 * WinHttpCloseHandle on a synchronous request", which is why the
 * synchronous form could not be cancelled.
 *
 * Each step (send, receive, query, read) is started and its completion
 * waited for on an event in slices of ICO_NET_STOP_POLL_MS, the stop
 * checked between slices.  On a stop the request handle is closed and the
 * HANDLE_CLOSING notification awaited for at most ICO_NET_CANCEL_WAIT_MS;
 * the request's state (its buffers, the event) is freed only after that
 * notification, and left allocated, with a log line, if it has not come by
 * then.  So perform returns at most ICO_NET_STOP_POLL_MS +
 * ICO_NET_CANCEL_WAIT_MS after the stop.  The callback is set on the
 * session before the connection and request handles exist, which inherit
 * it (https://learn.microsoft.com/en-us/windows/win32/api/winhttp/nf-winhttp-winhttpsetstatuscallback,
 * Remarks).
 */
#include "net_backend.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WH_READ_BYTES 16384

enum { WH_NONE = 0, WH_SENT, WH_HEADERS, WH_DATA, WH_READ };

/* One request's state, shared with WinHTTP's callback (its context) */
typedef struct WhReq {
    CRITICAL_SECTION cs;
    HANDLE ev; /* auto-reset: something completed */
    int step;  /* the last completion (WH_) */
    DWORD bytes;
    int failed;
    DWORD error;
    int closing; /* HANDLE_CLOSING arrived for the request handle */
    HINTERNET req;
    char *post; /* the body, kept until the handle is gone */
    DWORD post_len;
    char buf[WH_READ_BYTES];
} WhReq;

static void CALLBACK wh_callback(HINTERNET h, DWORD_PTR context, DWORD status, LPVOID info,
                                 DWORD info_len)
{
    WhReq *r = (WhReq *)context;

    if (r == NULL) {
        return; /* the session's and the connection's own notifications */
    }
    EnterCriticalSection(&r->cs);
    switch (status) {
    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
        r->step = WH_SENT;
        break;
    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
        r->step = WH_HEADERS;
        break;
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE:
        r->step = WH_DATA;
        r->bytes = info != NULL ? *(DWORD *)info : 0;
        break;
    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
        r->step = WH_READ;
        r->bytes = info_len;
        break;
    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
        r->failed = 1;
        r->error = info != NULL ? ((WINHTTP_ASYNC_RESULT *)info)->dwError : 0;
        break;
    case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
        if (h == r->req) {
            r->closing = 1;
        }
        break;
    default:
        LeaveCriticalSection(&r->cs);
        return;
    }
    LeaveCriticalSection(&r->cs);
    SetEvent(r->ev);
}

/* a UTF-8 string as a new UTF-16 one; NULL when out of memory */
static wchar_t *wide(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w;

    if (n <= 0) {
        return NULL;
    }
    w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (w != NULL && MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) <= 0) {
        free(w);
        w = NULL;
    }
    return w;
}

static void *winhttp_open(char *why, size_t n)
{
    /* nothing to load: winhttp.dll is imported; the session is per request
       (each carries its own User-Agent) */
    static int ctx = 1;

    (void)why;
    (void)n;
    return &ctx;
}

static void winhttp_close(void *ctx)
{
    (void)ctx;
}

/* how a step ended: WH_CALL is a WinHTTP call that failed at once
   (GetLastError), WH_FAILED a completion that reported an error */
enum { WH_OK = 0, WH_CALL, WH_FAILED, WH_STOPPED, WH_TIMEOUT };

/* waits for completion `want`, in slices of ICO_NET_STOP_POLL_MS */
static int wh_wait(WhReq *r, int want, IcoNetStopFn stop, void *stop_arg, ULONGLONG deadline)
{
    for (;;) {
        int step, failed;

        EnterCriticalSection(&r->cs);
        step = r->step;
        failed = r->failed;
        LeaveCriticalSection(&r->cs);
        if (failed) {
            return WH_FAILED;
        }
        if (step == want) {
            return WH_OK;
        }
        if (stop(stop_arg)) {
            return WH_STOPPED;
        }
        if (GetTickCount64() >= deadline) {
            return WH_TIMEOUT;
        }
        WaitForSingleObject(r->ev, ICO_NET_STOP_POLL_MS);
    }
}

/* the next step's completion is awaited from here */
static void wh_arm(WhReq *r)
{
    EnterCriticalSection(&r->cs);
    r->step = WH_NONE;
    LeaveCriticalSection(&r->cs);
}

static void wh_fail(IcoNetResult *out, WhReq *r, int how, const char *step)
{
    DWORD e;

    if (how == WH_STOPPED) {
        ico_net_fail(out, ICO_NET_E_CLOSED, "the network layer is shutting down");
        return;
    }
    if (how == WH_TIMEOUT) {
        ico_net_fail(out, ICO_NET_E_TRANSPORT, "WinHTTP %s: no answer within %u ms", step,
                     (unsigned)ICO_NET_TIMEOUT_MS);
        return;
    }
    if (how == WH_FAILED && r != NULL) {
        EnterCriticalSection(&r->cs);
        e = r->error;
        LeaveCriticalSection(&r->cs);
    } else {
        e = GetLastError();
    }
    /* ERROR_WINHTTP_NAME_NOT_RESOLVED, _CANNOT_CONNECT, _TIMEOUT,
       _SECURE_FAILURE (the certificate), _CONNECTION_ERROR: no answer */
    ico_net_fail(out,
                 (e == ERROR_NOT_ENOUGH_MEMORY || e == ERROR_INVALID_PARAMETER)
                     ? ICO_NET_E_FAILED
                     : ICO_NET_E_TRANSPORT,
                 "WinHTTP %s failed (error %lu)", step, (unsigned long)e);
}

/* closes the request handle (which aborts what is pending on it) and frees
   r once WinHTTP has said the handle is gone, or leaves r allocated after
   ICO_NET_CANCEL_WAIT_MS */
static void wh_release(WhReq *r)
{
    int confirmed = 1;

    if (r->req != NULL) {
        ULONGLONG until = GetTickCount64() + ICO_NET_CANCEL_WAIT_MS;

        WinHttpCloseHandle(r->req);
        for (;;) {
            int closing;

            EnterCriticalSection(&r->cs);
            closing = r->closing;
            LeaveCriticalSection(&r->cs);
            if (closing) {
                break;
            }
            if (GetTickCount64() >= until) {
                confirmed = 0;
                break;
            }
            WaitForSingleObject(r->ev, ICO_NET_STOP_POLL_MS);
        }
    }
    if (!confirmed) {
        /* WinHTTP may still call back into r: it stays allocated */
        fprintf(stderr,
                "net: WinHTTP did not confirm the cancelled request within %u ms; its %u bytes "
                "are left allocated\n",
                (unsigned)ICO_NET_CANCEL_WAIT_MS, (unsigned)sizeof(*r));
        return;
    }
    CloseHandle(r->ev);
    DeleteCriticalSection(&r->cs);
    if (r->post != NULL) {
        /* the body holds the sign-in's password or the token */
        SecureZeroMemory(r->post, r->post_len);
    }
    free(r->post);
    free(r);
}

static void winhttp_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                            IcoNetResult *out)
{
    wchar_t *wurl = wide(job->url);
    wchar_t *wua = wide(job->user_agent);
    wchar_t *whost = NULL;
    wchar_t *wpath = NULL;
    wchar_t *whdr = NULL;
    HINTERNET ses = NULL, con = NULL;
    WhReq *r = NULL;
    URL_COMPONENTS uc;
    DWORD flags = 0;
    DWORD status = 0, slen = sizeof(status);
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD_PTR rctx;
    ULONGLONG deadline = GetTickCount64() + ICO_NET_TIMEOUT_MS;
    int w;

    (void)ctx;
    if (wurl == NULL || wua == NULL) {
        ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
        goto done;
    }
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.dwHostNameLength = (DWORD)-1;
    uc.dwUrlPathLength = (DWORD)-1;
    uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) {
        ico_net_fail(out, ICO_NET_E_REFUSED, "WinHTTP: not a URL");
        goto done;
    }
    if (uc.nScheme == INTERNET_SCHEME_HTTPS) {
        flags = WINHTTP_FLAG_SECURE;
#ifdef ICO_NET_TEST_LOOPBACK
    } else if (uc.nScheme == INTERNET_SCHEME_HTTP) {
        flags = 0;
#endif
    } else {
        ico_net_fail(out, ICO_NET_E_REFUSED, "WinHTTP: not https");
        goto done;
    }
    whost = (wchar_t *)calloc((size_t)uc.dwHostNameLength + 1, sizeof(wchar_t));
    /* the path and the query together */
    wpath =
        (wchar_t *)calloc((size_t)uc.dwUrlPathLength + uc.dwExtraInfoLength + 2, sizeof(wchar_t));
    r = (WhReq *)calloc(1, sizeof(*r));
    if (whost == NULL || wpath == NULL || r == NULL) {
        free(r);
        r = NULL;
        ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
        goto done;
    }
    InitializeCriticalSection(&r->cs);
    r->ev = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (r->ev == NULL) {
        DeleteCriticalSection(&r->cs);
        free(r);
        r = NULL;
        ico_net_fail(out, ICO_NET_E_FAILED, "no event");
        goto done;
    }
    if (job->post_data != NULL) {
        r->post = (char *)malloc(job->post_len + 1);
        if (r->post == NULL) {
            ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
            goto done;
        }
        memcpy(r->post, job->post_data, job->post_len);
        r->post_len = (DWORD)job->post_len;
    }
    memcpy(whost, uc.lpszHostName, uc.dwHostNameLength * sizeof(wchar_t));
    if (uc.dwUrlPathLength != 0) {
        memcpy(wpath, uc.lpszUrlPath, uc.dwUrlPathLength * sizeof(wchar_t));
    } else {
        wpath[0] = L'/';
    }
    if (uc.dwExtraInfoLength != 0) {
        memcpy(wpath + wcslen(wpath), uc.lpszExtraInfo, uc.dwExtraInfoLength * sizeof(wchar_t));
    }

    ses = WinHttpOpen(wua, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                      WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
    if (ses == NULL) {
        wh_fail(out, NULL, WH_CALL, "open");
        goto done;
    }
    WinHttpSetTimeouts(ses, ICO_NET_CONNECT_TIMEOUT_MS, ICO_NET_CONNECT_TIMEOUT_MS,
                       ICO_NET_TIMEOUT_MS, ICO_NET_TIMEOUT_MS);
    if (WinHttpSetStatusCallback(
            ses, wh_callback, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES,
            0) == WINHTTP_INVALID_STATUS_CALLBACK) {
        wh_fail(out, NULL, WH_CALL, "callback");
        goto done;
    }
    con = WinHttpConnect(ses, whost, uc.nPort, 0);
    if (con == NULL) {
        wh_fail(out, NULL, WH_CALL, "connect");
        goto done;
    }
    r->req = WinHttpOpenRequest(con, job->post_data != NULL ? L"POST" : L"GET", wpath, NULL,
                                WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (r->req == NULL) {
        wh_fail(out, NULL, WH_CALL, "request");
        goto done;
    }
    /* the request's context from here on, so that even a request closed
       before it was sent reports its HANDLE_CLOSING to r */
    rctx = (DWORD_PTR)r;
    WinHttpSetOption(r->req, WINHTTP_OPTION_CONTEXT_VALUE, &rctx, sizeof(rctx));
    WinHttpSetOption(r->req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
    if (job->post_data != NULL) {
        char hdr[256];

        snprintf(hdr, sizeof(hdr), "Content-Type: %s\r\n", job->content_type);
        whdr = wide(hdr);
        if (whdr == NULL) {
            ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
            goto done;
        }
    }

    wh_arm(r);
    if (!WinHttpSendRequest(r->req, whdr != NULL ? whdr : WINHTTP_NO_ADDITIONAL_HEADERS,
                            whdr != NULL ? (DWORD)-1L : 0,
                            r->post != NULL ? (LPVOID)r->post : WINHTTP_NO_REQUEST_DATA,
                            r->post_len, r->post_len, rctx)) {
        wh_fail(out, NULL, WH_CALL, "send");
        goto done;
    }
    w = wh_wait(r, WH_SENT, stop, stop_arg, deadline);
    if (w != WH_OK) {
        wh_fail(out, r, w, "send");
        goto done;
    }
    wh_arm(r);
    if (!WinHttpReceiveResponse(r->req, NULL)) {
        wh_fail(out, NULL, WH_CALL, "receive");
        goto done;
    }
    w = wh_wait(r, WH_HEADERS, stop, stop_arg, deadline);
    if (w != WH_OK) {
        wh_fail(out, r, w, "receive");
        goto done;
    }
    if (!WinHttpQueryHeaders(r->req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen,
                             WINHTTP_NO_HEADER_INDEX)) {
        wh_fail(out, NULL, WH_CALL, "status");
        goto done;
    }
    for (;;) {
        DWORD avail, got;

        /* asynchronous: the counts come in the callback, the pointers NULL */
        wh_arm(r);
        if (!WinHttpQueryDataAvailable(r->req, NULL)) {
            wh_fail(out, NULL, WH_CALL, "query");
            goto done;
        }
        w = wh_wait(r, WH_DATA, stop, stop_arg, deadline);
        if (w != WH_OK) {
            wh_fail(out, r, w, "query");
            goto done;
        }
        EnterCriticalSection(&r->cs);
        avail = r->bytes;
        LeaveCriticalSection(&r->cs);
        if (avail == 0) {
            break;
        }
        wh_arm(r);
        if (!WinHttpReadData(r->req, r->buf,
                             avail < (DWORD)sizeof(r->buf) ? avail : (DWORD)sizeof(r->buf), NULL)) {
            wh_fail(out, NULL, WH_CALL, "read");
            goto done;
        }
        w = wh_wait(r, WH_READ, stop, stop_arg, deadline);
        if (w != WH_OK) {
            wh_fail(out, r, w, "read");
            goto done;
        }
        EnterCriticalSection(&r->cs);
        got = r->bytes;
        LeaveCriticalSection(&r->cs);
        if (got == 0) {
            break;
        }
        if (ico_net_body_append(out, r->buf, got) != 0) {
            goto done; /* too large or out of memory: said in out */
        }
    }
    if (out->body == NULL && ico_net_body_append(out, "", 0) != 0) {
        goto done;
    }
    out->error = ICO_NET_OK;
    out->status = (int)status;

done:
    if (r != NULL) {
        wh_release(r);
    }
    if (con != NULL) {
        WinHttpCloseHandle(con);
    }
    if (ses != NULL) {
        WinHttpCloseHandle(ses);
    }
    free(whdr);
    free(wpath);
    free(whost);
    free(wua);
    free(wurl);
}

static const IcoNetBackend k_winhttp = {"winhttp", ICO_NET_STOP_POLL_MS + ICO_NET_CANCEL_WAIT_MS,
                                        winhttp_open, winhttp_perform, winhttp_close};

const IcoNetBackend *ico_net_platform_backend(void)
{
    return &k_winhttp;
}
