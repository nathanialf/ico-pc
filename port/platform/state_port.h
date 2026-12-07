/*
 * port/platform/state_port.h
 *
 * The port's simulation globals in the save state registry
 * (state_registry.h): each owner registers its own blocks with the
 * function below, and ico_state_register_port calls them all once, in this
 * order (the registry's order is part of the build id, state_file.h).
 *
 * What is registered and why (plan "156 design", Registry; the game's own
 * .data/.bss is not here: it is saved whole, game_data_range.h):
 *
 *   kernel_host.c   the INTC/DMAC handler tables (function pointers: SCAN),
 *                   the masks, the next handler id, the SetVSyncFlag
 *                   pointers (SCAN) and the GS interrupt mask
 *   clock.c         the EE timers' rate and carried fractions
 *   hwregs.c        the EE I/O and GS privileged pages
 *   rand.c          rand()'s state
 *   matrix.c        VU0's R register
 *   matrix_stack.c  the current matrix, the matrix and VU0 save stacks and
 *                   the rotate-translate cache
 *   cdvd_host.c     the drive's command, error and stream state (the host
 *                   objects in the same record, the mounted disc, the
 *                   identification pointer and the clock callback, are
 *                   left out)
 *   iop_ram.c       IOP RAM and its heap table
 *   sif_host.c      the RPC counters and the module and DMA ids
 *   trace_host.c    the Main tick count (CLOCK)
 *   pad_script.c    the pad script's tick (CLOCK)
 *   door_grace.c    the doorway fix's arm and grace
 *   yorda_trip.c    Yorda trips' run count and its tick stamp
 *   no_shadows.c    No Shadows' final-fight hold (FRESH: a state made before
 *                   it existed keeps this run's words)
 *   gfx_null.c      the DMA channel register blocks
 *   host_loop.c     the vsync count and the next field
 *   audio_host.c    the audio side (ICO_STATE_AUDIO, copied under the
 *                   audio lock): the SPU2's state (scanned: its DMA and IRQ
 *                   callbacks), the libsd layer's time and effect
 *                   attributes, the gain tags and cached volumes, the
 *                   SNDN2DRV host's pages and carried packets (scanned),
 *                   the stream driver's voices, queue, staging and PCM
 *                   channels, the sync path's vsync count
 *   sound.c         the EE sequencer's .bss (sce/libsndn2, compiled into the
 *                   sound library, outside the game data ranges; AUDIO, the
 *                   pointer blocks scanned)
 *   difficulty.c    the journey's difficulty record (FRESH: a state made
 *                   before it existed builds the record from its own keys
 *                   text, ico_difficulty_state_loaded)
 *   zoom_toggle.c   Zoom type's latch: zoomed in, the last level, source
 *                   and camera mode (FRESH: a state made before it existed
 *                   keeps this run's words)
 *   camera_reset.c  Camera reset's last R3 level and stick mute (FRESH)
 *   yorda_look.c    Look at Yorda's last L3 level, toggle, stage and answer
 *                   (FRESH)
 *   ra_host_live.c  RetroAchievements' progress in the loaded set (FRESH: a
 *                   state made before it existed starts the set's
 *                   conditions over, ico_ra_host_state_loaded)
 *
 * Not registered: the scheduler's tables (ico_sched_state_save/restore
 * move their pointers themselves: a scan of them here would move them
 * twice), the vsync hook list and clock.c's "attached" flag that mirrors
 * it (host callbacks set up at start-up), FILE pointers, the trace file's
 * bookkeeping, the SIF server table (host callbacks), audio device state.
 */
#ifndef ICO_PLATFORM_STATE_PORT_H
#define ICO_PLATFORM_STATE_PORT_H

/* Registers every block below, once (later calls return the first call's
   result).  0, or -1 when a block could not be registered (the log names
   it): a state would then be incomplete, so save states stay off. */
int ico_state_register_port(void);

/* The owners' registrations: 0, or -1 when ico_state_register refused a
   block. */
int ico_kernel_state_register(void);       /* kernel_host.c */
int ico_clock_state_register(void);        /* clock.c */
int ico_hwregs_state_register(void);       /* hwregs.c */
int ico_rand_state_register(void);         /* port/math/newlib/rand.c */
int ico_matrix_state_register(void);       /* port/math/matrix.c */
int ico_matrix_stack_state_register(void); /* port/math/matrix_stack.c */
int ico_cdvd_host_state_register(void);    /* port/data/cdvd_host.c */
int ico_iop_ram_state_register(void);      /* port/data/iop_ram.c */
int ico_sif_host_state_register(void);     /* port/data/sif_host.c */
int ico_trace_state_register(void);        /* trace_host.c */
int ico_pad_script_state_register(void);   /* port/input/pad_script.c */
int ico_door_grace_state_register(void);   /* port/game/door_grace.c */
int ico_yorda_trip_state_register(void);   /* port/game/yorda_trip.c */
int ico_no_shadows_state_register(void);   /* port/game/no_shadows.c */
int ico_gfx_null_state_register(void);     /* port/null/gfx_null.c */
int ico_host_loop_state_register(void);    /* host_loop.c */
/* port/audio/audio_host.c (audio_host.h): the SPU2, the libsd layer, the
   gain tags, the SNDN2DRV host and its streams, the sync path's count */
int ico_audio_state_register(void);
int ico_sound_state_register(void);      /* sce/libsndn2/sound.c: the EE sequencer's .bss */
int ico_difficulty_state_register(void); /* port/game/difficulty.c: "difficulty.record" */
int ico_zoom_state_register(void);       /* port/game/zoom_toggle.c: "zoom_toggle.state" */
int ico_cam_reset_state_register(void);  /* port/game/camera_reset.c: "camera_reset.state" */
int ico_yorda_look_state_register(void); /* port/game/yorda_look.c: "yorda_look.state" */
int ico_ra_host_state_register(void);    /* port/ra/ra_host_live.c: "ra.progress" */

#endif /* ICO_PLATFORM_STATE_PORT_H */
