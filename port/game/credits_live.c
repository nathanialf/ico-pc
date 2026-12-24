/*
 * port/game/credits_live.c
 *
 * The Extras credits' engine (ico_credits.h): the game's side of the playback, in the program only.
 *
 * Start (from the Settings menu's proc on the title, stage 1): the game's
 * state is kept (below), the title theme fades and the stage changes to
 * STAFF1 the way a load from the title changes to the save's stage
 * (layout_action.c, la_load_processing: the theme's fade step, the stage
 * environment sounds closed, stgmgrForceSwitchWithFade, then
 * ACTGame_SetActors_Debug, which gives the boy's records to the stage at
 * the first exit into it, exit 26), and the boy's record is then put at the
 * entrance the real ending uses, the exit from 26b4demo2 into STAFF1 (216
 * on the European disc, 212 on the 2001 discs: region.h
 * credits_entrance_exit) (ACTGame_StageChangeGObjID, as RequestStageChange
 * does for him).  The
 * stage's own objects run actStaff1 and the rest of the ending's staff
 * scenes as in the real ending (end.c); under the flag actStaff3RollChk
 * goes back to the title when the roll ends.
 *
 * Start leaves the playback, as it skips the game's films and scenes
 * (ico_credits_main_tick, on the Main thread at a tick's end): the title is
 * requested the way actStaff3RollChk does it, every stream faded.  A press
 * counts from the tick after the row's own, so during STAFF1's load too, and
 * is kept until the scene can be left: no stage change under way, the scene
 * up for SETTLE_TICKS (its own sound request is made by then), no sound
 * request pending (the game's own skips wait for that too) and the roll
 * running.  The roll is stopped as the title's load starts, which does not
 * wait for the fade: the names go as the fade begins.  The real ending never sets the flag, so none of this
 * runs there.  Either way out, Options opens again on Extras, on the Credits
 * row (as Extras > Unused content's page does after its film).
 *
 * The state kept: everything a save holds (game_state_keep.c, shared with
 * Extras > Unused content's test rooms): the flags, the object records
 * that place the boy and Yorda in a stage, the generators, hints, the
 * character record, the back stage, itou's flags, the checkpoint image
 * gameSysMainSaveBuff, gFlagGameClear and systemStatus[2..4].  The
 * staff scenes move the boy's record to STAFF1, 2 and 3 (the entrance, then
 * each RequestStageChange), so without it the title would come back with
 * no boy, and its camera, falling back to him when the title's animation
 * ends, would read through a null object.  It is put back as stage 1 is
 * entered again (StageManager.c, start_stage_Load_thread, after exit_stage
 * and before the stage's objects are built), with gamesysMemoryLoad as the
 * title's Load does, then the flags bit by bit (ACTGame_SetActors_Debug
 * sets 394, 361, 360 or 343 by the disc: act-game.c).
 *
 * The poll (once per vsync, after the game's threads) logs the stages and
 * the song.  A start that never reaches STAFF1 is a failure: logged, the
 * title requested and the state put back as it is entered, the flag kept
 * until then (a bound on each wait; see REACH_TICKS).  A disc whose DATA.DF
 * has no staff scenes (the June 2001 demo: region.h credits_staff_packs) is
 * refused before anything changes, the reason logged.
 */
#include <stdio.h>

#include "ico_credits.h"
#include "../core/region.h" /* ico_region_cur */

#include "adpcm_init.h"
#include "game_state_keep.h"
#include "layout_texture.h" /* current_layout_id, lt_switch_layout */
#include "s_init.h"
#include "settings.h" /* the title return */
#include "staffroll.h"
#include "typedef.h" /* PadState */

/* the game's side, declared here as the callers in the game do */
extern int stage_no;
extern int systemStatus[];
extern struct SqEntry *titleAdpcm; /* op.c */
extern void stgmgrForceSwitchWithFade(int stage, float fadeIn, float fadeOut);
extern void ACTGame_SetActors_Debug(int stage, unsigned char flag);
extern void ACTGame_StageChangeGObjID(int no, int kind, int idx);
extern unsigned int ico_host_main_ticks(void);

extern struct SqEntry *sea; /* end.c: the ending's song */
extern int RequestStageChangeSimple(int no, float speed, float wait, unsigned char r,
                                    unsigned char gr, unsigned char b);
extern int scpAdpcmPlayRequestNum(void); /* script.c */
extern PadState pad[16];                 /* main.c */

/* The ending's song, "ICO -You were there-" (adpcmFile 47, event/39_8.int,
   265.6 s), starts in actEndDemo06Chk, six scenes before the roll.  Run
   headless from 13b4demo3 (stage 47, where actEndDemo06 is) with the flags
   of the scenes before it, the real ending opened it at Main tick 122 and
   started the roll at Main tick 3899: 3777 ticks at PAL's 25 Hz, 151.1 s
   into the song, so 114.5 s of it are left when the roll starts and it
   ends 12 s into the third scene (STAFF3, whose own piece starts there).
   The Japanese and Korean discs' endings run at their fixed 30 Hz (the
   Korean build is the Japanese program; region.h credits_roll_ms, the value
   and how it was found).  Both from the running disc's table
   (port/core/region.h). */
#define SONG (ico_region_cur()->credits_song)
#define SONG_AT_ROLL_MS (ico_region_cur()->credits_roll_ms)
/* the playback requests it in actStaff1Chk, on the roll's tick, and the
   script daemon has it playing two Main ticks later (the headless run) */
#define SONG_OPEN_MS 80

/* the real ending's way into STAFF1: 26b4demo2's sixth exit (actConte14_13,
   RequestStageChange(6, ...)), and the boy's object record (kind 1:
   ACTGame_SetActors_Debug's first row), the disc's: exitData 216 and label
   54 on the European, Japanese, Korean and Asian discs, exitData 212 (into
   58 or 59, STAFF1) and label 51, 50 and 47 on the North American disc, the
   August 2001 preview and the June 2001 demo (region.h) */
#define ENTRANCE_EXIT (ico_region_cur()->credits_entrance_exit)
#define BOY_LABEL (ico_region_cur()->credits_boy_label)
#define BOY_KIND 1

/* Main ticks the stage change may take before it counts as failed (the
   load of STAFF1 takes a few hundred): REACH_TICKS with no stage change
   running, REACH_LIMIT whatever runs; then RETURN_TICKS for the title's
   stage to come back before the state is put back where it stands */
#define REACH_TICKS 1500
#define REACH_LIMIT 4500
#define RETURN_TICKS 1500
/* the title's menu once the title's stage is up (its load is not counted:
   it takes as long as the storage does), as unused_live.c's: past this
   Options is not opened again (a log line) */
#define REOPEN_TICKS 250u

/* Start in pad[0].flags, the button that skips the game's scenes */
#define PAD_START 0x800
/* Main ticks a staff scene is up before it can be left: its script asks for
   its sound in the first few (actStaff3Chk), and a request made after the
   streams are faded would play on over the title */
#define SETTLE_TICKS 30u
/* AdpcmFadeCloseAll's step at the roll's end (end.c actStaff3RollChk) */
#define FADE_STEP 80

/* PH_RETURNING: the start failed and the title was requested; the flag
   stays set (a late STAFF1 runs the Extras' ending, not the real one's
   save) until the title's stage is entered */
enum { PH_IDLE, PH_SWITCHING, PH_PLAYING, PH_RETURNING };

static int s_phase = PH_IDLE;
static IcoGameKeep s_kept; /* the state at the start (game_state_keep.c) */
static unsigned int s_startTick;
static unsigned int s_returnTick;
static int s_lastStage;
static unsigned int s_songTick;
static int s_songSeen;
static int s_songStartMs; /* the playback's start of the song, ms into it (sector-rounded) */
/* the ending's song (end.c sea) as the poll last saw it, and the Main tick
   it opened at: the real ending's measure of the song at the roll */
static int s_seaOpen;
static unsigned int s_seaTick;
/* Start was pressed: leave once the scene can be left; then the title has
   been requested by it */
static int s_leaveAsked, s_leaving;
/* the scene as the Main tick last saw it, and the tick it came up at */
static int s_sceneStage;
static unsigned int s_sceneTick;
/* back at the title: Options opens on Extras once its menu is up */
static int s_reopen;
/* the title's stage has been seen up since, and the tick it was */
static int s_reopenUp;
static unsigned int s_reopenTick;

static int begin(void)
{
    /* first: the disc's own reason, wherever the game stands */
    if (!ico_region_cur()->credits_staff_packs) {
        fprintf(stderr,
                "credits: failed: this disc (%s) has no staff roll: its DATA.DF holds no "
                "STGSTAFF1.DF (stage %d), so the ending's staff scenes cannot be played\n",
                ico_region_cur()->disc_id, ICO_CREDITS_STAGE);
        return -1;
    }
    if (s_phase != PH_IDLE || stage_no != ICO_CREDITS_TITLE_STAGE || systemStatus[6] != 0) {
        fprintf(stderr, "credits: failed: not on the title (stage %d, stage change %d)\n", stage_no,
                systemStatus[6]);
        return -1;
    }
    ico_game_keep_take(&s_kept);
    ico_credits_set_active(1);
    s_phase = PH_SWITCHING;
    s_startTick = ico_host_main_ticks();
    s_lastStage = stage_no;
    s_songTick = 0;
    s_songSeen = 0;
    s_leaveAsked = 0;
    s_leaving = 0;
    s_sceneStage = -1;
    s_reopen = 0;
    /* as la_load_processing leaves the title for a save's stage */
    seEnvForceClose = 1;
    if (titleAdpcm != 0) {
        titleAdpcm->stream->fadeStep = 0x40;
    }
    titleAdpcm = 0;
    stgmgrForceSwitchWithFade(ICO_CREDITS_STAGE, 8.0f, 4.0f);
    ACTGame_SetActors_Debug(ICO_CREDITS_STAGE, 0);
    ACTGame_StageChangeGObjID(BOY_LABEL, BOY_KIND, ENTRANCE_EXIT);
    fprintf(stderr, "credits: stage %d requested at Main tick %u\n", ICO_CREDITS_STAGE,
            s_startTick);
    return 0;
}

static void finish(const char *why, int restore)
{
    int n = restore ? ico_game_keep_put_back(&s_kept) : 0;

    ico_adpcm_set_start(-1, 0); /* a song start not taken is not kept */
    /* a roll left part way: it would go on drawing over the title */
    staffRollStartFlag = 0;

    ico_credits_set_active(0);
    s_phase = PH_IDLE;
    fprintf(stderr, "credits: %s at Main tick %u%s (%d game flag%s differed after the load)\n", why,
            ico_host_main_ticks(), restore ? ", the game's state put back" : "", n,
            n == 1 ? "" : "s");
    /* the title comes up with no menu and no logo until its card check has
       decided, then Options opens on Extras (the poll) */
    ui_settings_title_return(UI_PAGE_EXTRAS);
    s_reopen = 1;
    s_reopenUp = 0;
}

void ico_credits_stage_enter(int stage)
{
    if (s_phase == PH_PLAYING && stage == ICO_CREDITS_TITLE_STAGE) {
        finish(s_leaving ? "back at the title (left with Start)" : "back at the title", 1);
    } else if (s_phase == PH_RETURNING && stage == ICO_CREDITS_TITLE_STAGE) {
        finish("failed: back at the title", 1);
    }
}

/* the start did not reach STAFF1: back to the title (the roll's own way
   there, actStaff3RollChk), the state put back as the title is entered;
   still on the title with no stage change running: put back now */
static void failStart(void)
{
    fprintf(stderr,
            "credits: failed: the staff roll's stage was not reached by Main tick %u (stage %d, "
            "stage change %d)\n",
            ico_host_main_ticks(), stage_no, systemStatus[6]);
    if (stage_no == ICO_CREDITS_TITLE_STAGE && systemStatus[6] == 0) {
        finish("failed: stopped on the title", 1);
        return;
    }
    s_phase = PH_RETURNING;
    s_returnTick = ico_host_main_ticks();
    RequestStageChangeSimple(ICO_CREDITS_TITLE_STAGE, 16.0f, 8.0f, 0, 0, 0);
}

void ico_credits_main_tick(void)
{
    if ((s_phase != PH_SWITCHING && s_phase != PH_PLAYING) || s_leaving) {
        return;
    }
    /* the tick the row was opened on ends here with its own press still in
       the flags: that one is not counted */
    if ((pad[0].flags & PAD_START) != 0 && !s_leaveAsked && ico_host_main_ticks() != s_startTick) {
        s_leaveAsked = 1;
        fprintf(stderr, "credits: Start pressed at Main tick %u (stage %d)\n",
                ico_host_main_ticks(), stage_no);
    }
    if (s_phase != PH_PLAYING) {
        return;
    }
    if (systemStatus[6] != 0) {
        s_sceneStage = -1;
        return;
    }
    if (stage_no != s_sceneStage) {
        s_sceneStage = stage_no;
        s_sceneTick = ico_host_main_ticks();
    }
    if (!s_leaveAsked || ico_host_main_ticks() - s_sceneTick < SETTLE_TICKS ||
        scpAdpcmPlayRequestNum() != 0 || staffRollStartFlag == 0) {
        return;
    }
    /* refused while the scene's own change to the next one is asked: tried
       again in that one */
    if (RequestStageChangeSimple(ICO_CREDITS_TITLE_STAGE, 16.0f, 8.0f, 0, 0, 0) == 0) {
        return;
    }
    AdpcmFadeCloseAll(FADE_STEP);
    s_leaving = 1;
    fprintf(stderr, "credits: left at Main tick %u (stage %d), the title requested\n",
            ico_host_main_ticks(), stage_no);
}

/* back at the title: Options on Extras once the title's menu is up and faded
   in (lt_switch_layout works only then), as unused_live.c's reopenPoll */
static void reopenPoll(void)
{
    const IcoRegionInfo *ri = ico_region_cur();
    const unsigned int now = ico_host_main_ticks();

    if (!s_reopenUp) {
        if (stage_no != ICO_CREDITS_TITLE_STAGE || systemStatus[6] != 0) {
            return;
        }
        s_reopenUp = 1;
        s_reopenTick = now;
    }
    if (stage_no == ICO_CREDITS_TITLE_STAGE && systemStatus[6] == 0 && lt_fade_status() == 2 &&
        ui_settings_title_decided() &&
        (current_layout_id == ri->layout_title_continue ||
         current_layout_id == ri->layout_title_new)) {
        const int to = ui_settings_reopen_row(UI_PAGE_EXTRAS, UI_OPT_EXTRAS_CREDITS);

        s_reopen = 0;
        if (to < 0) {
            /* or the title's own rows would stay hidden */
            ui_settings_title_return(-1);
            fprintf(stderr,
                    "credits: failed: Options refused to open on Extras; the title's menu shown "
                    "(layout %d)\n",
                    current_layout_id);
            return;
        }
        lt_switch_layout(to);
        fprintf(stderr,
                "credits: Options open again on Extras (layout %d), %u Main ticks after the title "
                "came up\n",
                to, now - s_reopenTick);
    } else if (now - s_reopenTick > REOPEN_TICKS) {
        s_reopen = 0;
        ui_settings_title_return(-1);
        fprintf(stderr,
                "credits: the title's menu did not come back; Options not reopened (stage %d, "
                "layout %d)\n",
                stage_no, current_layout_id);
    }
}

void ico_credits_host_poll(void)
{
    if (s_reopen) {
        reopenPoll();
    }
    if ((sea != 0) != s_seaOpen) {
        s_seaOpen = sea != 0;
        s_seaTick = ico_host_main_ticks();
    }
    if (s_phase == PH_IDLE) {
        return;
    }
    if (stage_no != s_lastStage) {
        fprintf(stderr, "credits: stage %d at Main tick %u\n", stage_no, ico_host_main_ticks());
        s_lastStage = stage_no;
    }
    if (s_phase == PH_SWITCHING) {
        if (stage_no == ICO_CREDITS_STAGE && systemStatus[6] == 0) {
            s_phase = PH_PLAYING;
            fprintf(stderr, "credits: stage %d up at Main tick %u; Start leaves\n", stage_no,
                    ico_host_main_ticks());
        } else {
            const unsigned int t = ico_host_main_ticks() - s_startTick;
            if ((t > REACH_TICKS && systemStatus[6] == 0) || t > REACH_LIMIT) {
                failStart();
            }
        }
        return;
    }
    if (s_phase == PH_RETURNING) {
        if (ico_host_main_ticks() - s_returnTick > RETURN_TICKS) {
            finish("failed: the title did not come back; the state put back where it stands", 1);
        }
        return;
    }
    if (!s_songSeen && s_songTick != 0 && sea != 0) {
        s_songSeen = 1;
        fprintf(stderr, "credits: the ending's song is playing at Main tick %u (requested at %u)\n",
                ico_host_main_ticks(), s_songTick);
    }
    /* playing: the roll's end (end.c, actStaff3RollChk) or Start
       (ico_credits_main_tick) changes to the title, and ico_credits_stage_enter ends the playback */
}

int ico_credits_song_start(void)
{
    const AdpcmDataRec *f = &adpcmFile[SONG];
    /* 16-byte ADPCM blocks of 28 samples per channel, the channels
       interleaved in 0x400-byte runs (a 2 KB sector holds both) */
    long long blocks = (long long)(SONG_AT_ROLL_MS + SONG_OPEN_MS) * f->pitch / 28 / 1000;
    int bytes = (int)(blocks * 16 * f->channels) & ~0x7FF;

    ico_adpcm_set_start(SONG, bytes);
    s_songStartMs =
        (int)((long long)bytes / (16 * f->channels) * 28 * 1000 / (f->pitch > 0 ? f->pitch : 1)) -
        SONG_OPEN_MS;
    s_songTick = ico_host_main_ticks();
    s_songSeen = 0;
    fprintf(stderr,
            "credits: the ending's song (stream %d) requested from byte %d of %d at Main tick %u\n",
            SONG, bytes, f->sectors << 11, s_songTick);
    return SONG;
}

/* The roll's start: where the ending's song is, by the Main ticks since it
   opened (the real ending: end.c's sea, actEndDemo06Chk) or since the
   playback started it at its table place (Extras > Credits), a tick
   systemStatus[1] fields of 50 Hz or 59.94 Hz (systemStatus[0]); the
   table's credits_roll_ms beside it, so a log of the real ending on a disc
   measures the value its region row should hold. -1: the song is not open. */
static void roll(void)
{
    const unsigned int now = ico_host_main_ticks();
    const int fields = systemStatus[1] > 0 ? systemStatus[1] : 2;
    const double tickMs = fields * (systemStatus[0] ? 20.0 : 1001.0 / 60.0);
    int at = -1;

    if (ico_credits_active() && s_songTick != 0) {
        at = s_songStartMs + (int)((now - s_songTick) * tickMs + 0.5);
    } else if (s_seaOpen) {
        at = (int)((now - s_seaTick) * tickMs + 0.5);
    }
    /* the disc is named: a log of the real ending measures the value of
       that disc's row, and the three discs' rows are three values */
    fprintf(stderr, "credits: roll start at Main tick %u, song at %d ms (table %d ms, %s)\n", now,
            at, SONG_AT_ROLL_MS, ico_region_cur()->disc_id);
}

static const IcoCreditsEngine kEngine = {begin, roll};

void ico_credits_engine_install(void)
{
    ico_credits_set_engine(&kEngine);
}
