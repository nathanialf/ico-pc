/* rd_internal_tools.h: the declarations the tests and the tools use
 * (recording without a device, the dumps, the readbacks, the counters'
 * reads, rd_png.c), moved verbatim out of rd_internal.h, which includes
 * this file where they stood (rd_internal.h is at the 256 KiB cap,
 * tools/check_no_rom.sh).  Include rd_internal.h, never this file alone. */
#include "rd_read_site.h"

/* ------------------------------------------------------ tests and tools */
/* Recording without a device: rd_* calls work, rd_end_frame closes frames
 * but replays nothing. */
bool rd__init_record_only(uint32_t gsW, uint32_t gsH);
const RdFrame *rd__last_frame(void);
/* F12's cull line for the frame f (rd_dump.c, rd_note_cull_drop), without
 * the log's prefix; the length written */
size_t rd__cull_drop_line(const RdFrame *f, char *line, size_t cap);
const RdFrame *rd__prev_frame(void);
/* the retained closed frame (last or before it) numbered n, else NULL */
const RdFrame *rd__retained_frame(uint32_t number);
/* Reads a target's colour (RGBA8, tightly packed, w * h * 4 bytes). */
bool rd__read_target_at(RdReadSite site, RdTarget t, void *dst, size_t dstSize, uint32_t *w,
                        uint32_t *h);
#define rd__read_target(...) rd__read_target_at(RD_READ_SITE, __VA_ARGS__)
/* The count the shadow levels read after the resolve of the count target
 * `color` (an RdTarget id): at its GS size, RGBA8, w * h * 4 bytes, the
 * reduced texture above 1x, the target's own colour at 1x; false when no
 * resolve of that target is held (tests, the shadow self-test).  Waits for
 * the GPU. */
bool rd__shadow_count_read_at(RdReadSite site, uint32_t color, void *dst, size_t dstSize,
                              uint32_t *w, uint32_t *h);
#define rd__shadow_count_read(...) rd__shadow_count_read_at(RD_READ_SITE, __VA_ARGS__)
/* The depth buffer of a target with one, as floats (w * h,
 * tests only). */
bool rd__read_target_depth(RdTarget t, float *dst, size_t dstSize, uint32_t *w, uint32_t *h);
/* Reads the headless presenter output (RGBA8). */
bool rd__read_present_at(RdReadSite site, void *dst, size_t dstSize, uint32_t *w, uint32_t *h);
#define rd__read_present(...) rd__read_present_at(RD_READ_SITE, __VA_ARGS__)
/* The last present's downsampled DISPLAY (RdSettings.downsample: its GS
 * size, RGBA8, tightly packed); false when no present has drawn it (tests) */
bool rd__read_present_downsample(void *dst, size_t dstSize, uint32_t *w, uint32_t *h);
/* The effects depth of the last present (RdSettings.effectsDepth), outW x
 * outH floats; false when no present has drawn it (tests). */
bool rd__read_present_depth(float *dst, size_t dstSize, uint32_t *w, uint32_t *h);
/* The effects depth pass runs only with an effects program
 * loaded (rhi_injector_name); true runs it whenever RdSettings.effectsDepth
 * is on, as with a program (tests: lavapipe has no layer). */
void rd__force_effects_depth(bool force);
/* The present reads SCENE's depth (the effects depth runs: the setting on
 * and an effects program loaded, or the tests' force): the store plan and
 * the fades fold keep that depth for it.  [video] effects_depth alone
 * (on by default) reads nothing without a program (never on Android). */
bool rd__effects_depth_wanted(void);
/* The photo capture's synchronous readback of an RHI texture (RGBA8 or BGRA8,
 * w x h, tightly packed), leaving it in COPY_SRC (*state follows).  It waits
 * for the GPU: not for a picture in play (rd_shot_late.h); one over 50 ms is
 * logged with the call that asked (rd_read_site.h), as those of the reads
 * here with a site are */
bool rd__read_rhi_texture_at(RdReadSite site, RhiTexture t, RhiState *state, uint32_t w, uint32_t h,
                             void *dst, size_t dstSize);
#define rd__read_rhi_texture(...) rd__read_rhi_texture_at(RD_READ_SITE, __VA_ARGS__)
/* Reads an image texture's level 0 back from the GPU as its
 * format holds it (tightly packed, w * h * rd__texel_bytes bytes); false
 * before its first upload. */
bool rd__read_texture_at(RdReadSite site, RdTex t, void *dst, size_t dstSize, uint32_t *w,
                         uint32_t *h);
#define rd__read_texture(...) rd__read_texture_at(RD_READ_SITE, __VA_ARGS__)

/* Dumps (rd_dump.c).  Loading creates the frame's textures and temporary
 * targets in the current context and rewrites the ids in the commands. */
#define RD_DUMP_MAGIC "ICORDMP\0"
/* The dump format's versions: 2 adds RDC_ALPHA, RDC_SHADE and
 * RdStateBlock.gouraud; 3 the VU meshes; 4 RDC_AA1 and RdStateBlock.aa1;
 * 5 RDC_OVERLAY_TEXT and RDC_SCREEN's RD_SCREEN_TEXT_QUADS; 6
 * RD_TARGET_FEED_HELD, a 17th fixed target; 7 RD_TEXEL_SHEET images, the
 * style in the view word; 8 RD_TARGET_DISPLAY_HELD, an 18th fixed target
 * (the motion blur); 9 RdStateBlock.tex1Lod, RDC_FILTER's u[0] and an image's GS
 * levels (RdTexRec.gsLevels) after its texels; 10 the native frame after
 * gsH: f32 aspect, f32 wExact, u32 cullW (RdFrame.aspect, .wExact, .cullW);
 * 11 a sheet image's bakedTexa word with bits 16..23 clear, its image as in
 * 10 (those bits set: a sheet w x h at every scale with a halo made on the
 * CPU in its bottom half, which loads as the image made again from the
 * coverage of its top half, rd_dump.c sheetFromHalo); 12 the disc's region
 * slug after cullW (char[RD_DUMP_REGION_BYTES], NUL-padded: "pal", "jpn";
 * an older dump is "pal", RdDumpInfo.region); 13 RD_TARGET_WORK3_HELD, a
 * 19th fixed target (the glow held between ticks); 14 RdFrame.hasTickCams
 * and tickCams after the meshes (a blended present's frame, rd.h
 * rd_dump_blended_arm); 17 RDC_UPSCALE_POINT; 18 an image's target word 1:
 * its GS levels are reductions of its base (RdTexRec.gsReduced).
 * rd__dump_frame writes this version; rd__load_frame reads 3 to it, and a
 * dump before 10 loads as the 4:3 frame (aspect 4/3, wExact 512, cullW 512).
 * A dump holds the picture as drawn at its width: a replay can crop it to a
 * narrower aspect, never widen it (rd_replay_tool). */
#define RD_DUMP_VERSION 18u
#define RD_DUMP_REGION_BYTES 8
bool rd__dump_frame(const RdFrame *f, const char *path);
/* the same dump of f in memory (malloc'd: the caller frees *buf), in the
   reads-only mode (no drain: the replaying thread's own call inside its
   picture's reads): the live check's picture between ticks, its blended
   frame (rd_live_pic.c) */
bool rd__dump_frame_mem_of(const RdFrame *f, void **buf, size_t *len);
bool rd__load_frame(const char *path, RdFrame *out);

/* A dump's header, read without loading it (rd_replay_tool sizes the
 * renderer and chooses the replay's aspect from it). */
typedef struct RdDumpInfo {
    uint32_t version;
    uint32_t gsW, gsH;
    float aspect;   /* 4/3 before version 10 */
    float wExact;   /* 512 before version 10 */
    uint32_t cullW; /* 512 before version 10 */
    /* the slug of the disc the frame was drawn on (a row of
       config/regions.txt; "pal" before version 12): rd_replay_tool selects
       it (ico_region_select) so the reduction's crop and border are that
       disc's */
    char region[RD_DUMP_REGION_BYTES];
} RdDumpInfo;

bool rd__dump_peek(const char *path, RdDumpInfo *info);

/* rd_water.c: render-to-texture surfaces (rd.h rd_alias_target,
 * rd_block_target, rd_push_camera).  The per-frame records live in rd_water.c,
 * one per frame slot, and are cleared by rd__frame_reset.
 *   rd__alias_of        the target rd_alias_target put in place of target id in
 *                      the current list of the open frame, 0 for none
 *   rd__camera_at       the camera of command index in list of f: the innermost
 *                      rd_push_camera scope that holds it, else the frame camera
 *                      (NULL when the frame has none)
 *   rd__camera_scopes   the number of scopes recorded in f
 *   rd__frame_projected rd_frame_projected is on and no rd_push_camera scope
 *                      is open: the draw recorded now gets
 *                      RD_SCREEN_FRAME_CAMERA / RD_SHADOW_FRAME_CAMERA
 *   rd__frame_projected_st rd_frame_projected_st's pair into st; true when
 *                      it is not (0, 0): a frame-projected screen draw gets
 *                      RD_SCREEN_ST_SHIFT */
typedef struct RdCameraScope {
    int32_t list;
    uint32_t start, end; /* command indices [start, end) of the list; end is
                            UINT32_MAX while open */
    RdCamera cam;
} RdCameraScope;

void rd__water_frame_reset(const RdFrame *f);
/* The F12 log line's summary of f's render-to-texture blocks (issue 106):
 * the blocks' scale rule, SCENE's scale, each block a draw of f wrote
 * or read (GS size, texels and scale, depth, the draws into it, the draws
 * reading it with their DATE, AFAIL and blend), the DATE draws by target,
 * and the draws sampling a texture-pack replacement (blank in a dump).  At
 * most cap - 1 characters; the length written.  Walks f once: for a dump,
 * never per frame */
size_t rd__water_dump_line(const RdFrame *f, char *line, size_t cap);
/* a draw samples src (rd_replay.c resolveTexture): counts it in
 * g_rdPerf.blockOtherScaleReads when src is a block not at SCENE's scale */
void rd__block_read(const RdTargetRec *src);
uint32_t rd__alias_of(uint32_t id);
/* rd_grid_screen_st's formula and scales for the grid draw being recorded,
 * and none for the draws after it (rd_mesh.c rd_draw_vu_grid) */
void rd__grid_screen_st_take(uint8_t *kind, float *sx, float *sy);
const RdCamera *rd__camera_at(const RdFrame *f, int list, uint32_t index);
uint32_t rd__camera_scopes(const RdFrame *f, const RdCameraScope **scopes);
bool rd__frame_projected(void);
bool rd__frame_projected_st(float st[2]);
/* the pipelines of these files' screen-prim states that the screen families
 * leave out (rd__enumerate_reachable adds them) */
uint32_t rd__enumerate_reachable_water(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* rd_replay.c: a screen-prim command under COLCLAMP 0 with an additive or
 * subtractive equation (ALPHA modes 0, 1, 5, 6, ABE on) wraps modulo 256
 * per channel as on the GS instead of clamping (doScreenWrap: wrap_acc_ps
 * into an RGBA16F accumulator, then wrap_resolve_ps).  True when state s
 * takes that path.  rd__wrap_shutdown frees the accumulator and the path's
 * pipelines (rd__gpu_shutdown); the pipelines are a private cache outside
 * rd__get_pipeline's, at most RD_WRAP_PIPES. */
bool rd__wrap_applies(const RdStateBlock *s);
void rd__wrap_shutdown(void);
uint32_t rd__wrap_pipeline_count(void);
#define RD_WRAP_PIPES 16

/* rd_blur_smooth.c: Options > Effects > Motion blur: Smooth
 * (RdSettings.motionBlurSmooth; docs/port/RENDER.md, "The motion blur
 * under Smooth").  The motion blur's sprite reads, instead of the DISPLAY
 * the tick started from, an RGBA16F accumulator of the scenes of every
 * present, A = S + a' (A - S), resolved into an RGBA8 scene-class temporary
 * target, with FIX' = clamp(round(128 (FIX / 128)^(dt / tick)), FIX, 127),
 * dt the time since the present before in [tick / 64, tick], or tick / k.
 * rd__blur_smooth_arm      the presenters, before a replay that presents
 *                          (rd_interp.c rd_present, rd_core.c replayOnHost;
 *                          the replay tool before its own): a tick's first
 *                          present, k the presents a tick (1..64), dt and
 *                          tick (tickMs 0: FIX' from k); a replay not armed
 *                          (a self-test, a dump's, --time) draws the sprite
 *                          as Original and leaves the accumulator alone
 * rd__blur_smooth_replay_end  rd__replay_frame after every replay: an armed
 *                          replay that is not a keep frame's and drew no
 *                          motion blur sprite (the game's alpha 0, the
 *                          option off) ends the trail: the next sprite
 *                          starts it again from its own scene (FIX' 0)
 * rd__blur_smooth_active   Smooth is in force (the setting, and the
 *                          accumulator not refused this run):
 *                          rd_interp.c feedback leaves DISPLAY_HELD alone
 * rd__blur_smooth_free     the accumulator, its target and the restart
 *                          (rd_core.c: the targets recreated, Smooth to
 *                          Original); why is logged when it held one
 * rd__blur_smooth_shutdown the above and the two pipelines (rd__gpu_shutdown)
 * rd__blur_smooth_fix      FIX' of FIX over k presents (pure)
 * rd__blur_smooth_fix_dt   the same at dt (pure; = fix(k) at tick / k)
 * rd__blur_smooth_block    the 10 s summary's line (rd_interp.c presentLog),
 *                          logged when the block drew a Smooth sprite or
 *                          restarted, then the block's counts start again
 * rd__blur_smooth_sizes    the pair's and the target's texture sizes (0 when
 *                          none: tests)
 * rd__blur_smooth_counts   since start: the sprites drawn under Smooth, the
 *                          restarts, the sprites drawn as Original while
 *                          Smooth was set (tests)
 * k (rd_interp.c rd_present): the present clock's tick over its step
 * (rd__present_clock_k) on the timer path, the presents the tick before
 * counted under the vsync lock, 1 for the first tick */
void rd__blur_smooth_arm(int firstOfTick, uint32_t presentsPerTick, double sinceMs, double tickMs);
void rd__blur_smooth_replay_end(int keep);
bool rd__blur_smooth_active(void);
void rd__blur_smooth_free(const char *why);
void rd__blur_smooth_shutdown(void);
uint8_t rd__blur_smooth_fix(uint32_t fix, uint32_t presentsPerTick);
uint8_t rd__blur_smooth_fix_dt(uint32_t fix, double dtMs, double tickMs);
void rd__blur_smooth_block(void);
void rd__blur_smooth_sizes(uint32_t acc[2], uint32_t res[2]);
void rd__blur_smooth_counts(uint64_t *drawn, uint64_t *restarts, uint64_t *original);
#define RD_BLUR_SMOOTH_PIPES 2
#define RD_BLUR_SMOOTH_K_MAX 64u

/* rd_blur_smooth.c: Options > Effects > Motion blur strength
 * (RdSettings.motionBlurStrength; docs/port/RENDER_POST.md, "The motion
 * blur's strength").  The motion blur's sprite takes
 * FIX_eff = round(FIX x strength / 100) for the game's FIX, in both of
 * Motion blur's ways: rd_blur_border.c rd__blur_post_sprite puts it in the
 * state for the sprite's draw (its pipeline key and DrawCB), and Smooth's
 * k-root takes it (rd__blur_smooth_sprite reads the state's FIX).  The
 * trail keeps FIX_eff / 128 of itself a tick: at 50 % half the PS2's share.
 * rd__blur_strength_pct     the percentage in force: 100 (the game's FIX)
 *                           for a RdSettings value of 0 or 100 and more
 * rd__blur_strength_fix     FIX_eff of FIX at pct (pure; FIX at 100)
 * rd__blur_strength_note    rd__blur_post_sprite, for every motion blur
 *                           sprite drawn at a lower FIX: the counts and the
 *                           event line (a new FIX or a new strength, the
 *                           first 8 then every 100th)
 * rd__blur_strength_counts  since start: those sprites, the last one's FIX
 *                           as the game recorded it and as drawn (tests)
 * The 10 s summary's line rides on rd__blur_smooth_block. */
uint32_t rd__blur_strength_pct(void);
uint8_t rd__blur_strength_fix(uint32_t fix, uint32_t pct);
void rd__blur_strength_note(uint32_t frame, uint8_t fix, uint8_t fixEff);
void rd__blur_strength_counts(uint64_t *drawn, uint8_t *fix, uint8_t *fixEff);

/* rd_crack_fill.c: the crack filler above 1x (issue 26; docs/port/RENDER_POST.md,
 * "Crack filling above 1x").  Before the fog of SCENE (rd_replay.c doFog,
 * rd_replay.h rd__crack_fill), under Enhanced with SCENE's scale above 1 on
 * an axis, a texel no draw covered (depth 0, the fog's table entry 0), or
 * a drawn one behind both by a step in depth (a farther surface seen
 * through the crack), between texels in front of it within the reach takes
 * the nearer one's colour and depth.
 * rd__crack_fill_init      rd_init: the switch (ICO_RD_CRACK_FILL=0, [dev]
 *                          crack_fill = false: off; =1, true: on; unset:
 *                          RdProfile.crackFill, on on every class)
 *                          and the counters from zero
 * rd__crack_fill_scene_made  rd_core.c after the named targets were made:
 *                          the state line when it changed ("crack fill: on
 *                          above 1x (scale ..., reach ...)", "off", "not
 *                          drawn ..."), a count in flight dropped
 * rd__crack_fill_set_enabled  the replay tool's --no-crack-fill, tests: the
 *                          switch for the run, over the environment
 * rd__crack_fill_count_all  every filled replay counted (tests, the tool's
 *                          --stats); the game counts none
 * rd__crack_fill_wait      waits for the GPU and reads the count in flight
 * rd__crack_fill_counts    since rd_init: replays filled, replays counted,
 *                          the pixels those filled, the last and the
 *                          largest count, the replays above 1x not
 *                          filled, the filled ones drawn after lists 4-6
 *                          (of them in the aura's paste pass, after the
 *                          glow's alpha), after the MSAA resolve, the last
 *                          fill's scale and reach
 * rd__crack_fill_block     the 10 s summary's lines (rd_interp.c presentLog)
 * rd__crack_fill_reach     the reach on an axis at scale s: ceil(s / 2)
 *                          above 1, at most RD_CRACK_REACH_MAX, else 0
 * rd__crack_fill_shutdown  rd_shutdown: the count's target and buffer */
typedef struct RdCrackCounts {
    uint64_t filled, counted, pixels, skipped;
    uint64_t late;       /* of the filled, drawn after lists 4-6 (rd__crack_fill_late) */
    uint64_t afterMsaa;  /* of the filled, drawn on the MSAA resolve's picture */
    uint64_t pasted;     /* of the late, drawn first in the aura's paste pass */
    uint64_t afterAlpha; /* of the late, RGB alone after the glow's alpha sprites */
    uint64_t noFog;      /* of the filled, in a picture without fog (rd_crack_nofog.c) */
    uint32_t last, max;
    float sx, sy;
    uint32_t rx, ry;
    bool enabled;
} RdCrackCounts;

void rd__crack_fill_init(void);
void rd__crack_fill_scene_made(void);
void rd__crack_fill_set_enabled(bool on);
void rd__crack_fill_force_general(bool on); /* tests: crack_fill_ps at a reach of 1 */
/* tests: the fill's place pinned to the start of list 7 (1, as
 * ICO_RD_CRACK_PLACE=7), where rd__crack_fill_place puts it (0), or as the
 * environment says (-1) */
void rd__crack_fill_set_place(int pinned);
void rd__crack_fill_count_all(bool on);
void rd__crack_fill_wait(void);
void rd__crack_fill_counts(RdCrackCounts *out);
void rd__crack_fill_block(void);
uint32_t rd__crack_fill_reach(float scale);
void rd__crack_fill_shutdown(void);
#define RD_CRACK_REACH_MAX 3u
/* a texel is in front of a crack's texel when nearer by more than
 * 1 / RD_CRACK_BEHIND of its own depth (blit.hlsl crack_front) */
#define RD_CRACK_BEHIND 64u

/* rd_png.c: 8-bit RGBA (or RGB with withAlpha = 0), stored deflate.  The
 * source is RGBA8 either way, rows pitch (>= w * 4) bytes apart. */
bool rd_write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t pitch,
                  int withAlpha);
