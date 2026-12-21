/*
 * port/platform/host_config.h
 *
 * What ico_pc needs to run from a double-click: the folder the executable
 * is in, the ico-pc.ini file beside it, the log folder, the disc image's
 * SHA-1, the Windows file-open dialog and error box (main_host.c uses
 * them).
 *
 * ico-pc.ini, next to the executable: `key=value` lines. A line whose first
 * non-blank character is `#` or `;` is a comment (whole lines only, so a
 * value may contain either). Key and value are trimmed of blanks; a value
 * in double quotes loses them (Explorer's "Copy as path" adds them). Paths
 * may contain spaces and backslashes; a relative path is taken from the
 * executable's folder. The common keys (host_config.c's ini_map lists
 * every key, the developer ones among them):
 *
 *   iso=PATH         the disc image (written back after the file dialog)
 *   ticks=N          exit after N Main ticks; absent: run until closed
 *   pad_script=PATH  the pad script (default: pad-script.txt beside the
 *                    executable, if present)
 *   trace=0          no trace file; trace=PATH writes it there instead of
 *                    logs/trace-<yyyymmdd-hhmmss>.txt
 *   verify=0         skip the disc image's SHA-1 check
 *   dump_every=N     window build: write every Nth rendered frame as an rd
 *                    dump (rd_replay_tool) into dump_dir=PATH (default
 *                    dumps beside the ini), named rd-NNNNN.rddump by the
 *                    renderer's frame number (one per Main tick)
 *   audio_dump=PATH  write the mixed 48 kHz audio to PATH (beside the ini)
 *                    as a WAV; audio_dump=1 is logs/audio.wav
 *   audio=0          window build: no audio device (the driver still runs)
 *   saves=PATH       the memory card folder (port/save):
 *                    the game's files are PATH/BESCES-50760ico/ (the
 *                    European disc; PATH/BISCPS-11003ico/ for the Japanese
 *                    one, PATH/BISCPS-56001ico/ for the Korean one, and each other disc's own
 *                    in the same way: port/core/region.h mc_save_dir);
 *                    default memcard beside the per-user folder
 *   saves2=PATH      a second card folder, the card in port 1; absent or
 *                    empty: port 1 has no card (the original behaviour),
 *                    unless Options > Gameplay > Second memory card is on
 *                    ([gameplay] second_memory_card): then memcard2 beside
 *                    memcard in the per-user folder
 *   keep_image=1     Android: keep the copy of the disc image the first
 *                    start made in the app's folder (Ico_PAL, Ico_JPN or Ico_KOR:
 *                    .iso, .chd or .bin);
 *                    by default it is deleted once the game's data is
 *                    ready, which gives its space back (main_host.c)
 */
#ifndef ICO_PLATFORM_HOST_CONFIG_H
#define ICO_PLATFORM_HOST_CONFIG_H

#include <stddef.h>

#define ICO_PATH_MAX 1024
#define ICO_INI_MAX_KEYS 32

typedef struct IcoIni {
    int count;
    char key[ICO_INI_MAX_KEYS][64];
    char value[ICO_INI_MAX_KEYS][ICO_PATH_MAX];
} IcoIni;

/* The executable's folder, without a trailing separator. 0, or -1 (then
   out is "."). Android: the app's files folder (port/platform/android/
   android_paths.h), where everything the port writes lives. Linux, run
   from an AppImage: the folder holding the AppImage file
   (ico_appimage_file, host_fs.h), not the read-only mount. */
int ico_host_exe_dir(char *out, size_t size);
/* dir + separator + name. A name that is already absolute is copied. 0, or
   -1 when the result does not fit in size: out is then "" (never a cut-off
   path), so a file is not created under another name. Check it where a file
   is created or written. */
int ico_path_join(char *out, size_t size, const char *dir, const char *name);
int ico_path_is_absolute(const char *path);
int ico_file_exists(const char *path);
/* Creates a folder; 0 if it exists afterwards. */
int ico_make_dir(const char *path);
/* Parses ini text (NUL-terminated) into *ini (cleared first). */
void ico_ini_parse(IcoIni *ini, const char *text);
/* Loads a file; 0, or -1 if it cannot be read (*ini is then empty). For the
   executable's own ini this is ico_ini_load_layered and then ico_ini_export:
   called once, at start-up (main_host.c). */
int ico_ini_load(IcoIni *ini, const char *path);
/* The layered read alone (ini > config.toml), with no side effect: no
   environment variable set, no folder made. 0, or -1 as ico_ini_load. */
int ico_ini_load_layered(IcoIni *ini, const char *path);
/* The side effects of ico_ini_load for an ini read from path with result r:
   the environment exports (ICO_*) and the dump and log folders. */
void ico_ini_export(const IcoIni *ini, const char *path, int r);
/* The value of key, or NULL. */
const char *ico_ini_get(const IcoIni *ini, const char *key);
/* Sets key=value in the file at path, keeping its other lines (the first
   line with that key is replaced, else one is appended; the file is
   created if missing). 0, or -1. */
int ico_ini_store(const char *path, const char *key, const char *value);

/* The folder per-user settings live in (config.toml). The window build
   (ico_pc compiled with ICO_HOST_SDL_PREFPATH) uses SDL's
   SDL_GetPrefPath("ico-pc", "ico-pc"); the headless build and the tests,
   which have no SDL, the executable's folder, as does a failing
   SDL_GetPrefPath. No trailing separator. 0, or -1 (then out is "."). */
int ico_host_pref_dir(char *out, size_t size);
/* Portable mode: ico-pc.ini's portable=1 (or an existing "userdata" folder
   beside the executable) makes ico_host_pref_dir that folder, created, so
   everything per-user stays with the program. setting 1 on, 0 off
   (portable=0), -1 the folder decides (the start). Loading the executable's
   own ini sets it from the file, before the folder is first used.
   Compiled with ICO_HOST_FORCE_PORTABLE (the Android build of ico_pc):
   the user folder is always the executable's folder itself, portable mode
   is always on, and a portable= in the file is logged as ignored. */
void ico_host_set_portable(int setting);
/* ico-pc.ini's portable= value as ico_host_set_portable takes it: -1 for
   none or empty, 0 for "0", "false", "no" or "off" in any case (spaces
   around ignored), 1 for anything else. */
int ico_host_portable_value(const char *v);
/* 1 when ico_host_pref_dir is the portable folder. */
int ico_host_pref_is_portable(void);
/* The ico-pc.ini override layer: beside the executable normally, in the
   per-user folder for a macOS app bundle. -1 only when the path does not
   fit in size (a folder lookup that fails gives "./ico-pc.ini"). */
int ico_host_ini_path(char *out, size_t size);
/* The logs folder (ico-pc.log and the files written beside it): <per-user
   folder>/logs for a macOS app bundle, else <executable's folder>/logs (the
   Documents folder on iOS, the app's files folder on Android). Not created.
   0, or -1 when no folder is known or the path does not fit (out "").
   After ico_host_set_logs_dir with a folder: that folder. */
int ico_host_logs_dir(char *out, size_t size);
/* The logs folder from now on, for every later ico_host_logs_dir: main_host.c
   sets <per-user folder>/logs when the one beside the program cannot be
   made (an AppImage or a program folder in a place the player cannot
   write to). NULL or "" goes back to the rule above. */
void ico_host_set_logs_dir(const char *dir);
/* ico_ini_load without the layering below: the file's own keys only. */
int ico_ini_load_file(IcoIni *ini, const char *path);
/* The ini key a config.toml path maps onto (the keys the ini has always had:
   "paths.iso" is iso=, "dev.ticks" is ticks=, "audio.enabled" is audio=), or
   NULL. A true/false toml value reads as 1/0 there. ico_ini_load of
   ico_host_ini_path() fills the ini's missing keys from these toml entries
   (ini beside the exe > config.toml > defaults) and exports the keys that
   other libraries read from the environment (ICO_AUDIO, ICO_AUDIO_DUMP,
   ICO_AUDIO_VOLUME, ICO_FIXED_CLOCK, ICO_RD_DUMP_*). */
const char *ico_config_ini_key(const char *toml_path);
/* The [dev] A/B switches (blend=, uber=, fog_path=, date_path=, store_plan=,
   blur_fold=, uint_view=, alpha_plan=, fx_plan=, fx_dst_local=,
   vu_planes=, shadow_one=, shadow_bspline=, dynamic_state=, gpu_checkpoints=,
   gpu_robust=, pass_split=, attachment_read=, legacy_passes=, subpass_read=,
   storage_pass_merge=, vu_prepass=, crack_fill=, joystick_directinput=, pipeline_set=, bind_cache=,
   aura_box=, pass_area=, clear_carry=, clear_skip=, last_store=, glow_fold=,
   jitter_test=):
   ico_dev_env_name
   gives the environment variable a key is exported as (ICO_RD_BLEND,
   ICO_RD_UBER, ICO_RD_FOG_PATH, ICO_RD_DATE_PATH, ICO_RD_STORE_PLAN, ICO_RD_BLUR_FOLD,
   ICO_RD_UINT_VIEW, ICO_RD_ALPHA_PLAN, ICO_RD_FX_PLAN, ICO_RD_FX_DST_LOCAL,
   ICO_RD_VU_PLANES, ICO_RD_SHADOW_ONE, ICO_RD_SHADOW_BSPLINE, ICO_VK_FAKE_NO_DYNAMIC, ICO_GPU_CHECKPOINTS, ICO_GPU_ROBUST, ICO_RD_PASS_SPLIT,
   ICO_VK_ATTACHMENT_READ, ICO_VK_LEGACY_PASSES, ICO_VK_SUBPASS_READ, ICO_RD_PASS_MERGE, ICO_RD_VU_PREPASS, ICO_RD_CRACK_FILL,
   ICO_JOYSTICK_DIRECTINPUT, ICO_PIPELINE_SET, ICO_DISC_READER,
   ICO_DISC_READ_AHEAD_KB, ICO_RHI_BIND_CACHE, ICO_RD_AURA_BOX, ICO_RD_PASS_AREA,
   ICO_RD_CLEAR_CARRY, ICO_RD_CLEAR_SKIP, ICO_RD_LAST_STORE, ICO_RD_GLOW_FOLD,
   ICO_RD_JITTER_TEST), NULL for any
   other key (the
   retired vu_plain_only= and vu_extended= among them: read, logged by
   ico_ini_export as "ico_pc: [dev] <key> = <value> is not used (every
   device compiles one set of 3D shaders); ignored", not exported);
   ico_dev_env_value the
   value exported for an ini value, NULL when nothing is set: aura_box
   pass_area, clear_carry, clear_skip and last_store "auto" as it is (else the default branch's 1 / 0);
   vu_prepass true/on -> "on" (the key written in the file: over the device
   table's no-pre-pass row too, issue 123), false/off -> "0"; blend
   "fixed", "attachment", "storage" or "exact" as they are (the
   fixed-function blend is the default: nothing set; exact opts into the
   device's best exact mode); uber "auto" as it is (else the default
   branch's 1 / 0); fog_path local, inplace, copy or buffer as
   they are; date_path stencil or snapshot as they are; uint_view "work" as
   it is; dynamic_state true/on -> "0", false/off -> "1", depth -> "blend"
   (the variable names what is static); pipeline_set full, careful or lazy as they are;
   present_fallback auto, off or fifo as they are (0/false/no -> "off");
   frame_rate_pin auto or off as they are (0/false/no -> "off");
   disc_reader thread or sync as they are (0/false/off/no -> "sync");
   disc_read_ahead_kb 0 to 4096 as it is (false/off/no -> "0"); vu_record
   auto, targets, stores or compute as they are; vu_prepass_min a count as it is
   (false/off/no -> "0"); jitter_test
   "x,y" (each -0.5..0.5) as it is; pass_split a
   count; velocity_sign 1 or -1 as it is; gpu_*, attachment_read, legacy_passes,
   subpass_read, storage_pass_merge, store_plan,
   blur_fold, uint_view, alpha_plan, fx_plan, fx_dst_local, vu_planes,
   shadow_one, shadow_bspline, vu_prepass_batch, velocity_test, upscale_test, upscale_debug_view,
   upscale_debug_checks, still_represent, glow_redraw, glow_fold,
   crack_fill, joystick_directinput and bind_cache (every other key: the default branch) 1/true/on/yes ->
   "1", 0/false/off/no -> "0". ico_ini_export sets them. */
const char *ico_dev_env_name(const char *key);
const char *ico_dev_env_value(const char *key, const char *value);
/* The value ico_ini_export sets for key: ico_dev_env_value's, except that
   blend gets "fixed" when retry (the ICO_STARTUP_RETRY value this run was
   started with, NULL when none) names a device-loss step or the crash
   order's fixedblend (startup_retry.h): the restart's fixed-function blend wins over blend=
   and over an ICO_RD_BLEND in the environment for that run. The restart
   is never chosen against a player's blending other than fixed, so this
   only ever replaces nothing or "fixed". vu_prepass gets "0" when retry
   names a step that draws without the VU vertex pre-pass (the crash
   order's noprepass and the steps after it, every loss step:
   startup_retry_value_no_prepass). vu_record gets "targets" when retry
   names the crash order's targets step or the loss order's losstargets
   (startup_retry_value_targets). gpu_robust gets "1" when retry names the
   loss order's robust step (startup_retry_value_robust). */
const char *ico_dev_env_export_value(const char *key, const char *value, const char *retry);
/* Whether the clock should be fixed (ICO_FIXED_CLOCK): fixed_clock= when
   present, else true for the headless build, headless=1, or a trace written
   to an explicit path (trace= other than 0/none; the default trace of a
   user run does not count), else false. */
int ico_host_fixed_clock(const IcoIni *ini);
/* The memory card folder: saves= in the ini at ico_host_ini_path(), or
   [paths] saves in config.toml (a relative path is taken from the
   executable's folder), else <pref dir>/memcard. Not created; a pure
   read (ico_ini_load_layered). 0, or -1 (then out is "memcard"). */
int ico_host_saves_dir(char *out, size_t size);
/* The port-1 card folder: saves2= or [paths] saves2, read as saves=
   (relative to the executable's folder); with neither, <pref dir>/memcard2
   when the second card is on (ico_host_second_card). An explicit saves2
   wins over the option.
   1 with out set, 0 when not configured (no card in port 1; out ""), -1 when
   the path does not fit (out ""). A pure read, like ico_host_saves_dir: the
   folder is made by the game's first Mkdir on the card (port/save/mc_host.c),
   as memcard is. */
int ico_host_saves2_dir(char *out, size_t size);
/* Options > Gameplay > Second memory card ([gameplay] second_memory_card,
   default false). The options module sets it (port/game/options.h
   ico_opt_set_second_memory_card's listener, main_host.c) from the run's
   settings store; until it does (-1: tools and tests), it is read from
   config.toml in the per-user folder. */
void ico_host_set_second_card(int on);
int ico_host_second_card(void);
/* PC port: a card folder's sibling for a disc whose saves cannot share the
   card (the August 2001 preview: port/core/region.h mc_card_suffix): dir
   with suffix appended after any trailing separators ("memcard" ->
   "memcard-preview", "cards/" -> "cards-preview"). NULL or "" suffix, or an
   empty dir: unchanged. 0, or -1 when it does not fit in size (dir
   unchanged). */
int ico_host_card_dir_beside(char *dir, size_t size, const char *suffix);

/* config.toml: a small TOML subset, enough for [sections] and key = value
   lines. Section headers are `[name]` or `[a.b]`; a key's path is
   "section.key" ("input.kb.cross"), so `[input] kb.cross = ..` and
   `[input.kb] cross = ..` are the same entry. Values: "basic" and 'literal'
   strings (quotes dropped), true/false, numbers, and one-line arrays, which
   are kept as written (brackets included) for the caller to split. A `#`
   outside quotes starts a comment; a repeated key keeps its last line.
   Not supported (ignored): multi-line values, inline tables, dates,
   [[arrays of tables]], escapes beyond \\ and \". */
typedef struct IcoToml IcoToml;
/* NULL only on out of memory (ico_toml_load: or an unreadable file). */
IcoToml *ico_toml_parse(const char *text);
IcoToml *ico_toml_load(const char *path);
void ico_toml_free(IcoToml *t);
/* The value text of path, or NULL (t may be NULL). */
const char *ico_toml_get(const IcoToml *t, const char *path);
/* A bool (true/false/1/0), or def if absent or malformed. */
int ico_toml_get_bool(const IcoToml *t, const char *path, int def);
double ico_toml_get_float(const IcoToml *t, const char *path, double def);
long long ico_toml_get_int(const IcoToml *t, const char *path, long long def);
/* Setters: a new key is added, an existing one changed (t may not be NULL).
   Strings are written quoted, the rest as written. 0, or -1 (out of memory). */
int ico_toml_set_string(IcoToml *t, const char *path, const char *value);
int ico_toml_set_bool(IcoToml *t, const char *path, int value);
int ico_toml_set_int(IcoToml *t, const char *path, long long value);
int ico_toml_set_float(IcoToml *t, const char *path, double value);
/* Whether path is in t. */
int ico_toml_has(const IcoToml *t, const char *path);
/* The file text with t's entries applied to `existing` (NULL: an empty
   file): a line whose key is in t and whose value differs is rewritten as
   `key = value`; everything else in the text (comments, unknown keys, array
   layout, the lines the reader ignores) is kept byte for byte; t's keys that
   are not in the text are added at the end of their section (a new [section]
   at the end of the file; top-level keys before the first section). Returns
   malloc'd text, or NULL on out of memory. */
char *ico_toml_render(const IcoToml *t, const char *existing);
/* Renders t over the file at path and writes it atomically (path.tmp, then
   rename over path). 0, or -1; the old file is intact on failure. */
int ico_toml_save(const IcoToml *t, const char *path);
/* The whole file at path as malloc'd text (NULL: missing, unreadable or out
   of memory). With ico_toml_write_text, the achievements file's off-thread
   path: the base text is read once and rendered in memory. */
char *ico_toml_read_text(const char *path);
/* Writes text atomically to path (path.tmp, fsync, rename over path): the
   second half of ico_toml_save, for text rendered earlier. 0, or -1; the old
   file is intact on failure. Any thread. */
int ico_toml_write_text(const char *text, const char *path);

/* SHA-1. */
typedef struct IcoSha1 {
    unsigned int h[5];
    unsigned long long length;
    unsigned char block[64];
    unsigned int used;
} IcoSha1;

void ico_sha1_init(IcoSha1 *s);
void ico_sha1_update(IcoSha1 *s, const void *data, size_t n);
void ico_sha1_final(IcoSha1 *s, unsigned char digest[20]);
/* The file's SHA-1 as 40 lowercase hex digits; *bytes gets its size. 0, or
   -1 if it cannot be read. (tests) */
int ico_sha1_file(const char *path, char hex[41], unsigned long long *bytes);
/* Sends stdout and stderr to log_path, created afresh: unbuffered on POSIX,
   fully buffered on Windows (msvcrt writes an unbuffered stream
   one character per OS call), where the host loop calls ico_host_log_flush
   once per vsync. Fatal errors still reach the original stderr on POSIX.
   Android: through host_android.c's mirror, to the file and logcat. 0,
   or -1 (the streams are unchanged when the file cannot be created). */
int ico_host_redirect_output(const char *log_path);
/* The same, keeping what log_path already holds (a run the crash handler
   started again writes on after the crashed run's lines, diag_host.h). */
int ico_host_redirect_output_keep(const char *log_path);
/* Writes out what stdout and stderr hold (the host loop, once per vsync). */
void ico_host_log_flush(void);
/* The same, and on Android what the log's mirror still holds in its pipe
   goes to the file and logcat now (the app going to the background, where
   the system may end the process unasked). */
void ico_host_log_flush_all(void);
/* Windows: the file-open dialog for the disc image, with `title` (UTF-8; NULL:
   "Choose your ICO disc image (one of the supported discs)"); 0 and the path,
   or -1 if cancelled. Elsewhere: -1. */
int ico_host_pick_iso(const char *title, char *out, size_t size);

/* The disc a start plays (main_host.c), by the first rule that names one:
   the [game] disc pin (pin, a row of config/regions.txt, or -1 for auto),
   the disc image the player gave (given: its row by its boot file, or -1),
   the only game data there is (have: bit i set when row i's archive is
   there), the disc played last ([game] last_disc: last, or -1), else row
   0, the European disc. count is the number of rows; a value outside
   0..count-1 names none. The row, and in *why (when given) the rule's
   words for the log ("[game] disc", "the disc image given", "the only game
   data there", "the disc played last", "the European disc"). */
int ico_host_choose_disc(int pin, int given, unsigned have, int last, int count, const char **why);
/* The disc image beside the program to use when no disc is pinned and
   several discs' images are there (main_host.c find_beside): found has bit
   i set when row i's image is there, have when row i's game data
   (archive) is. Among the images whose disc has no game data yet (the disc
   just added, set up at this start), else among them all: the only one;
   else the disc played last (last, or -1) when it is one of them; else the
   lowest row (0, the European disc, when its image is there). count is the
   number of rows. The row, or -1 when found names none; in *why (when
   given) the rule's words for the log ("the disc not set up yet", "the
   disc played last", "the European disc", "the only image there", joined
   with ", " when two apply, "no image"). */
int ico_host_choose_image(unsigned found, unsigned have, int last, int count, const char **why);
/* Whether a disc's game data is there: archive_name (port/core/region.h's
   archive_name, "ico.o2r", "ico-jpn.o2r") in the per-user folder
   (ico_host_pref_dir) or beside the program (ico_host_exe_dir). The `have`
   of ico_host_choose_disc (main_host.c mount_game_data) and the Settings
   menu's Disc row (ui_settings_set_disc_handler). 1 or 0. */
int ico_host_disc_archive_present(const char *archive_name);

/* Windows GUI program (-mwindows): stdout and stderr go nowhere until a
   console is attached. Attaches the console of the program that started
   this one (a command prompt), if there is one, and points stdout and
   stderr at it unless they were already redirected; 1 when the streams
   reach a console or a file, 0 when they go nowhere (started from
   Explorer). Elsewhere: 1. */
int ico_host_attach_console(void);
/* A message box with a UTF-8 text (Windows and Android; error != 0 for the
   error icon). Elsewhere: the text on stderr. */
void ico_host_message_box(const char *text, int error);

/* Logs the message (stderr, the log when redirected), shows it in a message
   box on Windows and Android naming the log (log_path NULL: no log was
   opened), and exits 1 (Android: the log written out, then _exit). */
/* Writes text (its own newlines) to the terminal the game was started from:
   the original stderr kept when the output was redirected to the log, else
   stderr itself.  One write(), no lock, no stdio: also for a thread that
   ends the run right after (start_guard_host.c's display start limit).
   Nothing on Windows (ico_host_attach_console's streams are the log's). */
void ico_host_console_text(const char *text);
/* Called by ico_host_fatal before its exit(1) when set (main_host.c sets
   ico_diag_exit_known): the exit marker then knows the end is the game's
   own (end_watch.h).  NULL in the programs without the diagnostics. */
extern void (*ico_host_exit_known_hook)(const char *why);
void ico_host_fatal(const char *log_path, const char *fmt, ...)
#ifdef __GNUC__
    __attribute__((format(printf, 2, 3), noreturn))
#endif
    ;

#endif /* ICO_PLATFORM_HOST_CONFIG_H */
