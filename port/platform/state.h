/*
 * port/platform/state.h   (CONTRACT for v0.9.6 save states; the A packages
 * implement it, the B packages build against it; change only by agreement
 * with the orchestrator)
 *
 * Save states ("suspend points"): a whole-memory snapshot of the running
 * game taken at the host loop's quiescent point (host_loop.c ico_host_step
 * returned: every game fiber parked in a kernel call, the rd frame closed),
 * written to <pref>/states/<disc slug>/slot<n>.ics (+ slot<n>.png), and put
 * back later by relocating the few host pointers that moved.
 *
 * What a state holds (plan.md "156 design"): the arena (arena.h), the
 * game's .data/.bss (game_data_range.h), the registered port globals
 * (state_registry.h), IOP RAM, the audio engine's state (under the audio
 * lock), the scheduler tables and every live fiber's control block and used
 * stack (fiber.h slots), pobjImageTables, and the address ranges those bytes
 * lived at.  Validity: the build id, the disc slug, the platform tag and
 * the hash of the simulation keys (sim_keys.h) must match; a state of
 * another build of the same format loads when its "syms" section
 * (state_xbuild.h) finds everything it points into unchanged.
 *
 * Threading: every function here runs on the host loop's thread except
 * ico_state_request_* (any thread; latched) and the writer thread inside
 * state_file.c.
 */
#ifndef ICO_PLATFORM_STATE_H
#define ICO_PLATFORM_STATE_H

#include <stddef.h>
#include <stdint.h>

#define ICO_STATE_SLOTS 4 /* slots 1..4 */
/* 2: the "syms" section (state_xbuild.h), so a later build can load a
   state whose code and data it still has; 1 had none */
#define ICO_STATE_FORMAT_VERSION 2
#define ICO_STATE_FORMAT_OLDEST 1

/* Why a save or a load was refused, or ICO_STATE_OK. */
typedef enum IcoStateResult {
    ICO_STATE_OK = 0,
    ICO_STATE_OFF, /* the feature is off on this build (ranges not bracketed, a sanitizer build) */
    ICO_STATE_NOT_PAUSED, /* the game is not on the pause menu (saves) or not quiescent for a load */
    ICO_STATE_STAGE_SWITCH,   /* systemStatus[6] != 0 */
    ICO_STATE_CARD_BUSY,      /* a memory card command is pending */
    ICO_STATE_DISC_BUSY,      /* a disc command or stream is active */
    ICO_STATE_MOVIE,          /* a movie is open */
    ICO_STATE_PHOTO,          /* photo mode, the credits or the gallery is active */
    ICO_STATE_EMPTY,          /* no state in that slot */
    ICO_STATE_BAD_FILE,       /* unreadable, truncated, a wrong magic or version */
    ICO_STATE_OTHER_BUILD,    /* saved by another build of the program */
    ICO_STATE_OTHER_DISC,     /* saved from another disc */
    ICO_STATE_OTHER_PLATFORM, /* saved on another platform */
    /* never returned: a state loads whatever the settings are (state_file.h
       ico_state_header_check); the value stays so the numbering holds */
    ICO_STATE_OTHER_SETTINGS,
    ICO_STATE_SELF_CHECK, /* the restored memory failed its checks; the game went on as before */
    ICO_STATE_IO,         /* the file could not be written */
    ICO_STATE_BUSY,       /* a save or load is already in flight */
    /* a load on a journey with Permadeath on (port/game/difficulty.h
       ico_difficulty_states_locked): refused before anything is read or
       touched; saving stays allowed */
    ICO_STATE_PERMADEATH
} IcoStateResult;

/* What the UI shows for a slot (state_host.c fills it from the header). */
typedef struct IcoStateSlotInfo {
    int present;              /* 1 when a file exists */
    int loadable;             /* 1 when it would load (build, disc, platform match) */
    IcoStateResult why_not;   /* when !loadable */
    unsigned int play_frames; /* the game's play time at the save (ico_gs_play_frames) */
    int stage_no;             /* for the area name (ui__settings_area_name) */
    long long saved_at;       /* time(NULL) at the save */
    char build_commit[48];    /* text, for the refusal popup */
    char png_path[260];       /* the thumbnail's path ("" when none) */
    /* 1 when it loads but cannot resume where it was saved: Load continues
       the game from the checkpoint the state holds (port/save/state_checkpoint.h) */
    int checkpoint;
    /* 1 while its verdict (another build's or platform's state) is still
       being worked out on a thread: listed from its header, loadable; a
       Load waits for the verdict (state_host.c) */
    int pending;
    /* slot 1 alone: the state the Quick save shortcut replaced there last is
       kept (ICO_STATE_SLOT_REPLACED), and ico_state_request_restore puts it
       back */
    int replaced;
} IcoStateSlotInfo;

/* 1 when save states work on this build and start-up (game_data_range
   verified, not a sanitizer build, the state folder writable). */
int ico_state_available(void);
/* The reason it is off, for the log and the page's note; "" when on. */
const char *ico_state_off_reason(void);

/* Requests, from any thread or the UI: latched and performed at the next
   ico_state_host_poll.  A second request before the poll replaces the
   first.  slot 1..ICO_STATE_SLOTS. */
void ico_state_request_save(int slot);
void ico_state_request_load(int slot);
void ico_state_request_delete(int slot);
/* The two shortcuts' requests (port/platform/window_shortcuts.c), latched
   the same way.
   Save: as ico_state_request_save, but the state the slot held is kept
   (slot 1: ICO_STATE_SLOT_REPLACED) for ico_state_request_restore.
   Load: the moment the game is at is kept in memory just before the load
   replaces it (port/game/state_kept.inc), and the same request made again
   while the way back is open (port/game/state_keys.h) puts that moment
   back instead of loading: reported as action 3, slot ICO_STATE_SLOT_KEPT.
   pressed_again 0: the button cannot be pressed again on the pause menu the
   load comes back on (a face button keeps its menu meaning there), so the
   notice does not say so; the moment is kept all the same, for a key. */
void ico_state_request_save_key(int slot);
void ico_state_request_load_key(int slot, int pressed_again);
/* The state the Quick save shortcut replaced in slot 1 back in the slot, the
   one there now kept in its place (files alone, nothing loads): action 4. */
void ico_state_request_restore(int slot);
/* 1 while a request waits for its poll */
int ico_state_request_waiting(void);
/* The Quick save shortcut in play, before it pauses the game: 1 when no
   state can be made here for a reason a pause does not end (reported
   through the completion callback as a refused save), else 0 */
int ico_state_save_key_refused(int slot);
/* ... and on the pause menu: what a save asked for now would still be refused
   or held up for, in words for the log, or NULL: it is made at once.  Its
   picture, of the game before the menu, comes after it. */
const char *ico_state_save_key_waits(void);
/* 1 when the save asked for last was the Quick save shortcut's */
int ico_state_save_was_key(void);

/* The way back from the last load by the shortcut, for the notice that names
   it: OPEN while the same press goes back; COMING while it is kept but a load
   is refused (a checkpoint's room still loading, the disc busy); NONE with no
   moment kept, or a button that cannot be pressed again there */
typedef enum IcoStateWay {
    ICO_STATE_WAY_NONE,
    ICO_STATE_WAY_COMING,
    ICO_STATE_WAY_OPEN
} IcoStateWay;

IcoStateWay ico_state_way_back(void);
/* The host loop calls this once per step right after ico_host_step (the
   quiescent point).  Performs the latched request; the result goes to the
   completion callback below. */
void ico_state_host_poll(void);

/* Why a state of another version cannot be resumed (a load refused with
   ICO_STATE_OTHER_BUILD), for the refusal box's words. */
typedef enum IcoStateBlocker {
    ICO_STATE_BLOCK_NONE = 0,
    ICO_STATE_BLOCK_OLD,    /* made before states carried over to later versions (format 1) */
    ICO_STATE_BLOCK_CODE,   /* the code it was saved in (a function a thread sits in) changed */
    ICO_STATE_BLOCK_DATA,   /* how the game holds its state in memory changed */
    ICO_STATE_BLOCK_PINNED, /* nothing to carry it over with: only its own version resumes it */
    /* it cannot resume here and holds no checkpoint to continue from (or
       none that could be found: state_checkpoint.h) */
    ICO_STATE_BLOCK_NO_CHECKPOINT
} IcoStateBlocker;

typedef struct IcoStateRefusal {
    IcoStateBlocker blocker;
    char saved_version[48]; /* the saving build's ("vX.Y.Z", "vX.Y.Z-3-g0123456789") */
    char this_version[48];
} IcoStateRefusal;

/* The last load refused as ICO_STATE_OTHER_BUILD: what blocked it and the
   two versions (blocker NONE when the last load was not refused so). */
void ico_state_last_refusal(IcoStateRefusal *out);

/* 1 when the last load that succeeded went through the state's checkpoint
   (it could not resume where it was saved; port/save/state_checkpoint.h),
   with the saving version's text ("vX.Y.Z...") in saved_version; 0 when it
   resumed exactly (or none succeeded since the last request). */
int ico_state_last_load_checkpoint(char *saved_version, size_t n);

/* The result of the last performed request (the UI's popup, the log line
   is written by state_host.c itself).  `detail` is a short UTF-8 text with
   the specifics (the key that differs, the other build's commit, the slot)
   or "". */
typedef void (*IcoStateDoneFn)(int action /* 0 save, 1 load, 2 delete, 3 back, 4 restore */,
                               int slot, IcoStateResult result, const char *detail, void *user);
void ico_state_set_done_callback(IcoStateDoneFn fn, void *user);
/* the callback set (NULL none) and its user, so a caller that sets its own
   can hand each result on (an rc build's remote, window_remote.c) */
IcoStateDoneFn ico_state_get_done_callback(void **user);

/* Slot listing for the UI: fills out[0..ICO_STATE_SLOTS-1]; cheap (reads
   the headers; cached until a save or delete). */
void ico_state_list(IcoStateSlotInfo out[ICO_STATE_SLOTS]);
/* The page that lists the slots closed: what each listing made ready for a
   save is let go (port/game/state_ready.h). */
void ico_state_page_closed(void);

/* The folder of the current disc's states (<pref>/states/<slug>), made on
   demand; "" when the pref dir is unknown. */
const char *ico_state_dir(void);

/* The thumbnail: the window hands the next presented picture after a save
   (rd_read_presented) here; state_host.c downscales to 320 px wide and
   writes slot<n>.png on the writer thread.  rgba is 8-bit RGBA, row pitch
   w * 4.  No-op when no save is waiting for a picture. */
void ico_state_thumbnail(const unsigned char *rgba, int w, int h);
/* 1 while a save waits for its picture (the window arms a capture). */
int ico_state_wants_thumbnail(void);

/* --- [dev] keys for the headless round trip (state_roundtrip_headless) ---
 * state_save_at = "<tick>:<slot>", state_load_at = "<tick>:<slot>",
 * state_hash_at = "<tick>": at that Main tick the poll saves / loads / logs
 * "state: hash <xxh3-64> of arena+gdata+gbss at tick N" (the game's state:
 * the host's pointers and handles in it left out, port/platform/state_hash.h)
 * and "state: hash masked N pointer words, M host ids ...".  Parsed by
 * state_host.c from the config at init; 0 = off. */
void ico_state_dev_set(unsigned int save_tick, int save_slot, unsigned int load_tick, int load_slot,
                       unsigned int hash_tick);
/* state_dump_at = "<tick>": at that Main tick (again after a load brought
 * the tick back) the poll writes the arena, the game's data and bss raw to
 * <states folder>/dump-<tick>-<k>/ with regions.txt and masked.txt, k
 * counting the run's dumps from 1 (tools/state_region_diff.py compares two:
 * the differing bytes by symbol).  0 = off. */
void ico_state_dev_set_dump(unsigned int dump_tick);

/* Android's renderer switch by a restart (port/platform/gfx_trial.h): the
   moment before the switch, in a file of its own (renderer-switch.ics in
   the disc's states folder), never one of the player's slots.  Requested,
   performed and reported as a slot (ico_state_request_save/_load, the
   completion callback's slot), never listed (ico_state_list fills slots 1
   to ICO_STATE_SLOTS). */
#define ICO_STATE_SLOT_SWITCH (ICO_STATE_SLOTS + 1)
/* The slot of the three shortcuts: Save state, Quick save and Load state */
#define ICO_STATE_SHORTCUT_SLOT 1
/* The moment a load by the shortcut replaced: held in memory until the game
   goes on from the load or closes, never a state file; undo.png is the pause
   picture that went with it.  The completion callback's slot for the way
   back. */
#define ICO_STATE_SLOT_KEPT (ICO_STATE_SLOTS + 2)
/* The state the Quick save shortcut replaced in slot 1
   (slot1-replaced.ics, .png): never listed as a slot, not in a backup. */
#define ICO_STATE_SLOT_REPLACED (ICO_STATE_SLOTS + 3)
/* [dev] state_load_at = "<tick>:<slot>:<back>": the load is the Load state
   shortcut's, pressed again at the first tick from <back> on after it (the
   way back; state_roundtrip_headless_back).  0 = off. */
void ico_state_dev_set_back(unsigned int back_tick);

#endif /* ICO_PLATFORM_STATE_H */
