/*
 * port/game/achievements.h
 *
 * The achievements: RetroAchievements' 32 for ICO (game 1319), tracked by
 * the port on every disc with no account.  Each row's condition is the
 * port's own, read from the game-state view (port/include/ico_gamestate.h)
 * once per Main tick; unlocks persist in <pref>/achievements.toml and show
 * a popup (port/ui/popup.h) unless [game] achievements = false.  When signed
 * in, RetroAchievements tracks the same rows (port/ra): an unlock both sides
 * see within ICO_ACH_PAIR_SECONDS shows one popup.
 *
 * Achievements are suspended while developer mode or [dev] start_stage is on,
 * and for the rest of a run in which either was (ico_gs_run_suspended): no
 * counter advances and nothing unlocks.  There is one kind of unlock.
 */
#ifndef ICO_PORT_GAME_ACHIEVEMENTS_H
#define ICO_PORT_GAME_ACHIEVEMENTS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum IcoAchState { ICO_ACH_LOCKED = 0, ICO_ACH_UNLOCKED = 1 } IcoAchState;

/* Main ticks between two popups, 5 s in the video mode in force
   (5 * ico_gs_tick_hz: 125 at the European disc's 25 Hz Main tick, 150 at
   30 Hz, the Japanese disc's and the European one's 60 Hz mode); a popup
   shows for 230 vsyncs, 115 ticks at 25 Hz. Further unlocks wait in a
   queue. */
int ico_ach_popup_gap_ticks(void);
/* Main ticks between two writes of changed counters (30 s at 25 Hz); an
   unlock writes at once */
#define ICO_ACH_STATS_FLUSH_TICKS 750
/* One unlock, one popup: RetroAchievements' notice of an achievement the
   port unlocked within this many seconds of the game's Main ticks shows no
   second popup.  RetroAchievements first: its notice is the popup and
   unlocks the row locally (ico_ach_remote_unlocked), so the port's own
   condition later shows nothing, at any distance.  Generous:
   the two conditions are written apart (the port's from the game's code,
   the set's by its makers) and may fire at the two ends of one scene. */
#define ICO_ACH_PAIR_SECONDS 60
/* ICO_ACH_PAIR_SECONDS in Main ticks at the video mode in force */
int ico_ach_pair_ticks(void);

/* Reads [game] achievements and the unlock file (NULL: <pref dir>/
   achievements.toml).  ico_ach_host_poll calls it on first use. */
void ico_ach_init(const char *path);
/* The host loop, once per vsync, with the Main tick count
   (ico_host_main_ticks): runs ico_ach_tick once for each new Main tick. */
void ico_ach_host_poll(unsigned int main_ticks);
/* A save state's load put the Main tick back (port/game/state_host.c): the
   poll counts on from main_ticks, nothing re-checked or skipped twice.
   The unlocks and the lifetime counters are kept (a load rewinds neither). */
void ico_ach_host_state_loaded(unsigned int main_ticks);
/* One Main tick: ico_gs_tick, then every locked achievement's condition,
   the popup queue, and the counters' write when due. */
void ico_ach_tick(void);
/* The run state per save slot (achievements.toml, run.slot_N_* for the
   European disc's saves, run.jpn_slot_N_* for the Japanese disc's, keyed
   as options.h's [mirror] slot_N; the unlocks and the counters are one set
   for both discs, the visited stages one per disc: stats.stages,
   stats.stages_jpn).  saved: the game wrote the block of slot
   `slot` (checksum `sum`): the run is stored.  loaded: it read that block:
   the run is restored when the stored checksum matches (1), else it stays
   as ico_gs_tick left it, not fresh (0).  A New Game after a load clears
   that slot's entry. */
void ico_ach_slot_saved(int slot, unsigned int sum);
int ico_ach_slot_loaded(int slot, unsigned int sum);
/* Writes the counters if they changed, waits for the background writer to
   finish and joins it (atexit, shutdown). */
void ico_ach_flush(void);
/* For tests: the file's text as last rendered (what the writer was or will
   be handed; the text read at start before any write), NULL with no file;
   hold keeps the writer from taking a waiting text (1) or lets it (0);
   the counts of texts handed over, files written and waiting texts
   replaced by a newer one. */
const char *ico_ach_written_text(void);
void ico_ach_writer_hold(int hold);
/* waits until nothing waits to be written and the writer is idle (the file
   on disk is then the last text rendered; hold must be off); the next
   read of the file's text goes to the disk again (a test that edited it) */
void ico_ach_writer_idle(void);
void ico_ach_reread_file(void);
void ico_ach_writer_counts(unsigned int *submitted, unsigned int *written, unsigned int *replaced);

/* --- RetroAchievements' list for ICO (game 1319) ----------------------------
   The one list: the set's 32 achievements, rows 0 .. ICO_ACH_COUNT - 1 in the
   set's display order (its ids ascending, 382734 .. 382765).  Each row is
   tracked by the port on every disc with no account (its condition reads the
   game-state view, docs/port/GAME_FEATURES.md "Achievements"), and by
   RetroAchievements when signed in (port/ra/ra_host.h's rows show both marks
   on one row). */
#define ICO_ACH_COUNT 32
/* ico_ach_count() is ICO_ACH_COUNT */
int ico_ach_count(void);
/* row index's RetroAchievements achievement id (the stable key of the row in
   achievements.toml as well); 0 for an index out of range */
unsigned ico_ach_ra_id(int index);
/* row index's points in the set; 0 for an index out of range */
unsigned ico_ach_points(int index);
/* the row of a RetroAchievements achievement id, or -1 */
int ico_ach_find_ra(unsigned ra_id);
/* the row's key in achievements.toml ("ra_<id>") */
const char *ico_ach_id(int i);
int ico_ach_find(const char *id);
/* the row's local mark: ICO_ACH_UNLOCKED once the port saw its condition */
IcoAchState ico_ach_state(int i);
/* 0 for every row (RetroAchievements' list shows every title) */
int ico_ach_hidden(int i);
/* the local unlock's time (seconds since 1970; 0 locked or unknown) and the
   game's play time then (seconds) */
long long ico_ach_time(int i);
unsigned int ico_ach_play_time(int i);
/* the title and description string ids (port/ui/strings.h UiStrId): the
   set's English text, the port's copy for showing the row signed out (the
   other language tables leave them NULL: English until translated) */
int ico_ach_title_str(int i);
int ico_ach_desc_str(int i);

/* popups on/off ([game] achievements; unlocks are recorded either way) */
int ico_ach_popups_enabled(void);
void ico_ach_set_popups(int on);
/* unlocks waiting for their popup */
int ico_ach_pending_popups(void);
/* A popup body broken into lines as the built-in achievements' are (a
   space before the 45th column, a wide character counting two), into out
   (size bytes with the end): RetroAchievements' unlock notices use it
   (port/ra/ra_host_live.c) */
void ico_ach_popup_wrap(const char *in, char *out, size_t size);

/* the persisted counters (beside them, the visited stages: stats.stages,
   read by the run report, port/platform/report.c) */
typedef struct IcoAchStats {
    unsigned int clears; /* endings seen (the Extras credits unlock on one) */
} IcoAchStats;

/* RetroAchievements' notice of an unlock (port/ra/ra_host_live.c): shown as
   a popup unless the port unlocked the same row within
   ICO_ACH_PAIR_SECONDS (then its popup is the one).  The row is then
   unlocked locally too when it was not (from_account, written at once):
   the port's own condition, later, finds it unlocked and shows nothing.
   0, or -1 when the popup queue is full (offered again at the next
   vsync). */
int ico_ach_remote_unlocked(unsigned ra_id, const char *title, const char *body);
/* The account's unlocks, carried over when the signed-in account's set is
   loaded (port/ra, the owner's rule): each id the list has and the port has
   not unlocked is unlocked, with the account's time (times[k] > 0; else
   now) and play time 0, marked from_account; no popup (earned before).  The
   file is written once and one line logs the ids.  Signing out, or another
   account, removes nothing.  The number carried over. */
int ico_ach_account_unlocks(const unsigned *ids, const long long *times, int n);
/* the row's local mark came from the account (carried over at a load, or
   RetroAchievements' unlock during play before the port's own condition) */
int ico_ach_from_account(int i);
/* RetroAchievements' own title and description of an achievement, for the
   local popup when signed in with the set loaded: 1 with the texts, 0
   (none: the port's text is shown) */
typedef int (*IcoAchRemoteTextFn)(unsigned ra_id, char *title, size_t title_n, char *desc,
                                  size_t desc_n);
void ico_ach_set_remote_text(IcoAchRemoteTextFn fn);
/* the row can be earned on the running disc (its scene is on it; the
   others are logged once at start) */
int ico_ach_on_disc(int i);

void ico_ach_stats(IcoAchStats *out);

/* Tests: forget everything (no file is written) and use path for the next
   writes; the clock for the unlock timestamps (seconds since 1970). */
void ico_ach_reset(const char *path);
void ico_ach_set_clock(long long (*now)(void));

#ifdef __cplusplus
}
#endif

#endif /* ICO_PORT_GAME_ACHIEVEMENTS_H */
