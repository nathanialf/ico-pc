# rcheevos (vendored subset)

RetroAchievements' client library, https://github.com/RetroAchievements/rcheevos

- Tag `v12.5.0` = commit `1433173220a7eaede6a9ed7a18e94117be1821e0` (2026-09-13, "update version").
- Licence: MIT, `LICENSE` here, unmodified ("Copyright (c) 2018 RetroAchievements.org"; SHA-256
  `bf820c034966a3b6be050bb85f94ec841a0b972bd5d477e362337d0574b5c219`).
- Every file below is upstream's, byte for byte, at the same path relative to the repository's root
  (`src/rc_client.c` SHA-256 `f3fcc544f082acef62ca32fdd8d05f43fed5f77e14484c344e8dca9402e0024f`).
  Compare with `git diff --no-index` against a checkout of the tag.

Only what `rc_client` needs is kept, built without `RC_CLIENT_SUPPORTS_HASH`,
`RC_CLIENT_SUPPORTS_EXTERNAL` and `RC_CLIENT_SUPPORTS_RAINTEGRATION` (the port works the disc's hash
out itself, docs/port/RA.md):

- `include/`: `rc_api_info.h`, `rc_api_request.h`, `rc_api_runtime.h`, `rc_api_user.h`,
  `rc_client.h`, `rc_consoles.h`, `rc_error.h`, `rc_export.h`, `rc_hash.h` (included by
  `rc_client.c`, no code of it compiled), `rc_runtime.h`, `rc_runtime_types.h`, `rc_util.h`
- `src/`: `rc_client.c`, `rc_client_internal.h`, `rc_compat.c`, `rc_compat.h`, `rc_util.c`,
  `rc_version.c`, `rc_version.h`
- `src/rapi/`: `rc_api_common.c`, `rc_api_common.h`, `rc_api_info.c`, `rc_api_runtime.c`,
  `rc_api_user.c`
- `src/rcheevos/`: `alloc.c`, `condition.c`, `condset.c`, `consoleinfo.c`, `format.c`, `lboard.c`,
  `memref.c`, `operand.c`, `rc_internal.h`, `richpresence.c`, `runtime.c`, `runtime_progress.c`,
  `trigger.c`, `value.c`
- `src/rhash/`: `md5.c`, `md5.h` only (the unlock request's signature and the progress block's
  checksum use MD5; no disc hashing is compiled)

Left out: the editor API (`rc_api_editor.*`), `rc_validate.*`, `rc_libretro.*`, the external and
RAIntegration clients, the rest of `rhash/`, the tests and the validator.

`src/rc_client.c` is 262761 bytes, past the repository's 256 KiB cap for a file outside `ico2/` and
`sce/`; `tools/check_no_rom.sh` names it as an exemption (upstream source, unmodified).

Built by `port/ra/CMakeLists.txt` as the static library `ico_rcheevos`, warnings off.
