# RetroAchievements (casual mode)

The port's client for [RetroAchievements](https://retroachievements.org), in casual mode
only, as RetroAchievements' terms for this port ask: casual unlocks only, never hardcore; the
existing set for the original game, used as it is; a clear, unique User-Agent. The library, its
wrapper, the network layer (Windows and Linux) and the host side that runs them in the game
(`port/ra/ra_host.c`, "In the running game" below) are in the program; Options > Achievements
(its account row and the one list's two marks a row) signs in and shows the rows through
`port/ra/ra_host.h`
([UI.md](UI.md#retroachievements)). Until someone signs in, or while no account is kept, nothing is made
and the program makes no network calls.

This page is technical. The port's achievements list is this set's 32, tracked by the port on
every disc and, when signed in, by RetroAchievements on the same rows ("The achievements list"
below; [GAME_FEATURES.md](GAME_FEATURES.md#achievements-and-the-game-state-view)).

## What is vendored

rcheevos, RetroAchievements' MIT client library, in `port/third_party/rcheevos/`: only the files
`rc_client` needs, unmodified, at upstream's paths. `port/third_party/rcheevos/README.md` names
the tag, the commit and every file; [THIRD_PARTY.md](../THIRD_PARTY.md) has the row and
`tools/notices/manifest.json` the notice. Left out: the disc hashing (`rhash/` but its MD5,
which the unlock request's signature and the progress block's checksum use), the editor API, the
external and RAIntegration clients, libretro support.

`port/ra/CMakeLists.txt` builds it as the static library `ico_rcheevos` (warnings off, pthreads or
a Windows critical section for its mutex, `fmod` from the C library) and the wrapper
`port/ra/ra_client.c` as `ico_ra`; `ico_ra_host` (`ra_host.c`, `ra_account.c`, `ra_hash.c`) links
both and the network layer into `ico_pc`, with `ra_host_live.c` (the program's wiring, compiled
into `ico_pc` only).

## Casual only: where it is enforced

rc_client starts in hardcore (`rc_client_create`, `port/third_party/rcheevos/src/rc_client.c:173`).
The wrapper makes casual the only state:

1. **Off at creation.** `ico_ra_create` calls `rc_client_set_hardcore_enabled(rc, 0)` before
   anything else can run, and turns encore and unofficial achievements off.
2. **No way back.** `port/ra/ra_client.h` names no rcheevos type and no hardcore switch; the
   `rc_client_t` object never leaves `ra_client.c`. The test `ra_client` reads the header and
   fails if it names `rc_client_t`, `rc_client.h`, `set_hardcore` or `hardcore_enabled`.
3. **Checked again each frame.** `ico_ra_frame`, `ico_ra_idle` and `ico_ra_load_game` turn
   hardcore off (and log `ra: hardcore was on; turned off (casual mode only)`) if it ever reads on.
4. **Every request checked before it leaves.** rcheevos writes its hardcore state into a
   request's `h` field: the unlock (`awardachievement`, `src/rapi/rc_api_runtime.c:646`, from
   `src/rc_client.c:4771`, which took it from the state at the unlock, `:4849`), the session start
   (`startsession`, `src/rapi/rc_api_user.c:124`, from `src/rc_client.c:2020`) and the ping
   (`ping`, `src/rapi/rc_api_runtime.c:587`, from `src/rc_client.c:5743`). The wrapper's send
   function (`server_call` in `ra_client.c`) runs `ico_ra_request_is_hardcore` over the URL's
   query and the POST body: any `h` field that is not exactly `0` (`h=1`, `h=`, a bare `h`) and the
   request is not sent; rc_client gets a client error, the refusal is counted
   (`ico_ra_refused`) and logged (`ra: a request asked for hardcore and was not sent (N refused)`).
5. **Leaderboards.** In casual mode rc_client neither activates (`src/rc_client.c:1608`) nor
   evaluates (`:6454`) leaderboards, and refuses to submit an entry
   (`rc_client_submit_leaderboard_entry`, `:5464`, "entry submission not allowed in softcore").
   The `allow_leaderboards_in_softcore` flag that would change this is internal to rcheevos and
   nothing sets it here. ICO's set has one leaderboard (a timed run); it does not run in casual
   mode.

## Memory: the peek rule

rcheevos numbers the PlayStation 2's memory as EE RAM from 0 to `0x01FFFFFF` at the EE's own
addresses and the scratchpad from `0x02000000` to `0x02003FFF` (EE `0x70000000`)
(`src/rcheevos/consoleinfo.c:816`). The wrapper maps the scratchpad back and reads every address
one byte at a time through the host's peek function, which has `ico_gs_peek`'s shape
(`port/include/ico_gamestate.h`): the selected disc's fixed globals from the tick's snapshot,
nothing else.

- **Unserved memory reads as 0 bytes.** rc_client's memory callback returns the number of bytes it
  read, 0 for an invalid address (`include/rc_client.h:25`). The wrapper returns the bytes the
  peek served before the first one it did not. At the set's load rc_client reads one byte at every
  address the set uses (`rc_client_validate_addresses`, `src/rc_client.c:1346`, the read at
  `:1363`) and turns off each achievement or leaderboard that reads an invalid one ("Disabled
  achievement N. Invalid address ..."): an address the port does not serve can never unlock
  anything by mistake.
- **Each unserved address is logged once and listed.**
  `ra: the set reads 0x0028FE74 (1 byte, 0 served), which the port does not serve: the
  achievements that read it stay off (1 such address)`; `ico_ra_unserved_count` and
  `ico_ra_unserved_address` give them in the order first read, `ico_ra_unserved_reads` counts
  every short read. A signed-in run therefore lists every address the set needs that the peek
  layer lacks. Addresses are only added to the peek layer from evidence; none is guessed.
- **Reads happen on the game's thread only.** The wrapper turns rc_client's background reads off
  (`rc_client_set_allow_background_memory_reads(rc, 0)`; rc_client defaults to on,
  `src/rc_client.c:175`), so the load's address check is queued
  (`rc_client_queue_activate_game`, `:2001`) and runs inside the next `ico_ra_frame` or
  `ico_ra_idle`. The load's completion arrives there too.

Named limits (in `port/ra/ra_client.h`): `ICO_RA_UNSERVED_MAX` (256) unserved addresses listed,
the rest counted with one line `ra: more than 256 addresses the port does not serve; the rest are
counted only`; `ICO_RA_USER_AGENT_MAX` (256) bytes for the User-Agent.

## The network seam

Nothing in `port/ra` opens a socket. rc_client hands every request to its server-call function
(`include/rc_client.h:35`); the wrapper turns it into an `IcoRaRequest` for the host's
`IcoRaHost.send`:

- `url`: `https://retroachievements.org/dorequest.php` for every API call (the host rcheevos
  builds in, `src/rapi/rc_api_common.c`); an image request (not used yet) is a GET of a media URL.
- `post_data`: the fields, URL-encoded (`r=<api>&u=<user>&t=<token>&...`); `NULL` means a GET.
- `content_type`: `application/x-www-form-urlencoded` with a body (`src/rapi/rc_api_common.h`).
- `user_agent`: see below.

The strings live only for the send call (rc_client frees the request when it returns): a sender
that answers later copies them. Each request is answered exactly once with `ico_ra_reply(reply,
status, body, length)`: the HTTP status and body, or `ICO_RA_REPLY_RETRY` (no answer, may be
retried: a timeout, no network) or `ICO_RA_REPLY_FAILED` (no answer, not to be retried) with the
error's text as the body (`include/rc_api_request.h:71-72`). The reply is to be given on the
thread that calls `ico_ra_frame` and `ico_ra_idle`: the network layer queues its answers and
delivers them there, so rc_client's callbacks and events all run on the game's thread.

What rc_client asks of the network: sign-in (`login2`), the game's set by hash
(`achievementsets`), the session (`startsession`), unlocks (`awardachievement`, retried with a
growing delay up to 120 s while the server cannot be reached, `src/rc_client.c:4684`), and a ping
every 2 minutes with the rich presence text while frames run (`:5771`). Bodies are small; the
set's answer is JSON with every achievement's title, description and condition.

## The network layer

`port/net` is the port's only network code, and it sends one kind of request: HTTPS to
RetroAchievements. The program makes its queue only through `port/ra/ra_host.c`, once someone
signs in or an account is kept; there is no config key.

- **The rule.** `ico_net_submit` sends only a URL that starts `https://` and whose host is
  `retroachievements.org` or one of its subdomains (`ICO_NET_HOST`), with no port, no user
  information and no spaces or control characters (`ico_net_url_allowed`). Anything else is
  answered "refused" without a lookup or a connection, and logged (`net: refused a request to
  example.invalid (only https to retroachievements.org is sent; not sent)`). No redirect is
  followed (libcurl `CURLOPT_FOLLOWLOCATION` 0 and its protocols limited to `https`; WinHTTP
  `WINHTTP_OPTION_REDIRECT_POLICY_NEVER` and the secure flag; Android
  `setInstanceFollowRedirects(false)`; `NSURLSession`'s redirect delegate method answering
  `nil`): a 3xx reply is the answer.
- **TLS is the system's.** Windows: WinHTTP (`winhttp.dll`, part of Windows; linked through
  mingw-w64's `libwinhttp.a`, which both toolchains carry), Schannel underneath, the system's
  proxy settings (`WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY`). Linux: the system's libcurl, loaded at
  run time (`dlopen("libcurl.so.4")`, then `libcurl-gnutls.so.4`), with whatever TLS library and
  certificate store the distribution built it with. The Linux package may need only SDL3, the C
  library and its parts and the loader (`tools/package_linux.sh` fails on any other `NEEDED`
  entry), and it already relies on loading system libraries by name for sound (SDL3's PipeWire,
  PulseAudio and ALSA backends); libcurl follows the same route, so the program gains no
  dependency. Without libcurl one line says so (`net: no HTTPS on this system (libcurl
  (libcurl.so.4) is not installed): RetroAchievements is unavailable, the game is unaffected`)
  and every request is answered "unavailable". The certificate check is never switched off:
  libcurl's `CURLOPT_SSL_VERIFYPEER` 1 and `CURLOPT_SSL_VERIFYHOST` 2 are set explicitly,
  WinHTTP's security flags are never touched. No TLS library is vendored. libcurl's option
  numbers are its stable ABI, written in `net_curl.c` from `include/curl/curl.h`
  (https://github.com/curl/curl/blob/curl-8_11_1/include/curl/curl.h); no curl header is needed
  to build.
- **Android: `HttpsURLConnection`** (`net_android.c` and the app's own Java class
  `com.defnf.icopc.IcoNet`, `android/app/src/main/java/com/defnf/icopc/IcoNet.java`), with the
  system's TLS (Conscrypt) and certificate store; no library is added.
  `ico_net_android_prepare`, called by `ra_host_live.c` at start on the program's main thread
  (`ico-main`, an SDL thread attached to Java) on its own stack, before the boot, finds the class
  through the activity's class loader, as `host_android.c` does for its own classes (a thread
  SDL started cannot `FindClass` the app's classes: it gets the system class loader), and keeps it
  (a global reference), its methods and fields and the `JavaVM` for the run (`net:
  com.defnf.icopc.IcoNet found through the activity's class loader on thread N "ico-main"; kept
  for the run`). The queue's open and close make no Java call. Reason: the Settings page's
  layouts run in the game's Main fiber (`lt_ext_add_layout` procs, run by `ExecIcoMisc`), so a
  sign-in makes the queue on a fiber's stack in the fiber pool (`0x3c10000000` on the owner's
  phone), far below the thread's own stack, and Android's runtime refuses a Java call made there:
  before invoking a method it compares the frame's address with the thread's stack end and throws
  `StackOverflowError`, returning null (`art/runtime/reflection.cc`, `InvokeWithVarArgs`, from AOSP's
  source as remembered, not re-read here, and the fixed device run is what confirms it). That
  is how `SDL_GetAndroidActivity` (SDL 3.4.18: `Android_JNI_GetEnv`, then
  `CallStaticObjectMethod(SDLActivity.getContext)`, read from the shipped `libSDL3.so`'s code)
  returned NULL in the first device test, with the environment itself valid. When the start's
  search failed, an open looks again only where `on_thread_stack` (the frame inside
  `pthread_getattr_np`'s stack) says Java can be called, and otherwise fails naming the thread and
  the stack (`asked on thread N "ico-main" on a stack at 0x... outside the thread's 0x...-0x... (a
  game fiber's), where Java refuses calls`). The worker (an `ico_thread`, its own stack) attaches
  itself to Java for each request and detaches after. Each request runs on a Java thread of its own (`IcoNet.start`), so the
  worker only waits (`IcoNet.await`, 50 ms at a time). `setUseCaches(false)`; the app installs
  no `CookieHandler` or `ResponseCache` (a request made while one is installed fails rather
  than send a cookie); the User-Agent and `Content-Type` are set as given, the POST body with
  `setFixedLengthStreamingMode`; Java zeroes its copy of the body once the request is done.
  The manifest asks for `android.permission.INTERNET`, a normal permission granted at install
  (the player is never asked), and sets `android:usesCleartextTraffic="false"` (also Android's
  default for the app's target SDK, 35): plain http could not be sent from the app at all.
  Minification is off (`app/build.gradle`, `minifyEnabled = false`), so no keep rule is needed
  for a class only native code calls; turning R8 on would need one for `IcoNet`.
- **macOS and iOS: `NSURLSession`** (`net_apple.m`, Objective-C, linked with `-framework
  Foundation`; the top `CMakeLists.txt` enables `OBJC` on Apple for it). One session per request,
  from `ephemeralSessionConfiguration` (which keeps no caches, cookies or credentials on disk:
  Apple's `NSURLSessionConfiguration` documentation) with its cookie store, cache
  and credential store also set to nil and cookies never set; the system's trust evaluation (the
  delegate answers no authentication challenge). The body is collected by the delegate on the
  session's own queue, up to `ICO_NET_REPLY_MAX` (a larger `Content-Length` or body cancels the
  task); the worker waits on the delegate's condition 50 ms at a time. App Transport Security
  asks nothing of https to a host with a current certificate, so `Info.plist` gains no key; the
  macOS app is signed ad hoc without entitlements (`tools/package_macos.sh`) and is not
  sandboxed, so `com.apple.security.network.client` is not needed (it would be in a sandboxed
  build); the iOS app is an unsigned IPA for LiveContainer (`tools/package_ios.sh`), which needs
  no network entitlement either. Foundation copies the POST body (`HTTPBody` is a copy
  property): the port cannot wipe that copy.
- **`net_stub.c`** (every request answered "unavailable") is built only for a system with none of
  these; every platform the port ships on has a backend. A backend that does not open (a Linux
  system without a usable libcurl, the Android class not found) fails that sign-in and is tried
  again at the next one (`ra_host.c` `open_session`); it is not "unavailable" for the run.
- **The queue.** `ico_net_submit(net, url, post_data or NULL, content_type, user_agent, done,
  userdata)` copies every string (rc_client frees its request as soon as the server call
  returns); a line break in the User-Agent or the content type becomes a space, so neither can
  add a header. One worker thread (`ico_thread`) performs the requests one after another; a
  POST carries `Content-Type` and the User-Agent and nothing else (libcurl's `Expect:` is
  removed). `ico_net_pump` hands the finished replies back on the thread that calls it, each
  exactly once, with the HTTP status and body, or an error kind and its text: `ICO_NET_E_TRANSPORT`
  (no answer: lookup, connection, TLS, timeout; may work later), `_REFUSED`, `_UNAVAILABLE`,
  `_TOO_LARGE`, `_CLOSED`, `_FAILED`. `ico_net_destroy` stops the worker (a request in flight
  is abandoned, below), joins it, and answers every request still open with `ICO_NET_E_CLOSED`,
  each once, a request submitted from a callback meanwhile too.
- **Quitting never waits on the network.** A request in flight is waited on in slices of
  `ICO_NET_STOP_POLL_MS` (50 ms) with the stop checked between them, and abandoned at the next
  check; `ico_net_exit_wait_ms` gives the backend's bound, logged at start (`quitting waits at
  most N ms for a request in flight`) and when a request was abandoned (`net: a request in
  flight was abandoned at shutdown: stopped in 12 ms (at most 50)`).
  - Linux: libcurl's multi interface, `curl_multi_poll` with a 50 ms timeout ("blocks until
    activity is detected on at least one of the handles or timeout_ms has passed", and waits the
    timeout even with no file descriptor: https://curl.se/libcurl/c/curl_multi_poll.html). The one
    step that could hold a stop is a name lookup. A libcurl built without asynchronous lookups
    times a lookup out with `SIGALRM` only, which the needed `CURLOPT_NOSIGNAL` turns off
    (https://curl.se/libcurl/c/CURLOPT_CONNECTTIMEOUT_MS.html), so such a libcurl is not used; and
    with the threaded resolver, removing a transfer waits for a lookup still in progress unless
    `CURLOPT_QUICK_EXIT` is 1 ("canceling and/or forgetting about a resolver thread",
    https://curl.se/libcurl/c/CURLOPT_QUICK_EXIT.html, added in 7.87.0; the code:
    `Curl_resolver_kill` in https://github.com/curl/curl/blob/curl-8_11_1/lib/asyn-thread.c#L546-L558
    waits unless `quick_exit` is 1, and `destroy_async_data` detaches a thread still in the
    lookup, #L406-L419). So the port needs libcurl 7.87.0 or later with `AsynchDNS`
    (`curl_version_info`); an older one is reported like a missing one (`net: no HTTPS on this
    system (libcurl.so.4 is 7.81.0; the port needs 7.87.0 or later with asynchronous lookups)`).
    Bound: `ICO_NET_STOP_POLL_MS` plus libcurl's non-blocking removal of the transfer (it closes
    the socket; a blocked resolver thread is left to end by itself).
  - Windows: WinHTTP in asynchronous mode (`WINHTTP_FLAG_ASYNC`, a status callback set on the
    session and inherited by the request: Microsoft's `WinHttpSetStatusCallback` page, Remarks).
    Each step's completion is awaited on an event in 50 ms slices; on a stop the request handle
    is closed, which "can terminate an in-progress asynchronous request"
    (https://learn.microsoft.com/en-us/windows/win32/api/winhttp/nf-winhttp-winhttpclosehandle,
    Remarks; the same page says a synchronous request must never be closed that way, which is why
    the layer does not use one). The page also says callbacks can still arrive for the closed
    handle and the context must live until `WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING`: the request's
    state (its body copy, read buffer, event) is freed only after that notification, awaited for
    at most `ICO_NET_CANCEL_WAIT_MS` (1000 ms); if it has not come by then the state is left
    allocated rather than waited on, with a line (`net: WinHTTP did not confirm the cancelled
    request within 1000 ms; its N bytes are left allocated`). Bound: `ICO_NET_STOP_POLL_MS +
    ICO_NET_CANCEL_WAIT_MS` (1050 ms), the second part only if WinHTTP is slow to confirm.
  - Android: the request runs on its own Java thread; the worker waits on it in 50 ms slices
    (`Object.wait`) and on a stop calls `IcoNet.cancel`, which marks the request and calls
    `HttpURLConnection.disconnect` on yet another thread (a TLS socket's close can block) and
    returns at once; the request's thread ends by itself (a name lookup in progress is not
    interrupted, it is left to finish). Bound: `ICO_NET_STOP_POLL_MS`.
  - macOS and iOS: the worker waits on the delegate's `NSCondition` in 50 ms slices and on a
    stop calls `cancel` on the task and `invalidateAndCancel` on the session, neither of which
    waits; the session keeps the delegate (and the body it collects) until it is done with
    them. Bound: `ICO_NET_STOP_POLL_MS`.
  - The Android and Apple backends also enforce `ICO_NET_TIMEOUT_MS` for the whole request
    themselves (the worker's deadline, then the same cancel), as their own timeouts are per
    read.
- **Named limits** (`port/net/net.h`): `ICO_NET_REPLY_MAX` (4 MiB) per reply body; a longer one
  is dropped and logged (`net: a reply from retroachievements.org passed 4194304 bytes (the most
  kept) and was dropped`), the request answered "too large"; a set's JSON is far smaller.
  `ICO_NET_CONNECT_TIMEOUT_MS` (10 s) for the lookup and connection, `ICO_NET_TIMEOUT_MS` (30 s)
  for the whole request (a request that runs out is answered as no answer); these bound a
  request, not quitting, which the two constants above bound.
- **Log lines.** `net: HTTPS through libcurl (the system's TLS), to retroachievements.org only`
  (`winhttp`, `HttpsURLConnection`, `NSURLSession` on the other systems), at a queue's first
  request `net: the first request (to retroachievements.org) goes out through
  HttpsURLConnection`, `net: libcurl.so.4 loaded (libcurl <version>, <its build's host
  triplet>)`, `net: retroachievements.org: no answer: <reason>` (Android: the Java exception's
  class and message, `UnknownHostException: Unable to resolve host ...`; Apple: the error's
  description, domain and code, `... (NSURLErrorDomain -1009)`),
  and the refusal, unavailable and too-large lines above. They name the host, never the path,
  the query or the body.
- **The glue.** `port/ra/ra_net.c`: `ico_ra_net_send` is the `IcoRaHost.send` function (its user
  pointer the `IcoNet`); each reply goes to `ico_ra_reply` from `ico_net_pump`. No answer
  (`ICO_NET_E_TRANSPORT`) becomes `ICO_RA_REPLY_RETRY`, so rc_client retries an unlock later;
  every other error becomes `ICO_RA_REPLY_FAILED`. The order is fixed: `ico_net_pump` on the game's
  thread before `ico_ra_frame` or `ico_ra_idle`; at the end `ico_net_destroy` first (it answers
  what is open while rc_client is there to take it; rc_client's callbacks touch the client, so
  an answer after `ico_ra_destroy` would use freed memory), then `ico_ra_destroy`.
- **What the end frees.** rcheevos's `rc_client_destroy` does not free the work rc_client has
  scheduled for a later `rc_client_idle` (`state.scheduled_callbacks` in `rc_client.c`), nor what
  that work holds: a set's load whose last answer came with no frame or idle after it
  (`rc_client_queue_activate_game`: the load's state with the whole set, eight allocations, about
  6.5 KB with the test's set of five), and an unlock that waits for its next try
  (`rc_client_award_achievement_callback`). The first happens whenever the queue's last answers
  arrive inside `ico_net_destroy`: a quit, a sign-out or a new sign-in while the set loads. So
  `ico_ra_destroy` gives the load up first (`rc_client_unload_game`), then runs each piece of
  scheduled work once with no request sent (`server_call` answers it as failed for good), which
  is rc_client's own way to free it: the load's done function runs with 0 (`ra: the game's set
  did not load: The requested game is no longer active`), a waiting unlock raises
  `ICO_RA_EV_SERVER_ERROR` (`ra: award_achievement (201) still waited for the server at the end
  and was given up, not sent again`). No memory is read there. `ra_client_test` (`check_end`)
  checks both in any build; `ra_host_test` `shutdown_as_set_answers` holds the session's answer
  until the queue stops, which a sanitizer build's leak check at exit failed on every run before
  (and about one run in eight by chance in the cases that shut down right after a sign-in).
- **Tests.** `net_queue` runs the queue and libcurl against an HTTP server inside the test on
  the loopback address. Plain http to the loopback address is allowed only by `ICO_NET_TEST_LOOPBACK`, a compile
  definition of the test's own build of the queue (`ico_net_loopback`); the program's `ico_net`
  is compiled without it and refuses anything but https to RetroAchievements. `ra_net` runs the
  glue with a fake backend. The Java and Objective-C backends cannot run on the build host:
  `net_queue` checks what they share (the URL rule, `ico_net_header_ok`, the reply ceiling of
  `ico_net_body_append`, and shutdown through a fake backend that waits in slices as they do);
  the rest is checked on a device by the log lines above. No test sends a request off the
  machine.

## What is sent, to whom, when

For the player documentation's privacy note, when RetroAchievements can be switched on:

The port sends nothing over the network unless the player signs in to RetroAchievements. After
that it sends HTTPS requests to RetroAchievements (`retroachievements.org`) only, and only for
RetroAchievements: the sign-in (the user name and, once, the password, after that the token the
server gave in place of the password), asking for the game's achievement set by the disc's hash
(an MD5 of the boot file's name and bytes, which identifies the game's release, not the
player's copy), starting a
session, each achievement earned, and every two minutes while playing a ping carrying the game's
rich presence text (where the player is in the game, as the set defines it). Every request
carries the User-Agent above: the port's name and version, the operating system's name and
version, and rcheevos's version. The connection itself shows the server the player's IP address,
as any connection does. Nothing else is sent: no host name, no user name of the computer, no
hardware identifiers, no logs, no save data. The password is never stored; the user name and the
token are, in a file of their own (`retroachievements-account.txt`; on a phone or tablet in the
app's private storage, left out of the phone's own backups and transfers to a new device) that a
bug report and the game's backup never include, deleted at sign-out. No other host is contacted,
and nothing is sent for the port's own marks on the achievements list ("The achievements list"
below).

## The User-Agent

`ICO-PC/<version> (<platform>) rcheevos/<its version>`, built once at creation by
`ico_ra_user_agent_format` from `IcoRaHost.version` and `IcoRaHost.os`, with rcheevos's own clause
(`rc_client_get_user_agent_clause`, `src/rc_client.c:7129`):

- version: the package label (`ICO_VERSION_LABEL`, `port/platform/ico_version.h.in`) without its
  leading `v`; `0.0.0-dev` for a development build (an empty label);
- system: what `ico_os_text` (`port/net/os_text.c`) gives: `Windows 11` or `Windows 10` (from
  ntdll's `RtlGetVersion`, which reports the real version whatever the program's manifest says;
  11 is version 10.0 with build 22000 or later), `Linux 6.14` (the kernel release's major and minor
  only, from `uname`: the rest of the release string can name a distribution's build), `Android
  13` (the system property `ro.build.version.release`, which is what `Build.VERSION.RELEASE`
  reads, through `__system_property_get` in C: no Java call and no thread to attach for the same
  text), `macOS 15.2` and `iOS 18.1` (`NSProcessInfo`'s `operatingSystemVersion`, in
  `net_apple.m`). Android's, macOS's and iOS's become name and major[.minor] through
  `ico_os_version_text` (`8.1.0` gives `Android 8.1`; text after the numbers is dropped; a release
  that does not start with a digit, such as a preview's code name, is not used). When the version
  cannot be read: the system's name alone (`Android`, `ra_host_live.c` `platform_text`). Never the
  architecture, the device's model, the host name or a user name (the owner's rule). Left out when
  empty;
- in the version, spaces, `/` and parentheses become `-`; in the platform, parentheses do.

Example: `ICO-PC/<version> (Windows 11) rcheevos/12.5`; a development build on Linux:
`ICO-PC/0.0.0-dev (Linux 6.14) rcheevos/12.5`; `(Android 13)`, `(macOS 15.2)`, `(iOS 18.1)` on the
others (`ra_net_test` checks the form). RetroAchievements' guide to the format:
https://github.com/RetroAchievements/rcheevos/wiki/rc_client-integration#user-agent-header

## Sign-in

`ico_ra_login_password` once; the server answers with the user name and a token
(`src/rapi/rc_api_user.c`, the `User` and `Token` fields), which `ico_ra_user_name` and
`ico_ra_user_token` give. Those two are what to keep; the password is never kept. Every later
start uses `ico_ra_login_token`. Decided: the token is kept in a file of its own, never in
`ico-pc.ini`, because a bug report's zip carries the whole `ico-pc.ini` (`port/platform/report.c`
adds it) and the report must never hold the token. `port/ra/ra_account.c` keeps it ("The account's
file" below). Sign-in log lines: `ra: signed in as <user>`, `ra: sign-in failed: <reason>`.

`ico_ra_login_end` tells the host how a sign-in ended (`ICO_RA_END_OK`, `_REFUSED` for rcheevos's
`RC_INVALID_CREDENTIALS`, `RC_EXPIRED_TOKEN` and `RC_ACCESS_DENIED`, `_NO_ANSWER` for
`RC_NO_RESPONSE`, `_FAILED` for the rest); rcheevos does not retry a sign-in itself, so the host
does (below). rcheevos names the account in three of its own info lines ("Attempting to log in
<user> (with token)", "<user> logged in successfully", "Logging <user> out",
`src/rc_client.c:824,857,733,877`); the wrapper writes them with the name replaced by "the
account", so `ra: signed in as <user>` is the only log line that names it.

## The game's hash

`ico_ra_load_game` takes the disc's RetroAchievements hash; the port works it out itself, so
rcheevos's disc hashing is not built. rcheevos's definition for the PlayStation 2
(`rc_hash_ps2`, https://github.com/RetroAchievements/rcheevos/blob/v12.5.0/src/rhash/hash_disc.c#L981):

1. read `SYSTEM.CNF` from the disc's root (its first 2047 bytes) and find the `BOOT2` line; take
   its value after `=`, drop a leading `cdrom0:` and any `\`, and stop at a space or `;`
   (`rc_hash_find_playstation_executable`, same file, line 864): the boot file's name without its
   `;1`;
2. MD5 of that name's bytes followed by the whole boot file's bytes (its size from the directory
   record, capped at 64 MiB; `rc_hash_cd_file`, line 174).

The extracted archive keeps the boot file byte for byte (`disc/<name>`) and the directory records
in `meta.json` (`port/data/archive.h`), so the hash can be computed from the archive.

## Progress in save states

`rc_client_serialize_progress_sized` writes the runtime's state for the loaded set: a marker,
chunks for the memory references (16 bytes each), the achievements' and leaderboards' condition
states and the rich presence, then an end chunk and an MD5 (at least 28 bytes,
`src/rcheevos/runtime_progress.c:21`). `ico_ra_progress_size` gives the size; the test's set of
three achievements and one leaderboard takes 100 bytes. Loading a state without this block resets
the runtime (`rc_client_deserialize_progress` with `NULL`). The wrapper's `ico_ra_progress_save`
and `ico_ra_progress_load` do both (a refused block resets as well); the save state's block that
carries it is in "In the running game".

## In the running game

`port/ra/ra_host.c` runs the wrapper in the program, behind two headers: `ra_host.h` for the
settings page (the state, the game's set, sign-in and sign-out) and `ra_host_port.h` for the
program (the start, the per-vsync poll, the save state's block, the end). `ra_host_live.c` gives
it the program's parts: `ico_gs_peek`, the user folder (`ico_host_pref_dir`), the package label,
the mounted disc's hash, the popup and the port's achievements' suspension.

- **One thread.** Everything runs on the host loop's thread, the one that runs the game's
  vsyncs and pumps the window (`port/platform/main_host.c`): the network queue's answers,
  rc_client's callbacks and events, the frames and the settings page's calls. The status the
  page reads is a plain copy.
- **The set's list.** `ico_ra_host_achievement_count` and
  `ico_ra_host_achievement` (at the end of `ra_host.h`) give the loaded set's core achievements:
  id, title, description, points, and unlocked for the account (either mode: rc_client's
  softcore or hardcore bit), else not checked (rc_client's
  `RC_CLIENT_ACHIEVEMENT_BUCKET_UNSUPPORTED`), else locked. The copy is taken on the host loop's thread from
  `rc_client_create_achievement_list` (`ico_ra_achievements` in `ra_client.c`, grouped by lock
  state, at most `ICO_RA_HOST_ACH_MAX`), again at most once a vsync and whenever the state or the
  set changes, so an unlock shows at the next vsync; texts are cut at a whole UTF-8 character to
  `ICO_RA_HOST_ACH_TITLE_MAX` and `_DESC_MAX`. Empty unless signed in with the set
  `ICO_RA_GAME_READY`. The merged rows below are built from it; the Achievements page reads those.
  `ra_host_test` `snapshot_list` checks it over the fake backend.
- **Start and end.** `main_host.c` calls `ico_ra_host_live_start` once the disc is mounted and
  the save state registry is set up, before the boot. With no network backend
  (`ICO_RA_HOST_UNAVAILABLE`: a build with `net_stub.c`, for the run) or no kept account (`ICO_RA_HOST_SIGNED_OUT`) nothing is made: no client, no queue, no
  thread, no socket. With a kept account the queue and the client are made and the token signs
  in. A sign-in from the page makes them the same way; sign-out ends them. At the end
  (`at_shutdown`) and at sign-out `ico_net_destroy` runs first (it answers what is open while
  the client can take it), then `ico_ra_destroy`.
- **The account's file.** `retroachievements-account.txt`, in the folder `ra_host_live.c`
  `account_dir` gives. On Windows, Linux and macOS that is the user folder, beside `config.toml`
  (the portable folder in a portable install, as `ico_host_pref_dir` gives it). On Android the
  user folder is the app's folder on the shared storage (`Android/data/com.defnf.icopc/files`),
  which a USB cable reaches and which, on Android 9 and older, another app holding the storage
  permission may read (Android's guide to app-specific storage,
  https://developer.android.com/training/data-storage/app-specific#external); so the account
  goes in the app's internal files folder instead (`SDL_GetAndroidInternalStoragePath`,
  `Context.getFilesDir()`, `/data/user/0/com.defnf.icopc/files`), which only the app can read.
  The backup rules (`res/xml/backup_rules.xml`, `data_extraction_rules.xml`) list the files they
  keep and do not name it, so Android's backup and device transfer leave it out. On iOS the user
  folder is `Documents`, which the Files app shows (`Info.plist` `UIFileSharingEnabled`); the
  account goes in a folder of its own, `retroachievements` in SDL's preference folder under
  `Library` (`SDL_GetPrefPath`), which the Files app does not show. The token is a credential and
  must not travel to another device, so at every start that folder is marked excluded from iCloud
  and device backups (`NSURLIsExcludedFromBackupKey` on the folder, `ra_account_apple.m`). The mark
  is on the folder rather than the file because the file is written as `<file>.tmp` and renamed
  over the old one, a new file each time, which would drop a mark set on the file. A folder
  that is never backed up (`Library/Caches`, `tmp`) was not used: the system may empty those when
  space runs low, which would sign the player out. The keychain was not used either: the iOS app
  is an unsigned IPA run inside LiveContainer, and its keychain access depends on LiveContainer's
  signing. If the mark cannot be set, the folder is not used and nothing is kept (`ra: the
  account's folder <dir> could not be kept out of backups (<reason>): no account is kept on this
  device`; the sign-in lasts the session); else `ra: the account's folder <dir> is kept out of
  iCloud and device backups`. macOS: the file stays in the user folder
  (`~/Library/Application Support/ico-pc/ico-pc`), which Time Machine backs up as it backs up
  `config.toml`. That backup is on the player's own disk, but Migration Assistant restoring from it
  to another Mac would carry the token with it, as a Windows roaming profile would. This is left
  as it is: keeping it out would need the same folder of its own and mark on macOS. The
  `the account is kept in <path>` line names the folder. Its text:
  three comment lines, then `user = <name>` and `token = <token>` (`ra_account.c`). Written
  whole to `<file>.tmp` and renamed over the old one (`ico_rename_replace`, after `ico_fsync`);
  on Linux, Android, macOS and iOS the file is made owner-only (mode 0600, `open` and `fchmod`); on Windows
  it takes the user folder's permissions (the user's profile). Written after a password sign-in
  and when the server's name or token differs from the kept ones; deleted at sign-out. Not in
  `ico-pc.ini` or `config.toml`: a bug report's zip carries both (`port/platform/report.c`),
  and neither the report nor the backup (`port/platform/backup.c`, an explicit list) takes this
  file; `report_test` checks the zip.
- **The kept sign-in.** At start the token signs in. Refused (`ICO_RA_END_REFUSED`): the file is
  deleted, the state is `ICO_RA_HOST_SIGNED_OUT` with the server's words as the message, the
  session ends, one log line. No answer (`ICO_RA_END_NO_ANSWER`): the file is kept, the state is
  `ICO_RA_HOST_FAILED` with a message, and the token is tried again after
  `ICO_RA_HOST_RETRY_MS` (2 minutes; `ra_host_port.h`). A password sign-in that fails ends the
  session and keeps nothing; the password is handed to the queue (which copies it into the
  request and wipes the copy before freeing it, `net_queue.c`, `net_winhttp.c`) and never kept.
- **The disc's hash.** Worked out once per run, when signed in and the set is first wanted
  (`ra_hash.c`, "The game's hash" above), from the mounted game data's `SYSTEM.CNF` and boot
  file, and logged. A disc the server does not know (`RC_NO_GAME_LOADED`, its answer "Unknown
  game") ends as `ICO_RA_GAME_UNKNOWN` with the message "RetroAchievements has no achievements
  for this disc."; nothing is checked. A set that could not be fetched is tried again after
  `ICO_RA_HOST_RETRY_MS`.
- **Frames.** `port/platform/host_loop.c` calls `ico_ra_host_vsync` once per host vsync, after
  the game's threads ran and the port's achievements' poll took the tick's snapshot
  (`ico_ach_host_poll`), and outside every save state load (those run at the loop's quiescent
  point, `ico_state_host_poll`, after the step). At a vsync where the game's Main tick moved,
  rc_client runs as many frames as vsyncs passed since the tick before, at most
  `ICO_RA_HOST_TICK_FRAMES_MAX` (4): RetroAchievements' PlayStation 2 frame is a vsync, and the
  game's memory changes only at its Main ticks (2 vsyncs on the European disc, 1 or 2 on the
  others). At every other vsync, and whenever the game is not stepping (menus, the pause, photo
  mode: no Main tick moves), `ico_ra_idle` runs instead (rcheevos's retries and the session's
  ping). While the port's own achievements are suspended (`ico_gs_achievements_suspended`:
  developer mode, a jump to a stage, the model viewer, the Extras credits, an Unused content
  room, the cheat-like variants) only the idle work runs, logged when it starts and ends. The
  first vsync after a state load takes the tick as it is and runs no frame.
- **Unlocks.** An unlock is handed to the port's list (`env.notice` with the achievement's id,
  `ico_ach_remote_unlocked` in `ra_host_live.c`), which raises the popup (`ui_popup_push`, the
  body wrapped as the port's achievements wrap theirs) with the server's title and description,
  once, at the frame it happens, whether or not the server has answered, unless the port unlocked
  the same row within `ICO_ACH_PAIR_SECONDS` ("The achievements list" below); up to
  `ICO_RA_HOST_NOTICES` (8) wait for room in the popup queue. They show whatever the port's own
  achievements' `[game]` setting is. The popup's font covers ASCII, Latin-1, Latin Extended-A
  and the typographic punctuation (`tools/subset_font_arimo.py`); a set's text outside those
  shows the missing-glyph box. Offline: rcheevos sends the unlock again with a growing delay
  (up to 120 s, `src/rc_client.c:4684`) and raises "disconnected"; the host turns that into
  the status message "An unlock is waiting for RetroAchievements' answer; it is sent again
  until the server takes it." and clears it at "reconnected". rcheevos keeps waiting unlocks in
  memory only: one not taken by the end of the run is lost, and the achievement unlocks again
  the next time its conditions are met.
- **Progress in save states.** The registry block `ra.progress` (`ICO_STATE_FRESH`,
  `ICO_RA_HOST_PROGRESS_BYTES`, 64 KiB; registered last in `state_port.c`): a 64-byte head (the
  marker `ICORAPR1`, the game's id, the progress's size, the disc's hash) and
  `ico_ra_progress_save`'s bytes. `state_host.c` packs it before every state's copy (saves and
  the replay anchors); the progress only while a set is loaded (otherwise the head gives size 0).
After an exact
  load the progress is put back when the head matches the loaded set; a state without the block
  (an earlier build's: `state_block_absent`), with none in it, of another set, or refused by
  rcheevos starts every condition over (`ico_ra_progress_load(NULL)`), logged. A state that
  continues from its checkpoint (`state_checkpoint_live.c`) starts them over too. FRESH means a
  state saved before the block existed still loads and the block keeps this run's bytes until
  the reset; the block is a port global outside the game's data ranges
  (`port/platform/game_data_range.h`), so the game's code hashes and the legacy tables
  (`port/state_legacy/README.md`) are unaffected.
- **The block's name and size are fixed.** Every state that holds the block carries
  `ra.progress` at 65536 bytes (`ICO_RA_HOST_STATE_BLOCK`, `ICO_RA_HOST_PROGRESS_BYTES`,
  `port/ra/ra_host_port.h`, the one place both are written; `ra_host_live.c` registers it and
  `state_host.c` looks it up by that name). A state's blocks are matched by name and size
  (`state_xbuild.c`): a later version that renames the block or changes its size refuses those
  states' exact resume, and they continue from their checkpoint. Keep both. Grow only inside the
  block, behind its head's marker, which a later reader can version. `ra_host_test`
  `state_file_round_trip` pins both and runs whole state files through the registry and the
  state file's writer and reader (`state_file.h`, as `state_host.c` uses them):
  - a state saved signed in mid-progress loads with rc_client's progress exactly as saved;
  - a state saved signed in loads signed out, and one saved signed out loads signed in, both
    without a refusal (the conditions start over);
  - a state whose registry had no block is another build's state here, and the load's hook
    starts the conditions over.
  The port's own list carries no block: a load holds it until play settles
  (`ico_gs_state_replaced`, `achievements_test` `test_replaced`).
- **The set's addresses.** When the set loads, one line lists every address it reads, with the
  bytes a frame reads there and whether the port serves all of them (`ICO_RA_SET_ADDRESSES_MAX`,
  4096, are listed): `ra: the set reads 28 addresses, the port serves 28 of them (each with the
  bytes a frame reads; one not served switches its achievements off): 0x0028FE74 1 B, ...`. The
  list is rcheevos's own memory references of the loaded set (`ico_ra_set_address`; the
  wrapper reads them from the vendored `src/rc_client_internal.h` and
  `src/rcheevos/rc_internal.h`, built with the same switches as `ico_rcheevos`), each with the
  bytes rcheevos reads for its size (`rc_memref_shared_size`, `src/rcheevos/memref.c:612`: 8 bits,
  a bit or a nibble read 1 byte, 16 bits 2, 24 and 32 bits 4). The line before it counts the
  core achievements: `ra: the set is checked as the game runs: 32 achievements, 0 unlocked by
  this account; 32 checked, 0 switched off (...)` (`ico_ra_achievement_states`, from
  `rc_client_create_achievement_list`).
- **What switches an achievement off.** Three things in the vendored rcheevos: at the load, a
  1-byte read at one of its addresses that the port does not serve
  (`rc_client_validate_addresses`, `src/rc_client.c:1346`); in any frame, a read that comes back
  shorter than its size, such as a 16-bit read at the last byte of a served global
  (`rc_client_peek` and `rc_client_peek_le` → `rc_client_invalidate_processing_memref`,
  `:5864-5899`), so an address served for its first byte only passes the load and is switched off
  at the first frame (the summary's `not served` names it beforehand); and a condition that does
  not parse (`Parse error`, `:2113-2128`). Reads through a pointer are not checked that way
  (`processing_memref` is not set for them). rcheevos logs each (`Disabled achievement N. Invalid
  address ...`).
- **The European set's "Map ID".** RetroAchievements' code note names 0x28FE74 "Map ID" (an 8-bit
  read); it is the stage word of `stageMgrMsg` (`ico2/common/src/main.c`; `StgMgrMsg`, main.h:
  `int cmd; int stage; ...`), the stage the latest stage switch asked for
  (`stgmgrForceSwitch*`, `ico2/common/src/StageManager.c`): the game's stage number, the room it
  is in or going to. `ico_gs_peek` serves the word on every disc at its link's address
  (`port/game/gamestate.c`, the source beside each row).
- **The password and the token never reach the log.** The host logs neither, nor any request's
  body; rcheevos's lines name the account as "the account" (Sign-in, above). `ra_host_test`
  reads its whole log, with rcheevos at every level, and checks it.

## The achievements list

Marks go one way, from the account to the port's list: no local unlock, one granted at the file's
read included ([GAME_FEATURES.md](GAME_FEATURES.md#achievements-and-the-game-state-view)), is ever
sent; the server hears only of what rc_client sees in the game's memory while signed in.

The port's list (`port/game/achievements.c`) is this set's 32 core achievements, keyed by their
ids, with conditions the port wrote from the game's code (the set's logic is not used or read
from a client). Both trackers mark the same rows:

- **The merged rows.** `ico_ra_host_row_count` and `ico_ra_host_row` (`ra_host.h`,
  `IcoRaHostRow`) give the page one row per achievement of the port's list, in its order: the id,
  the points, the title and description (the server's when signed in with the set loaded and the
  id in it, `text_from_server`; else the port's English), the port's own mark and its time
  (`local_unlocked`, `local_time`, `local_play_secs`, `local_from_account`), and
  RetroAchievements' state: `ICO_RA_HOST_ROW_NOT_SIGNED_IN`, `_NOT_CHECKED` (signed in, but no
  set for the disc, the set not loaded yet, the id not in it, or rc_client cannot check it),
  `_LOCKED` or `_UNLOCKED`. The rows are taken on the host loop's thread from the port's list
  (`env.local_count`, `env.local_row`) and the set's copy above, at most once a vsync and
  whenever the state or the set changes. `ra_host_test` `merged_rows` checks them with a fake
  list.
- **One unlock, one popup.** The port's popup for a row and RetroAchievements' notice of the
  same achievement within `ICO_ACH_PAIR_SECONDS` (60 s of the game's Main ticks,
  `port/game/achievements.h`) show one popup. RetroAchievements first: its notice is the popup
  and the row is unlocked locally too. Only one side (another disc, signed out, a switched-off
  achievement, a moment more than the window apart): that side's popup, once.
- **The account's unlocks carried over.** Each time the set is loaded for the signed-in account
  (`H.carry_due` at `on_load`, `carry_over` at the next vsync), every achievement the account
  has unlocked, in either mode (rc_client's softcore or hardcore bit: another client's hardcore
  unlock counts), is handed to the port's list (`env.account_unlocks`,
  `ico_ach_account_unlocks`), which marks each row it has not yet unlocked with the account's
  unlock time (rc_client's `unlock_time`; now when none is given) and play time 0, with no popup
  (they were earned before), writes `achievements.toml` once and logs `achievements: N carried
  over from the account: <ids>`. An unlock during play comes as the notice above and is carried
  the same way. Signing out removes nothing; another account signing in adds its unlocks and
  removes nothing. `ra_host_test` `carried_over` checks the hand-over (two unlocked on the fake
  account, one of them hardcore) and `achievements_test` `test_carry` the list's side.
- **Only play counts.** The port's list unlocks nothing from a loaded game: after any
  replacement of the game's state (a save state, either way; a card's Continue or Load; New Game;
  the title; a game over; another disc; the start) its rows wait for a second of calm play
  (`ico_gs_state_replaced`, [GAME_FEATURES.md](GAME_FEATURES.md#achievements-and-the-game-state-view)).
  rc_client's own conditions start over at a state load as before.
- **One way.** The port's own unlocks never ask RetroAchievements for anything: nothing in the
  port's list reaches rc_client, and only the set's own conditions, evaluated by rc_client in
  casual mode, award on the account. Every guarantee in "Casual only" above holds as it was.

## Log lines

All start with `ra: `: `client ready, casual mode only; User-Agent ...`, `signed in as ...`,
`game N loaded (title), casual mode`, `the game's set did not load: ...`, `achievement N earned:
title`, `every achievement of the game earned`, `the server refused <api> (N): ...`, `an unlock is
waiting for the server`, `the waiting unlocks went through`, the unserved-address and refusal
lines above, and rcheevos's own messages at its info level as `ra: rcheevos: ...` (the account
named "the account"; never the password or the token).

The host's (`ra_host.c`, `ra_host_live.c`): `signed out (no account kept); nothing is sent`,
`unavailable on this system (this build has no HTTPS backend); nothing is sent`, `the network
layer did not open (the line above says why; N times this run); nothing is sent; the next sign-in
tries again` (the state is then FAILED with "No secure connection could be opened. Try signing in
again.", so the page offers the fields again; with a kept account `the account is kept; the
queue is tried again in 2 minutes` and the retry after `ICO_RA_HOST_RETRY_MS`), `signing in with
the kept account`, `signing in with a password (used for this request only, never kept)`, `the
account is kept in <path> (the user name and the token)`, `RetroAchievements refused the kept
sign-in (<reason>); the account's file was deleted; signed out`, `the kept sign-in got no answer
(<reason>); the account is kept and tried again in 2 minutes`, `signed out; the account's file
is deleted; nothing more is sent`, `the hash is MD5 of the boot file's name SCES_507.60 and its
N bytes`, `the disc's RetroAchievements hash: <32 hex digits>`, `the set is checked as the game
runs: N achievements, K unlocked by this account; A checked, D switched off (...)`, `the set
reads N addresses, the port serves S of them (...): 0x... 1 B, 0x... 4 B not served, ...`, `RetroAchievements knows no set for
this disc (hash ...): nothing is checked`, `the set was not fetched (<reason>); tried again in 2
minutes`, `frames held while the port's achievements are suspended (...)`, `frames run again`,
`the state's achievement progress is back (N bytes)`, `no achievement progress put back
(<reason>): the set's conditions start over`, `a state loaded from its checkpoint: the set's
conditions start over`.

## Still to come

Any addresses the set needs that the peek layer does not serve yet (the set's summary line names
them at load).
