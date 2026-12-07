package com.defnf.icopc;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.CookieHandler;
import java.net.HttpURLConnection;
import java.net.ResponseCache;
import java.net.URL;
import java.net.URLConnection;
import java.util.Arrays;

import javax.net.ssl.HttpsURLConnection;

// One RetroAchievements request over the platform's HTTPS
// (HttpsURLConnection, the system's TLS and certificate store), for
// port/net/net_android.c, the Android backend of the port's network layer
// (docs/port/RA.md, "The network layer"). Reached from native code only.
//
// start() runs the request on a thread of its own and returns at once; the
// native worker waits on it in slices (await) and checks the layer's stop
// between them, so quitting never waits on the network: cancel() marks the
// request and disconnects it from yet another thread (a TLS socket's close
// may block), and the request's own thread ends by itself. The native side
// has already applied the layer's URL rule (https to retroachievements.org
// only); this class refuses anything but https once more.
//
// No redirect is followed, nothing is cached, no cookie is sent or kept
// (the app installs no CookieHandler or ResponseCache; a request made while
// one is installed is refused rather than sent), the User-Agent is the
// native side's exactly, the reply body is kept up to max bytes. The fields
// are read by net_android.c once await() says the request is done.
final class IcoNet implements Runnable {
    // net.h's ICO_NET_ values
    static final int OK = 0;
    static final int TRANSPORT = 1;
    static final int REFUSED = 2;
    static final int TOO_LARGE = 4;
    static final int CLOSED = 5;
    static final int FAILED = 6;

    private final String url;
    private final byte[] post;
    private final String contentType;
    private final String userAgent;
    private final int connectMs;
    private final int readMs;
    private final int max;

    // the outcome, set once by finish() before done
    int kind = FAILED;
    int status;
    byte[] body;
    String msg = "";

    private boolean done;
    private boolean cancelled;
    private HttpURLConnection conn;

    private IcoNet(String url, byte[] post, String contentType, String userAgent, int connectMs,
            int readMs, int max) {
        this.url = url;
        this.post = post;
        this.contentType = contentType;
        this.userAgent = userAgent;
        this.connectMs = connectMs;
        this.readMs = readMs;
        this.max = max;
    }

    // post null: a GET
    static IcoNet start(String url, byte[] post, String contentType, String userAgent,
            int connectMs, int readMs, int max) {
        IcoNet r = new IcoNet(url, post, contentType, userAgent, connectMs, readMs, max);
        Thread t = new Thread(r, "ico-net");
        t.setDaemon(true);
        t.start();
        return r;
    }

    // true once the request is done (waits at most ms)
    synchronized boolean await(int ms) {
        if (!done && ms > 0) {
            try {
                wait(ms);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
        return done;
    }

    // the layer stopped, the request ran out of time or its reply is too
    // large: never waits
    void cancel() {
        final HttpURLConnection c;
        synchronized (this) {
            cancelled = true;
            c = conn;
            conn = null;
        }
        if (c != null) {
            Thread t = new Thread(new Runnable() {
                @Override
                public void run() {
                    c.disconnect();
                }
            }, "ico-net-cancel");
            t.setDaemon(true);
            t.start();
        }
    }

    private synchronized boolean isCancelled() {
        return cancelled;
    }

    private synchronized void finish(int k, int s, byte[] b, String m) {
        if (done) {
            return;
        }
        kind = cancelled && k != OK && k != TOO_LARGE ? CLOSED : k;
        status = s;
        body = b;
        msg = m != null ? m : "";
        done = true;
        notifyAll();
    }

    private static String describe(Throwable e) {
        String m = e.getMessage();
        return e.getClass().getSimpleName() + (m != null ? ": " + m : "");
    }

    @Override
    public void run() {
        HttpURLConnection c = null;
        try {
            if (CookieHandler.getDefault() != null || ResponseCache.getDefault() != null) {
                finish(FAILED, 0, null, "a cookie handler or response cache is installed");
                return;
            }
            URL u = new URL(url);
            if (!"https".equalsIgnoreCase(u.getProtocol())) {
                finish(REFUSED, 0, null, "not https");
                return;
            }
            URLConnection uc = u.openConnection();
            if (!(uc instanceof HttpsURLConnection)) {
                finish(REFUSED, 0, null, "not an HTTPS connection");
                return;
            }
            c = (HttpURLConnection) uc;
            synchronized (this) {
                if (cancelled) {
                    finish(CLOSED, 0, null, "cancelled");
                    return;
                }
                conn = c;
            }
            c.setInstanceFollowRedirects(false);
            c.setUseCaches(false);
            c.setAllowUserInteraction(false);
            c.setConnectTimeout(connectMs);
            c.setReadTimeout(readMs);
            c.setRequestProperty("User-Agent", userAgent);
            if (post != null) {
                c.setRequestMethod("POST");
                c.setDoOutput(true);
                c.setRequestProperty("Content-Type", contentType);
                c.setFixedLengthStreamingMode(post.length);
                try (OutputStream os = c.getOutputStream()) {
                    os.write(post);
                }
            } else {
                c.setRequestMethod("GET");
            }
            int s = c.getResponseCode();
            if (s < 0) {
                finish(TRANSPORT, 0, null, "not a valid HTTP reply");
                return;
            }
            long declared = c.getContentLengthLong();
            if (declared > max) {
                finish(TOO_LARGE, 0, null, "the reply passed " + max + " bytes");
                return;
            }
            // 400 and above: the body is the error stream (may be none)
            InputStream in = s >= 400 ? c.getErrorStream() : c.getInputStream();
            ByteArrayOutputStream got = new ByteArrayOutputStream(
                    declared > 0 ? (int) declared : 16384);
            if (in != null) {
                try {
                    byte[] buf = new byte[16384];
                    int n;
                    while ((n = in.read(buf)) > 0) {
                        if (isCancelled()) {
                            finish(CLOSED, 0, null, "cancelled");
                            return;
                        }
                        if (got.size() + n > max) {
                            finish(TOO_LARGE, 0, null, "the reply passed " + max + " bytes");
                            return;
                        }
                        got.write(buf, 0, n);
                    }
                } finally {
                    in.close();
                }
            }
            finish(OK, s, got.toByteArray(), "");
        } catch (IOException e) {
            // lookup, connection, TLS (a certificate that does not check
            // out included), timeouts, a cut connection: no answer
            finish(TRANSPORT, 0, null, describe(e));
        } catch (RuntimeException e) {
            // SecurityException without the INTERNET permission, and the
            // rest
            finish(FAILED, 0, null, describe(e));
        } catch (OutOfMemoryError e) {
            finish(FAILED, 0, null, "out of memory for the reply");
        } finally {
            if (post != null) {
                // the sign-in's password or the token: not left in the heap
                Arrays.fill(post, (byte) 0);
            }
            synchronized (this) {
                conn = null;
            }
            if (c != null) {
                c.disconnect();
            }
            finish(FAILED, 0, null, "the request ended without an outcome");
        }
    }
}
