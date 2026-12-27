/*
 * port/platform/host_loop.c
 *
 * The host loop in simulated time (host_loop.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include "../audio/audio_host.h"
#include "../audio/start_music.h"
#include "../game/options.h"
#include "../game/camera_reset.h"
#include "../game/yorda_look.h"
#include "../game/difficulty.h"
#include "../data/cdvd_host.h"
#include "../game/achievements.h"
#include "../include/ico_credits.h"
#include "../include/ico_gamestate.h"
#include "../include/ico_unused.h"
#include "../input/pad_light.h"
#include "../ra/ra_host_port.h"
#include "../save/mc_host.h"
#include "arena.h"
#include "busy_note.h"
#include "diag_host.h"
#include "fpenv.h"
#include "host_loop.h"
#include "clock.h"
#include "sched.h"
#include "state_port.h"
#include "state_registry.h"
#include "trace_host.h"

/* The game's main (common/src/main.c, renamed by CMakeLists.txt) and its
   video mode word: systemStatus[0] is 0 for NTSC (60 Hz), 1 for PAL. */
int ico_game_main(void);
extern int systemStatus[];
/* the step profile's context (common/src/main.c) */
extern int stage_no;
extern int data_loading;
/* port/ui/gallery_play.c: the music gallery's engine */
void gallery_engine_install(void);
/* port/game/credits_live.c: the Extras credits' engine */
void ico_credits_engine_install(void);
/* port/game/voice_bank_live.c: Voice volume's test for the voice bank */
void ico_voice_bank_install(void);

static unsigned int vsyncs;

/* GS_CSR.FIELD of the next vsync, alternating from 0 (the vblank
   handler's odd_even, the movie's field pacing).  The flip's half-pixel
   decision does not read it: a progressive display never applies the
   interlace half pixel (GsBase.c, gsbHostField). */
static int field;

static IcoStepProfile profile;

/* The save state's blocks (state_port.h): the vsync count the timers and
   the presenter count from and the field the next vsync reports. */
int ico_host_loop_state_register(void)
{
    int rc = 0;

    rc |= ico_state_register("host_loop.vsyncs", &vsyncs, sizeof vsyncs, 0);
    rc |= ico_state_register("host_loop.field", &field, sizeof field, 0);
    return rc != 0 ? -1 : 0;
}

/* The EE's main thread starts at priority 0 and libkernl's InitThread
   (sce/libkernl/thread.c, run by _InitSys before main) sets it to 1. */
#define BOOT_PRIORITY 1

static void boot_main(void *arg)
{
    (void)arg;
    ico_game_main();
    /* main returned: crt0 would call Exit */
    fprintf(stderr, "ico_pc: the game's main returned\n");
#if !defined(__ANDROID__) /* the Android game data stays as v0.12.6 (objcheck) */
    ico_diag_exit_known("the game's main returned");
#endif
    exit(0);
}

void ico_host_init(void)
{
    ico_fpenv_sim_enter();
    if (ico_arena_init() != 0) {
        fprintf(stderr, "ico_pc: cannot allocate the EE RAM arena\n");
#if !defined(__ANDROID__) /* the Android game data stays as v0.12.6 (objcheck) */
        ico_diag_exit_known("no EE RAM arena");
#endif
        exit(1);
    }
    /* The base turns the object pointers in the renderer's draw keys (a
       flapping draw's key shifted right by 16) back into EE addresses, and
       so into the heap partition and the allocation they came from. */
    fprintf(stderr, "ico_pc: EE RAM arena at %p\n", (void *)ico_arena_base());
    ico_diag_name_func((void *)boot_main, "boot (the game's main)");
    /* the SPU2 and the SNDN2DRV host, before the game binds to it; mirror
       mode handed over first (the audio library reads no option itself) */
    ico_audio_host_set_mirror(ico_opt_mirror());
    /* the start-up screen's music faded out and its stream closed, SDL's
       audio quit, before the game's own device opens (start_music.h) */
    start_music_release_for_game();
    ico_audio_host_init();
    gallery_engine_install();
    ico_voice_bank_install(); /* Voice volume's sound effects (mix_gain.h) */
    ico_credits_engine_install();
    ico_unused_engine_install(); /* Extras > Unused content (unused_live.c) */
    /* the EE timers follow the video mode (50 or 60 Hz vsyncs) */
    ico_clock_set_mode_word(systemStatus);
    ico_sched_reset();
    ico_sched_set_fiber_start_hook(ico_fpenv_sim_enter);
    /* the port's blocks in the save state registry, before the game runs
       (state_port.h; the result is kept for state_host.c) */
    (void)ico_state_register_port();
    /* Camera reset's press edge: the Main tick count (camera_reset.h) */
    ico_cam_reset_set_clock(ico_host_main_ticks);
    /* Look at Yorda's press edge: the same clock (yorda_look.h) */
    ico_yorda_look_set_clock(ico_host_main_ticks);
    ico_sched_boot(boot_main, NULL, BOOT_PRIORITY);
    ico_sched_run();
}

/* The light bar's colour (port/input/pad_light.h): one step per new Main
   tick, from the snapshot the achievements' poll took (a backlog of ticks
   is one step: the events are counters, none is lost).  Not in play (the
   title, a movie, a load, the game's pause) nothing changes; while the game
   does not step at all (menus, photo mode, the model viewer) this is not
   reached with a new tick. */
static void pad_light_poll(void)
{
    static unsigned int s_tick;
    IcoPadLightIn in;

    if (ico_gs_ticks() == s_tick) {
        return;
    }
    s_tick = ico_gs_ticks();
    ico_gs_pad_light_in(&in);
    ico_pad_light_host_step(&in);
}

static double ms_since(unsigned long long *t)
{
    const unsigned long long now = ico_diag_now_ns();
    const double ms = (double)(now - *t) / 1e6;

    *t = now;
    return ms;
}

void ico_host_step(void)
{
    /* the step's phases in real time (ico_host_step_profile) */
    const unsigned long long start = ico_diag_now_ns();
    unsigned long long t = start;
    const unsigned long switches = ico_sched_switch_count();
    IcoCdvdStats cd0, cd1;

    ico_cdvd_host_stats(&cd0);
    /* the simulation's FP mode again: the host's work between steps (the
       window, SDL, the GPU driver) runs in the host mode and may leave
       anything in MXCSR or FPCR, and the fiber switch does not save it
       (fiber.h) */
    ico_fpenv_sim_enter();
    ico_sched_vsync_advance();
    vsyncs++;
    ico_vsync(field);
    field ^= 1;
    ico_host_run_vsync_hooks();
    profile.hooksMs = ms_since(&t);
    /* on the game's clock this vsync's audio from the SPU2 state the last
       sound tick left; the sound thread the vsync woke ticks in
       ico_sched_run below, and its writes take effect from the next block.
       On the device's clock nothing is rendered here (audio_host.h) */
    ico_audio_host_set_stage(stage_no);
    ico_audio_host_set_mirror(ico_opt_mirror());
    {
        static IcoBusyNote busy;

        ico_audio_host_set_busy(
            ico_busy_note(&busy, stage_no, systemStatus[6] != 0, ico_diag_pipelines_made()));
    }
    ico_audio_host_vsync(ico_host_vsync_hz());
    profile.audioMs = ms_since(&t);
    /* the audio push is an SDL call */
    ico_fpenv_sim_enter();
    ico_sched_switch_max_reset();
    ico_sched_run();
    profile.threadsMs = ms_since(&t);
    /* the port's achievements: once per new Main tick, after the threads
       have run; reads game state, writes none */
    ico_ach_host_poll(ico_host_main_ticks());
    /* the knock-down limit's in-fall latch, from the snapshot that poll
       took: the next knock-down counts once Ico is out of the down act and
       his get-up timer has run out */
    {
        const int boy_mode = ico_gs_boy_act_mode();

        ico_difficulty_tick(boy_mode >= 0, boy_mode, ico_gs_boy_down_timer());
    }
    /* the Extras credits' playback: nothing unless one is running; then it
       watches the stage and puts the game flags back at the title */
    ico_credits_host_poll();
    /* Extras > Unused content's test rooms: the same, and Options opened
       again on the page once the title's menu is back */
    ico_unused_host_poll();
    pad_light_poll();
    /* RetroAchievements (ra_host_port.h): the network's answers, then the
       set's frames at a new Main tick from the snapshot the poll above
       took, else its idle work; nothing at all while signed out. After the
       threads ran, before the quiescent point's state save or load
       (main_host.c), so no frame runs inside a load or mid-tick */
    ico_ra_host_vsync(ico_host_main_ticks(), vsyncs);
    profile.achMs = ms_since(&t);
    profile.totalMs = (double)(t - start) / 1e6;
    profile.switches = ico_sched_switch_count() - switches;
    profile.longestMs = (double)ico_sched_switch_max(&profile.longestId) / 1e6;
    ico_cdvd_host_stats(&cd1);
    profile.cdReads = cd1.reads - cd0.reads;
    profile.cdSectors = cd1.sectors - cd0.sectors;
    profile.cdWaitMs = (double)(cd1.wait_ns - cd0.wait_ns) / 1e6;
    profile.cdHits = cd1.hits - cd0.hits;
    profile.mcPending = ico_mc_host_pending();
    profile.stage = stage_no;
    profile.loading = data_loading;
}

void ico_host_step_profile(IcoStepProfile *out)
{
    *out = profile;
}

unsigned int ico_host_vsync_count(void)
{
    return vsyncs;
}

int ico_host_vsync_hz(void)
{
    return systemStatus[0] != 0 ? 50 : 60;
}
