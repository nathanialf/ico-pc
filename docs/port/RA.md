# RetroAchievements (casual mode)

The port's client for [RetroAchievements](https://retroachievements.org), in casual mode
only, as RetroAchievements' terms for this port ask: casual unlocks only, never hardcore; the
existing set for the original game, used as it is; a clear, unique User-Agent. What exists so
far is the library and its wrapper, built and tested on the host; nothing in the game or the
window calls it, and the port makes no network calls.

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

## The User-Agent

`ICO-PC/<version> (<platform>) rcheevos/<its version>`, built once at creation by
`ico_ra_user_agent_format` from `IcoRaHost.version` and `IcoRaHost.os`, with rcheevos's own clause
(`rc_client_get_user_agent_clause`, `src/rc_client.c:7129`):

- version: the package label (`ICO_VERSION_LABEL`, `port/platform/ico_version.h.in`) without its
  leading `v`; `0.0.0-dev` for a development build (an empty label);
- platform: the text the start's summary line names (`Windows x64`, `Linux arm64`, `Android
  arm64`, ...); left out when empty. The port logs no operating system version today; when the
  network layer adds one it goes into this part;
- in the version, spaces, `/` and parentheses become `-`; in the platform, parentheses do.

Example: `ICO-PC/0.0.0-dev (Linux x64) rcheevos/12.5`. RetroAchievements' guide to the format:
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

The network layer per platform with the system's own TLS, the sign-in page and keeping the token,
computing the disc's hash, the calls from the game loop (`ico_ra_frame` once per game frame,
`ico_ra_idle` while paused or in menus), progress in save states, the Android network
permission, the player documentation and its privacy note, and any addresses the set needs that
the peek layer does not serve yet.
