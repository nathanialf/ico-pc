/*
 * port/net/net_apple.m
 *
 * The macOS and iOS backend of the network layer (net_backend.h): the
 * system's own HTTPS, Foundation's NSURLSession (docs/port/RA.md, "The
 * network layer").  No library of its own; linked with -framework
 * Foundation.
 *
 *   - One session per request, made from the ephemeral configuration (no
 *     cookies, no cache, no credentials kept on disk) with its cookie
 *     store, cache and credential store also taken away, so nothing of a
 *     request outlives it.  The system's TLS and trust evaluation: the
 *     delegate answers no authentication challenge itself.
 *   - No redirect is followed: the delegate's redirect method answers nil,
 *     so the 3xx reply itself is the answer (as with the other backends).
 *   - The reply body is collected by the delegate (on the session's own
 *     queue) up to ICO_NET_REPLY_MAX; a longer one (or a Content-Length
 *     above it) cancels the task.
 *   - perform waits on the delegate's condition in ICO_NET_STOP_POLL_MS
 *     slices, the stop and ICO_NET_TIMEOUT_MS checked between them; a stop
 *     cancels the task and invalidates the session without waiting, and the
 *     delegate (kept by the session until it is invalidated) owns
 *     everything the session's queue can still touch.
 *
 * Written to compile with and without automatic reference counting (the
 * build passes no -fobjc-arc today): every object kept past its statement
 * is released through ICO_NA_RELEASE, which is nothing under ARC.
 */
#import <Foundation/Foundation.h>
#include <TargetConditionals.h>

#include <stdio.h>
#include <string.h>

#include "ico_thread.h"
#include "net_backend.h"

#if __has_feature(objc_arc)
#define ICO_NA_RELEASE(x) ((void)0)
#else
#define ICO_NA_RELEASE(x) [(x) release]
#endif

@interface IcoNetDelegate : NSObject <NSURLSessionDataDelegate>
{
  @public
    NSCondition *cond;
    NSMutableData *data;
    NSInteger status;
    NSInteger errorCode; /* NSURLErrorDomain's code, 0 for none */
    int otherError;      /* an error of another domain */
    int tooLarge;
    int done;
    char msg[160];
}
@end

@implementation IcoNetDelegate

- (instancetype)init
{
    self = [super init];
    if (self != nil) {
        cond = [[NSCondition alloc] init];
        data = [[NSMutableData alloc] init];
    }
    return self;
}

#if !__has_feature(objc_arc)
- (void)dealloc
{
    [cond release];
    [data release];
    [super dealloc];
}
#endif

- (void)URLSession:(NSURLSession *)session
                          task:(NSURLSessionTask *)task
    willPerformHTTPRedirection:(NSHTTPURLResponse *)response
                    newRequest:(NSURLRequest *)request
             completionHandler:(void (^)(NSURLRequest *))completionHandler
{
    (void)session;
    (void)task;
    (void)response;
    (void)request;
    completionHandler(nil); /* the 3xx reply is the answer */
}

- (void)URLSession:(NSURLSession *)session
              dataTask:(NSURLSessionDataTask *)task
    didReceiveResponse:(NSURLResponse *)response
     completionHandler:(void (^)(NSURLSessionResponseDisposition))completionHandler
{
    long long declared = [response expectedContentLength];

    (void)session;
    (void)task;
    [cond lock];
    if ([response isKindOfClass:[NSHTTPURLResponse class]]) {
        status = [(NSHTTPURLResponse *)response statusCode];
    }
    if (declared > (long long)ICO_NET_REPLY_MAX) {
        tooLarge = 1;
    }
    [cond unlock];
    completionHandler(declared > (long long)ICO_NET_REPLY_MAX ? NSURLSessionResponseCancel
                                                              : NSURLSessionResponseAllow);
}

- (void)URLSession:(NSURLSession *)session
          dataTask:(NSURLSessionDataTask *)task
    didReceiveData:(NSData *)more
{
    int cancel = 0;

    (void)session;
    [cond lock];
    if ([data length] + [more length] > (NSUInteger)ICO_NET_REPLY_MAX) {
        tooLarge = 1;
        cancel = 1;
    } else {
        [data appendData:more];
    }
    [cond unlock];
    if (cancel) {
        [task cancel];
    }
}

- (void)URLSession:(NSURLSession *)session
                    task:(NSURLSessionTask *)task
    didCompleteWithError:(NSError *)error
{
    (void)session;
    (void)task;
    [cond lock];
    if (error != nil) {
        const char *text = [[error localizedDescription] UTF8String];

        if ([[error domain] isEqualToString:NSURLErrorDomain]) {
            errorCode = [error code];
        } else {
            otherError = 1;
        }
        snprintf(msg, sizeof(msg), "%s (%s %ld)", text != NULL ? text : "no description",
                 [[error domain] UTF8String], (long)[error code]);
    }
    done = 1;
    [cond broadcast];
    [cond unlock];
}

@end

/* nothing to load: Foundation is always there; a context that is not NULL */
static char k_apple_ctx;

static void *apple_open(char *why, size_t n)
{
    (void)why;
    (void)n;
    return &k_apple_ctx;
}

static void apple_close(void *ctx)
{
    (void)ctx;
}

/* the delegate's outcome, into out (its lock held) */
static void take_outcome(IcoNetDelegate *d, IcoNetResult *out)
{
    if (d->tooLarge) {
        ico_net_fail(out, ICO_NET_E_TOO_LARGE, "the reply passed %u bytes",
                     (unsigned)ICO_NET_REPLY_MAX);
    } else if (d->otherError) {
        ico_net_fail(out, ICO_NET_E_FAILED, "%s", d->msg);
    } else if (d->errorCode == NSURLErrorAppTransportSecurityRequiresSecureConnection ||
               d->errorCode == NSURLErrorUnsupportedURL) {
        ico_net_fail(out, ICO_NET_E_REFUSED, "%s", d->msg);
    } else if (d->errorCode != 0) {
        /* lookup, connection, TLS (a certificate that does not check out
           included), timeouts, a cut connection: no answer */
        ico_net_fail(out, ICO_NET_E_TRANSPORT, "%s", d->msg);
    } else {
        NSUInteger len = [d->data length];

        out->error = ICO_NET_OK;
        if (ico_net_body_append(out, [d->data bytes], (size_t)len) == 0) {
            out->status = (int)d->status;
        }
    }
}

static void apple_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                          IcoNetResult *out)
{
    double deadline = ico_thread_now_ms() + ICO_NET_TIMEOUT_MS;

    (void)ctx;
    if (!ico_net_header_ok(job->url) || !ico_net_header_ok(job->user_agent) ||
        (job->post_data != NULL && !ico_net_header_ok(job->content_type))) {
        ico_net_fail(out, ICO_NET_E_FAILED, "a URL or header that is not printable ASCII");
        return;
    }
    @autoreleasepool {
        NSURL *url = [NSURL URLWithString:[NSString stringWithUTF8String:job->url]];
        NSURLSessionConfiguration *cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        NSMutableURLRequest *req;
        IcoNetDelegate *d;
        NSURLSession *session;
        NSURLSessionDataTask *task;
        int stopped = 0, timed_out = 0;

        if (url == nil || [[url scheme] caseInsensitiveCompare:@"https"] != NSOrderedSame) {
            ico_net_fail(out, ICO_NET_E_REFUSED, "not an https URL");
            return;
        }
        cfg.HTTPCookieStorage = nil;
        cfg.HTTPCookieAcceptPolicy = NSHTTPCookieAcceptPolicyNever;
        cfg.HTTPShouldSetCookies = NO;
        cfg.URLCache = nil;
        cfg.URLCredentialStorage = nil;
        cfg.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
        cfg.timeoutIntervalForRequest = ICO_NET_TIMEOUT_MS / 1000.0;
        cfg.timeoutIntervalForResource = ICO_NET_TIMEOUT_MS / 1000.0;

        req = [NSMutableURLRequest requestWithURL:url
                                      cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                  timeoutInterval:ICO_NET_TIMEOUT_MS / 1000.0];
        req.HTTPShouldHandleCookies = NO;
        [req setValue:[NSString stringWithUTF8String:job->user_agent]
            forHTTPHeaderField:@"User-Agent"];
        if (job->post_data != NULL) {
            /* HTTPBody is a copy property: the request keeps its own bytes,
               which Foundation frees (and the port cannot wipe) */
            req.HTTPMethod = @"POST";
            [req setValue:[NSString stringWithUTF8String:job->content_type]
                forHTTPHeaderField:@"Content-Type"];
            req.HTTPBody = [NSData dataWithBytes:job->post_data length:job->post_len];
        } else {
            req.HTTPMethod = @"GET";
        }

        d = [[IcoNetDelegate alloc] init];
        if (d == nil) {
            ico_net_fail(out, ICO_NET_E_FAILED, "out of memory");
            return;
        }
        /* the session keeps the delegate until it is invalidated; a nil
           queue: the session makes a serial queue of its own */
        session = [NSURLSession sessionWithConfiguration:cfg delegate:d delegateQueue:nil];
        task = [session dataTaskWithRequest:req];
        if (session == nil || task == nil) {
            [session invalidateAndCancel];
            ICO_NA_RELEASE(d);
            ico_net_fail(out, ICO_NET_E_FAILED, "the request could not start");
            return;
        }
        [task resume];

        [d->cond lock];
        while (!d->done) {
            if (stop(stop_arg)) {
                stopped = 1;
                break;
            }
            if (ico_thread_now_ms() >= deadline) {
                timed_out = 1;
                break;
            }
            [d->cond waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:ICO_NET_STOP_POLL_MS /
                                                                        1000.0]];
        }
        if (d->done) {
            take_outcome(d, out);
        }
        [d->cond unlock];

        if (stopped || timed_out) {
            /* never waits: the task's end comes on the session's queue
               later, to the delegate alone */
            [task cancel];
            [session invalidateAndCancel];
            if (stopped) {
                ico_net_fail(out, ICO_NET_E_CLOSED, "the network layer is shutting down");
            } else {
                ico_net_fail(out, ICO_NET_E_TRANSPORT, "no answer within %d ms",
                             ICO_NET_TIMEOUT_MS);
            }
        } else {
            [session finishTasksAndInvalidate];
        }
        ICO_NA_RELEASE(d);
    }
}

/* the User-Agent's system part (os_text.c): the system's name and
   operatingSystemVersion's major.minor */
int ico_net_apple_os_text(char *out, size_t n)
{
    char release[48];
    NSInteger major, minor;

    @autoreleasepool {
        NSProcessInfo *info = [NSProcessInfo processInfo];
        NSOperatingSystemVersion v = [info operatingSystemVersion];

        major = v.majorVersion;
        minor = v.minorVersion;
    }
    if (major <= 0) {
        return 0;
    }
    snprintf(release, sizeof(release), "%ld.%ld", (long)major, (long)(minor >= 0 ? minor : 0));
#if TARGET_OS_IPHONE
    return ico_os_version_text(out, n, "iOS", release) != 0;
#else
    return ico_os_version_text(out, n, "macOS", release) != 0;
#endif
}

static const IcoNetBackend k_apple = {"NSURLSession", ICO_NET_STOP_POLL_MS, apple_open,
                                      apple_perform, apple_close};

const IcoNetBackend *ico_net_platform_backend(void)
{
    return &k_apple;
}
