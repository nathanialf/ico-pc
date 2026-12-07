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
 * Synchronous mode on the queue's worker thread.  WinHTTP's documentation
 * says never to close a synchronous request's handle to cancel it
 * (WinHttpCloseHandle, Remarks), so a request on the wire runs to its end
 * or its timeouts (ICO_NET_CONNECT_TIMEOUT_MS, ICO_NET_TIMEOUT_MS) when the
 * layer shuts down; the body is read in pieces and the stop is checked
 * between them.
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

static void fail_last(IcoNetResult *out, const char *step)
{
    DWORD e = GetLastError();
    int kind = ICO_NET_E_TRANSPORT;

    if (e == ERROR_NOT_ENOUGH_MEMORY || e == ERROR_INVALID_PARAMETER) {
        kind = ICO_NET_E_FAILED;
    }
    /* ERROR_WINHTTP_NAME_NOT_RESOLVED, _CANNOT_CONNECT, _TIMEOUT,
       _SECURE_FAILURE (the certificate), _CONNECTION_ERROR: no answer */
    ico_net_fail(out, kind, "WinHTTP %s failed (error %lu)", step, (unsigned long)e);
}

static void winhttp_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                            IcoNetResult *out)
{
    wchar_t *wurl = wide(job->url);
    wchar_t *wua = wide(job->user_agent);
    wchar_t *whost = NULL;
    wchar_t *wpath = NULL;
    wchar_t *whdr = NULL;
    HINTERNET ses = NULL, con = NULL, req = NULL;
    URL_COMPONENTS uc;
    DWORD flags = 0;
    DWORD status = 0, slen = sizeof(status);
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;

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
    if (whost == NULL || wpath == NULL) {
        ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
        goto done;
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
                      WINHTTP_NO_PROXY_BYPASS, 0);
    if (ses == NULL) {
        fail_last(out, "open");
        goto done;
    }
    WinHttpSetTimeouts(ses, ICO_NET_CONNECT_TIMEOUT_MS, ICO_NET_CONNECT_TIMEOUT_MS,
                       ICO_NET_TIMEOUT_MS, ICO_NET_TIMEOUT_MS);
    con = WinHttpConnect(ses, whost, uc.nPort, 0);
    if (con == NULL) {
        fail_last(out, "connect");
        goto done;
    }
    req = WinHttpOpenRequest(con, job->post_data != NULL ? L"POST" : L"GET", wpath, NULL,
                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (req == NULL) {
        fail_last(out, "request");
        goto done;
    }
    WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
    if (job->post_data != NULL) {
        char h[256];

        snprintf(h, sizeof(h), "Content-Type: %s\r\n", job->content_type);
        whdr = wide(h);
        if (whdr == NULL) {
            ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
            goto done;
        }
    }
    if (!WinHttpSendRequest(
            req, whdr != NULL ? whdr : WINHTTP_NO_ADDITIONAL_HEADERS, whdr != NULL ? (DWORD)-1L : 0,
            job->post_data != NULL ? (LPVOID)job->post_data : WINHTTP_NO_REQUEST_DATA,
            (DWORD)job->post_len, (DWORD)job->post_len, 0)) {
        fail_last(out, "send");
        goto done;
    }
    if (!WinHttpReceiveResponse(req, NULL)) {
        fail_last(out, "receive");
        goto done;
    }
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen,
                             WINHTTP_NO_HEADER_INDEX)) {
        fail_last(out, "status");
        goto done;
    }
    for (;;) {
        char buf[16384];
        DWORD got = 0;

        if (stop(stop_arg)) {
            ico_net_fail(out, ICO_NET_E_CLOSED, "the network layer is shutting down");
            goto done;
        }
        if (!WinHttpReadData(req, buf, sizeof(buf), &got)) {
            fail_last(out, "read");
            goto done;
        }
        if (got == 0) {
            break;
        }
        if (ico_net_body_append(out, buf, got) != 0) {
            goto done; /* too large or out of memory: said in out */
        }
    }
    if (out->body == NULL && ico_net_body_append(out, "", 0) != 0) {
        goto done;
    }
    out->error = ICO_NET_OK;
    out->status = (int)status;

done:
    if (req != NULL) {
        WinHttpCloseHandle(req);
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

static const IcoNetBackend k_winhttp = {"winhttp", winhttp_open, winhttp_perform, winhttp_close};

const IcoNetBackend *ico_net_platform_backend(void)
{
    return &k_winhttp;
}
