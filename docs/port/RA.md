# RetroAchievements (casual mode)

The port's client for [RetroAchievements](https://retroachievements.org), in casual mode
only, as RetroAchievements' terms for this port ask: casual unlocks only, never hardcore; the
existing set for the original game, used as it is; a clear, unique User-Agent. What exists so
far is the library, its wrapper and the network layer it will use (Windows and Linux), built and
tested on the host; nothing in the game or the window calls them, so the program makes no
network calls.

This page is technical. The port's own 30 achievements (`port/game/achievements.c`) are separate
and stay as they are.

## What is vendored

rcheevos, RetroAchievements' MIT client library, in `port/third_party/rcheevos/`: only the files
`rc_client` needs, unmodified, at upstream's paths. `port/third_party/rcheevos/README.md` names
the tag, the commit and every file; [THIRD_PARTY.md](../THIRD_PARTY.md) has the row and
`tools/notices/manifest.json` the notice. Left out: the disc hashing (`rhash/` but its MD5,
which the unlock request's signature and the progress block's checksum use), the editor API, the
external and RAIntegration clients, libretro support.

`port/ra/CMakeLists.txt` builds it as the static library `ico_rcheevos` (warnings off, pthreads or
a Windows critical section for its mutex, `fmod` from the C library) and the wrapper
`port/ra/ra_client.c` as `ico_ra`. Neither is linked into `ico_pc`.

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
RetroAchievements. It is built and tested but not linked into the program; nothing calls it yet
and there is no config key.

- **The rule.** `ico_net_submit` sends only a URL that starts `https://` and whose host is
  `retroachievements.org` or one of its subdomains (`ICO_NET_HOST`), with no port, no user
  information and no spaces or control characters (`ico_net_url_allowed`). Anything else is
  answered "refused" without a lookup or a connection, and logged (`net: refused a request to
  example.invalid (only https to retroachievements.org is sent; not sent)`). No redirect is
  followed (libcurl `CURLOPT_FOLLOWLOCATION` 0 and its protocols limited to `https`; WinHTTP
  `WINHTTP_OPTION_REDIRECT_POLICY_NEVER` and the secure flag).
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
- **Android, macOS and iOS** have no backend yet (`net_stub.c`): every request there is answered
  "unavailable", so every target links. Android will use `HttpsURLConnection` through the JNI
  bridge (with the `INTERNET` permission in the manifest), macOS and iOS `NSURLSession`.
- **The queue.** `ico_net_submit(net, url, post_data or NULL, content_type, user_agent, done,
  userdata)` copies every string (rc_client frees its request as soon as the server call
  returns); a line break in the User-Agent or the content type becomes a space, so neither can
  add a header. One worker thread (`ico_thread`) performs the requests one after another; a
  POST carries `Content-Type` and the User-Agent and nothing else (libcurl's `Expect:` is
  removed). `ico_net_pump` hands the finished replies back on the thread that calls it, each
  exactly once, with the HTTP status and body, or an error kind and its text: `ICO_NET_E_TRANSPORT`
  (no answer: lookup, connection, TLS, timeout; may work later), `_REFUSED`, `_UNAVAILABLE`,
  `_TOO_LARGE`, `_CLOSED`, `_FAILED`. `ico_net_destroy` stops the worker (libcurl abandons a
  request on the wire within about a second through its progress callback), joins it, and
  answers every request still open, those that never ran with `ICO_NET_E_CLOSED`, a request
  submitted from a callback meanwhile too.
- **Named limits** (`port/net/net.h`): `ICO_NET_REPLY_MAX` (4 MiB) per reply body; a longer one
  is dropped and logged (`net: a reply from retroachievements.org passed 4194304 bytes (the most
  kept) and was dropped`), the request answered "too large"; a set's JSON is far smaller.
  `ICO_NET_CONNECT_TIMEOUT_MS` (10 s) for the lookup and connection, `ICO_NET_TIMEOUT_MS` (30 s)
  for the whole request on Linux and for sending and each wait for the answer on Windows.
  WinHTTP cannot cancel a synchronous request (Microsoft's `WinHttpCloseHandle` page: "An
  application should never call WinHttpCloseHandle on a synchronous request"), so on Windows
  `ico_net_destroy` waits for a request already on the wire until it ends or times out.
- **Log lines.** `net: HTTPS through libcurl (the system's TLS), to retroachievements.org only`,
  `net: libcurl.so.4 loaded (<curl_version()>)`, `net: retroachievements.org: no answer: <reason>`,
  and the refusal, unavailable and too-large lines above. They name the host, never the path,
  the query or the body.
- **The glue.** `port/ra/ra_net.c`: `ico_ra_net_send` is the `IcoRaHost.send` function (its user
  pointer the `IcoNet`); each reply goes to `ico_ra_reply` from `ico_net_pump`. No answer
  (`ICO_NET_E_TRANSPORT`) becomes `ICO_RA_REPLY_RETRY`, so rc_client retries an unlock later;
  every other error becomes `ICO_RA_REPLY_FAILED`. The order is fixed: `ico_net_pump` on the game's
  thread before `ico_ra_frame` or `ico_ra_idle`; at the end `ico_net_destroy` first (it answers
  what is open while rc_client is there to take it; rc_client's callbacks touch the client, so
  an answer after `ico_ra_destroy` would use freed memory), then `ico_ra_destroy`.
- **Tests.** `net_queue` runs the queue and libcurl against an HTTP server inside the test on
  the loopback address. Plain http to the loopback address is allowed only by `ICO_NET_TEST_LOOPBACK`, a compile
  definition of the test's own build of the queue (`ico_net_loopback`); the program's `ico_net`
  is compiled without it and refuses anything but https to RetroAchievements. `ra_net` runs the
  glue with a fake backend. No test sends a request off the machine.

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
token are (once the sign-in page exists). No other host is contacted, and nothing is sent for the
port's own achievements.

## The User-Agent

`ICO-PC/<version> (<platform>) rcheevos/<its version>`, built once at creation by
`ico_ra_user_agent_format` from `IcoRaHost.version` and `IcoRaHost.os`, with rcheevos's own clause
(`rc_client_get_user_agent_clause`, `src/rc_client.c:7129`):

- version: the package label (`ICO_VERSION_LABEL`, `port/platform/ico_version.h.in`) without its
  leading `v`; `0.0.0-dev` for a development build (an empty label);
- system: what `ico_os_text` (`port/net/os_text.c`) gives: `Windows 11` or `Windows 10` (from
  ntdll's `RtlGetVersion`, which reports the real version whatever the program's manifest says;
  11 is version 10.0 with build 22000 or later), `Linux 6.14` (the kernel release's major and minor
  only, from `uname`: the rest of the release string can name a distribution's build); on
  Android, macOS and iOS the platform text the start's summary line names (`Android arm64`).
  Nothing else is read: no host name, no user name. Left out when empty;
- in the version, spaces, `/` and parentheses become `-`; in the platform, parentheses do.

Example: `ICO-PC/<version> (Windows 11) rcheevos/12.5`; a development build on Linux:
`ICO-PC/0.0.0-dev (Linux 6.14) rcheevos/12.5`. RetroAchievements' guide to the format:
https://github.com/RetroAchievements/rcheevos/wiki/rc_client-integration#user-agent-header

## Sign-in

`ico_ra_login_password` once; the server answers with the user name and a token
(`src/rapi/rc_api_user.c`, the `User` and `Token` fields), which `ico_ra_user_name` and
`ico_ra_user_token` give. Those two are what to keep; the password is never kept. Every later
start uses `ico_ra_login_token`. Sign-in log lines: `ra: signed in as <user>`, `ra: sign-in
failed: <reason>`.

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
the runtime (`rc_client_deserialize_progress` with `NULL`).

## Log lines

All start with `ra: `: `client ready, casual mode only; User-Agent ...`, `signed in as ...`,
`game N loaded (title), casual mode`, `the game's set did not load: ...`, `achievement N earned:
title`, `every achievement of the game earned`, `the server refused <api> (N): ...`, `an unlock is
waiting for the server`, `the waiting unlocks went through`, the unserved-address and refusal
lines above, and rcheevos's own messages at its info level as `ra: rcheevos: ...` (they name the
user, never the password or the token).

## Still to come

The network layer on Android, macOS and iOS (Windows and Linux are above), the sign-in page and
keeping the token,
computing the disc's hash, the calls from the game loop (`ico_ra_frame` once per game frame,
`ico_ra_idle` while paused or in menus), progress in save states, the Android network
permission, the player documentation and its privacy note, and any addresses the set needs that
the peek layer does not serve yet.
