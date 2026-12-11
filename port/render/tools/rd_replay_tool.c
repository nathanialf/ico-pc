/* rd_replay_tool: loads an rd frame dump (rd_dump_frame) and renders it
 * headless to a PNG, for the renderer verification plan (backend against
 * backend, before against after).
 *
 *   rd_replay_tool <dump> <out.png> [--target NAME] [--present WxH]
 *                  [--pass-dump DIR] [--backend vulkan|d3d12|opengl|d3d11]
 *
 * <dump> is an .rddump, or the .zip F12 writes: its first .rddump entry is
 * taken (and for --interp's PREV given as a zip, its second, the tick
 * before F12 and the loss dump zip beside the frame: `rd_replay_tool
 * frame.zip out.png --interp 0.5 frame.zip`) (extracted to a temporary file in the temp folder, deleted at exit).
 * The replay runs as the disc the dump was drawn on (its region, dump
 * version 12 and later; the European disc for an older dump): the reduction's crop
 * and the border mask are that disc's.
 *
 * NAME is a named target (SCENE, DISPLAY (default), SHADOW0..2, WORK0..3,
 * AA0, AA1, FEED128, AURA_WORK, AURA_TAP, WORK2_PAD, FEED_HELD,
 * DISPLAY_HELD, WORK3_HELD); an unknown name is an error (exit 1, the names listed).
 * --pass-dump DIR renders the frame once and writes every one of those
 * targets to DIR/<NAME>.png (DIR must exist; <out.png> is unused, give -),
 * and with --present WxH the presented picture to DIR/PRESENT.png (a second
 * replay in a fresh context, so it equals a run of its own; with
 * --game-selftests the context runs them again first); a target that
 * cannot be read back is named on stderr and the exit is 1, the others are
 * still written.  --present renders the Original presenter into a W x H
 * output and writes that instead.  Commands the replayer does not model are
 * skipped with a message (the final line counts them).
 *
 * --backend picks the RHI backend (default: the build's default,
 * port/rhi/rhi.h rhi_create_backend; "vk" and "gl" are taken too), so the
 * same dump can be rendered on Vulkan, D3D12, OpenGL and D3D11 and the PNGs
 * compared; a name the build does not link is an error (exit 1).
 *
 * --render-thread off|sync|on runs every replay, the present's
 * interpolation and the renderer's calls on a thread of their own, as the
 * window's render thread does (port/render/rd_thread.h): sync waits for
 * each, on hands the pictures over and reads back after them (the
 * rd_thread_ab test: the same PNGs as off, byte for byte; a presented
 * picture without --pass-dump, --occlusion, --save-blended or --dump-temps
 * goes as the window's presents go, its submit and present on the submit
 * thread, rd_submit_thread.h).  Not with
 * OpenGL (its context stays on the main thread; the line says so and the
 * replays stay on it).  --repeat N (1..1000) makes that picture N times in
 * a row, the PNG read after the last: with --render-thread on (N up to 8)
 * the N are handed over back to back, so with the frame slots apart each
 * one's end, submit and present on the submit thread go on while the next
 * one records (rd_submit_thread.h "the slots"); off and sync (and on, past
 * 8) make the same N one after the other, so the last picture's bytes
 * compare as one.  On a keep frame (fbKeep: lists 11-12 over the picture
 * before, a stage switch's fade) --repeat N is N ticks of the keep loop:
 * each replay reads the DISPLAY (or, under a temporal upscaler, the
 * composite) the one before left, as the game's ticks do (give the
 * picture before with --prev: under a temporal upscaler a keep frame with
 * no picture held is refused); --presents re-shows one tick's picture, as
 * the window's later presents of a tick do, and does not iterate it.
 *
 * The display options: a dump does not carry them, so the replay takes them
 * here, the PS2 picture by default:
 *   --enhanced            the Enhanced flag: the deferred text and UI scale,
 *                         and the --present box as the default resolution;
 *                         the four options below apply without it, but a
 *                         replay at a scale above 1x still wants it for the
 *                         game's picture
 *   --aspect A            the dump's own aspect (default; 4:3 before dump
 *                         version 10), 16:10, 16:9, 21:9 (64/27), 32:9, 48:9
 *                         (the widest the game allows is 20:3) or a number
 *                         (w / h).  A dump holds the picture as drawn at
 *                         its aspect: a narrower A crops it (the --present
 *                         picture is the recorded one cut to the box of A,
 *                         the centre columns; a target is the whole
 *                         recorded frame), a wider A is an error ("a dump
 *                         drawn at 4:3 cannot show 16:9: capture an aspect
 *                         sweep"); a dump before version 10 is a 4:3 dump
 *   --resolution R        the scene's resolution: WxH or Nx (default: the
 *                         --present box with --enhanced, else the GS size)
 *   --full-height         the full-height scene
 *   --downsample          Downsampling: To original size (RdSettings.downsample):
 *                         with a --resolution above 1x, DISPLAY box-averaged
 *                         to its GS size before the present, which then
 *                         draws it as at 1x; --stats names the reduce
 *   --fsr1 [S]            Upscaling: FSR 1.0 (RdSettings.upscale, rd_fsr1.c):
 *                         where the picture has fewer texels than the
 *                         --present box on both axes, EASU and RCAS draw it
 *                         at the box's size; S the Sharpness row, 0..100
 *                         (default 80); --stats names the pass ("present:
 *                         fsr1 WxH -> wxh", or "present: fsr1 off")
 *   --fsr3 Q              Upscaling: FSR 3.1 (RdSettings.upscale, rd_fsr3.c) at
 *                         the Upscaling quality Q (native, quality, balanced
 *                         or performance; Native AA at 1x and under the
 *                         Original preset), Sharpness 80: the FidelityFX
 *                         upscaler at the upscale point (Vulkan; exit 77
 *                         where it cannot run, with the reason).  A dump
 *                         holds no history: each replay starts FSR from
 *                         empty, as a camera cut does, so this proves the
 *                         dispatch runs, not FSR's picture.  --stats names
 *                         it ("upscale: fsr3 ran N presents (...),
 *                         validation errors E", or "upscale: fsr3 off")
 *   --fsr3-dump DIR       (with --fsr3 or --upscale-test) the pictures F12
 *                         saves under an upscaler (rd_upscale_capture.h), of
 *                         the last replay's dispatch (the last of --repeat,
 *                         the last of --presents): DIR/<dump>-scene.png
 *                         (SCENE before the upscale, render size),
 *                         -velocity.png, -depth.png (the 24-bit step in R,
 *                         G, B) and -composite.png (the upscaler's output
 *                         before the display layer, display size), full
 *                         size; prints "fsr3-dump: <stem>-scene.png WxH,
 *                         ..."; exit 1 when the replay held no dispatch or a
 *                         picture was not written.  The same pictures as a
 *                         reporter's zip, for a side-by-side (under the
 *                         display layer --target SCENE reads the composite:
 *                         this is the way to the pre-upscale SCENE)
 *   --jitter X,Y          the scene's sub-pixel jitter (rd_jitter.h), X right
 *                         and Y down in texels of the bound target, each
 *                         -0.5..0.5, added after the GS's snap in the
 *                         frame groups of SCENE, WORK2 and AURA_WORK (what a
 *                         temporal upscaler's jitter does; [dev]
 *                         jitter_test = X,Y in the game); 0,0 adds 0.0 and
 *                         draws the picture without it byte for byte;
 *                         --stats names it ("jitter X, Y: N frame groups")
 *   --upscale-test [R]    the upscale point (rd_upscale.h, [dev]
 *                         upscale_test): the scene-class targets at the
 *                         display scale (the --resolution row's) over R
 *                         (1..3, default 1.5), and at the reduction SCENE
 *                         upscaled into UPSCALED by the test's bilinear
 *                         hook, which the reduction then reads; no
 *                         supersampling or MSAA; the motion vectors on (as
 *                         --velocity).  A dump from before version 17 has
 *                         no marker: nothing is upscaled.  --stats names
 *                         it ("upscale point: SCENE WxH -> UPSCALED wxh,
 *                         ...", or "upscale point off")
 *   --upscale-phases N    (with --upscale-test) the jitter's phase count:
 *                         the replay's present takes Halton (2, 3) at index
 *                         0 (0, -1/6) as a temporal upscaler's first frame
 *   --full-pixel          the reduction draws the whole frame: no black border
 *   --border-mask         the game's Full pixel off: the same picture, the
 *                         border masked over it at present (rd__border_mask)
 *   --water-ps2           the dump's render-to-texture blocks that are not
 *                         scene-sized (the reflections in water, the queen
 *                         barrier's copy) at their GS size, the PS2's, as
 *                         v0.11.6's Water reflections: Original drew them
 *                         (sets ICO_RD_WATER_SCALE=0 before rd_init); without
 *                         it they take the scene's scale as the game draws
 *                         them (rd_core.c rd__target_scale_of).  No dump
 *                         records the option it was made with: one made under
 *                         Original replays as made with this.  A dump from
 *                         before the block mark marks no block and replays at
 *                         the GS size either way.  --water-sharp, the old
 *                         switch for the scene's scale, is the default now
 *                         and is accepted for older command lines
 *   --motion-blur M       original (the default) or smooth: Options > Effects
 *                         > Motion blur's way (RdSettings.motionBlurSmooth,
 *                         rd_blur_smooth.c).  Smooth's trail is an
 *                         accumulator of the replays before: one replay
 *                         alone holds none (the trail starts with it); the
 *                         --prev dumps and --presents' PREV feed it, as
 *                         the presents of a run do
 *   --motion-blur-strength N  10..100: Options > Effects > Motion blur
 *                         strength (RdSettings.motionBlurStrength): the
 *                         motion blur's FIX drawn as round(FIX N / 100), with
 *                         either --motion-blur; 100 (the default) is the
 *                         dump's own FIX
 *   --no-crack-fill       the crack filler off (rd_crack_fill.c; [dev]
 *                         crack_fill = false): above 1x under --enhanced the
 *                         pixels no draw covered between drawn ones keep the
 *                         clear and take the fog's colour, as before it (an
 *                         A/B of the filler)
 *   --work-clear RRGGBB   every target but SCENE, DISPLAY and the feedback
 *                         kept across frames (DISPLAY_HELD, FEED128,
 *                         FEED_HELD, WORK3_HELD) cleared to RRGGBB at the head of the
 *                         replay (rd_upload.c, ICO_RD_WORK_CLEAR for the
 *                         game): a texel the frame reads before drawing it
 *                         shows the colour downstream (issue 129's stale
 *                         column; --target and --pass-dump show where)
 *   --no-glow-edge        the glow's blur drawn as recorded: on a frame wider
 *                         than 512 its first pass leaves WORK1's column 0
 *                         (rd_blur_border.c glowEdge, an A/B of the fix)
 *   --filter F            original, trilinear or anisotropic
 *   --mirror              the mirror mode: UI prims flipped at replay, the
 *                         present flipped (any preset)
 *   --present-linear      a present of one texel a pixel read with the
 *                         settings' filter, not nearest (the A/B; its count
 *                         said at the end: rd_present_scene.h)
 *   --crt MODE            (with --present) the CRT filter in MODE
 *                         (scanlines, consumer, trinitron, pvm, shadow) at
 *                         full strength, the modes' own parameters;
 *                         --crt-strength K (0..1, after it) sets the strength
 *   --overlay-test        (with --present) registers a presentation overlay
 *                         (rd.h rd_set_present_overlay) drawing a test
 *                         pattern after the box blit: a one-pixel white
 *                         outline on the box's edge and a 32 x 32 square,
 *                         opaque red, 16 pixels in from the box's top-left
 *                         corner, plus a half-transparent white one beside
 *                         it, and a popup: a dark panel with two rows of
 *                         text ("Continue", "Quit Game") through font.c's
 *                         overlay mode.  Without it the tool registers no
 *                         overlay
 *
 * Inspection:
 *   --fine-check          after the replay, the shadow's levels at the
 *                         scene's scale read back and compared with the CPU
 *                         reference on the same count (tools/rd_replay_fine.c
 *                         says the rule and the lines); exit 1 outside the
 *                         rule or with no chain to check.  A step from the
 *                         stencil (rd_shadow_count.h) also has the full-size
 *                         count drawn after it, so the count it stood for is
 *                         read back (the stencil-to-table equality)
 *   --list                prints every command of the replayed lists: the
 *                         list, index, type and key; for a draw its texture
 *                         (id and size), and for screen prims the prim,
 *                         space, vertex count, the bounding box in GS pixels
 *                         and the texel rectangle (UV, or STQ times the size);
 *                         "[display layer begins]" before the command where
 *                         a temporal upscaler's display layer would begin
 *                         (rd_layer.h: after the last scene-class command
 *                         of lists 11-12) and "[keep copy]" after a keep
 *                         frame's keep sprite the layer holds 1:1
 *   --no-device           no device: the dump is loaded into a record-only
 *                         renderer (rd__init_record_only) for
 *                         --list, --mesh and --dump-textures and nothing is
 *                         rendered (<out.png> is not written); --list falls
 *                         back to it by itself when there is no device.
 *                         --list also prints, per texture, its alpha (min,
 *                         max, the share below 0x80, the share of black
 *                         texels; "replacement (blank)" for a pack's
 *                         texture, dumped blank), the state's FBA, PABE,
 *                         TEXA, DATE and targets, and a post record's kind,
 *                         rectangle, UVs, scalar, RGBA and blend
 *   --nop SPEC            turns commands A..B of list L into NOPs before the
 *                         replay (repeatable), to find the draw behind a pixel;
 *                         SPEC is L:A[-B], several of them separated by commas
 *                         (0:12-14,0:40, the --occlusion line's form), or
 *                         @FILE for the spec in FILE (--occlusion-out's);
 *                         the state commands in a range stay as they are
 *   --mesh NAME           prints the VU meshes of that name vertex by vertex
 *                         (stream quadwords; '*' where the static index list
 *                         draws the triangle ending at the vertex, '^' where
 *                         that triangle overlaps an earlier one in its plane
 *                         and is drawn in front of it; then 'j'
 *                         where its strip is joined to another strip of
 *                         the mesh, ICO_VU_MARK_JOINED: not a card)
 *   --region-stats        the region rule's verdict on every triangle of the
 *                         VU draws of lists 0-6 under it (prelit, lit,
 *                         skinned, grid), through the CPU oracle at the
 *                         replayed frame's camera (with --interp the blended
 *                         one and the ticks' cameras): a line a draw
 *                         ("<dump>: region: L:I mesh NAME tris T: exact E
 *                         clip C strip S drop D (behind-eye B, out-of-box X,
 *                         card K; rescued at a tick R) det -|+"), a line a
 *                         list and the frame's, which ends in the draws
 *                         that draw nothing as a --nop spec
 *                         (rd_replay_region.c); with --mesh NAME only that
 *                         mesh's draws get a line.  With --no-device too,
 *                         in the record-only renderer's state (the
 *                         display options not applied: the Original
 *                         preset at 1x, so extended only on a frame wider
 *                         than 4:3)
 *   --region-png FILE     (implies --region-stats) the dropped triangles of
 *                         the frame camera's draws as the GPU would draw
 *                         them, on black at the native frame's size (red a
 *                         vertex behind the eye, yellow out of the box, cyan
 *                         a card), the 4:3 band outlined in green
 *   --region-out FILE     (implies --region-stats) writes the draws that draw
 *                         nothing as a --nop spec ("none" for none): replayed
 *                         with --nop @FILE the pass dumps are the same
 *   --region-mask FILE    (implies --region-stats) where the PS2's rule
 *                         ([dev] region_rule = ps2) and the camera rule draw
 *                         differently, whichever is in force, on black at
 *                         the native frame's GS size: red a triangle the
 *                         PS2's drops (or draws beside the picture only)
 *                         and the camera's draws, green one the PS2's card
 *                         test draws and the camera's drops (a back face),
 *                         blue a sprite the PS2 drops out of the box;
 *                         tools/region_camera_report.py holds every pixel
 *                         the two rules' pictures differ in to it
 *   --crack-model SPEC    (a developer's measure, rd_replay_crack.c) SCENE's
 *                         depth after lists 0-6 drawn on the CPU at each
 *                         scale of SPEC (Nx, N.Nx or SCENE's texels WxH;
 *                         up to four, comma separated), the VU's X and Y on
 *                         the GS grid and off it, the crack filler's test
 *                         over each, every crack classed by the draws at
 *                         its ends ("<dump>: crack model: ..." lines; with
 *                         --no-device too); --crack-model-sub N the GPU's
 *                         sub-pixel bits (4..12, default 8)
 *   --sheet-tris WxH      (a developer's measure, rd_replay_sheettri.c) the
 *                         additive sheets' bound per triangle at SCENE's WxH
 *   --l0-fill WxH         (a developer's measure, rd_replay_l0fill.c) list 0's
 *                         fill, overdraw and orders at SCENE's WxH
 *   --dump-textures DIR   writes every image texture of the dump to
 *                         DIR/tex-<id>-<w>x<h>.png as decoded (RGBA8, the
 *                         alpha byte as stored: GS 0x80 = 1.0; an R8
 *                         texture as grey, its byte in each channel), and
 *                         a texture's GS levels (RdTexRec.gsChain) as
 *                         tex-<id>-<w>x<h>-gslevel<N>.png
 *   --stats               prints the replay's counts from its performance
 *                         record (rd.h RdPerfRecord): draws, passes, bind
 *                         groups created (rd's uniform and texture groups
 *                         apart), bind group and pipeline binds, ring bytes,
 *                         pipeline barriers and copies, the screen-prim
 *                         draws one per command and merged (on Direct3D
 *                         11 and OpenGL ES's replacements a line of the
 *                         bytes uploaded, RdPerfRecord.backendWriteBytes), then "stats:
 *                         bind cache: P pipeline, G bind group and S state
 *                         repeats skipped" (the binds the RHI found in
 *                         force and recorded nothing for: RhiStats
 *                         *Skipped, docs/port/RHI.md); a second line:
 *                         the exact blend's destination-read draws, storage
 *                         passes and pass switches, the glow's passes, the
 *                         target snapshots copied and swapped, the draws
 *                         through the above-1x kernels (rd.h
 *                         RdPerfRecord); a third: the VU vertex pre-pass,
 *                         on or off, its passes, vertices and draws and the
 *                         mesh and grid draws drawn the old way; the last:
 *                         the crack filler's line (its passes, the pixels
 *                         it filled, every filled replay counted, the scale
 *                         and the reach, the fills drawn inside the
 *                         scene pass with the local fog, those drawn after
 *                         the MSAA resolve, or why it did not draw); then
 *                         the region-mode mesh vertices in front of the eye
 *                         whose GS Z saturates (on the CPU, vu1_ref), which a
 *                         GPU-clipped triangle draws at their GS position in
 *                         a state other than out of the box; on a device
 *                         with GPU timestamps, after the picture is written,
 *                         the frame is replayed RHI_FRAMES_IN_FLIGHT + 2
 *                         more times and the last replay's GPU times are
 *                         printed: the uploads, each list, each picture
 *                         effect (rd.h RD_PERF_POST_*, inside the lists'
 *                         times), the present and the VU pre-pass.  Among
 *                         the lines, "stats: two-pass blend: N draws drawn
 *                         twice (T VU triangles), C through the colour pass
 *                         alone" (RdPerfRecord noDualPairs, noDualTris,
 *                         noDualColour: 0 with dual-source blending) and
 *                         "stats: pipelines: P made this run"
 *                         (rd_pipeline_count: the self-tests' and the
 *                         replays' own; the tool makes no start-up set),
 *                         which the draw pattern gate reads
 *                         (test/rd_draw_pattern.cmake)
 *   --game-selftests      the start-up self-tests in the game window's order
 *                         (port/platform/window_host.c): rd_blend_selftest,
 *                         rd_vuprepass_selftest, then rd_fog_selftest (DATE's,
 *                         the local reads', the shadow count's, the volumes'
 *                         and composites' entries, the crack fill's swap,
 *                         the turn fold, the desktop's local-read probe) in
 *                         place of the tool's own few (the crack fill's swap,
 *                         the turn fold, and those ICO_RD_VOLUME_FS and
 *                         ICO_RD_COMP_SPEC ask for), so the replay draws as
 *                         the game would on the device the fakes stand for;
 *                         one line "game self-tests: blend <passed|failed>,
 *                         VU pre-pass <on|off>, fog <passed|failed>".  A rule
 *                         that a start-up self-test turns on is in force in
 *                         a replay only with it (or its own variable)
 *   --keys                the pipelines the replay asks for against the start-up
 *                         set (rd__enumerate_reachable): the replay is walked
 *                         with nothing drawn (rd__pipeline_gather) and the keys
 *                         it names are made, again while a replay names new
 *                         ones (at most 6 rounds); then one line a key,
 *                         "<dump>: key: <in set|MISSING> <family>: <words>",
 *                         and "<dump>: keys: N asked, M in the set of K, X
 *                         missing"; exit 1 on a miss.  <out.png> is unused
 *                         (give -).  The profile the set was made for is
 *                         printed first ("<dump>: keys: profile ...")
 *   --gpu-repeat K        (with --stats) the GPU times of K warm replays:
 *                         RHI_FRAMES_IN_FLIGHT + 1 + K replays after the
 *                         picture, and after the gpu line one more, "<dump>:
 *                         gpu median of R replays: total X ms, list 0 Y ms,
 *                         VU pre-pass Z ms" over the records that came back
 *                         (R, the first replay after the picture left out)
 *   --occlusion           the hidden-draw measurement (docs/port/RENDER.md,
 *                         "Culling"; rd_occlusion.c): the picture's replay
 *                         draws each list-0 GPU draw inside an occlusion
 *                         query of its own, under ICO_RD_VU_MERGE=0,
 *                         ICO_RD_BLEND=fixed and the screen-prim runs off
 *                         (one GPU draw a command; the tool sets them and
 *                         says so), and prints "<dump>: occlusion: hidden N
 *                         of M list-0 draws, T of U triangles (index count /
 *                         3); hidden commands: SPEC": a draw command (screen
 *                         prims, mesh, skinned, grid, particles) whose draws
 *                         all passed 0 samples is hidden, SPEC its --nop spec
 *                         ("none" when there is none); then a line of the
 *                         commands, the shares, the queries and the draws not
 *                         counted.  Vulkan only (another backend: exit 77).
 *                         The same --nop SPEC replayed under --pass-dump
 *                         draws the same pictures (nothing hidden drew a
 *                         pixel), and under --stats --gpu-repeat K says what
 *                         leaving the hidden draws out takes off list 0's
 *                         GPU time (tools/occlusion_corpus.py)
 *                         The measurement replays with the visibility test
 *                         off (ICO_RD_CULL=0): it counts what every draw
 *                         puts on the screen
 *   --cull MODE           the scene draws' visibility test (rd_vis.c, [dev]
 *                         cull): off, frustum (the default) or full (the
 *                         frustum test and list 0's occlusion test,
 *                         rd_vis_hiz.c); sets ICO_RD_CULL.  --stats prints
 *                         "stats: cull MODE: N of M scene draws skipped (F
 *                         frustum, O occluded), T ms" (M the VU draw
 *                         commands walked, N those replayed as NOPs), what
 *                         it did not test and the occlusion test's
 *                         occluder triangles, cells, draws tested, resets
 *                         and time, then "stats: cull why: <reason> <count>; ..."
 *                         (one reason a command, rd_vis.h RD_VIS_WHY_*) and
 *                         "stats: cull occlusion: <reason> <count>; ..."
 *                         (list 0's occluder candidates by the rule that
 *                         refused them, its occludee candidates by why they
 *                         were kept, RD_VIS_HZ_*), then "stats: cull
 *                         occlusion cost: collect C ms (...)" (its time by
 *                         part, the vertex pass's counts, the collect
 *                         cache's hits; ICO_RD_CULL_HIZ_FAST on or off and
 *                         ICO_RD_CULL_HIZ_CHECK's checked and wrong)
 *   --occlusion-out FILE  (with --occlusion) writes SPEC to FILE, for
 *                         --nop @FILE
 *   --occlusion-csv FILE  (with --occlusion) writes a line a command of the
 *                         list that made a GPU draw: "cmd,type,draws,counted,
 *                         triangles,samples".  Under ICO_VK_DEPTH_ALWAYS=1
 *                         (every depth test passes) the hidden ones are those
 *                         that draw nothing whatever the depth says (outside
 *                         the view or the scissor, every fragment
 *                         discarded); the corpus script takes them from the
 *                         hidden set to leave what the depth hid
 *   --skin-check          the skinned draws' bone-block check (issue 163;
 *                         rd_vu_skin_check.h, docs/port/VU_SKIN_CHECK.md)
 *                         on every skinned command of the frame, after the
 *                         picture: replays of the frame with every command
 *                         probed (80 a replay), each read back at once; the
 *                         check's own lines on stderr, then "<dump>: skin
 *                         check: N skinned commands, C checks, W wrong
 *                         (address A), B blocks whose bytes differed (R
 *                         changed after the draw), X of Y box checks with
 *                         samples outside; on the wrong ones c1 right K, c2
 *                         right L (c2 drawn in M); reads as: WORDS; ...; P
 *                         checks past the probe's rows (Q boxed over every
 *                         batch)" (a command past the probe's rows: its box
 *                         made over every batch it draws).  Vulkan
 *                         only (another backend: exit 77);
 *                         ICO_RD_VU_SKIN_SABOTAGE=A[,ring] the tests' wrong
 *                         reads
 *   --pass-times          (implies --stats) every replay timed pass by pass
 *                         ([dev] perf_passes, rd_perf.c): after the gpu line
 *                         the warm replay's passes, one line each ("pass N:
 *                         <label> <target> WxH, list L, D draws, B
 *                         pipeline binds, GPU <us> us, CPU <us> us"; a
 *                         pass with a render area says " area WxH at X,Y"
 *                         after its size, rd_pass_area.c), then
 *                         the window's top-passes text over that replay and
 *                         its passes by kind
 *   --traffic             after the picture, the traffic ledger (rd_replay_traffic.h):
 *                         every pass's loads and stores with their readers
 *   --layers              --traffic and each draw's pixels (rd_replay_layers.h)
 *   --bench K             after the picture is written, the rc bench over
 *                         the frame (rd_bench_run.h rd_bench_tool: every
 *                         variant, W 1 and K timed replays a block, one
 *                         round; its "bench: " lines and CSV rows on
 *                         stdout; a baseline's presented picture after it
 *                         against the one before it); needs --present,
 *                         not --interp; exit 1 when a variant did not run
 *                         or the pictures differ
 *   --bench-candidates DIR  with --bench: the phone's set (the release's
 *                         candidates, rd_bench.h rd_bench_candidates) and
 *                         the picture check (bench_pic.h), each variant's
 *                         first difference written into DIR as two PNGs
 *   --live-check DIR      after the picture is written, the live picture
 *                         check over the frame (rd_bench_live.h
 *                         rd_bench_live_tool): the frame posted six times
 *                         back to back as play posts them, the live
 *                         picture (rd_live_pic.h: DISPLAY copied in its
 *                         present's list, read at its slot's recycle) taken
 *                         and compared with the frame's quiet redraws; a
 *                         difference's two pictures written into DIR as
 *                         live-f1-quiet.png and -live.png; needs --present
 *                         and the Vulkan backend, not --interp; give
 *                         --render-thread on for play's threads
 *   --time N              after the picture is written, the frame replayed
 *                         N more times (with --interp the presenter's frame
 *                         built again before each, rd__interp_frame: the
 *                         first as the tick's first present, the others as
 *                         its later presents) and one line of the N
 *                         replays' records (rd.h RdPerfRecord), each CPU
 *                         phase's mean and least: "<dump>: time: N
 *                         replays, CPU mean (min) ms: total, interp, wait,
 *                         acquire, upload, walk, bind, submit, present;
 *                         per replay: ring, uniform and interp KB, draws,
 *                         pipeline and bind group binds", then "time: bind
 *                         cache: P pipeline, G bind group and S state
 *                         repeats skipped a replay" (as stats', in KB a
 *                         replay),
 *                         then the first replay's interp alone; with
 *                         --interp DISPLAY after the first and the last of
 *                         them compared byte for byte ("pictures
 *                         identical", else the bytes that differ and exit
 *                         1) and the replays that pasted the first's glow
 *                         ("glow held in N of M replays", rd_glow_hold.c)
 *   --prev DUMP           (repeatable, oldest first) replays DUMP in the same
 *                         context before <dump>, so the targets a frame
 *                         reads back from the frame before (the motion
 *                         blur's previous picture, FEED128) hold the run's
 *                         pictures instead of zero; give the dumps of the
 *                         ticks just before <dump>
 *   --no-half             every TARGET command without the field's half
 *                         pixel (RD_TARGET_HALF_Y): the frame as the flip
 *                         of the other field draws it
 *   --no-aa1              replays with PRIM.AA1 off: every RDC_AA1 a NOP and
 *                         the start state's bit clear, the frame without
 *                         the GS's edge antialiasing (an on/off pair from
 *                         one dump)
 *
 * The loss bisect (docs/port/RENDER.md, "The loss bisect"):
 *   --loss-bisect         replays the frame as the game's next start after a
 *                         device loss does (rd.h rd_loss_bisect: one pass
 *                         longer each time, waiting for the GPU after each)
 *                         and prints what it found; <out.png> is unused (give
 *                         -).  Exit 0 when it ran (lost or not), 1 when it
 *                         could not
 *   --loss-overlap BEFORE the bisect's last step too (rd.h rd_loss_overlap):
 *                         after a clean bisect the frame of BEFORE (a dump;
 *                         "-" for none) and the frame are replayed back to back,
 *                         4 times each, with no wait for the GPU between them,
 *                         then one wait; prints "loss overlap: clean|lost|not
 *                         run; frames B and L, N replays".  Implies
 *                         --loss-bisect
 *   --passes A[-B]        replays passes A..B only (rd_internal.h
 *                         rd__replay_set_window: the draws and copies of the
 *                         other passes left out, the walk stopped where pass
 *                         B + 1 begins); A alone is pass A alone
 *   --draws A[-B]         with --passes: in the window's last pass only its
 *                         draws A..B (numbered as the pass asks for them;
 *                         rd__replay_set_window_draws, the second level of
 *                         the loss bisect); A alone is draw A alone
 *   --mask-marks          every VU draw with its triangles' marks left out
 *                         (the second level's MASK_MARKS)
 *   With --loss-bisect, --passes P and --draws or --mask-marks make one step
 *   of the second level instead (rd.h rd_loss_bisect_step: passes 1..P - 1
 *   and pass P's draws through the window, then a wait for the GPU) and
 *   print its verdict and the note of the last draw it recorded
 *
 * Interpolation:
 *   --interp T PREV       replays the frame the presenter builds between the
 *                         dump PREV (the tick before, e.g. the game's
 *                         rd-NNNNN-prev.rddump) and <dump> at alpha T (0..1)
 *                         instead of <dump> itself: rd__interp_frame as a
 *                         tick's first present; the two must be
 *                         consecutive frames.  The meshes' kept versions are
 *                         not in a dump: each frame's own mesh is its stream
 *   --presents N          (with --interp T PREV) PREV replayed once (the tick
 *                         before: the motion blur's old frame), then N
 *                         presents of <dump> at alpha T (k + 1) / N, k = 0
 *                         .. N - 1, as the presenter draws a tick of N
 *                         presents (the first the tick's first present),
 *                         each written to <out>-p<k>.png (<out> without its
 *                         .png); the motion blur takes k = N presents a
 *                         tick.  Each line names the glow: "glow drawn"
 *                         at the first, "glow held" at a later present
 *                         that pasted the first's (rd_glow_hold.c;
 *                         ICO_RD_GLOW_REDRAW=1 draws it at every one,
 *                         "glow redrawn ([dev] glow_redraw)"), "no glow".  Under --motion-blur original the N
 *                         pictures' motion blur is one (DISPLAY_HELD), under
 *                         smooth its trail moves on at each.  Each line
 *                         ends "rendered" or "shown again": a present whose
 *                         frame hashes as the last rendered one's is shown
 *                         again (rd_reshow.c; ICO_RD_STILL_REPRESENT=0
 *                         renders every one, the pictures the same)
 *   --velocity            the temporal upscaler's switch on (rd_velocity.h,
 *                         [dev] velocity_test): the replay draws the scene's
 *                         motion vectors into VELOCITY from the VuPrevCBs the
 *                         dump carries (version 16; an older dump has none:
 *                         every vector 0), with --interp T PREV from the
 *                         blend at 0 (PREV's tick) to the one at T; prints
 *                         "velocity: N of M mesh and grid draws carry their
 *                         previous transform; the replay drew D into
 *                         VELOCITY, Z of list 0 left at 0".  The pictures are
 *                         the same bytes as without it
 *   --velocity-dump PNG   (implies --velocity) VELOCITY as a picture: x and y
 *                         in R and G about 128 (8 levels a pixel), the length
 *                         in B (16 a pixel), black where no draw wrote it;
 *                         prints "velocity-dump: WxH -> PNG: moving N texels,
 *                         the largest L pixels"; exit 1 when it cannot
 *   --save-blended DUMP   (with --interp T PREV, not --presents) writes the
 *                         frame built between the two, after its replay, as
 *                         the dump F12 saves of a present drawn between the
 *                         ticks (rd.h rd_dump_blended_arm, the same writer):
 *                         replayed on its own, without --interp, it gives
 *                         the same picture
 *   --interp-any          (with --interp) PREV is taken for the tick right
 *                         before <dump> whatever their frame numbers (dumps
 *                         saved some ticks apart, as the F12 sets are): no
 *                         gap snap; the other snaps (a camera past the cut
 *                         thresholds) still apply
 *                         The third interp line counts the still draws
 *                         (rd_interp.c stillDraw), those the blend would
 *                         have re-rounded, the
 *                         parts of the world drawn as the tick's and the
 *                         draws marked for the ticks' cameras
 *   --no-reproject        (with --interp) the draws the frame camera
 *                         projected on the CPU (lightning, lines, shadow
 *                         volumes) blend in screen space instead of being
 *                         seen through the blended camera
 *                         (rd__interp_set_reproject): the before of a
 *                         before/after pair from one build
 *   --interp-nop-prev L:A[-B]
 *                         (with --interp, repeatable) turns commands A..B
 *                         of list L of PREV into NOPs before the blend, as
 *                         --nop does to <dump>: their draws in <dump> find
 *                         no match and are drawn as the tick's alone
 *                         (unmatched), to make chosen parts of the world
 *                         the tick's in a blended picture (the mixed
 *                         picture of rd_interp.c, RdInterpStats.mixed)
 *
 * Exit: 0 written (or, with --no-device, listed), 1 error, 77 no device or no dump file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h> /* _getpid: the zip's temporary dump */
#else
#include <unistd.h> /* getpid: the zip's temporary dump */
#endif
#include "../../include/ico_endian.h"
#include "dump_zip.h" /* port/platform: the F12 zip */
#include "rd_fsr1.h"
#include "rd_fsr3.h"
#include "rd_upscale_temporal.h"
#include "vk/rhi_vk.h" /* the validation layer's count (--fsr3's stats) */
#include "rd_internal.h"
#include "rd_price_env.h"
#include "rd_upload_late.h"
#include "rd_jitter.h"
#include "rd_layer.h"
#include "rd_aura_paste.h" /* --stats: the aura's paste split */
#include "rd_late_pass.h"  /* --stats: the late passes on SCENE */
#include "rd_lamps.h"      /* --stats: the lamps' glow for less */
#include "rd_glow_blur.h"  /* --stats: the glow blur in two passes */
#include "rd_paste_spec.h" /* --stats: the glow's paste by its own entry */
#include "rd_volume_fs.h"  /* --stats: the shadow volumes' stencil-only entry */
#include "rd_comp_spec.h"  /* --stats: the shadow composites' own entry */
#include "rd_reduce_hw.h"
#include "rd_mblur_spec.h"       /* --stats: the motion blur by its own entry */
#include "rd_mblur_forms.h"      /* --stats: the motion blur's forms */
#include "rd_mblur_gather.h"     /* --stats: its three gathers */
#include "rd_soft_hw.h"          /* --stats: the softening's composite by the lean entry */
#include "rd_flat_hw.h"          /* --stats: an untextured screen draw by its own entry */
#include "rd_mask_spec.h"        /* --stats: the glow's mask by its own entry */
#include "rd_a1x_hw.h"           /* --stats: a screen draw above 1x by its own entry */
#include "rd_fx_plain.h"         /* --stats: a blur sprite without a blend by its own entry */
#include "rd_fx_blend.h"         /* --stats: a blended blur sprite by its own entry */
#include "rd_fx_box.h"           /* --stats: the glow's reduction at fixed taps */
#include "rd_fx_straight.h"      /* --stats: the straight-line entries */
#include "rd_crack_straight.h"   /* --stats: the crack fill's straight-line entries */
#include "rd_fog_straight.h"     /* --stats: the fog by its own entry */
#include "rd_fog_ztest.h"        /* --stats: its Z test by the depth test */
#include "rd_sprite_straight.h"  /* --stats: the sprites' straight-line entries */
#include "rd_glow_straight.h"    /* --stats: the paste, mask, constant fold straight */
#include "rd_aa0_rows.h"         /* --stats: the softening's AA0 in two steps */
#include "rd_aura_rows.h"        /* --stats: the aura's rows at fixed taps */
#include "rd_replay_holdtick.h"  /* ICO_RD_HOLD_FAKE_TICK */
#include "rd_aura_alpha.h"       /* --stats, its self-test: the aura's alpha at fixed taps */
#include "rd_aura_lerp.h"        /* --stats, its self-test: the moved paste's own entry */
#include "rd_perf_hooks.h"       /* rd__perf_rebase: --stats counts the replays alone */
#include "rd_menu_lean.h"        /* --stats: the pause menu's textured draws' entries */
#include "rd_count_straight.h"   /* --stats: the shadow count by a fixed window */
#include "rd_post_lean.h"        /* --stats: the paste's and the motion blur's lean entries */
#include "rd_l0_price.h"         /* --stats: the list 0 price rows */
#include "rd_vtx_price.h"        /* --stats: SCENE's two passes' draws */
#include "rd_mblur_axis.h"       /* --stats: the motion blur's inside by its table */
#include "rd_glow_box.h"         /* --stats: the glow's reduction in two passes */
#include "rd_depth_alone.h"      /* --stats: the depth copied without its stencil */
#include "rd_snap_tile.h"        /* --stats: the composites over the live tiles */
#include "rd_shadow_rects.h"     /* --stats: the count and composites over rectangles */
#include "rd_glow_cleanup.h"     /* --stats: cleanUpFB not drawn in a lamps picture */
#include "rd_date_area.h"        /* --stats: the DATE snapshot's pass over its area */
#include "rd_sheet_half.h"       /* --stats: lists 4-6's sheets at reduced size */
#include "rd_tail_depth.h"       /* --stats: the last step without SCENE's dead depth */
#include "rd_glow_band.h"        /* --stats: the glow's rows over the lamps' rows alone */
#include "rd_glow_rows.h"        /* --stats: the glow's paste over its rows */
#include "rd_fog_early.h"        /* --stats: the fog inside SCENE's pass */
#include "rd_fog_ro.h"           /* --stats: the fog's depth read in place */
#include "rd_ro_stencil.h"       /* --stats: the read-only pass's stencil */
#include "rd_turn_all.h"         /* the present turned whole: its self-test, its line */
#include "rd_cpu_phase.h"        /* --time: the CPU phases of the N replays */
#include "rd_mblur_pass.h"       /* --stats: the motion blur in SCENE's open pass */
#include "rd_aura_move.h"        /* --stats: the aura at the shadow break */
#include "rd_aa0_pairs.h"        /* the softening's AA0 by bilinear pairs: its self-test */
#include "rd_aa0_quads.h"        /* and by bilinear quads: its self-test */
#include "rd_f2b.h"              /* list 0 front to back: --stats */
#include "rd_zfirst.h"           /* an alpha-test split by depth first: its self-test, --stats */
#include "rd_vu_lean.h"          /* list 0's lean pixel entries: the --stats line */
#include "rd_vu_pm.h"            /* the premultiplied passes' lean entries: --stats */
#include "rd_vu_early.h"         /* their early twins: --stats */
#include "rd_zero_cut.h"         /* lists 4-6's zero work: --stats */
#include "rd_sheet_add.h"        /* and their additive sheets within 2 levels */
#include "rd_fold_dead.h"        /* list 11's dead sprites: --stats */
#include "rd_mblur_local.h"      /* --stats: the motion blur on the local read */
#include "rd_soft_fold.h"        /* --stats: the softening applied in the reduction */
#include "rd_reduce_spec.h"      /* --stats: the reduction by its own entry */
#include "rd_const_spec.h"       /* --stats: the constant fold's alpha alone by its own entry */
#include "rd_turn_fold.h"        /* the turn in the present's blit's self-test */
#include "rd_fill11.h"           /* --stats: the crack fill in list 11's pass */
#include "rd_fog_one.h"          /* --stats: the crack fill in the fog's pass */
#include "rd_present_scene.h"    /* --stats: the present from SCENE */
#include "rd_stencil_selftest.h" /* --stats: the stencil outside the shadow window */
#include "rd_vu_compact.h"       /* --stats: the index compaction's counts */
#include "rd_vu_share.h"         /* --stats: the shared vertices */
#include "rd_drawjoin.h"         /* --stats: the draw joins */
#include "rd_vu_zero.h"          /* --stats: the zero-area cull */
#include "rd_cmd_skip.h"         /* --stats: the VU plans kept by their inputs */
#include "rd_walk_keep.h"        /* --stats: the VU DrawCBs kept by their inputs */
#include "rd_walk_cost.h"        /* --stats: the VU blocks' copies */
#include "rd_drv_share.h"        /* --stats: the driver's recording time */
#include "rhi_fold.h"            /* --stats: the tests' command fold */
#include "rd_plain_ab.h"         /* --stats: the plain path's evaluator against the record */
#include "rd_native.h"           /* --stats: the native draw (ICO_RD_NATIVE_DRAW) */
#include "rd_plain_draw.h"       /* --stats: the plain path's draw (ICO_RD_PLAIN_DRAW) */
#include "rd_ab_run.h"           /* --stats: the in-play judge's arms */
#include "rd_fastps.h"           /* --stats: the fast pixel build */
#include "rd_onepass.h"          /* --stats: the one-pass blend */
#include "rd_onepass_comp.h"     /* --stats: the shadow composites in one pass */
#include "rd_alpha_drop.h"       /* --stats: their alpha passes not drawn */
#include "rd_onepass_screen.h"   /* --stats: the screen draws' and the fog's pairs */
#include "rd_nodual_count.h"     /* --stats: the two-pass blend's draws by module */
#include "rd_nodiscard.h"        /* --stats: the discard-free twins */
#include "rd_ratecard.h"         /* --game-selftests: the rate card */
#include "rd_shadow_box.h"       /* --stats: the shadows over the volumes' box */
#include "rd_shadow_tile.h"      /* --stats: the shadow composites over the tile mask */
#include "rd_replay_fine.h"      /* --fine-check */
#include "rd_shadowres.h"        /* --stats: the shadow's levels above 1x */
#include "rd_shadow_count.h"     /* --stats, --fine-check: the full-size count's form */
#include "rd_no_volume.h"        /* --stats: a shadow window with no volume */
#include "rd_upscale.h"
#include "rd_upscale_capture.h" /* --fsr3-dump */
#include "rd_velocity.h"
#include "rd_bench_run.h"  /* --bench: the rc bench over the frame */
#include "rd_bench_live.h" /* --live-check: the live picture check over the frame */
#if ICO_DIAG179
#include "rd_diag179_tool.h" /* --diag179 SPEC: issue 179's test build on the host */
#endif
#include "rd_mesh.h"
#include "rd_vis.h"
#include "rd_vu_rec_early.h" /* ICO_RD_EARLY_PREPARE=1 */
#include "rd_vu_record.h"
#include "rd_vu_skin_check.h"
#include "../core/region.h"              /* the dump's disc (version 12) */
#include "../vu1_ref/vu1_ref.h"          /* --vu-ref: the CPU mirror of the VU programs */
#include "../../shaders/shader_consts.h" /* ICO_VU_MARK_*: the marks --mesh shows */
#include "font.h"                        /* port/ui: the overlay test's text */
#include "rd_replay_region.h"            /* --region-stats */
#include "rd_replay_crack.h"             /* --crack-model */
#include "rd_replay_sheettri.h"          /* --sheet-tris */
#include "rd_replay_l0fill.h"            /* --l0-fill */
#include "rd_replay_traffic.h"           /* --traffic */
#include "rd_replay_layers.h"            /* --layers */

static const char *const kNames[] = {
    "SCENE",    "DISPLAY",   "SHADOW0",   "SHADOW1",      "SHADOW2",   "WORK0", "WORK1",
    "WORK2",    "WORK3",     "AA0",       "AA1",          "FEED128",   "",      "AURA_WORK",
    "AURA_TAP", "WORK2_PAD", "FEED_HELD", "DISPLAY_HELD", "WORK3_HELD"};

static const char *const kCmdNames[RDC_COUNT] = {
    "NOP",          "TEST",           "BLEND",     "ABE",          "ZWRITE",       "FBA",
    "PABE",         "COLCLAMP",       "TEXA",      "FILTER",       "WRAP",         "TEXTURE",
    "TEXTURE_OFF",  "UVOFFSET",       "COLORMASK", "TARGET",       "SCISSOR",      "ALPHA",
    "SHADE",        "CLEAR",          "SCREEN",    "EXACT_BLEND",  "COPY",         "MESH",
    "SKINNED",      "GRID",           "PARTICLES", "WORLD_PRIMS",  "SHADOW_STRIP", "POST_STUB",
    "SHADOW_RESET", "SHADOW_RESOLVE", "AA1",       "OVERLAY_TEXT", "UPSCALE_POINT"};

static const char *const kPrimNames[] = {"points",   "lines",  "linestrip", "tris",
                                         "tristrip", "trifan", "sprites"};

static const char *const kPostNames[RD_POST_COUNT] = {
    "REDUCTION",  "KEEP",          "FADE",         "LETTERBOX",    "BRIGHTNESS",
    "FILM_NOISE", "AA_DOWNSAMPLE", "AA_COMPOSITE", "FOG",          "SHADOW_RESOLVE",
    "BLUR",       "COMPOSITE_FIX", "COPY",         "PRESENT_BLIT", "MOTION_BLUR",
    "DOF",        "FLARE",         "BLOOM",        "AURA",         "EYE_BLUR"};

/* the name of a named target's id, else the id in hex */
static const char *targetName(uint32_t id, char buf[16])
{
    if (id == 0) {
        return "none";
    }
    for (int k = 0; k < RD_TARGET_COUNT; k++) {
        if (k == RD_TARGET_DATE_SNAPSHOT) {
            if (rd_target((RdTargetId)k).id == id) {
                return "DATE_SNAPSHOT";
            }
        } else if (k < (int)(sizeof(kNames) / sizeof(kNames[0])) &&
                   rd_target((RdTargetId)k).id == id) {
            return kNames[k];
        }
    }
    snprintf(buf, 16, "%#x", id);
    return buf;
}

/* --list: a texture's alpha as the GS sees it (0x80 = 1.0): min and max,
 * the share below 0x80 and the share of black texels (RGB 0); a dumped
 * replacement is a blank image (rd_dump.c), every byte 0 */
static void texSummary(uint32_t id)
{
    const RdTexRec *t = rd__tex_rec(id);
    if (!t) {
        printf(" (no record)");
        return;
    }
    if (t->kind == RD_TEXKIND_TARGET) {
        char buf[16];
        printf(" target %s view %u", targetName(t->target, buf), t->view);
        return;
    }
    if (!t->pixels || (t->format != RD_TEXEL_RGBA8 && !rd__texel_is_coverage(t->format))) {
        printf(" no texels");
        return;
    }
    const size_t n = (size_t)t->w * t->h;
    if (rd__texel_is_coverage(t->format)) {
        unsigned lo = 255, hi = 0;
        for (size_t k = 0; k < n; k++) {
            lo = t->pixels[k] < lo ? t->pixels[k] : lo;
            hi = t->pixels[k] > hi ? t->pixels[k] : hi;
        }
        printf(" %s %02x..%02x", t->format == RD_TEXEL_SHEET ? "sheet" : "r8", lo, hi);
        return;
    }
    unsigned lo = 255, hi = 0;
    size_t below = 0, black = 0, zero = 0;
    for (size_t k = 0; k < n; k++) {
        const uint8_t *px = t->pixels + k * 4;
        lo = px[3] < lo ? px[3] : lo;
        hi = px[3] > hi ? px[3] : hi;
        below += px[3] < 0x80;
        black += (px[0] | px[1] | px[2]) == 0;
        zero += (px[0] | px[1] | px[2] | px[3]) == 0;
    }
    if (zero == n) {
        printf(" replacement (blank)");
        return;
    }
    printf(" alpha %02x..%02x below80 %.1f%% black %.1f%%", lo, hi,
           n ? 100.0 * (double)below / (double)n : 0.0,
           n ? 100.0 * (double)black / (double)n : 0.0);
    if (t->gsLevels > 1) {
        printf(" gs levels %u", t->gsLevels);
    }
}

/* --stats: the vertices of the frame's region-mode mesh draws (static and
 * skinned; not the grids) in front of the eye whose ftoi4 Z saturates and X
 * and Y do not (vu1_ref.h vu1ref_region_z_saturated, the shaders' own
 * transform): the corners vu_common.hlsli vu_corner_cut_position keeps at
 * their GS position when a GPU-clipped triangle has them, in a state other
 * than out of the box.  clip RD_VU_CLIP_SCISSOR counts code 36's draws
 * instead: a triangle with such a corner past the guard band is GPU-clipped
 * with it at its true depth (vu_triangle_out_pos), as the PS2's cut has it.
 * *drawsOut: the draws with one or more */
static uint64_t satZVertices(const RdFrame *f, int clip, uint32_t *drawsOut)
{
    static float bones[240][4];
    uint64_t n = 0;
    uint32_t draws = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            if (c->type != RDC_MESH && c->type != RDC_SKINNED) {
                continue;
            }
            const RdMeshRec *m = rd__mesh_rec(c->u[0]);
            RdVuPayload p;
            if (!m || !m->stream ||
                (uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
                continue;
            }
            memcpy(&p, f->payload + c->u[1], sizeof(p));
            int kind;
            switch (p.prog) {
            case RD_PROG_PRELIT:
            case RD_PROG_LIT:
            case RD_PROG_LIT_SPEC:
            case RD_PROG_REFLECT:
                kind = VU1REF_CARD_NORMAL;
                break;
            case RD_PROG_SKIN:
            case RD_PROG_SKIN_SPEC:
                kind = VU1REF_CARD_CLUSTER;
                break;
            default:
                kind = -1;
                break;
            }
            if (kind < 0 || p.clip != clip ||
                (kind == VU1REF_CARD_CLUSTER) != (c->type == RDC_SKINNED)) {
                continue;
            }
            const float (*mem)[4] =
                (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(p));
            if (kind == VU1REF_CARD_CLUSTER) {
                const uint32_t nb = p.boneQw < 240u ? p.boneQw : 240u;
                if ((uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) + (uint64_t)nb * 16 >
                    f->payloadSize) {
                    continue;
                }
                memset(bones, 0, sizeof(bones));
                memcpy(bones, mem + 36, (size_t)nb * 16);
            }
            uint32_t last = p.firstBatch + p.batchCount;
            if (last > m->batchCount || p.batchCount == 0) {
                last = m->batchCount;
            }
            uint64_t k = 0;
            for (uint32_t b = p.firstBatch; b < last; b++) {
                const uint32_t v0 = m->batches[b].firstVertex;
                for (uint32_t v = v0; v < v0 + m->batches[b].vertexCount; v++) {
                    k += (uint64_t)vu1ref_region_z_saturated(
                        kind, mem, (const float (*)[4])bones,
                        (const float (*)[4])(m->stream + (size_t)v * m->qwPerVertex));
                }
            }
            n += k;
            draws += k != 0;
        }
    }
    *drawsOut = draws;
    return n;
}

/* --list, RDC_SKINNED: the drawn vertices' place as cluster.vsm computes it
 * (vu_skin.hlsl: two bones, the world-to-screen matrix at VU memory 4..7,
 * the divide), on the CPU: the bounding box in GS pixels of the target and
 * the GS Z range.  A summary of where the draw lands, not a raster */
static void skinnedPlace(const RdFrame *f, const RdCmd *c, const RdStateBlock *st)
{
    RdVuPayload p;
    const RdMeshRec *m = rd__mesh_rec(c->u[0]);
    if (!m || !m->stream || m->qwPerVertex < 5 ||
        (uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
        return;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const float (*mem)[4] = (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(p));
    const float (*bone)[4] = mem + 36;
    if ((uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) + (uint64_t)p.boneQw * 16 >
        f->payloadSize) {
        return;
    }
    uint32_t last = p.firstBatch + p.batchCount;
    if (last > m->batchCount || p.batchCount == 0) {
        last = m->batchCount;
    }
    double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30, z0 = 1e30, z1 = -1e30;
    const double ox = 2048.0 - (double)(st->gsW >> 1), oy = 2048.0 - (double)(st->gsH >> 1);
    for (uint32_t b = p.firstBatch; b < last; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        for (uint32_t v = br->firstVertex; v < br->firstVertex + br->vertexCount; v++) {
            const float (*q)[4] = m->stream + (size_t)v * m->qwPerVertex;
            uint32_t a[2];
            memcpy(&a[0], &q[2][0], 4);
            memcpy(&a[1], &q[2][2], 4);
            const float w[2] = {q[2][1], q[2][3]};
            float pb[3] = {0, 0, 0};
            for (int k = 0; k < 2; k++) {
                const uint32_t i = (a[k] < 16 ? 16 : a[k]) - 16;
                if (i + 3 >= p.boneQw) {
                    continue;
                }
                for (int e = 0; e < 3; e++) {
                    const float t = bone[i][e] * q[0][0] + bone[i + 1][e] * q[0][1] +
                                    bone[i + 2][e] * q[0][2] + bone[i + 3][e];
                    pb[e] += t * w[k];
                }
            }
            float h[4];
            for (int e = 0; e < 4; e++) {
                h[e] = mem[4][e] * pb[0] + mem[5][e] * pb[1] + mem[6][e] * pb[2] + mem[7][e];
            }
            if (h[3] <= 0.0f) {
                continue;
            }
            const double x = h[0] / h[3] - ox, y = h[1] / h[3] - oy, z = 16.0 * h[2] / h[3];
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
            y0 = y < y0 ? y : y0;
            y1 = y > y1 ? y : y1;
            z0 = z < z0 ? z : z0;
            z1 = z > z1 ? z : z1;
        }
    }
    if (x1 >= x0) {
        printf(" place (%.1f,%.1f)-(%.1f,%.1f) z %.0f..%.0f", x0, y0, x1, y1, z0, z1);
    }
}

static uint32_t s_listed;
/* --list: the display layer's plan of the frame (rd_layer.h) */
static RdLayerPlan s_layerPlan;

static void listCmd(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *st)
{
    const RdFrame *f = user;
    if (s_listed == s_layerPlan.boundaryOrd) {
        printf("   [display layer begins]\n");
    }
    s_listed++;
    char nb[2][16];
    printf("%2d:%-5u %-14s key %08x%08x", list, index,
           c->type < RDC_COUNT ? kCmdNames[c->type] : "?", c->keyHi, c->keyLo);
    if (c->type == RDC_TEXTURE) {
        const RdTexRec *t = rd__tex_rec(c->u[0]);
        printf(" tex %u %ux%u fn %u tcc %u", c->u[0], t ? t->w : 0, t ? t->h : 0, c->b[0], c->b[1]);
        texSummary(c->u[0]);
    } else if (c->type == RDC_FILTER || c->type == RDC_WRAP) {
        printf(" %u %u", c->b[0], c->b[1]);
        if (c->type == RDC_FILTER && c->u[0]) {
            /* TEX1's mipmap fields (rd_tex1_lod) */
            printf(" mmin %u mxl %u lcm %u l %u k %d", RD_TEX1_MMIN(c->u[0]), RD_TEX1_MXL(c->u[0]),
                   RD_TEX1_LCM(c->u[0]), RD_TEX1_L(c->u[0]), (int)RD_TEX1_K(c->u[0]));
        }
    } else if (c->type == RDC_TARGET) {
        printf(" colour %s depth %s gs %ux%u offset %u", targetName(c->u[0], nb[0]),
               targetName(c->u[1], nb[1]), c->u[2] & 0xFFFF, c->u[2] >> 16, c->b[0]);
    } else if (c->type == RDC_ALPHA) {
        printf(" blend %u fix %u", c->b[0], c->b[1]);
    } else if (c->type == RDC_COLORMASK) {
        printf(" fbmsk %08x", c->u[0]);
    } else if (c->type == RDC_SCISSOR) {
        printf(" (%d,%d)-(%d,%d)", (int32_t)c->u[0], (int32_t)c->u[1], (int32_t)c->u[2],
               (int32_t)c->u[3]);
    } else if (c->type == RDC_UPSCALE_POINT) {
        printf(" src %u dst %u", c->u[0], c->u[1]);
        if (c->u[2] & RD_UPSCALE_NO_HISTORY) {
            /* the attach's mark and its reason (rd_velocity.h; 0 = first in a
             * dump made before the reasons) */
            static const char *const kWhy[8] = {"first",  "size",      "cut", "keep run",
                                                "camera", "forgotten", "?",   "?"};
            printf(" new history (%s)", kWhy[RD_UPSCALE_WHY(c->u[2])]);
        }
    } else if (c->type <= RDC_STATE_LAST || c->type == RDC_AA1) {
        if (c->type != RDC_TEXTURE_OFF && c->type != RDC_NOP && c->type != RDC_UVOFFSET) {
            printf(" %u", c->b[0]);
        }
    } else if (c->type == RDC_SHADOW_RESET || c->type == RDC_SHADOW_RESOLVE) {
        printf(" step %u", rd__shadow_step(c)); /* rd_shadow.c "The step" */
    } else if (c->type == RDC_SHADOW_STRIP && c->b[0] == RD_SHADOW_TRIS) {
        /* the triangles that count +1 and -1 (an older North American dump: +1 none) */
        printf(" tris +1 %u -1 %u", c->u[0] / 3, c->u[3] / 3);
    } else if (c->type == RDC_CLEAR) {
        printf(" %s rgba %u,%u,%u,%u depth %u z %u", targetName(c->u[0], nb[0]), c->b[0], c->b[1],
               c->b[2], c->b[3], c->b[4], c->u[1]);
    } else if (c->type == RDC_SCREEN &&
               c->u[0] + (uint64_t)c->u[1] * sizeof(RdScreenVtx) <= f->payloadSize) {
        const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
        const RdTexRec *t = st->ds.texEnabled ? rd__tex_rec(st->tex) : NULL;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        float u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
        for (uint32_t i = 0; i < c->u[1]; i++) {
            float x = v[i].x / 16.0f, y = v[i].y / 16.0f, s = v[i].s, tt = v[i].t;
            if (c->b[2]) {
                s /= 16.0f;
                tt /= 16.0f;
            } else if (t && v[i].q != 0.0f) {
                s = s / v[i].q * (float)t->w;
                tt = tt / v[i].q * (float)t->h;
            }
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
            y0 = y < y0 ? y : y0;
            y1 = y > y1 ? y : y1;
            u0 = s < u0 ? s : u0;
            u1 = s > u1 ? s : u1;
            v0 = tt < v0 ? tt : v0;
            v1 = tt > v1 ? tt : v1;
        }
        printf(" %s space %u n %u xy (%.2f,%.2f)-(%.2f,%.2f)%s",
               c->b[0] < 7 ? kPrimNames[c->b[0]] : "?", c->b[1], c->u[1], x0, y0, x1, y1,
               c->b[3] == RD_SCREEN_TEXT_QUADS ? " text-quads" : "");
        if (c->u[1] > 0u) {
            /* the first vertex's colour: a flat sprite's one colour */
            printf(" rgba %u,%u,%u,%u", v[0].rgba[0], v[0].rgba[1], v[0].rgba[2], v[0].rgba[3]);
        }
        if (st->aa1) {
            printf(" aa1");
        }
        if (c->b[5] == RD_SCREEN_ST_SHIFT) {
            /* rd.h rd_frame_projected_st: S / Q and T / Q per 12.4 unit */
            printf(" st-shift (%g,%g)", (double)c->f[0], (double)c->f[1]);
        }
        if (st->ds.texEnabled) {
            printf(" tex %u %ux%u %s (%.3f,%.3f)-(%.3f,%.3f) filter %u/%u", st->tex, t ? t->w : 0,
                   t ? t->h : 0, c->b[2] ? "uv" : "stq", u0, v0, u1, v1, st->ds.magFilter,
                   st->ds.minFilter);
        }
    } else if (c->type == RDC_OVERLAY_TEXT && c->u[1] <= f->payloadSize &&
               c->u[2] <= f->payloadSize - c->u[1]) {
        if (c->b[0] == RD_OTEXT_ITEM && c->u[2] == sizeof(RdTextItem)) {
            RdTextItem it;
            memcpy(&it, f->payload + c->u[1], sizeof(it));
            it.utf8[RD_TEXT_BYTES - 1] = '\0';
            printf(" item \"%s\" at (%.2f,%.2f) size %.1f flags %x rgba %u,%u,%u,%u%s%s", it.utf8,
                   it.x, it.y, it.size, it.flags, it.rgba[0], it.rgba[1], it.rgba[2], it.rgba[3],
                   it.additive ? " additive" : "", it.hasXf ? " xf" : "");
        } else if (c->b[0] == RD_OTEXT_OP && c->u[2] == sizeof(RdTextOp)) {
            RdTextOp op;
            memcpy(&op, f->payload + c->u[1], sizeof(op));
            printf(" op post %u rgba %u,%u,%u,%u fix %u lines %u", c->b[1], op.rgba[0], op.rgba[1],
                   op.rgba[2], op.rgba[3], op.fix, op.lines);
        }
    } else if (c->type == RDC_POST_STUB && c->u[1] <= f->payloadSize &&
               sizeof(RdPostRec) <= f->payloadSize - c->u[1]) {
        RdPostRec r;
        memcpy(&r, f->payload + c->u[1], sizeof(r));
        printf(" post %s rgba %u,%u,%u,%u fix %u blend %u abe %u exact %u z %u lines %u"
               " rect (%g,%g)-(%g,%g) uv (%g,%g)-(%g,%g) scalar (%g,%g,%g,%g)"
               " src %s dst %s view %u target %s depth %s",
               c->b[0] < RD_POST_COUNT ? kPostNames[c->b[0]] : "?", r.rgba[0], r.rgba[1], r.rgba[2],
               r.rgba[3], r.fix, r.blend, r.abe, r.exactInt, r.z, r.lines, (double)r.rect[0],
               (double)r.rect[1], (double)r.rect[2], (double)r.rect[3], (double)r.uv[0],
               (double)r.uv[1], (double)r.uv[2], (double)r.uv[3], (double)r.scalar[0],
               (double)r.scalar[1], (double)r.scalar[2], (double)r.scalar[3],
               targetName(r.src, nb[0]), targetName(r.dst, nb[1]), r.srcView,
               targetName(st->color, nb[0]), targetName(st->depth, nb[1]));
        if (st->ds.texEnabled) {
            printf(" tex %u", st->tex);
            texSummary(st->tex);
        }
    } else if (c->type >= RDC_MESH && c->type <= RDC_PARTICLES) {
        const RdMeshRec *m = rd__mesh_rec(c->u[0]);
        if (m) {
            printf(" mesh %s (%u vertices, %u batches)", m->name, m->vertexCount, m->batchCount);
        }
        printf(" prog %u", c->b[0]);
        if (c->u[1] <= f->payloadSize && sizeof(RdVuPayload) <= f->payloadSize - c->u[1]) {
            RdVuPayload p;
            memcpy(&p, f->payload + c->u[1], sizeof(p));
            printf(" code %u clip %u batches %u+%u", p.code, p.clip, p.firstBatch, p.batchCount);
        }
        if (c->b[3]) {
            printf(" stretch"); /* drawn across a wide target (rd_mesh.c pushVu) */
        }
        if (c->type == RDC_GRID && c->b[5]) {
            /* pool.c's ST formula (rd.h rd_grid_screen_st) and its scales */
            printf(" screen st %u (%g, %g)", c->b[5], (double)c->f[0], (double)c->f[1]);
        }
        if (c->type == RDC_MESH && c->b[5]) {
            /* a clip plane in the model's space (rd_chain.h, Natural chains) */
            printf(" plane %u %g", c->b[5], (double)c->f[0]);
        }
        if (c->type == RDC_SKINNED) {
            skinnedPlace(f, c, st);
        }
        if (st->ds.texEnabled) {
            printf(" tex %u", st->tex);
            texSummary(st->tex);
        }
    }
    if (c->type >= RDC_CLEAR) {
        const RdTestState *t = &st->ds.test;
        printf(" | ate %u atst %u aref %u afail %u zte %u ztst %u zwrite %u abe %u blend %u fix %u"
               " fba %u pabe %u texa %u date %u colclamp %u mask %x",
               t->ate, t->atst, t->aref, t->afail, t->zte, t->ztst, st->ds.zwrite, st->ds.abe,
               st->ds.blend, st->ds.blendFix, st->ds.fba, st->ds.pabe, st->ds.texa, t->date,
               st->ds.colclamp, st->ds.colorMask);
        if (c->type != RDC_CLEAR) {
            printf(" target %s depth %s", targetName(st->color, nb[0]),
                   targetName(st->depth, nb[1]));
        }
    }
    printf("\n");
    if (s_listed - 1u == s_layerPlan.keepOrd) {
        printf("   [keep copy]\n");
    }
}

/* --mesh NAME: every vertex of the VU meshes of that name, per batch: the
 * quadwords as the stream holds them and whether the static index list
 * draws the triangle that ends at the vertex */
static void listMesh(const char *name)
{
    for (uint32_t i = 0; g_rd.meshes && i < RD_MAX_MESHES; i++) {
        const RdMeshRec *m = &g_rd.meshes[i];
        if (!m->live || !m->vu || strcmp(m->name, name) != 0) {
            continue;
        }
        printf("mesh %u %s: %u vertices, %u qw each, %u batches\n", (m->gen << 16) | (i + 1),
               m->name, m->vertexCount, m->qwPerVertex, m->batchCount);
        for (uint32_t b = 0; b < m->batchCount; b++) {
            const RdVuBatchRec *br = &m->batches[b];
            printf(" batch %u: prim %03x material %u, vertices %u..%u, %u indices\n", b, br->prim,
                   br->material, br->firstVertex, br->firstVertex + br->vertexCount - 1,
                   br->indexCount);
            for (uint32_t v = br->firstVertex; v < br->firstVertex + br->vertexCount; v++) {
                bool drawn = false, later = false, joined = false;
                for (uint32_t k = 0; k < br->indexCount; k++) {
                    const uint32_t ix = m->index[br->firstIndex + k];
                    const uint32_t mk = rd__mesh_kick_mark(m, ix / 4);
                    drawn |= ix / 4 == v;
                    later |= ix / 4 == v && (mk & ICO_VU_MARK_LATER) != 0;
                    joined |= ix / 4 == v && (mk & ICO_VU_MARK_JOINED) != 0;
                }
                printf("  %4u %c%c", v, later ? '^' : drawn ? '*' : ' ', joined ? 'j' : ' ');
                for (uint32_t q = 0; q < m->qwPerVertex; q++) {
                    const float *f = m->stream[(size_t)v * m->qwPerVertex + q];
                    printf(" (%g %g %g %g)", f[0], f[1], f[2], f[3]);
                }
                printf("\n");
            }
        }
    }
}

static void dumpTextures(const char *dir)
{
    char path[1024];
    for (uint32_t i = 0; g_rd.textures && i < RD_MAX_TEXTURES; i++) {
        const RdTexRec *t = &g_rd.textures[i];
        if (!t->live || t->kind != RD_TEXKIND_IMAGE || !t->pixels) {
            continue;
        }
        const uint32_t id = (t->gen << 16) | (i + 1);
        snprintf(path, sizeof(path), "%s/tex-%u-%ux%u.png", dir, id, t->w, t->h);
        if (rd__texel_is_coverage(t->format)) {
            /* coverage as grey (a sheet's too) */
            uint8_t *grey = malloc((size_t)t->w * t->h * 4);
            for (size_t k = 0; grey && k < (size_t)t->w * t->h; k++) {
                grey[k * 4] = grey[k * 4 + 1] = grey[k * 4 + 2] = t->pixels[k];
                grey[k * 4 + 3] = 0xFF;
            }
            if (grey && rd_write_png(path, grey, t->w, t->h, t->w * 4, 0)) {
                printf("%s\n", path);
            }
            free(grey);
        } else if (rd_write_png(path, t->pixels, t->w, t->h, t->w * 4, 1)) {
            printf("%s\n", path);
        }
        /* the GS levels (gsChain: levels 1.. as RGBA8, each half the one before) */
        const uint8_t *lv = t->gsLevels > 1 ? t->gsChain : NULL;
        uint32_t w = t->w, h = t->h;
        for (uint32_t l = 1; lv && l < t->gsLevels; l++) {
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
            snprintf(path, sizeof(path), "%s/tex-%u-%ux%u-gslevel%u.png", dir, id, t->w, t->h, l);
            if (rd_write_png(path, lv, w, h, w * 4, 1)) {
                printf("%s\n", path);
            }
            lv += (size_t)w * h * 4;
        }
    }
}

static char s_zipTemps[2][1100];

static void removeZipTemp(void)
{
    for (int k = 0; k < 2; k++) {
        if (s_zipTemps[k][0] != '\0') {
            remove(s_zipTemps[k]);
        }
    }
}

/* a .zip given as a dump: its .rddump goes to a temporary file (the loader
   takes a path) and *dump names that file; false with a message when it
   cannot.  nth 0: the zip's first .rddump (the frame); 1: --interp's PREV,
   the zip's second (F12's and the loss dump's tick before), its first when
   it holds one only */
static bool unzipDump(const char **dump, int nth)
{
    char *tmp = s_zipTemps[nth];
    const char *path = *dump;
    const size_t n = strlen(path);

    if (n < 4 || (strcmp(path + n - 4, ".zip") != 0 && strcmp(path + n - 4, ".ZIP") != 0)) {
        return true;
    }
    size_t size = 0;
    void *data = nth ? ico_dump_zip_extract_nth(path, 1, &size, NULL, 0) : NULL;
    if (data == NULL) {
        data = ico_dump_zip_extract(path, &size, NULL, 0);
    }

    if (data == NULL) {
        fprintf(stderr, "%s: no .rddump in this zip\n", path);
        return false;
    }
    const char *dir = getenv("TMPDIR");

    if (dir == NULL) {
        dir = getenv("TEMP");
    }
    if (dir == NULL) {
        dir = getenv("TMP");
    }
    if (dir == NULL) {
        dir = "/tmp";
    }
    /* named by the process: no two live tools share a name.  The name was the
       low 24 bits of the extracted copy's address, which ASLR leaves 12 random
       bits of (a page-aligned mmap chunk), so two replays run side by side
       (ctest -j: rd_fades_fold_ab and rd_crack_late_ab both replay the phone's
       v4657.zip) could pick one name: the first to exit removed the other's
       dump before it was read ("rd: load: cannot open", exit 1), or one
       overwrote the other's with a different frame */
#ifdef _WIN32
    const unsigned pid = (unsigned)_getpid();
#else
    const unsigned pid = (unsigned)getpid();
#endif
    snprintf(tmp, sizeof(s_zipTemps[0]), "%s/rd_replay_%u_%d.rddump", dir, pid, nth);
    FILE *fp = fopen(tmp, "wb");
    const bool ok = fp != NULL && fwrite(data, 1, size, fp) == size;

    if (fp != NULL && fclose(fp) != 0) {
        tmp[0] = '\0';
        free(data);
        return false;
    }
    free(data);
    if (!ok) {
        fprintf(stderr, "%s: cannot write the temporary dump\n", tmp);
        removeZipTemp();
        tmp[0] = '\0';
        return false;
    }
    static bool registered;
    if (!registered) {
        registered = true;
        atexit(removeZipTemp);
    }
    *dump = tmp;
    return true;
}

#define kAspect43 (4.0f / 3.0f)

/* an aspect as the options name it (16:9) or its number */
static const char *aspectName(float a, char buf[16])
{
    static const struct {
        float v;
        const char *n;
    } known[] = {{4.0f / 3.0f, "4:3"},    {16.0f / 10.0f, "16:10"}, {16.0f / 9.0f, "16:9"},
                 {64.0f / 27.0f, "21:9"}, {32.0f / 9.0f, "32:9"},   {48.0f / 9.0f, "48:9"},
                 {60.0f / 9.0f, "60:9"}};

    for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); k++) {
        if (fabsf(a - known[k].v) < 1e-3f) {
            snprintf(buf, 16, "%s", known[k].n);
            return buf;
        }
    }
    snprintf(buf, 16, "%.3f", (double)a);
    return buf;
}

/* a named target's picture to path (--target, --pass-dump) */
static bool writeTarget(int k, const char *path)
{
    const size_t cap = (size_t)4096 * 4096 * 4;
    static uint8_t *px;
    uint32_t w = 0, h = 0;

    if (!px) {
        px = malloc(cap);
    }
    return px && rd__read_target(rd_target((RdTargetId)k), px, cap, &w, &h) &&
           rd_write_png(path, px, w, h, w * 4, 1);
}

/* The presented picture (an ow x oh output) to path as a pw x ph picture.
 * When the output is the whole picture (ow x oh = pw x ph) that is the
 * readback; when --aspect asked for less than the dump holds (a crop) the
 * output is the recorded aspect's box at the requested box's height, and the
 * picture is the centre columns of it that the requested box (want, in the
 * pw x ph picture) covers, on black. */
static bool writePresent(const char *path, uint32_t ow, uint32_t oh, RhiRect want, uint32_t pw,
                         uint32_t ph)
{
    uint32_t w = 0, h = 0;
    uint8_t *px = malloc((size_t)ow * oh * 4);
    bool ok = px && rd_read_presented(px, &w, &h) && w == ow && h == oh;

    if (ok && (ow != pw || oh != ph)) {
        uint8_t *canvas = calloc((size_t)pw * ph, 4);
        const uint32_t cx = (ow - (uint32_t)want.w) / 2;

        ok = canvas != NULL && (uint32_t)want.w <= ow && (uint32_t)want.h <= oh;
        for (uint32_t y = 0; ok && y < (uint32_t)want.h; y++) {
            memcpy(canvas + (((size_t)want.y + y) * pw + (size_t)want.x) * 4,
                   px + ((size_t)y * ow + cx) * 4, (size_t)want.w * 4);
        }
        for (size_t k = 3; ok && k < (size_t)pw * ph * 4; k += 4) {
            canvas[k] = 0xFF;
        }
        ok = ok && rd_write_png(path, canvas, pw, ph, pw * 4, 1);
        free(canvas);
    } else if (ok) {
        ok = rd_write_png(path, px, w, h, w * 4, 1);
    }
    free(px);
    return ok;
}

/* --overlay-test: rd_overlay_prims sprites in 12.4 output pixels */
static void overlaySprite(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint8_t c[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = x0 * 16;
    v[0].y = y0 * 16;
    v[1].x = x1 * 16;
    v[1].y = y1 * 16;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, c, 4);
    memcpy(v[1].rgba, c, 4);
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, (RdTex){0}, RD_BLEND_LERP_AS);
}

static void overlayTest(const RdOverlayCtx *ctx, void *user)
{
    (void)user;
    static const uint8_t white[4] = {0xFF, 0xFF, 0xFF, 0x80}, red[4] = {0xFF, 0, 0, 0x80},
                         half[4] = {0xFF, 0xFF, 0xFF, 0x40};
    const int32_t x0 = ctx->box.x, y0 = ctx->box.y;
    const int32_t x1 = x0 + (int32_t)ctx->box.w, y1 = y0 + (int32_t)ctx->box.h;
    overlaySprite(x0, y0, x1, y0 + 1, white);
    overlaySprite(x0, y1 - 1, x1, y1, white);
    overlaySprite(x0, y0, x0 + 1, y1, white);
    overlaySprite(x1 - 1, y0, x1, y1, white);
    overlaySprite(x0 + 16, y0 + 16, x0 + 48, y0 + 48, red);
    overlaySprite(x0 + 64, y0 + 16, x0 + 96, y0 + 48, half);
    /* a popup as port/ui draws one (a dark panel, two rows of
     * text through font.c's overlay mode), to see the UI under the filter */
    static const uint8_t panel[4] = {0x10, 0x10, 0x18, 0x60}, row[4] = {0xFF, 0xFF, 0xFF, 0x80},
                         dim[4] = {0xA0, 0xA0, 0xA0, 0x80};
    ui_begin_overlay(ctx);
    ui_draw_rect(200.0f, 170.0f, 440.0f, 282.0f, panel);
    ui_draw_text(320.0f, 214.0f, 27.0f, row, "Continue", UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_draw_text(320.0f, 254.0f, 27.0f, dim, "Quit Game", UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_end_overlay();
}

/* the replay's frame edits and the interpolation (prepareFrame) */
typedef struct NopRange {
    unsigned l, a, b;
    bool prev; /* --interp-nop-prev: applied to the --interp PREV */
} NopRange;

static NopRange *nops;

static int nopCount, nopCap;
static bool noAa1, interpAny;
static const char *interpPrev, *saveBlended;

/* rd__interp_frame where rd_present builds its frame: on the render thread
 * with --render-thread (rd_thread.h; the interpolation's state is that
 * thread's), else here */
typedef struct InterpCall {
    const RdFrame *prev, *cur;
    float t;
    int first;
    RdInterpStats *st;
    const RdFrame *out;
} InterpCall;

static void interpJob(void *arg)
{
    InterpCall *c = arg;
    c->out = rd__interp_frame(c->prev, c->cur, c->t, c->first, c->st);
}

static const RdFrame *interpAt(const RdFrame *prev, const RdFrame *cur, float t, int first,
                               RdInterpStats *st)
{
    InterpCall c = {prev, cur, t, first, st, NULL};
    if (!rd__render_call(interpJob, &c)) {
        interpJob(&c);
    }
    return c.out;
}

static float interpT = 1.0f;
/* --prev DUMP (repeatable, oldest first): frames replayed in this context
 * before <dump>, so the retained targets (the motion blur's previous
 * picture, FEED128, keep) hold what the game's run left there */
static const char *prevDumps[16];
static int prevCount;
static bool noHalf;
/* --velocity, --velocity-dump PNG: the motion vectors (rd_velocity.h) */
static bool velocityOn;
static const char *velocityPng;
/* --fsr3 Q: Upscaling: FSR 3.1 (rd_fsr3.c) */
static bool fsr3Asked;
/* --motion-blur smooth (every replay armed as a present, rd__blur_smooth_arm)
 * and --presents N */
static bool motionSmooth;
static int presentsN;
/* --repeat N: the presented picture made N times in a row (1: once) */
static int repeatN = 1;
/* --fsr3-dump DIR: the upscaler's four pictures of the last replay (the
 * game's F12 capture, rd_upscale_capture.h) as DIR/<dump>-scene.png etc. */
static const char *fsr3Dump;
static char fsr3Stem[1100];
static uint32_t fsr3Written0, fsr3Taken0;

static void fsr3DumpArm(const char *dump)
{
    if (!fsr3Dump) {
        return;
    }
    const char *b = strrchr(dump, '/');
    b = b ? b + 1 : dump;
    char base[512];
    snprintf(base, sizeof(base), "%s", b);
    char *dot = strrchr(base, '.');
    if (dot && (strcmp(dot, ".rddump") == 0 || strcmp(dot, ".zip") == 0)) {
        *dot = '\0';
    }
    snprintf(fsr3Stem, sizeof(fsr3Stem), "%s/%s", fsr3Dump, base);
    fsr3Written0 = rd__upscale_capture_stats()->written;
    fsr3Taken0 = rd__upscale_capture_stats()->taken;
    if (!rd_capture_upscale(fsr3Stem, 0)) {
        fprintf(stderr, "%s: --fsr3-dump: not armed (no device)\n", dump);
    }
}

/* after the last replay: the pictures written (by the present's finish or
 * here), each named with its size; false when they were not */
static bool fsr3DumpFinish(const char *dump)
{
    if (!fsr3Dump) {
        return true;
    }
    rhi_wait_frame();
    (void)rd__upscale_capture_finish();
    const RdUpscaleCaptureStats *cs = rd__upscale_capture_stats();
    if (cs->taken == fsr3Taken0) {
        fprintf(stderr,
                "%s: --fsr3-dump: no dispatch of the upscale point in the replay (no "
                "upscaler in force, or a dump without the marker)\n",
                dump);
        return false;
    }
    const bool ok = cs->written > fsr3Written0;
    printf("%s: fsr3-dump: %s%s %ux%u, %s %ux%u, %s %ux%u, %s %ux%u%s\n", dump, fsr3Stem,
           rd__upscale_capture_suffix(0), cs->w[0], cs->h[0], rd__upscale_capture_suffix(1),
           cs->w[1], cs->h[1], rd__upscale_capture_suffix(2), cs->w[2], cs->h[2],
           rd__upscale_capture_suffix(3), cs->w[3], cs->h[3],
           ok ? "" : " (not all written: the log line says which)");
    return ok;
}

/* --no-half: every TARGET command without the field's half pixel
   (RD_TARGET_HALF_Y), as a flip in the other field sends the frame */
static void dropHalf(RdFrame *f)
{
    for (int l = 0; noHalf && l < RD_LIST_COUNT; l++) {
        for (uint32_t c = 0; c < f->lists[l].count; c++) {
            if (f->lists[l].cmds[c].type == RDC_TARGET) {
                f->lists[l].cmds[c].b[0] &= (uint8_t)~RD_TARGET_HALF_Y;
            }
        }
    }
}

/* one L:A[-B] item of a --nop spec; false when it is not one */
static bool addNop(const char *item, bool prev)
{
    unsigned l = 0, a = 0, b = 0;
    char tail = 0;
    const int n = sscanf(item, "%u:%u-%u%c", &l, &a, &b, &tail);
    if ((n != 2 && n != 3) || l >= RD_LIST_COUNT || (n == 3 && b < a)) {
        return false;
    }
    if (n == 2 && strchr(item, '-') != NULL) {
        return false;
    }
    if (nopCount == nopCap) {
        const int cap = nopCap ? nopCap * 2 : 64;
        NopRange *nr = realloc(nops, sizeof(*nr) * (size_t)cap);
        if (!nr) {
            return false;
        }
        nops = nr;
        nopCap = cap;
    }
    nops[nopCount].l = l;
    nops[nopCount].a = a;
    nops[nopCount].b = n == 3 ? b : a;
    nops[nopCount++].prev = prev;
    return true;
}

/* a --nop spec: items separated by commas (and, from a file, white space),
 * or @FILE; "none" (the --occlusion line's empty spec) adds nothing; false
 * on a bad item or an unreadable file */
static bool addNopSpec(const char *spec, bool prev)
{
    char *text = NULL;
    if (spec[0] == '@') {
        FILE *fp = fopen(spec + 1, "rb");
        if (!fp) {
            fprintf(stderr, "%s: cannot be read\n", spec + 1);
            return false;
        }
        size_t cap = 4096, len = 0;
        text = malloc(cap);
        size_t got;
        while (text && (got = fread(text + len, 1, cap - len - 1, fp)) > 0) {
            len += got;
            if (len + 1 == cap) {
                char *t = realloc(text, cap * 2);
                if (!t) {
                    free(text);
                    text = NULL;
                    break;
                }
                text = t;
                cap *= 2;
            }
        }
        fclose(fp);
        if (!text) {
            return false;
        }
        text[len] = '\0';
    } else {
        text = malloc(strlen(spec) + 1);
        if (!text) {
            return false;
        }
        strcpy(text, spec);
    }
    bool ok = true;
    for (char *tok = strtok(text, ", \t\r\n"); tok && ok; tok = strtok(NULL, ", \t\r\n")) {
        if (strcmp(tok, "none") != 0) {
            ok = addNop(tok, prev);
            if (!ok) {
                fprintf(stderr, "bad --nop item '%s' (L:A or L:A-B)\n", tok);
            }
        }
    }
    free(text);
    return ok;
}

/* the median of v[0 .. n - 1] (sorted in place), 0 for none */
static int cmpDouble(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static double medianOf(double *v, int n)
{
    if (!v || n <= 0) {
        return 0.0;
    }
    qsort(v, (size_t)n, sizeof(double), cmpDouble);
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

/* setenv for --occlusion's settings: the mingw C runtime has _putenv_s */
static void setEnv(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

/* a draw command of the lists (rd_occlusion.c's measurement counts these) */
static bool isDrawCmd(uint8_t type)
{
    return type == RDC_SCREEN || type == RDC_MESH || type == RDC_SKINNED || type == RDC_GRID ||
           type == RDC_PARTICLES;
}

/* --occlusion's lines from the measurement (rd__occlusion_take) of frame
 * f's list; the --nop spec written to outFile when given.  Ranges join
 * hidden commands across state commands and NOPs only, so a range NOPs
 * nothing but hidden draws (prepareFrame keeps the state commands) */
static bool printOcclusion(const char *dump, const RdFrame *f, const RdOccResult *o,
                           const char *outFile, const char *csvFile)
{
    const RdCmdList *cl = &f->lists[o->list];
    uint64_t draws = 0, hidden = 0, tris = 0, hiddenTris = 0, other = 0;
    uint32_t cmds = 0, hiddenCmds = 0;
    bool *hid = calloc(cl->count ? cl->count : 1, sizeof(bool));
    if (!hid) {
        return false;
    }
    for (uint32_t c = 0; c < o->cmdCount; c++) {
        const RdOccCmd *e = &o->cmds[c];
        if (!e->draws) {
            continue;
        }
        if (c >= cl->count || !isDrawCmd(cl->cmds[c].type)) {
            other += e->draws; /* a clear or a fill drawn in the list: not a candidate */
            continue;
        }
        cmds++;
        draws += e->draws;
        tris += e->tris;
        if (e->counted == e->draws && e->samples == 0) {
            hid[c] = true;
            hiddenCmds++;
            hidden += e->draws;
            hiddenTris += e->tris;
        }
    }
    size_t cap = 256, len = 0;
    char *spec = malloc(cap);
    if (!spec) {
        free(hid);
        return false;
    }
    spec[0] = '\0';
    for (uint32_t c = 0; c < cl->count; c++) {
        if (!hid[c]) {
            continue;
        }
        uint32_t b = c;
        for (uint32_t k = c + 1; k < cl->count; k++) {
            const uint8_t t = cl->cmds[k].type;
            if (hid[k]) {
                b = k;
            } else if (!rd__cmd_is_state(t) && t != RDC_NOP) {
                break;
            }
        }
        char item[48];
        const int n =
            b == c ? snprintf(item, sizeof(item), "%s%d:%u", len ? "," : "", o->list, c)
                   : snprintf(item, sizeof(item), "%s%d:%u-%u", len ? "," : "", o->list, c, b);
        if (len + (size_t)n + 1 > cap) {
            while (len + (size_t)n + 1 > cap) {
                cap *= 2;
            }
            char *t = realloc(spec, cap);
            if (!t) {
                free(spec);
                free(hid);
                return false;
            }
            spec = t;
        }
        memcpy(spec + len, item, (size_t)n + 1);
        len += (size_t)n;
        c = b;
    }
    free(hid);
    printf("%s: occlusion: hidden %llu of %llu list-%d draws, %llu of %llu triangles (index count "
           "/ 3); hidden commands: %s\n",
           dump, (unsigned long long)hidden, (unsigned long long)draws, o->list,
           (unsigned long long)hiddenTris, (unsigned long long)tris, len ? spec : "none");
    printf("%s: occlusion: %u of %u draw commands hidden; %.1f %% of the draws, %.1f %% of the "
           "triangles; %u queries, %u without a count, %u draws past the %u queries; %llu draws "
           "of other commands not counted; measured under ICO_RD_VU_MERGE=0, ICO_RD_BLEND=fixed "
           "and the screen-prim runs off\n",
           dump, hiddenCmds, cmds, draws ? 100.0 * (double)hidden / (double)draws : 0.0,
           tris ? 100.0 * (double)hiddenTris / (double)tris : 0.0, o->queries, o->unread,
           o->overflow, (unsigned)RHI_MAX_OCCLUSION, (unsigned long long)other);
    bool ok = true;
    if (outFile) {
        FILE *fp = fopen(outFile, "wb");
        ok = fp && fprintf(fp, "%s\n", len ? spec : "none") >= 0;
        if (fp && fclose(fp) != 0) {
            ok = false;
        }
        if (!ok) {
            fprintf(stderr, "%s: the --nop spec could not be written\n", outFile);
        }
    }
    free(spec);
    if (csvFile) {
        /* every command of the list that made a GPU draw, for the corpus
           script's joins (tools/occlusion_corpus.py) */
        FILE *fp = fopen(csvFile, "wb");
        bool csvOk = fp && fprintf(fp, "cmd,type,draws,counted,triangles,samples\n") >= 0;
        for (uint32_t c = 0; csvOk && c < o->cmdCount; c++) {
            const RdOccCmd *e = &o->cmds[c];
            if (e->draws) {
                const uint8_t t = c < cl->count ? cl->cmds[c].type : RDC_NOP;
                csvOk = fprintf(fp, "%u,%s,%u,%u,%llu,%llu\n", c,
                                c < cl->count && t < RDC_COUNT ? kCmdNames[t] : "-", e->draws,
                                e->counted, (unsigned long long)e->tris,
                                (unsigned long long)e->samples) >= 0;
            }
        }
        if (fp && fclose(fp) != 0) {
            csvOk = false;
        }
        if (!csvOk) {
            fprintf(stderr, "%s: the per-command table could not be written\n", csvFile);
            ok = false;
        }
    }
    return ok;
}

/* --velocity: the frame's draws carrying their previous transform and the
 * replay's velocity pass, and with --velocity-dump PNG VELOCITY as a
 * picture: x and y in R and G about 128 (8 levels a pixel, clamped), the
 * length in B (16 levels a pixel), alpha 255 where a draw wrote it, black
 * where none did; then the moving texels' count.  False when PNG was asked
 * and VELOCITY could not be read or written. */
static bool velocityReport(const char *dump, const RdFrame *rf, const char *pngPath)
{
    uint32_t carried = 0, vu = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < rf->lists[l].count; i++) {
            const RdCmd *c = &rf->lists[l].cmds[i];
            if (c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID) {
                vu++;
                carried += rd__velocity_prev(rf, c) != NULL;
            }
        }
    }
    const RdVelocityStats *vs = rd__velocity_stats();
    printf("%s: velocity: %u of %u mesh and grid draws carry their previous transform; the replay "
           "drew %u into VELOCITY, %u of list 0 left at 0\n",
           dump, carried, vu, vs->drawn, vs->noRecord);
    if (!pngPath) {
        return true;
    }
    RhiTexture t;
    RhiState *st;
    uint32_t w = 0, h = 0;
    if (!rd__velocity_target(&t, &st, &w, &h)) {
        fprintf(stderr, "%s: --velocity-dump: no VELOCITY\n", dump);
        return false;
    }
    float *v = malloc((size_t)w * h * 4 * sizeof(float));
    uint8_t *px = malloc((size_t)w * h * 4);
    bool ok = v && px && rd__velocity_read(v, (size_t)w * h * 4, &w, &h);
    uint64_t moving = 0;
    double most = 0.0;
    for (size_t k = 0; ok && k < (size_t)w * h; k++) {
        const float *q = &v[k * 4];
        const double len = sqrt((double)q[0] * q[0] + (double)q[1] * q[1]);
        uint8_t *o = &px[k * 4];
        if (!(q[3] > 0.5f)) {
            o[0] = o[1] = o[2] = o[3] = 0;
            continue;
        }
        const double x = 128.0 + q[0] * 8.0, y = 128.0 + q[1] * 8.0, b = len * 16.0;
        o[0] = (uint8_t)(x < 0.0 ? 0.0 : (x > 255.0 ? 255.0 : x));
        o[1] = (uint8_t)(y < 0.0 ? 0.0 : (y > 255.0 ? 255.0 : y));
        o[2] = (uint8_t)(b > 255.0 ? 255.0 : b);
        o[3] = 255;
        moving += len > 0.01;
        most = len > most ? len : most;
    }
    ok = ok && rd_write_png(pngPath, px, w, h, w * 4, 0);
    if (ok) {
        printf("%s: velocity-dump: %ux%u -> %s: moving %llu texels, the largest %.3f pixels\n",
               dump, w, h, pngPath, (unsigned long long)moving, most);
    } else {
        fprintf(stderr, "%s: --velocity-dump: VELOCITY not read or %s not written\n", dump,
                pngPath);
    }
    free(v);
    free(px);
    return ok;
}

/* replays the --prev dumps in order; false on a load failure */
static bool replayPrev(void)
{
    for (int k = 0; k < prevCount; k++) {
        RdFrame q;
        memset(&q, 0, sizeof(q));
        if (!rd__load_frame(prevDumps[k], &q)) {
            fprintf(stderr, "%s: --prev load failed\n", prevDumps[k]);
            return false;
        }
        dropHalf(&q);
        if (motionSmooth) {
            rd__blur_smooth_arm(1, 1, 0.0, 0.0); /* Smooth's trail fed by the frames before */
        }
        const bool ok = rd__replay_frame(&q, (int)q.keep, false);
        rhi_wait_frame();
        printf("prev %s: frame %u replayed%s\n", prevDumps[k], q.number, ok ? "" : " (failed)");
        rd__frame_free(&q);
    }
    return true;
}

/* Loads <dump> (and the --interp PREV) into the current context, applies
 * --nop and --no-aa1, and returns the frame to replay: <dump> itself, or the
 * interpolated frame.  NULL after shutting the renderer down on failure.
 * Called again after a re-init (--pass-dump's present pass). */
static const RdFrame *prepareFrame(const char *dump, RdFrame *pf, RdFrame *f)
{
    memset(pf, 0, sizeof(*pf));
    if (interpPrev && !rd__load_frame(interpPrev, pf)) {
        rd_shutdown();
        return NULL;
    }
    if (!rd__load_frame(dump, f)) {
        rd__frame_free(pf);
        rd_shutdown();
        return NULL;
    }
    uint32_t prevNops = 0;
    for (int k = 0; k < nopCount; k++) {
        RdFrame *nf = nops[k].prev ? pf : f; /* main: --interp-nop-prev needs --interp */
        const RdCmdList *cl = &nf->lists[nops[k].l];
        for (uint32_t c = nops[k].a; c <= nops[k].b && c < cl->count; c++) {
            if (!rd__cmd_is_state(cl->cmds[c].type)) {
                prevNops += nops[k].prev && cl->cmds[c].type != RDC_NOP;
                cl->cmds[c].type = RDC_NOP;
            }
        }
    }
    if (prevNops) {
        /* those draws' matches in <dump> are the tick's alone */
        printf("interp-nop-prev: %u draws of PREV turned into NOPs\n", prevNops);
    }
    dropHalf(f);
    if (noAa1) {
        f->startState.aa1 = 0;
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            for (uint32_t c = 0; c < f->lists[l].count; c++) {
                if (f->lists[l].cmds[c].type == RDC_AA1) {
                    f->lists[l].cmds[c].type = RDC_NOP;
                }
            }
        }
    }
    const RdFrame *rf = f;
    if (interpPrev) {
        /* the presenter's frame between the two */
        RdInterpStats ist;
        if (interpAny) {
            pf->number = f->number - 1; /* the tick before, whatever was saved between */
        }
        if (rd__velocity_on() && interpT > 0.0f) {
            /* the picture before for the motion vectors: the present at
             * alpha 0, PREV's tick (rd_velocity.h) */
            (void)interpAt(pf, f, 0.0f, 1, &ist);
            printf("velocity: the picture before is the blend at 0 (PREV's tick)\n");
        }
        rf = interpAt(pf, f, interpT, 1, &ist);
        if (!rf) {
            fprintf(stderr, "rd__interp_frame failed\n");
            rd__frame_free(pf);
            rd__frame_free(f);
            rd_shutdown();
            return NULL;
        }
        printf("interp %u -> %u at %g: snap %u, %u keyed draws: %u blended, %u unmatched, %u "
               "mismatched, %u jumped; %u mesh streams blended; %u blended as rotations; %u lights "
               "re-paired; %u paired by place; %u grid STs blended, %u through the blended "
               "camera\n",
               pf->number, f->number, (double)interpT, ist.snap, ist.keyed, ist.lerped, ist.missing,
               ist.mismatch, ist.jump, ist.morph, ist.rotated, ist.lightPaired, ist.placed,
               ist.gridSt, ist.gridStCamera);
        printf("interp: unmatched %u not drawn before, %u fewer before, %u left by the place "
               "pairing, %u payload; %u paired with another place; %u of the tick before kept, "
               "%u held; %u CPU-projected draws re-projected (%u re-projected draws with their "
               "texture shifted: the ripples); %u draws turned the long way, "
               "%u kept at the tick's pose for their turn; %u VU draws blended across a change "
               "of payload size, %u mismatched by size\n",
               ist.unmatchedWhy[RD_UNMATCHED_ABSENT], ist.unmatchedWhy[RD_UNMATCHED_FEWER],
               ist.unmatchedWhy[RD_UNMATCHED_UNPLACED], ist.unmatchedWhy[RD_UNMATCHED_PAYLOAD],
               ist.apart, ist.prevKept, ist.prevHeld, ist.reprojected, ist.stShifted, ist.longWay,
               ist.turnSnap, ist.sizeTailBlended, ist.why[RD_MISMATCH_SIZE]);
        static const char *const kCamOff[RD_CAM_OFF_COUNT] = {"on (or the frame not blended)",
                                                              "off: alpha out of range",
                                                              "off at alpha 1",
                                                              "off: no camera",
                                                              "off: legacy",
                                                              "off: the blend failed"};
        printf("interp: %u still draws, each drawn from the tick's block through the blended "
               "camera; %u of them the blend would have re-rounded; %u parts of the world drawn "
               "as the tick's beside blended ones; %u VU draws with the ticks' cameras; a mixed "
               "picture (no blended camera): %u parts of the world from the tick before, %u from "
               "the tick, %u in the minority; the blended camera: %s\n",
               ist.stillDraws, ist.stillReRounded, ist.curWorld, ist.tickCams, ist.worldPrevRaw,
               ist.worldCurRaw, ist.mixed,
               kCamOff[ist.camOffWhy < RD_CAM_OFF_COUNT ? ist.camOffWhy : 0]);
    }
    return rf;
}

/* --vu-ref L:I (a developer's probe): the VU mirror's vertices of the
 * prelit mesh draw I of list L at this frame's matrices: GS X, Y (12.4 /
 * 16), Z, the clip w, the scissor loop's clip flags, the region test's
 * inside bit and ADC; then the fans SCISSOR_COMMON cut. */
static void vuRefDraw(const RdFrame *f, int l, uint32_t i)
{
    if (l < 0 || l >= RD_LIST_COUNT || i >= f->lists[l].count) {
        printf("vu-ref: no command %d:%u\n", l, i);
        return;
    }
    const RdCmd *c = &f->lists[l].cmds[i];
    const RdMeshRec *m = c->type == RDC_MESH ? rd__mesh_rec(c->u[0]) : NULL;
    if (!m || !m->stream || m->qwPerVertex != 3 || c->b[0] != 0 || c->u[1] > f->payloadSize ||
        sizeof(RdVuPayload) > f->payloadSize - c->u[1]) {
        printf("vu-ref: %d:%u is not a prelit mesh draw\n", l, i);
        return;
    }
    RdVuPayload p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const float *mem = (const float *)(const void *)(f->payload + c->u[1] + sizeof(p));
    static Vu1Ref r;
    vu1ref_init(&r);
    vu1ref_load_common(&r, (const float (*)[4])mem);
    vu1ref_normal_set_matrix(&r, (const float (*)[4])(mem + 16 * 4));
    static float in[VU_BATCH_MAX + 1][4];
    static VuBatchOut out;
    printf("vu-ref %d:%u mesh %s code %u clip %u batches %u+%u\n", l, i, m->name, p.code, p.clip,
           p.firstBatch, p.batchCount);
    for (uint32_t b = p.firstBatch; b < p.firstBatch + p.batchCount && b < m->batchCount; b++) {
        const uint32_t first = m->batches[b].firstVertex, n = m->batches[b].vertexCount;
        if (n > VU_BATCH_MAX || first + n > m->vertexCount) {
            continue;
        }
        memset(in, 0, sizeof(in));
        uint32_t tag[4] = {n | 0x8000u, 0x10000000u, 0x412u,
                           0}; /* NLOOP n, EOP; the regs as pac packs them */
        memcpy(in[0], tag, 16);
        memcpy(in[1], m->stream[(size_t)first * 3], (size_t)n * 3 * 16);
        vu1ref_normal_c(&r, (int)p.code, (const float (*)[4])in, &out);
        printf(" batch %u: %u vertices in, %d out, %d fans\n", b, n, out.count, out.fanCount);
        for (int v = 0; v < out.count; v++) {
            const VuGsVertex *g = &out.v[v];
            printf(
                "  v%-3d x %9.3f y %9.3f z %10d w %10.3f flags 0x%02x inside %d adc %d stq %g %g %g\n",
                v, g->xyz[0] / 16.0, g->xyz[1] / 16.0, g->xyz[2], (double)g->clipW, g->clipFlags,
                g->inside, vu_gs_adc(g), (double)g->stq[0], (double)g->stq[1], (double)g->stq[2]);
        }
        /* the kicked triangles that contain the GS point ICO_VU_REF_AT=x,y */
        const char *at = getenv("ICO_VU_REF_AT");
        double ax = 0, ay = 0;
        if (at && sscanf(at, "%lf,%lf", &ax, &ay) == 2) {
            static int kicks[VU_BATCH_MAX + VU_FANS_MAX];
            int nk = vu1ref_kicks(&out, kicks);
            for (int q = 0; q < out.fanCount && nk < VU_BATCH_MAX + VU_FANS_MAX; q++) {
                kicks[nk++] = out.fans[q].beforeVertex; /* the cut triangles, by their kick */
            }
            for (int t = 0; t < nk; t++) {
                const int k = kicks[t];
                if (k < 2 || k >= out.count) {
                    continue;
                }
                double x[3], y[3];
                for (int j = 0; j < 3; j++) {
                    x[j] = out.v[k - 2 + j].xyz[0] / 16.0;
                    y[j] = out.v[k - 2 + j].xyz[1] / 16.0;
                }
                double s0 = (x[1] - x[0]) * (ay - y[0]) - (y[1] - y[0]) * (ax - x[0]);
                double s1 = (x[2] - x[1]) * (ay - y[1]) - (y[2] - y[1]) * (ax - x[1]);
                double s2 = (x[0] - x[2]) * (ay - y[2]) - (y[0] - y[2]) * (ax - x[2]);
                if ((s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0)) {
                    printf(
                        "  kick v%d (v%d v%d v%d) contains (%g, %g): flags 0x%02x 0x%02x 0x%02x\n",
                        k, k - 2, k - 1, k, ax, ay, out.v[k - 2].clipFlags, out.v[k - 1].clipFlags,
                        out.v[k].clipFlags);
                    for (int j = 0; j < 3; j++) {
                        const VuGsVertex *g = &out.v[k - 2 + j];
                        printf(
                            "     v%-3d x %9.3f y %9.3f z %10d flags 0x%02x stq %g %g %g rgba %d %d %d %d\n",
                            k - 2 + j, g->xyz[0] / 16.0, g->xyz[1] / 16.0, g->xyz[2], g->clipFlags,
                            (double)g->stq[0], (double)g->stq[1], (double)g->stq[2],
                            g->rgba[0] & 255, g->rgba[1] & 255, g->rgba[2] & 255, g->rgba[3] & 255);
                    }
                }
            }
        }
        for (int k = 0; k < out.fanCount; k++) {
            const VuGsFan *fan = &out.fans[k];
            printf("  fan %d (before v%d): %d corners\n", k, fan->beforeVertex, fan->n);
            for (int v = 0; v < fan->n; v++) {
                printf("   f%-2d x %9.3f y %9.3f z %10d stq %g %g %g\n", v, fan->v[v].xyz[0] / 16.0,
                       fan->v[v].xyz[1] / 16.0, fan->v[v].xyz[2], (double)fan->v[v].stq[0],
                       (double)fan->v[v].stq[1], (double)fan->v[v].stq[2]);
            }
        }
    }
}

/* DISPLAY's texels into *px (grown to fit); false when it cannot be read */
static bool readDisplay(uint8_t **px, size_t *cap, size_t *size)
{
    const RdTargetRec *tr = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const size_t want = tr ? (size_t)tr->tw * tr->th * 4 : 0;
    uint32_t w = 0, h = 0;
    if (!want) {
        return false;
    }
    if (want > *cap) {
        uint8_t *p = realloc(*px, want);
        if (!p) {
            return false;
        }
        *px = p;
        *cap = want;
    }
    if (!rd__read_target(rd_target(RD_TARGET_DISPLAY), *px, *cap, &w, &h)) {
        return false;
    }
    *size = (size_t)w * h * 4;
    return true;
}

/* --time N (the usage comment): rf replayed n times, with --interp built
 * again from pf and f before each; false on a failure or, with --interp,
 * when DISPLAY after the first replay and after the last differ */
static bool timeReplays(const char *dump, const RdFrame *pf, const RdFrame *f, const RdFrame *rf,
                        int n, bool present)
{
    enum {
        TP_TOTAL,
        TP_INTERP,
        TP_WAIT,
        TP_ACQUIRE,
        TP_UPLOAD,
        TP_WALK,
        TP_BIND,
        TP_SUBMIT,
        TP_PRESENT,
        TP_COUNT
    };

    double sum[TP_COUNT] = {0}, low[TP_COUNT] = {0};
    double ring = 0.0, uniform = 0.0, interp = 0.0, draws = 0.0, pipes = 0.0, groups = 0.0;
    double skipPipes = 0.0, skipGroups = 0.0, skipStates = 0.0; /* the bind cache's */
    double d3d11 = 0.0;    /* RdPerfRecord.backendWriteBytes (Direct3D 11 only) */
    uint32_t glowHeld = 0; /* RdPerfRecord.glowHeld: replays that pasted the held glow */
    RdPerfRecord first;
    uint8_t *pic[2] = {NULL, NULL};
    size_t cap[2] = {0, 0}, size[2] = {0, 0};
    bool ok = true;
    memset(&first, 0, sizeof(first));
    double wl[RD_LIST_COUNT] = {0};
    RdCpuWindow cw;
    rd_cpu_phase_take(&cw); /* the N replays' alone */
    for (int k = 0; k < n && ok; k++) {
        if (interpPrev) {
            RdInterpStats ist;
            const double t0 = rd__now_ms();
            rf = interpAt(pf, f, interpT, k == 0, &ist);
            const double ms = rd__now_ms() - t0;
            rd__perf_interp_ms(ms); /* charged to the replay below, as rd_present does */
            if (!rf) {
                fprintf(stderr, "%s: time: rd__interp_frame failed\n", dump);
                ok = false;
                break;
            }
        }
        if (!rd__replay_frame(rf, (int)rf->keep, present)) {
            fprintf(stderr, "%s: time: replay %d failed\n", dump, k + 1);
            ok = false;
            break;
        }
        const RdPerfRecord r = g_rdPerf; /* the record the replay just closed */
        while (rd_perf_pop(NULL)) {}
        const double v[TP_COUNT] = {r.totalMs, r.interpMs, r.waitMs,   r.acquireMs, r.uploadMs,
                                    r.walkMs,  r.bindMs,   r.submitMs, r.presentMs};
        for (int p = 0; p < TP_COUNT; p++) {
            sum[p] += v[p];
            low[p] = k == 0 || v[p] < low[p] ? v[p] : low[p];
        }
        ring += (double)r.uploadBytes;
        d3d11 += (double)r.backendWriteBytes;
        uniform += (double)r.uploadUniformBytes;
        interp += (double)r.uploadInterpBytes;
        draws += r.draws;
        pipes += r.pipelineBinds;
        groups += r.bindGroupBinds;
        skipPipes += r.pipelineBindsSkipped;
        skipGroups += r.bindGroupBindsSkipped;
        skipStates += r.stateSetsSkipped;
        glowHeld += r.glowHeld;
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            wl[l] += r.walkListMs[l];
        }
        if (k == 0) {
            first = r;
        }
        if (interpPrev && (k == 0 || k == n - 1)) {
            const int at = k == 0 ? 0 : 1;
            if (!readDisplay(&pic[at], &cap[at], &size[at])) {
                fprintf(stderr, "%s: time: DISPLAY cannot be read after replay %d\n", dump, k + 1);
                ok = false;
            }
        }
    }
    if (ok) {
        const double m = (double)n;
        printf("%s: time: %d replays, CPU mean (min) ms: total %.3f (%.3f), interp %.3f (%.3f), "
               "wait %.3f (%.3f), acquire %.3f (%.3f), upload %.3f "
               "(%.3f), walk %.3f (%.3f), bind %.3f (%.3f), submit %.3f (%.3f), present %.3f "
               "(%.3f); per replay: ring %.1f KB, uniform %.1f KB, interp %.1f KB, %.1f draws, "
               "%.1f pipeline binds, %.1f bind group binds\n",
               dump, n, sum[TP_TOTAL] / m, low[TP_TOTAL], sum[TP_INTERP] / m, low[TP_INTERP],
               sum[TP_WAIT] / m, low[TP_WAIT], sum[TP_ACQUIRE] / m, low[TP_ACQUIRE],
               sum[TP_UPLOAD] / m, low[TP_UPLOAD], sum[TP_WALK] / m, low[TP_WALK], sum[TP_BIND] / m,
               low[TP_BIND], sum[TP_SUBMIT] / m, low[TP_SUBMIT], sum[TP_PRESENT] / m,
               low[TP_PRESENT], ring / m / 1024.0, uniform / m / 1024.0, interp / m / 1024.0,
               draws / m, pipes / m, groups / m);
        printf("%s: time: bind cache: %.1f pipeline, %.1f bind group and %.1f state repeats "
               "skipped a replay\n",
               dump, skipPipes / m, skipGroups / m, skipStates / m);
        if (d3d11 > 0.0) {
            /* the ring's bytes Direct3D 11's submits copied to the GPU */
            printf("%s: time: %s %.1f KB to the GPU a replay\n", dump,
                   rhi_backend() == RHI_BACKEND_OPENGL_ES ? "OpenGL ES's replacements uploaded"
                                                          : "Direct3D 11 submits wrote",
                   d3d11 / m / 1024.0);
        }
        printf("%s: time: the first replay: interp %.3f ms, total %.3f\n", dump, first.interpMs,
               first.totalMs);
        char cl[1200];
        int o = snprintf(cl, sizeof(cl), "walk ms by list 0-12:");
        for (int l = 0; l < RD_LIST_COUNT && o > 0 && o < (int)sizeof(cl); l++) {
            o += snprintf(cl + o, sizeof(cl) - (size_t)o, " %.3f", wl[l] / m);
        }
        printf("%s: time: %s\n", dump, cl);
        rd_cpu_phase_take(&cw);
        if (rd_cpu_phase_format(&cw, cl, sizeof(cl))) {
            printf("%s: time: %s\n", dump, cl);
        }
        if (interpPrev) {
            /* rd_glow_hold.c: the later replays of the tick paste the first's glow */
            printf("%s: time: glow held in %u of %d replays\n", dump, glowHeld, n);
        }
    }
    if (ok && interpPrev) {
        /* two sizes: every byte of the larger counts */
        size_t diff = size[0] != size[1] ? (size[0] > size[1] ? size[0] : size[1]) : 0;
        for (size_t i = 0; size[0] == size[1] && i < size[0]; i++) {
            diff += pic[0][i] != pic[1][i];
        }
        if (diff == 0) {
            printf("%s: time: DISPLAY after replay 1 and replay %d: pictures identical\n", dump, n);
        } else {
            printf("%s: time: DISPLAY after replay 1 and replay %d: %zu bytes differ\n", dump, n,
                   diff);
            ok = false;
        }
    }
    free(pic[0]);
    free(pic[1]);
    return ok;
}

/* --keys: the replay's pipelines against the start-up set.  The rounds are
 * rd_dump.c bisectPipelines': a replay that only names the keys it finds no
 * pipeline for, then those keys made (a key a draw asks for only once
 * another exists, the fallback pair's second pass, shows in a later round).
 * The set is enumerated after the rounds, from the same state the keys were
 * asked in.  1 on a miss. */
#define KEYS_ROUNDS 6

static int checkKeys(const char *dump, const RdFrame *rf)
{
    static RdPipeKeyInt asked[RD_PIPELINE_CACHE_MAX];
    static RdPipeKeyInt round[RD_PIPELINE_CACHE_MAX];
    static RdPipeKeyInt set[RD_PIPELINE_CACHE_MAX]; /* as rd_precreate_pipelines enumerates */
    uint32_t na = 0, rounds = 0;
    for (int r = 0; r < KEYS_ROUNDS; r++) {
        bool stopped = false;
        rd__pipeline_gather(true);
        (void)rd__replay_frame(rf, (int)rf->keep, false);
        rd__pipeline_gather(false);
        rhi_wait_idle();
        const uint32_t got = rd__pipeline_gathered(round, RD_PIPELINE_CACHE_MAX);
        for (uint32_t i = 0; i < got; i++) {
            na = rd__add_pipe_key(asked, RD_PIPELINE_CACHE_MAX, na, &round[i]);
        }
        if (got == 0) {
            break;
        }
        rounds++;
        (void)rd__pipeline_create_gathered(&stopped);
        if (stopped || rhi_device_lost()) {
            fprintf(stderr, "%s: keys: stopped in round %d\n", dump, r + 1);
            return 1;
        }
    }
    const uint32_t ns = rd__enumerate_reachable(set, RD_PIPELINE_CACHE_MAX);
    const uint32_t nsm = ns < RD_PIPELINE_CACHE_MAX ? ns : RD_PIPELINE_CACHE_MAX;
    const uint32_t nam = na < RD_PIPELINE_CACHE_MAX ? na : RD_PIPELINE_CACHE_MAX;
    const RdProfile *pr = &g_rd.profile;
    printf("%s: keys: profile tiler %d, local read %d, fog local %d, DATE stencil %d, blur fold "
           "%d, dynamic depth %d, dynamic blend %d, VU pre-pass %d\n",
           dump, pr->tiler, pr->localRead, pr->fogLocal, pr->dateStencil, pr->blurFold,
           g_rd.dynDepth, g_rd.dynBlend, g_rd.vuPrepass);
    uint32_t miss = 0;
    for (uint32_t i = 0; i < nam; i++) {
        bool in = false;
        for (uint32_t j = 0; j < nsm && !in; j++) {
            in = rd__pipe_key_equal(&asked[i], &set[j]);
        }
        char w[200];
        rd__pipe_key_text(&asked[i], w, sizeof(w));
        printf("%s: key: %s %s: %s\n", dump, in ? "in set" : "MISSING",
               rd__pipe_family_name(rd__pipe_key_family(&asked[i])), w);
        miss += !in;
    }
    printf("%s: keys: %u asked in %u rounds, %u in the set of %u, %u missing\n", dump, nam, rounds,
           nam - miss, ns, miss);
    return miss ? 1 : 0;
}

/* --presents N: PREV replayed once, then N presents of the tick at alpha
 * T (k + 1) / N, each picture to <png>-p<k>.png (a target's readback, or
 * the presented picture with --present); 0 written, 1 a failure */
static int presentsRun(const char *dump, const char *png, RdFrame *pf, RdFrame *f, int target,
                       uint32_t ow, uint32_t oh, RhiRect want, uint32_t pw, uint32_t ph)
{
    char stem[1024];
    snprintf(stem, sizeof(stem), "%s", png);
    const size_t n = strlen(stem);
    if (n > 4 && strcmp(stem + n - 4, ".png") == 0) {
        stem[n - 4] = '\0';
    }
    rd__blur_smooth_arm(1, (uint32_t)presentsN, 0.0, 0.0);
    if (!rd__replay_frame(pf, (int)pf->keep, false)) {
        fprintf(stderr, "%s: --presents: PREV's replay failed\n", dump);
        return 1;
    }
    rhi_wait_frame();
    printf("%s: presents: PREV (frame %u) replayed as the tick before\n", dump, pf->number);
    const size_t cap = (size_t)4096 * 4096 * 4;
    uint8_t *px = pw ? NULL : malloc(cap);
    int rc = 0;
    for (int k = 0; k < presentsN && rc == 0; k++) {
        const float a = interpT * (float)(k + 1) / (float)presentsN;
        RdInterpStats ist;
        const RdFrame *rf = interpAt(pf, f, a, k == 0, &ist);
        const int glow = rd__glow_hold_last(); /* rd_glow_hold.c: held or drawn */
        if (!rf) {
            fprintf(stderr, "%s: --presents: rd__interp_frame failed at present %d\n", dump, k);
            rc = 1;
            break;
        }
        rd__blur_smooth_arm(k == 0, (uint32_t)presentsN, 0.0, 0.0);
        if (k == presentsN - 1) {
            fsr3DumpArm(dump); /* --fsr3-dump: the last present's dispatch */
        }
        char name[1100];
        snprintf(name, sizeof(name), "%s-p%d.png", stem, k);
        uint32_t w = 0, h = 0;
        const uint64_t shown0 = rd__reshow_count(RD_RESHOW_SHOWN);
        bool ok = rd__present_blended(rf, k == 0, pw != 0);
        const bool reshown = rd__reshow_count(RD_RESHOW_SHOWN) != shown0;
        if (ok && pw) {
            ok = writePresent(name, ow, oh, want, pw, ph);
            w = pw;
            h = ph;
        } else if (ok) {
            ok = px && rd__read_target(rd_target((RdTargetId)target), px, cap, &w, &h) &&
                 rd_write_png(name, px, w, h, w * 4, 1);
        }
        rhi_wait_frame();
        uint64_t drawn = 0, restarts = 0;
        rd__blur_smooth_counts(&drawn, &restarts, NULL);
        printf("%s: present %d of %d at alpha %.4f (snap %u): %ux%u -> %s; motion blur %s (%llu "
               "drawn through the accumulator, %llu restarts); %s; %s\n",
               dump, k, presentsN, (double)a, ist.snap, w, h, ok ? name : "(failed)",
               motionSmooth ? "smooth" : "original", (unsigned long long)drawn,
               (unsigned long long)restarts, rd__glow_hold_text(glow),
               reshown ? "shown again" : "rendered");
        rc = ok ? 0 : 1;
    }
    free(px);
    if (rc == 0 && !fsr3DumpFinish(dump)) {
        rc = 1;
    }
    return rc;
}

/* rd_msaa_shadow.c (rd_replay.h needs the shaders' include path, which this
   tool does not have): the counts drawn in the MSAA epoch in the last replay (--stats) */
uint32_t rd__msaa_shadow_counts(void);
/* rd_crack_fill.c's FILLSWAP and CRACKTAP (declared in rd_replay.h, for the
   same reason): the swap's self-test, its result (0 not run, 1 passed, 2
   failed), its switch and a copy's reason, the early leave's switch */
bool rd__crack_swap_selftest(void);
int rd__crack_swap_test(void);
bool rd__crack_swap_on(void);
const char *rd__crack_swap_why_text(uint32_t why);
bool rd__crack_tap2_on(void);
/* CRACKTAP's and CRACKGATHER's own self-test (rd_crack_fill.c tapSelftest,
   declared in rd_bench.h): 0 not run, 1 passed, 2 failed; the gathers in
   force and the fills drawn with them */
int rd__crack_early_test(void);
int rd__crack_gather_test(void);
bool rd__crack_gather_on(void);
uint64_t rd__crack_gather_draws(void);

static const char *tpWord(int t)
{
    return t == 1 ? "passed" : (t == 2 ? "failed" : "not run");
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr,
                "usage: %s <dump> <out.png> [--target NAME] [--present WxH] [--enhanced] "
                "[--aspect A] [--resolution WxH|Nx] [--full-height] [--full-pixel] "
                "[--border-mask] [--water-ps2] [--motion-blur original|smooth] [--no-crack-fill] "
                "[--motion-blur-strength N] "
                "[--work-clear RRGGBB] [--no-glow-edge] "
                "[--filter F] "
                "[--mirror] [--overlay-test] [--backend vulkan|d3d12|opengl|d3d11] "
                "[--render-thread off|sync|on] [--repeat N] [--list] "
                "[--nop L:A[-B][,...]|@FILE] [--occlusion [--occlusion-out FILE] "
                "[--occlusion-csv FILE]] [--skin-check] [--cull off|frustum|full] "
                "[--gpu-repeat K] "
                "[--region-stats] [--region-png FILE] [--region-out FILE] [--region-mask FILE] "
                "[--crack-model SPEC [--crack-model-sub N]] [--sheet-tris WxH] [--l0-fill WxH] "
                "[--mesh NAME] [--dump-textures DIR] [--no-aa1] [--stats] [--pass-times] "
                "[--time N] [--bench K] [--bench-candidates DIR] [--live-check DIR] [--keys] "
                "[--game-selftests] "
                "[--pass-dump DIR] "
                "[--velocity] [--velocity-dump PNG] "
                "[--prev DUMP]... [--no-half] [--interp T PREV [--interp-any] [--no-reproject] "
                "[--interp-nop-prev L:A[-B]] [--presents N] [--save-blended DUMP]]\n"
                "       [--loss-bisect [--loss-overlap BEFORE|-]] [--passes A[-B]] [--draws A[-B]] "
                "[--mask-marks]\n"
                "       [--no-device (with --list, --mesh or --dump-textures; <out.png> unused)]\n"
                "       [--crt scanlines|consumer|trinitron|pvm|shadow [--crt-strength K]]\n"
                "       [--aa off|ssaa2|ssaa4|msaa2|msaa4|msaa8 (with --enhanced)]\n"
                "       [--downsample (with --resolution above 1x)] [--fsr1 [0..100]]\n"
                "       [--fsr3 native|quality|balanced|performance [0..100 sharpness]]\n"
                "       [--fsr3-dump DIR (with --fsr3 or --upscale-test)]\n"
                "       [--jitter X,Y (texels, each -0.5..0.5)]\n"
                "       [--upscale-test [1..3] [--upscale-phases N]]\n",
                argv[0]);
        return 1;
    }
    const char *dump = argv[1], *png = argv[2];
    int target = RD_TARGET_DISPLAY;
    uint32_t pw = 0, ph = 0;
    /* the display options */
    RdSettings s;
    bool list = false, overlay = false, stats = false, passTimes = false, traffic = false;
    int timeN = 0;                /* --time N */
    int benchK = 0;               /* --bench K */
    const char *benchPics = NULL; /* --bench-candidates DIR */
    const char *liveDir = NULL;   /* --live-check DIR */
#if ICO_DIAG179
    const char *diagSpec = NULL; /* --diag179 SPEC (rd_diag179_tool.h) */
#endif
    int gpuRepeat = 1;               /* --gpu-repeat K */
    bool occlusion = false;          /* --occlusion */
    const char *occlusionOut = NULL; /* --occlusion-out FILE */
    const char *occlusionCsv = NULL; /* --occlusion-csv FILE */
    bool occFailed = false;          /* the spec could not be written */
    bool skinCheck = false;          /* --skin-check */
    bool skinFailed = false;         /* a replay of its check failed */
    bool velFailed = false;          /* --velocity-dump: no VELOCITY or no PNG */
    bool fsr3Failed = false;         /* --fsr3-dump: no dispatch or a picture not written */
    bool regionStats = false;        /* --region-stats (rd_replay_region.c) */
    RdRegionOpts regionOpts = {NULL, NULL, NULL, NULL};
    RdCrackModelOpts crackModel;     /* --crack-model (rd_replay_crack.c) */
    unsigned sheetW = 0, sheetH = 0; /* --sheet-tris */
    unsigned l0W = 0, l0H = 0;       /* --l0-fill */
    memset(&crackModel, 0, sizeof(crackModel));
    crackModel.subBits = 8;
    bool regionFailed = false; /* its picture or spec could not be written */
    bool noDevice = false, aspectGiven = false;
    bool keysCheck = false;
    bool gameSelftests = false; /* --game-selftests */
    int vuRefL[8], vuRefCount = 0;
    uint32_t vuRefI[8];
    const char *passDir = NULL;
    const char *tempsDir = NULL; /* --dump-temps: every per-frame temp target after the replay */
    bool fineCheck = false;      /* --fine-check: the fine shadow levels against the reference */
    bool fineFailed = false;
    const char *texDir = NULL, *meshName = NULL;
    bool lossBisect = false, maskMarks = false;
    const char *overlapBefore = NULL;
    uint32_t drawA = 0, drawB = 0;
    unsigned passA = 0, passB = 0;
    memset(&s, 0, sizeof(s));
    s.preset = RD_PRESET_ORIGINAL;
    s.aspect = 4.0f / 3.0f;
    for (int i = 3; i < argc; i++) {
        if (strcmp(argv[i], "--target") == 0 && i + 1 < argc) {
            const char *n = argv[++i];
            target = -1;
            if (strncmp(n, "0x", 2) == 0) {
                /* a target by its id as --list prints it (a per-frame block,
                   "target 0x10014"): read back after the replay */
                target = (int)strtoul(n, NULL, 16);
            }
            for (int k = 0; k < (int)(sizeof(kNames) / sizeof(kNames[0])); k++) {
                if (kNames[k][0] != '\0' && strcmp(n, kNames[k]) == 0) {
                    target = k;
                }
            }
            if (target < 0) {
                fprintf(stderr, "unknown target \"%s\": the targets are", n);
                for (int k = 0; k < (int)(sizeof(kNames) / sizeof(kNames[0])); k++) {
                    fprintf(stderr, "%s%s", kNames[k][0] ? " " : "", kNames[k]);
                }
                fprintf(stderr, "\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc) {
            if (!rhi_create_backend(argv[++i])) {
                fprintf(stderr, "backend %s is not in this build\n", argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "--enhanced") == 0) {
            s.preset = RD_PRESET_ENHANCED;
        } else if (strcmp(argv[i], "--full-height") == 0) {
            s.fullHeightScene = 1;
        } else if (strcmp(argv[i], "--downsample") == 0) {
            s.downsample = 1;
        } else if (strcmp(argv[i], "--fsr1") == 0) {
            s.upscale = RD_UPSCALE_FSR1;
            s.upscaleSharpness = 80; /* the row's default */
            char *end = NULL;
            const long v = i + 1 < argc ? strtol(argv[i + 1], &end, 10) : -1;
            if (i + 1 < argc && end && end != argv[i + 1] && *end == '\0') {
                if (v < 0 || v > 100) {
                    fprintf(stderr, "--fsr1: the sharpness is 0..100\n");
                    return 1;
                }
                s.upscaleSharpness = (uint8_t)v;
                i++;
            }
        } else if (strcmp(argv[i], "--jitter") == 0 && i + 1 < argc) {
            float j[2];
            if (!rd__frame_jitter_parse(argv[++i], j)) {
                fprintf(stderr, "--jitter: X,Y with each -0.5..0.5 (\"%s\")\n", argv[i]);
                return 1;
            }
            rd__frame_jitter_set(j[0], j[1]);
        } else if (strcmp(argv[i], "--fsr3") == 0 && i + 1 < argc) {
            /* Upscaling: FSR 3.1 at the quality named (rd_fsr3.c) */
            static const char *const qn[RD_UPSCALE_Q_COUNT] = {"native", "quality", "balanced",
                                                               "performance"};
            int q = -1;
            for (int k = 0; k < RD_UPSCALE_Q_COUNT; k++) {
                q = strcmp(argv[i + 1], qn[k]) == 0 ? k : q;
            }
            if (q < 0) {
                fprintf(stderr, "--fsr3: native, quality, balanced or performance (\"%s\")\n",
                        argv[i + 1]);
                return 1;
            }
            s.upscale = RD_UPSCALE_FSR3;
            s.upscaleQuality = (uint8_t)q;
            s.upscaleSharpness = 80; /* the row's default */
            fsr3Asked = true;
            i++;
            /* an optional sharpness 0..100 after the quality (the row's) */
            char *end = NULL;
            const long v = i + 1 < argc ? strtol(argv[i + 1], &end, 10) : -1;
            if (i + 1 < argc && end && end != argv[i + 1] && *end == '\0') {
                if (v < 0 || v > 100) {
                    fprintf(stderr, "--fsr3: the sharpness is 0..100\n");
                    return 1;
                }
                s.upscaleSharpness = (uint8_t)v;
                i++;
            }
        } else if (strcmp(argv[i], "--fsr3-dump") == 0 && i + 1 < argc) {
            fsr3Dump = argv[++i];
        } else if (strcmp(argv[i], "--upscale-test") == 0) {
            /* the upscale point's test (rd_upscale.h), at the ratio given */
            float ratio = 1.5f;
            char *end = NULL;
            const float v = i + 1 < argc ? strtof(argv[i + 1], &end) : 0.0f;
            if (i + 1 < argc && end && end != argv[i + 1] && *end == '\0') {
                if (!(v >= 1.0f && v <= 3.0f)) {
                    fprintf(stderr, "--upscale-test: the ratio is 1..3 (\"%s\")\n", argv[i + 1]);
                    return 1;
                }
                ratio = v;
                i++;
            }
            rd__upscale_set(true, ratio);
        } else if (strcmp(argv[i], "--upscale-phases") == 0 && i + 1 < argc) {
            char *end = NULL;
            const long n = strtol(argv[++i], &end, 10);
            if (!end || *end != '\0' || n < 1 || n > 1024) {
                fprintf(stderr, "--upscale-phases: 1..1024 (\"%s\")\n", argv[i]);
                return 1;
            }
            rd__upscale_set_phases((uint32_t)n);
        } else if (strcmp(argv[i], "--full-pixel") == 0) {
            s.fullPixel = 1;
        } else if (strcmp(argv[i], "--border-mask") == 0) {
            s.borderMask = 1;
        } else if (strcmp(argv[i], "--motion-blur") == 0 && i + 1 < argc) {
            const char *m = argv[++i];
            if (strcmp(m, "smooth") != 0 && strcmp(m, "original") != 0) {
                fprintf(stderr, "bad --motion-blur (original or smooth)\n");
                return 1;
            }
            motionSmooth = strcmp(m, "smooth") == 0;
            s.motionBlurSmooth = motionSmooth ? 1 : 0;
        } else if (strcmp(argv[i], "--motion-blur-strength") == 0 && i + 1 < argc) {
            char *end = NULL;
            const long n = strtol(argv[++i], &end, 10);
            if (!end || *end != '\0' || n < 10 || n > 100) {
                fprintf(stderr, "bad --motion-blur-strength (10..100)\n");
                return 1;
            }
            s.motionBlurStrength = (uint8_t)n;
        } else if (strcmp(argv[i], "--presents") == 0 && i + 1 < argc) {
            char *end = NULL;
            const long n = strtol(argv[++i], &end, 10);
            if (!end || *end != '\0' || n < 1 || n > (long)RD_BLUR_SMOOTH_K_MAX) {
                fprintf(stderr, "bad --presents (1..%u)\n", RD_BLUR_SMOOTH_K_MAX);
                return 1;
            }
            presentsN = (int)n;
        } else if (strcmp(argv[i], "--water-ps2") == 0) {
            setEnv("ICO_RD_WATER_SCALE", "0"); /* read at rd_init (rd_core.c) */
        } else if (strcmp(argv[i], "--water-sharp") == 0) {
            /* the default since v0.11.7: the blocks at the scene's scale */
        } else if (strcmp(argv[i], "--mirror") == 0) {
            s.mirror = 1;
        } else if (strcmp(argv[i], "--present-linear") == 0) {
            (void)rd__present_one_linear(1);
        } else if (strcmp(argv[i], "--pass-dump") == 0 && i + 1 < argc) {
            passDir = argv[++i];
        } else if (strcmp(argv[i], "--render-thread") == 0 && i + 1 < argc) {
            RdThreadMode m;
            if (!rd_thread_mode_parse(argv[++i], &m)) {
                fprintf(stderr, "bad --render-thread (off, sync or on)\n");
                return 1;
            }
            rd_thread_local_want(m); /* every rd_init from here (rd_thread.h) */
        } else if (strcmp(argv[i], "--repeat") == 0 && i + 1 < argc) {
            const int n = atoi(argv[++i]);
            if (n < 1 || n > 1000) {
                fprintf(stderr, "bad --repeat (1..1000)\n");
                return 1;
            }
            repeatN = n;
        } else if (strcmp(argv[i], "--dump-temps") == 0 && i + 1 < argc) {
            tempsDir = argv[++i];
        } else if (strcmp(argv[i], "--fine-check") == 0) {
            fineCheck = true;
            rd__shadow_count_set_keep(true); /* the count the step stood for, read back */
        } else if (strcmp(argv[i], "--aspect") == 0 && i + 1 < argc) {
            unsigned a = 0, b = 0;
            aspectGiven = true;
            const char *v = argv[++i];
            if (sscanf(v, "%u:%u", &a, &b) == 2 && a == 21 && b == 9) {
                /* "21:9" is the game's 64:27 (2560x1080), as the Aspect
                   option means it (video_options.c), not 2.333 */
                s.aspect = 64.0f / 27.0f;
            } else if (sscanf(v, "%u:%u", &a, &b) == 2 && a && b) {
                s.aspect = (float)a / (float)b;
            } else if ((s.aspect = (float)atof(v)) <= 0.0f) {
                fprintf(stderr, "bad --aspect\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--resolution") == 0 && i + 1 < argc) {
            unsigned a = 0, b = 0;
            const char *v = argv[++i];
            if (sscanf(v, "%ux%u", &a, &b) == 2 && a && b) {
                s.sceneWidth = a;
                s.sceneHeight = b;
            } else if (sscanf(v, "%ux", &a) == 1 && a) {
                s.sceneScale = (float)a;
            } else {
                fprintf(stderr, "bad --resolution\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--filter") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            s.filterUpgrade = strcmp(v, "anisotropic") == 0 ? RD_FILTER_UPGRADE_ANISOTROPIC
                              : strcmp(v, "trilinear") == 0 ? RD_FILTER_UPGRADE_TRILINEAR
                                                            : RD_FILTER_UPGRADE_OFF;
        } else if (strcmp(argv[i], "--overlay-test") == 0) {
            overlay = true;
        } else if (strcmp(argv[i], "--stats") == 0) {
            stats = true;
            rd__crack_fill_count_all(true); /* the replay's own count */
            rd__vtxp_account_arm();         /* SCENE's two passes' draws (rd_vtx_price.c) */
        } else if (strcmp(argv[i], "--no-crack-fill") == 0) {
            rd__crack_fill_set_enabled(false);
        } else if (strcmp(argv[i], "--work-clear") == 0 && i + 1 < argc) {
            char *end = NULL;
            const char *v = argv[++i];
            const unsigned long rgb = strtoul(v, &end, 16);
            if (!end || *end != '\0' || end - v != 6) {
                fprintf(stderr, "bad --work-clear (six hex digits, RRGGBB)\n");
                return 1;
            }
            rd__set_work_clear(true, (uint32_t)rgb);
        } else if (strcmp(argv[i], "--no-glow-edge") == 0) {
            rd__set_glow_edge_fill(false);
        } else if (strcmp(argv[i], "--keys") == 0) {
            keysCheck = true;
        } else if (strcmp(argv[i], "--game-selftests") == 0) {
            gameSelftests = true;
        } else if (strcmp(argv[i], "--traffic") == 0 || strcmp(argv[i], "--layers") == 0) {
            traffic = true;
            rd_replay_traffic_arm();
            if (argv[i][2] == 'l') {
                rd_replay_layers_arm();
            }
        } else if (strcmp(argv[i], "--pass-times") == 0) {
            stats = passTimes = true;
        } else if (strcmp(argv[i], "--time") == 0 && i + 1 < argc) {
            char *end = NULL;
            const long n = strtol(argv[++i], &end, 10);
            if (!end || *end != '\0' || n < 1 || n > 100000) {
                fprintf(stderr, "bad --time (a count of replays, 1..100000)\n");
                return 1;
            }
            timeN = (int)n;
        } else if (strcmp(argv[i], "--bench") == 0 && i + 1 < argc) {
            benchK = atoi(argv[++i]);
            if (benchK < 1 || benchK > ICO_BENCH_K_MAX) {
                fprintf(stderr, "bad --bench (timed replays a block, 1..%d)\n", ICO_BENCH_K_MAX);
                return 1;
            }
        } else if (strcmp(argv[i], "--bench-candidates") == 0 && i + 1 < argc) {
            benchPics = argv[++i];
        } else if (strcmp(argv[i], "--live-check") == 0 && i + 1 < argc) {
            liveDir = argv[++i];
#if ICO_DIAG179
        } else if (strcmp(argv[i], "--diag179") == 0 && i + 1 < argc) {
            diagSpec = argv[++i];
            rd_diag179_tool_prestart(diagSpec);
#endif
        } else if (strcmp(argv[i], "--no-aa1") == 0) {
            noAa1 = true;
        } else if (strcmp(argv[i], "--velocity") == 0) {
            velocityOn = true;
        } else if (strcmp(argv[i], "--velocity-dump") == 0 && i + 1 < argc) {
            velocityOn = true;
            velocityPng = argv[++i];
        } else if (strcmp(argv[i], "--interp-any") == 0) {
            interpAny = true;
        } else if (strcmp(argv[i], "--no-reproject") == 0) {
            rd__interp_set_reproject(false);
        } else if (strcmp(argv[i], "--no-half") == 0) {
            noHalf = true;
        } else if (strcmp(argv[i], "--prev") == 0 && i + 1 < argc && prevCount < 16) {
            prevDumps[prevCount++] = argv[++i];
        } else if (strcmp(argv[i], "--save-blended") == 0 && i + 1 < argc) {
            saveBlended = argv[++i];
        } else if (strcmp(argv[i], "--interp") == 0 && i + 2 < argc) {
            char *end = NULL;
            interpT = strtof(argv[++i], &end);
            if (!end || *end != '\0' || !(interpT >= 0.0f && interpT <= 1.0f)) {
                fprintf(stderr, "bad --interp alpha\n");
                return 1;
            }
            interpPrev = argv[++i];
        } else if (strcmp(argv[i], "--crt") == 0 && i + 1 < argc) {
            /* the CRT filter's mode, at full strength */
            static const char *const modes[] = {"scanlines", "consumer", "trinitron", "pvm",
                                                "shadow"};
            const char *v = argv[++i];
            int m = -1;
            for (int k = 0; k < 5; k++) {
                if (strcmp(v, modes[k]) == 0) {
                    m = k;
                }
            }
            if (m < 0) {
                fprintf(stderr, "bad --crt (scanlines, consumer, trinitron, pvm or shadow)\n");
                return 1;
            }
            rd_crt_settings(&s, (RdCrtMode)(m + 1), s.crtMode ? s.crtStrength : 1.0f);
        } else if (strcmp(argv[i], "--crt-strength") == 0 && i + 1 < argc) {
            char *end = NULL;
            const float k = strtof(argv[++i], &end);
            if (!end || *end != '\0' || !(k >= 0.0f && k <= 1.0f) || !s.crtMode) {
                fprintf(stderr, "bad --crt-strength (0..1, after --crt)\n");
                return 1;
            }
            s.crtStrength = k;
        } else if (strcmp(argv[i], "--aa") == 0 && i + 1 < argc) {
            /* the anti-aliasing (RdSettings.antiAlias; off under the Original
               preset, an MSAA count the device lacks drawn as off) */
            static const char *const aas[RD_AA_COUNT] = {"off",   "ssaa2", "ssaa4",
                                                         "msaa2", "msaa4", "msaa8"};
            const char *v = argv[++i];
            int a = -1;
            for (int k = 0; k < RD_AA_COUNT; k++) {
                if (strcmp(v, aas[k]) == 0) {
                    a = k;
                }
            }
            if (a < 0) {
                fprintf(stderr, "bad --aa (off, ssaa2, ssaa4, msaa2, msaa4 or msaa8)\n");
                return 1;
            }
            s.antiAlias = (uint8_t)a;
        } else if (strcmp(argv[i], "--list") == 0) {
            list = true;
        } else if (strcmp(argv[i], "--no-device") == 0) {
            noDevice = true;
        } else if (strcmp(argv[i], "--loss-bisect") == 0) {
            lossBisect = true;
        } else if (strcmp(argv[i], "--loss-overlap") == 0 && i + 1 < argc) {
            lossBisect = true;
            overlapBefore = argv[++i];
        } else if (strcmp(argv[i], "--draws") == 0 && i + 1 < argc) {
            const int n = sscanf(argv[++i], "%u-%u", &drawA, &drawB);
            if (n < 1 || drawA == 0 || (n == 2 && drawB < drawA)) {
                fprintf(stderr, "bad --draws\n");
                return 1;
            }
            if (n == 1) {
                drawB = drawA;
            }
        } else if (strcmp(argv[i], "--mask-marks") == 0) {
            maskMarks = true;
        } else if (strcmp(argv[i], "--passes") == 0 && i + 1 < argc) {
            const int n = sscanf(argv[++i], "%u-%u", &passA, &passB);
            if (n < 1 || passA == 0 || (n == 2 && passB < passA)) {
                fprintf(stderr, "bad --passes\n");
                return 1;
            }
            if (n == 1) {
                passB = passA;
            }
        } else if (strcmp(argv[i], "--mesh") == 0 && i + 1 < argc) {
            meshName = argv[++i];
        } else if (strcmp(argv[i], "--dump-textures") == 0 && i + 1 < argc) {
            texDir = argv[++i];
        } else if ((strcmp(argv[i], "--nop") == 0 || strcmp(argv[i], "--interp-nop-prev") == 0) &&
                   i + 1 < argc) {
            const bool prev = strcmp(argv[i], "--interp-nop-prev") == 0;
            if (!addNopSpec(argv[++i], prev)) {
                fprintf(stderr, "bad %s\n", argv[i - 1]);
                return 1;
            }
        } else if (strcmp(argv[i], "--cull") == 0 && i + 1 < argc) {
            const char *v = argv[++i];
            if (strcmp(v, "off") != 0 && strcmp(v, "frustum") != 0 && strcmp(v, "full") != 0) {
                fprintf(stderr, "bad --cull (off, frustum or full)\n");
                return 1;
            }
            setEnv("ICO_RD_CULL", v); /* read at rd_init (rd_vis.c rd__vis_init) */
        } else if (strcmp(argv[i], "--occlusion") == 0) {
            occlusion = true;
        } else if (strcmp(argv[i], "--skin-check") == 0) {
            skinCheck = true;
        } else if (strcmp(argv[i], "--occlusion-out") == 0 && i + 1 < argc) {
            occlusionOut = argv[++i];
        } else if (strcmp(argv[i], "--occlusion-csv") == 0 && i + 1 < argc) {
            occlusionCsv = argv[++i];
        } else if (strcmp(argv[i], "--crack-model") == 0 && i + 1 < argc) {
            const int sub = crackModel.subBits;
            if (!rd_crack_model_parse(argv[++i], &crackModel)) {
                fprintf(stderr,
                        "bad --crack-model (Nx, N.Nx or WxH, up to %d, comma "
                        "separated)\n",
                        RD_CRACK_MODEL_MAX);
                return 1;
            }
            crackModel.subBits = sub;
        } else if (strcmp(argv[i], "--l0-fill") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%ux%u", &l0W, &l0H) != 2) {
                fprintf(stderr, "bad --l0-fill (WxH)\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--sheet-tris") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%ux%u", &sheetW, &sheetH) != 2) {
                fprintf(stderr, "bad --sheet-tris (WxH)\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--crack-model-sub") == 0 && i + 1 < argc) {
            char *end = NULL;
            const long n = strtol(argv[++i], &end, 10);
            if (!end || *end != '\0' || n < 4 || n > 12) {
                fprintf(stderr, "bad --crack-model-sub (the GPU's sub-pixel bits, 4..12)\n");
                return 1;
            }
            crackModel.subBits = (int)n;
        } else if (strcmp(argv[i], "--region-stats") == 0) {
            regionStats = true;
        } else if (strcmp(argv[i], "--region-png") == 0 && i + 1 < argc) {
            regionStats = true;
            regionOpts.png = argv[++i];
        } else if (strcmp(argv[i], "--region-out") == 0 && i + 1 < argc) {
            regionStats = true;
            regionOpts.out = argv[++i];
        } else if (strcmp(argv[i], "--region-mask") == 0 && i + 1 < argc) {
            regionStats = true;
            regionOpts.mask = argv[++i];
        } else if (strcmp(argv[i], "--gpu-repeat") == 0 && i + 1 < argc) {
            char *end = NULL;
            const long n = strtol(argv[++i], &end, 10);
            if (!end || *end != '\0' || n < 1 || n > 1000) {
                fprintf(stderr, "bad --gpu-repeat (a count of replays, 1..1000)\n");
                return 1;
            }
            gpuRepeat = (int)n;
        } else if (strcmp(argv[i], "--present") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%ux%u", &pw, &ph) != 2 || !pw || !ph) {
                fprintf(stderr, "bad --present size\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--vu-ref") == 0 && i + 1 < argc && vuRefCount < 8) {
            if (sscanf(argv[++i], "%d:%u", &vuRefL[vuRefCount], &vuRefI[vuRefCount]) != 2) {
                fprintf(stderr, "bad --vu-ref\n");
                return 1;
            }
            vuRefCount++;
        } else {
            fprintf(stderr, "unknown argument %s\n", argv[i]);
            return 1;
        }
    }
    for (int k = 0; k < nopCount; k++) {
        if (nops[k].prev && !interpPrev) {
            fprintf(stderr, "--interp-nop-prev needs --interp\n");
            return 1;
        }
    }
    if (presentsN && (!interpPrev || passDir || timeN)) {
        fprintf(stderr, "--presents needs --interp T PREV (and not --pass-dump or --time)\n");
        return 1;
    }
    if (saveBlended && (!interpPrev || presentsN)) {
        fprintf(stderr, "--save-blended needs --interp T PREV (and not --presents)\n");
        return 1;
    }
    if (skinCheck && (presentsN || lossBisect || keysCheck || noDevice || occlusion)) {
        fprintf(stderr, "--skin-check replays the frame itself: not with --presents, "
                        "--loss-bisect, --keys, --no-device or --occlusion\n");
        return 1;
    }
    if ((occlusionOut || occlusionCsv) && !occlusion) {
        fprintf(stderr, "--occlusion-out and --occlusion-csv need --occlusion\n");
        return 1;
    }
    if (occlusion && (presentsN || lossBisect || keysCheck || noDevice)) {
        fprintf(stderr, "--occlusion measures one replay of the frame: not with --presents, "
                        "--loss-bisect, --keys or --no-device\n");
        return 1;
    }
    if (occlusion) {
        /* one GPU draw a command (rd_occlusion.c): the VU draw merge off
           (read at rd_init) and the fixed-function blend, the measurement's
           settings whatever the environment says */
        setEnv("ICO_RD_VU_MERGE", "0");
        setEnv("ICO_RD_BLEND", "fixed");
        /* every draw replayed: the visibility test's NOPs would hide the
           draws it measures (rd_vis.c) */
        setEnv("ICO_RD_CULL", "0");
        printf("note: --occlusion: the replays run under ICO_RD_VU_MERGE=0, ICO_RD_BLEND=fixed, "
               "ICO_RD_CULL=0 and the screen-prim runs off (one GPU draw a command)\n");
    }
    {
        /* the tests' command fold (rhi_fold.h, ICO_RHI_FOLD=1): every replay
           timed pass by pass (ICO_RD_PERF_PASSES=1, read at the device's
           start: rd_perf.c rd__perf_passes_init), so the pass stamps are in
           every picture of the run.  Otherwise a replay is timed when 250 ms
           of the clock have passed since the last timed one (rd_perf.c
           RD_PERF_PASS_EVERY_MS), and its stamps (one a pass and one after
           the last) land in the second picture of one run and the third of
           the next: the same work, a fold that follows the clock */
        const char *fold = getenv("ICO_RHI_FOLD");
        if (fold != NULL && strcmp(fold, "1") == 0) {
            setEnv("ICO_RD_PERF_PASSES", "1");
            printf("note: ICO_RHI_FOLD=1: every replay timed pass by pass (ICO_RD_PERF_PASSES=1), "
                   "so the fold does not follow the clock\n");
        }
    }
    uint32_t gw = 0, gh = 0;
    if (!unzipDump(&dump, 0) || (interpPrev && !unzipDump(&interpPrev, 1))) {
        return 1;
    }
    FILE *probe = fopen(dump, "rb");
    if (!probe) {
        /* rd_pixel writes the dump; without a Vulkan device it skipped */
        fprintf(stderr, "%s: no such dump (skipped)\n", dump);
        return 77;
    }
    fclose(probe);
    RdDumpInfo info;
    if (!rd__dump_peek(dump, &info) || !info.gsW || !info.gsH || info.gsW > 4096 ||
        info.gsH > 4096) {
        fprintf(stderr, "%s: not an rd dump\n", dump);
        return 1;
    }
    gw = info.gsW;
    gh = info.gsH;
    /* the disc the frame was drawn on (dump version 12; "pal" before): the
     * reduction's crop and the border mask are its (rd_post.c
     * rd__reduction_crop), so the replay draws what the player saw */
    if (ico_region_select(info.region) != 0) {
        fprintf(stderr, "%s: the dump's region '%s' is not a row of config/regions.txt\n", dump,
                info.region);
        return 1;
    }
    /* The aspect: a dump holds the picture as drawn at its own width (4:3
     * before version 10).  Replaying narrower crops it in the present;
     * wider has nothing to show.  The renderer is built at the dump's
     * aspect; --aspect (default: the dump's) only chooses the crop. */
    const float recAspect = info.aspect;
    float reqAspect = aspectGiven ? s.aspect : recAspect;
    if (reqAspect < kAspect43) {
        reqAspect = kAspect43; /* the box is 4:3 at least (rd__present_box) */
    }
    if (reqAspect > recAspect + 1e-3f) {
        char a[16], b[16];
        fprintf(stderr,
                "%s: a dump drawn at %s cannot show %s: capture an aspect sweep (Shift+F12 in "
                "photo mode)\n",
                dump, aspectName(recAspect, a), aspectName(reqAspect, b));
        return 1;
    }
    const bool crop = reqAspect < recAspect - 1e-3f;
    s.aspect = recAspect;
    if (crop && !pw && !list) {
        printf("note: --aspect crops the --present picture only; a target is the recorded frame "
               "(%s)\n",
               aspectName(recAspect, (char[16]){0}));
    }
    /* the output the present renders into: the box of the requested aspect
     * in --present WxH is filled by the recorded picture cropped to it, so
     * the present draws the whole recorded picture at the same scale into
     * an output as high as that box (the recorded aspect's box), and the
     * centre columns the box takes are cut out after (cropPresent) */
    RhiRect want = {0, 0, (int32_t)pw, (int32_t)ph};
    uint32_t ow = pw, oh = ph;
    if (pw && crop) {
        rd__present_box(pw, ph, reqAspect, &want);
        oh = (uint32_t)want.h;
        ow = (uint32_t)((float)oh * recAspect + 0.5f);
    }
    /* --pass-dump renders the targets with no output, as --target did, and
     * the present in a second context */
    s.outputWidth = passDir ? 0 : ow;
    s.outputHeight = passDir ? 0 : oh;
    /* --no-device (or --list without a device) loads the dump into a
       record-only renderer, lists it and renders nothing */
    if (keysCheck && noDevice) {
        fprintf(stderr, "--keys needs a device\n");
        return 77;
    }
    if (noDevice && !list && !texDir && !meshName && !vuRefCount && !regionStats && !crackModel.n &&
        !sheetW && !l0W) {
        fprintf(stderr, "--no-device renders nothing: give --list, --mesh, --dump-textures, "
                        "--region-stats or --crack-model\n");
        return 1;
    }
    if (noDevice || !rd_init(gw, gh, &s, NULL)) {
        if (!noDevice && !list) {
            fprintf(stderr, "no usable %s device\n", rhi_backend_kind_name(rhi_backend()));
            return 77;
        }
        noDevice = true;
        if (!rd__init_record_only(gw, gh)) {
            fprintf(stderr, "rd__init_record_only failed\n");
            return 1;
        }
    }
    rd__set_not_implemented_fatal(false);
    if (!noDevice && gameSelftests) {
        /* the game window's start-up self-tests, in its order
         * (window_host.c: the blend's and the VU pre-pass's before the
         * start-up set, the fog's after it; rd_fog_selftest runs the
         * crack fill's swap, the turn fold and the shadows' entries) */
        const bool blendOk = rd_blend_selftest();
        (void)rd_vuprepass_selftest();
        const bool prepassOn = rd_vu_prepass_on(); /* off by the settings or the device too */
        const bool fogOk = rd_fog_selftest();
        printf("game self-tests: blend %s, VU pre-pass %s, fog %s\n", blendOk ? "passed" : "failed",
               prepassOn ? "on" : "off", fogOk ? "passed" : "failed");
    } else if (!noDevice) {
        /* the crack fill's swap is on only where its self-test passed
         * (rd_crack_fill.c; the game runs it with the other self-tests,
         * rd_fog_selftest, which the tool does not run) */
        (void)rd__crack_swap_selftest();
        (void)rd__turn_fold_selftest(); /* where ICO_RD_TURN_FOLD asks (rd_turn_fold.c) */
        /* OpenGL's textures first (rd_price_env.h), any build */
        rd__upload_tex_first_set(rd__price_tex_first_of(getenv("ICO_RHI_GL_TEXTURES_FIRST")));
        rd__tween_tool_env(); /* the hold and the stub, any build (rd_tween.h) */
        if (getenv("ICO_RD_TURN_ALL") != NULL) {
            (void)rd__turn_all_selftest(); /* the present turned whole (rd_turn_all.c) */
        }
        /* the volumes' stencil-only entry where ICO_RD_VOLUME_FS asks
         * (rd_volume_fs.c: the game runs it with rd_fog_selftest; its replays
         * of the shadow count's frame are left out of every other test's run) */
        if (getenv("ICO_RD_VOLUME_FS") != NULL) {
            (void)rd__volume_fs_selftest();
        }
        /* the shadow composites' own entry where ICO_RD_COMP_SPEC asks
         * (rd_comp_spec.c: the game runs it with rd_fog_selftest; its two
         * replays on SCENE are left out of every other test's run) */
        if (getenv("ICO_RD_COMP_SPEC") != NULL) {
            (void)rd__comp_spec_selftest();
        }
        /* the fog inside SCENE's pass where ICO_RD_FOG_EARLY asks
         * (rd_fog_early.c: the game runs it with rd_fog_selftest on the depth
         * path it chose; its two replays on SCENE are left out of every other
         * test's run) */
        if (getenv("ICO_RD_FOG_EARLY") != NULL) {
            (void)rd__fog_early_selftest();
        }
        /* the motion blur in SCENE's open pass where ICO_RD_MBLUR_PASS asks
         * (rd_mblur_pass.c: the game runs it with rd_fog_selftest; its two
         * replays are left out of every other test's run) */
        if (getenv("ICO_RD_MBLUR_PASS") != NULL) {
            (void)rd__mblur_pass_selftest();
        }
        /* the aura at the shadow break where ICO_RD_AURA_MOVE asks
         * (rd_aura_move.c: the game runs it with rd_fog_selftest) */
        if (getenv("ICO_RD_AURA_MOVE") != NULL) {
            (void)rd__aura_move_selftest();
            /* the moved paste's own entry (rd_aura_lerp.c: run where the
             * move's passed, as the game runs it after the move's) */
            (void)rd__aura_lerp_selftest();
        }
        /* the softening's AA0 by bilinear pairs where ICO_RD_AA0_PAIRS asks
         * (rd_aa0_pairs.c: the game runs it with rd_fog_selftest) */
        if (getenv("ICO_RD_AA0_PAIRS") != NULL) {
            (void)rd__aa0_pairs_selftest();
        }
        /* and by bilinear quads where ICO_RD_AA0_QUADS asks (rd_aa0_quads.c) */
        if (getenv("ICO_RD_AA0_QUADS") != NULL) {
            (void)rd__aa0_quads_selftest();
        }
        /* an alpha-test split by depth first where ICO_RD_ZFIRST asks
         * (rd_zfirst.c: the game runs it after the native draw's check) */
        if (getenv("ICO_RD_ZFIRST") != NULL) {
            rd__zf_selftest(rd__target_rec(rd_target(RD_TARGET_SCENE).id));
        }
        /* the motion blur on the local read by its own entry where
         * ICO_RD_MBLUR_LOCAL asks (rd_mblur_local.c: the game runs it with
         * rd_fog_selftest; its two replays are left out of every other
         * test's run) */
        if (getenv("ICO_RD_MBLUR_LOCAL") != NULL) {
            (void)rd__mblur_local_selftest();
        }
        /* the crack fill in the fog's pass where ICO_RD_FOG_FILL asks
         * (rd_fog_one.c: the game runs it with rd_fog_selftest, after the
         * swap's; its three replays on SCENE are left out of every other
         * test's run) */
        if (getenv("ICO_RD_FOG_FILL") != NULL) {
            (void)rd__fog_fill_selftest();
        }
        /* the fog's one case by its own entry where ICO_RD_FOG_STRAIGHT asks
         * (rd_fog_straight.c: the game runs it with rd_fog_selftest, after the
         * fog fill's; its two replays on SCENE are left out of every other
         * test's run) */
        if (getenv("ICO_RD_FOG_STRAIGHT") != NULL) {
            (void)rd__fog_straight_selftest();
        }
        if (getenv("ICO_RD_FOG_ZTEST") != NULL) { /* rd_fog_ztest.c: after the entry's */
            (void)rd__fog_zt_selftest();
        }
        /* the last step without SCENE's dead depth where ICO_RD_TAIL_DEPTH
         * asks (rd_tail_depth.c: the game runs it with rd_fog_selftest's last
         * checks; held until it passes, so its A/B needs it here) */
        if (getenv("ICO_RD_TAIL_DEPTH") != NULL) {
            (void)rd__tail_depth_selftest();
        }
        /* the shadow count by a fixed window where ICO_RD_COUNT_STRAIGHT asks
         * (rd_count_straight.c: the game runs it with rd_fog_selftest, after
         * the fog's straight entry; held until it passes, so its A/B needs it
         * here: without it the unit stayed "asked, held" and drew nothing) */
        if (getenv("ICO_RD_COUNT_STRAIGHT") != NULL) {
            (void)rd__count_straight_selftest();
        }
        /* the glow's rows over the lamps' rows alone where ICO_RD_GLOW_BAND
         * asks (rd_glow_band.c: the game runs it with rd_fog_selftest's last
         * checks; held until it passes, so its A/B needs it here) */
        if (getenv("ICO_RD_GLOW_BAND") != NULL) {
            (void)rd__glow_band_selftest();
        }
        /* the shadow composites over the live tiles on DATE's snapshot path
         * where ICO_RD_SNAP_TILE asks (rd_snap_tile.c: the game runs it with
         * rd_fog_selftest's last checks; held until it passes, so without
         * this its A/B stayed "self-test not run" and drew nothing) */
        if (getenv("ICO_RD_SNAP_TILE") != NULL) {
            (void)rd__snap_tile_selftest();
        }
        /* the aura's AURA_WORK into WORK0 at fixed taps where
         * ICO_RD_AURA_ALPHA asks (rd_aura_alpha.c: the game runs it with
         * rd_fog_selftest's last checks; held until it passes, so its A/B
         * needs it here) */
        if (getenv("ICO_RD_AURA_ALPHA") != NULL) {
            (void)rd__aura_alpha_selftest();
        }
        /* the shadow count and composites over the volumes' rectangles and
         * the glow's WORK2 into WORK0 in two passes where ICO_RD_SHADOW_RECTS
         * and ICO_RD_GLOW_BOX ask (rd_shadow_rects.c, rd_glow_box.c: the game
         * runs them with rd_fog_selftest's last checks, in the table's order;
         * each is held until it passes, so without this their A/Bs stayed
         * "self-test not run" and drew nothing, and the glow band's A/B,
         * which asks for the glow box, found no rows pass to band) */
        if (getenv("ICO_RD_SHADOW_RECTS") != NULL) {
            (void)rd__shadow_rects_selftest();
        }
        if (getenv("ICO_RD_GLOW_BOX") != NULL) {
            (void)rd__glow_box_selftest();
        }
        /* the motion blur's inside by its table and the depth copied
         * without its stencil where ICO_RD_MBLUR_AXIS and ICO_RD_DEPTH_ALONE
         * ask (the game runs both with rd_fog_selftest's checks; each is
         * held until it passes, so without this their A/Bs stayed "self-test
         * not run" and drew nothing) */
        if (getenv("ICO_RD_MBLUR_AXIS") != NULL) {
            (void)rd__mblur_axis_selftest();
        }
        if (getenv("ICO_RD_DEPTH_ALONE") != NULL) {
            (void)rd__depth_alone_selftest();
        }
        /* the DATE snapshot's pass over its area where ICO_RD_DATE_AREA asks
         * (rd_date_area.c: the game runs it last of the table; held until it
         * passes) */
        if (getenv("ICO_RD_DATE_AREA") != NULL) {
            (void)rd__date_area_selftest();
        }
        /* lists 4-6's sheets at reduced size where ICO_RD_SHEET_HALF asks
         * (rd_sheet_half.c: held until its self-test passes) */
        if (getenv("ICO_RD_SHEET_HALF") != NULL) {
            (void)rd__sheet_half_selftest();
        }
        /* the rate card, as the window runs it after the fog's self-test
           (rd_ratecard.h: only under ICO_RD_RATECARD=1 or a results file) */
        rd_rate_card();
        /* --stats counts the replays alone: a self-test above that draws on
         * its own after another's replays (the aura's moved paste's after
         * the move's) left its draws and passes for the first replay's
         * record (rd_perf.c counts the RHI's from the last record's end) */
        rd__perf_rebase();
    }
    if (!noDevice && getenv("ICO_RD_EARLY_PREPARE") != NULL &&
        strcmp(getenv("ICO_RD_EARLY_PREPARE"), "1") == 0) {
        /* the game window's start-up preparation (rd_vu_rec_early.h), with
           no memory function: the record's own limit (rd_vu_rec_early_ab) */
        rd_vu_record_prepare(NULL);
        printf("early: record %u rows, arena %s\n", rd_vu_record_early_rows(),
               rd_vu_record_early_arena() ? "made" : "not made");
    }
    if (fsr3Asked && !noDevice && !rd_upscale_temporal_supported()) {
        /* a skip only where FSR 3.1 cannot be expected; a build with it on a
           Vulkan 1.2 device that refuses it is a failure */
        const char *notExpected = rd__fsr3_not_expected();
        if (notExpected) {
            printf("skip: --fsr3: %s (FSR 3.1: %s)\n", notExpected, rd_upscale_temporal_why());
            rd_shutdown();
            return 77;
        }
        fprintf(stderr,
                "--fsr3: this build has FSR 3.1 and the device is Vulkan 1.2 or later, but FSR "
                "3.1 is not available (%s)\n",
                rd_upscale_temporal_why());
        rd_shutdown();
        return 1;
    }
    if (overlay) {
        rd_set_present_overlay(overlayTest, NULL);
    }
    if (velocityOn) {
        rd__velocity_set(true); /* the temporal upscaler's switch (rd_velocity.h) */
    }
    if (!noDevice && prevCount && !replayPrev()) {
        rd_shutdown();
        return 1;
    }
    if (lossBisect) {
        if (noDevice) {
            fprintf(stderr, "--loss-bisect needs a device\n");
            return 77;
        }
        if (passA && (drawA || maskMarks)) {
            /* one step of the second level on pass B's draws */
            RdLossStep o;
            char note[400];
            rd_loss_bisect_step(dump, passB, drawA ? drawA : 1u, drawA ? drawB : UINT32_MAX,
                                maskMarks ? 1 : 0, 0, &o);
            static const char *const kStep[] = {"not run", "lost", "clean"};
            rd_draw_note_text(&o.note, note, sizeof(note));
            printf("%s: loss bisect step: %s; pass %u of %u, draws %u..%u of %u%s, %u drawn, in "
                   "%.1f s%s%s\n",
                   dump, kStep[o.result], passB, o.passes, drawA ? drawA : 1u,
                   drawA ? drawB : o.draws, o.draws, maskMarks ? ", marks masked" : "", o.drawn,
                   o.ms / 1000.0, o.line[0] ? ": " : "", o.line);
            printf("%s: loss bisect step: the last draw: %s\n", dump, note);
            rd_shutdown();
            return o.result == RD_BISECT_NOT_RUN ? 1 : 0;
        }
        RdLossBisect b;
        rd_loss_bisect(dump, &b);
        static const char *const kResult[] = {"not run", "lost", "clean"};
        printf("%s: loss bisect: %s; frame %u, %u passes, %u replays in %.1f s%s%s\n", dump,
               kResult[b.result], b.frame, b.passes, b.replays, b.ms / 1000.0,
               b.line[0] ? ": " : "", b.line);
        if (b.next[0]) {
            printf("%s: loss bisect: the replay stopped as %s began\n", dump, b.next);
        }
        if (overlapBefore && b.result == RD_BISECT_CLEAN) {
            RdLossOverlap ov;

            rd_loss_overlap(dump, strcmp(overlapBefore, "-") == 0 ? NULL : overlapBefore, 4u, &ov);
            printf("%s: loss overlap: %s; frames %u and %u, %u replays in %.1f s%s%s\n", dump,
                   kResult[ov.result], ov.beforeFrame, ov.lostFrame, ov.replays, ov.ms / 1000.0,
                   ov.line[0] ? ": " : "", ov.line);
            if (ov.result == RD_BISECT_NOT_RUN) {
                rd_shutdown();
                return 1;
            }
        }
        rd_shutdown();
        return b.result == RD_BISECT_NOT_RUN ? 1 : 0;
    }
    RdFrame pf, f;
    const RdFrame *rf = prepareFrame(dump, &pf, &f);
    if (!rf) {
        return 1;
    }
    {
        /* ICO_RD_SCENE_HOLD=paused: the frame taken as the game's paused one
           (rd_hold.c; the tests' A/B), not the start-up self-tests' frames */
        const char *hold = getenv("ICO_RD_SCENE_HOLD");
        if (hold && strcmp(hold, "paused") == 0) {
            ((RdFrame *)rf)->paused = 1u;
        }
    }
    if (list) {
        RdStateBlock st = rf->startState;
        s_listed = 0;
        bool carried = false;
        rd__layer_plan(rf, (int)rf->keep, false, &carried, &s_layerPlan);
        rd__walk(rf, (int)rf->keep, &st, listCmd, (void *)rf);
        printf("dump: version %u, GS %ux%u, aspect %.4f (%s), visible width %g, cull width %u, "
               "region %s\n",
               info.version, info.gsW, info.gsH, (double)info.aspect,
               aspectName(info.aspect, (char[16]){0}), (double)info.wExact, info.cullW,
               info.region);
        printf("listed %u commands of frame %u (%ux%u, fba/pabe/texa/date per action)\n", s_listed,
               rf->number, rf->gsW, rf->gsH);
        /* the game's F12 line about the water (rd_water.c rd__water_dump_line),
           at this replay's options */
        char water[1536];
        rd__water_dump_line(rf, water, sizeof(water));
        printf("water: %s\n", water);
    }
    for (int k = 0; k < vuRefCount; k++) {
        vuRefDraw(rf, vuRefL[k], vuRefI[k]);
    }
    if (texDir) {
        dumpTextures(texDir);
    }
    if (meshName) {
        listMesh(meshName);
    }
    if (regionStats) {
        regionOpts.mesh = meshName;
        regionFailed = !rd_replay_region(dump, rf, &regionOpts);
    }
    if (crackModel.n) {
        regionFailed = !rd_replay_crack_model(dump, rf, &crackModel) || regionFailed;
    }
    if (sheetW) {
        regionFailed = !rd_replay_sheet_tris(dump, rf, sheetW, sheetH) || regionFailed;
    }
    if (l0W) {
        regionFailed = !rd_replay_l0_fill(dump, rf, l0W, l0H) || regionFailed;
    }
    int rc = 1;
    if (noDevice) {
        rd__frame_free(&f);
        rd__frame_free(&pf);
        rd_shutdown();
        return regionFailed ? 1 : 0;
    }
    if (keysCheck) {
        const int krc = checkKeys(dump, rf);
        rd__frame_free(&f);
        rd__frame_free(&pf);
        rd_shutdown();
        return krc;
    }
    if (passA) {
        rd__replay_set_window_draws(passA, passB, drawA, drawA ? drawB : 0u, maskMarks ? 1 : 0, 0);
    } else if (maskMarks) {
        rd__replay_set_window_draws(1, UINT32_MAX, 0, 0, 1, 0);
    }
    if (presentsN && rf->keep) {
        printf("%s: keep frame: --presents re-shows as the window does; --repeat iterates the keep "
               "loop\n",
               dump);
    }
    if (presentsN && !list) {
        rc = presentsRun(dump, png, &pf, &f, target, ow, oh, want, pw, ph);
        rd__frame_free(&f);
        rd__frame_free(&pf);
        rd_shutdown();
        return rc;
    }
    if (motionSmooth) {
        /* a replay of its own is a tick's first present; its trail is the
           --prev frames' (none without them: the trail starts here) */
        rd__blur_smooth_arm(1, 1, 0.0, 0.0);
        if (!prevCount) {
            printf("note: --motion-blur smooth on one replay holds no trail (give --prev DUMP or "
                   "--interp T PREV --presents N)\n");
        }
    }
    if (occlusion) {
        if (!rhi_occlusion_supported()) {
            fprintf(stderr, "%s: occlusion: not measured: no occlusion queries on %s\n", dump,
                    rhi_backend_kind_name(rhi_backend()));
            rd__frame_free(&f);
            rd__frame_free(&pf);
            rd_shutdown();
            return 77;
        }
        rd__set_screen_merge(false);
        rd__occlusion_arm(0);
    }
    bool replayed;
    if (rd_thread_host_on() && pw != 0 && !passDir && !occlusion && !saveBlended && !tempsDir &&
        !fineCheck && repeatN <= 8) {
        /* --render-thread: the presented picture handed over as the
           window's are (sync: waited), its submit and present on the
           submit thread (rd_submit_thread.h), read back after the drain;
           --repeat's pictures back to back, nothing drained between them */
        rd_replay_holdtick_arm(rf); /* ICO_RD_HOLD_FAKE_TICK (rd_replay_holdtick.c) */
        for (int k = 0; k < repeatN; k++) {
            if (k == repeatN - 1) {
                fsr3DumpArm(dump); /* --fsr3-dump: the last picture's dispatch */
            }
            (void)rd__replay_frame_async(rf, (int)rf->keep, true);
        }
        (void)rd_thread_drain();
        rd_replay_holdtick_end();
        replayed = rd_thread_last_ok();
    } else {
        replayed = true;
        for (int k = 0; k < repeatN && replayed; k++) {
            if (k == repeatN - 1) {
                fsr3DumpArm(dump); /* --fsr3-dump: the last picture's dispatch */
            }
            replayed = rd__replay_frame(rf, (int)rf->keep, pw != 0 && !passDir);
        }
    }
    rd_hold_line(); /* the paused scene's hold, when a picture was taken as paused (rd_hold.c) */
    if (occlusion) {
        /* the counts before anything else recycles a frame slot */
        RdOccResult occ;
        const bool measured = rd__occlusion_take(&occ);
        if (!replayed) {
            fprintf(stderr, "%s: occlusion: the replay failed\n", dump);
        } else if (!printOcclusion(dump, rf, &occ, occlusionOut, occlusionCsv)) {
            occFailed = true; /* the picture still written; the exit says the spec is not */
        } else if (!measured) {
            printf("%s: occlusion: no list-0 draw was measured\n", dump);
        }
        free(occ.cmds);
    }
    if (replayed && skinCheck) {
        if (rhi_backend() != RHI_BACKEND_VULKAN) {
            fprintf(stderr, "%s: skin check: not run: Vulkan only (%s)\n", dump,
                    rhi_backend_kind_name(rhi_backend()));
            rd__frame_free(&f);
            rd__frame_free(&pf);
            rd_shutdown();
            return 77;
        }
        RdSkinSummary sk;
        const int wrong = rd__vu_skin_check_frame(rf, (int)rf->keep, &sk);
        if (wrong < 0) {
            fprintf(stderr, "%s: skin check: a replay failed\n", dump);
            skinFailed = true;
        }
        printf("%s: skin check: %u skinned commands, %u checks, %u wrong (address %u), %u blocks "
               "whose bytes differed (%u changed after the draw), %u of %u box checks with "
               "samples outside; on the wrong ones c1 right %u, c2 right %u (c2 drawn in %u); "
               "reads as: %s; twins: %u read (%u through the draw's own pipeline), %u differ (%u "
               "of them through it); "
               "%u wrong vertices dropped (non-finite); the ring read: c3 right %u (c3 drawn in "
               "%u), ring twins %u read, %u differ from B; %u checks past the probe's rows (%u "
               "boxed over every batch)\n",
               dump, sk.commands, sk.checks, sk.wrong, sk.lastAddr, sk.blocksDiffer,
               sk.rereadDiffer, sk.boxOutside, sk.boxChecks, sk.c1Right, sk.c2Right, sk.c2Run,
               sk.decision[0] ? sk.decision : "every check right", sk.twins, sk.twinsOwn,
               sk.twinsDiffer, sk.twinsDifferOwn, sk.dropped, sk.c3Right, sk.c3Run, sk.ringTwins,
               sk.ringDiffer, sk.past, sk.pastBoxed);
    }
    if (replayed && saveBlended) {
        /* after the replay, as rd_present writes F12's (rd_interp.c
           blendedDumpTake) */
        const bool saved = rd__dump_frame(rf, saveBlended);
        printf("%s: the blended frame (frame %u at alpha %g) %s %s\n", dump, rf->number,
               (double)interpT, saved ? "saved to" : "could not be saved to", saveBlended);
        if (!saved) {
            rd__frame_free(&f);
            rd__frame_free(&pf);
            rd_shutdown();
            return 1;
        }
    }
    if (replayed && tempsDir) {
        /* the frame's temp targets (the water blocks among them), read back
           before anything frees them, as DIR/temp-<n>-<w>x<h>.png */
        for (uint32_t k = 0; k < rf->tempCount; k++) {
            const RdTargetRec *tr = rd__target_rec(rf->tempTargets[k]);
            if (!tr || tr->format == RHI_FMT_R8_UNORM) {
                continue;
            }
            size_t cap = (size_t)tr->tw * tr->th * 4;
            uint8_t *tp = malloc(cap);
            uint32_t tw = 0, th = 0;
            char tn[1024];
            snprintf(tn, sizeof(tn), "%s/temp-%u-%ux%u.png", tempsDir, k, tr->w, tr->h);
            if (tp && rd__read_target((RdTarget){rf->tempTargets[k]}, tp, cap, &tw, &th) &&
                rd_write_png(tn, tp, tw, th, tw * 4, 1)) {
                printf("temp target %u: %ux%u GS, %ux%u texels%s -> %s\n", k, tr->w, tr->h, tw, th,
                       tr->withDepth ? " with depth" : "", tn);
            } else {
                fprintf(stderr, "temp target %u: readback or PNG write failed\n", k);
            }
            free(tp);
        }
    }
    if (fineCheck && (!replayed || rd_replay_fine_check() != 0)) {
        fineFailed = true; /* the pictures still written; the exit says the levels are not */
    }
    if (replayed && velocityOn && !velocityReport(dump, rf, velocityPng)) {
        velFailed = true;
    }
    if (replayed && fsr3Dump && !fsr3DumpFinish(dump)) {
        fsr3Failed = true;
    }
    if (passA) {
        RdReplayWindowStats ws;
        rd__replay_window_stats(&ws);
        printf("%s: passes %u-%u of the %u begun%s; %u draws in pass %u\n", dump, passA, passB,
               ws.passes, ws.stopped ? " (the walk stopped after the window)" : "", ws.lastDraws,
               passB);
        if (drawA) {
            char note[400];
            RdDrawNote n;
            rd__replay_window_note(&n);
            rd_draw_note_text(&n, note, sizeof(note));
            printf("%s: draws %u-%u of pass %u: %u drawn; the last: %s\n", dump, drawA, drawB,
                   passB, ws.drawn, note);
        }
        rd__replay_set_window(0, 0);
    } else if (maskMarks) {
        rd__replay_set_window(0, 0);
    }
    if (replayed && stats) {
        /* the record rd__perf_end just closed (rd_perf_pop hands it out only
         * once its timestamps are in, RHI_FRAMES_IN_FLIGHT replays later) */
        const RdPerfRecord *pr = &g_rdPerf;
        printf("%s: stats: %u draws, %u passes, %u bind groups (%u uniform, %u texture), %u bind "
               "group binds, %u pipeline binds, %llu ring bytes, %u barriers, %u copies, %u "
               "dispatches; screen prims %u draws merged into %u\n",
               dump, pr->draws, pr->renderPasses, pr->bindGroups, pr->uniformGroups,
               pr->textureGroups, pr->bindGroupBinds, pr->pipelineBinds,
               (unsigned long long)pr->uploadBytes, pr->barriers, pr->copies, pr->dispatches,
               pr->screenCmds, pr->screenDraws);
        /* the passes begun as VkRenderPass objects (Vulkan under a driver row
         * of rhi_pass_row.h: every pass the row begins; 0 elsewhere) */
        printf("%s: stats: render passes: %u begun, %u as VkRenderPass objects\n", dump,
               pr->renderPasses, pr->passObjects);
        /* the two-pass blend's draws (no dual-source blending,
         * rd__expand_no_dual; rd_perf_hooks.c) and the pipelines made so
         * far: what the draw pattern gate pins a device profile by */
        printf("%s: stats: two-pass blend: %u draws drawn twice (%u VU triangles), %u through "
               "the colour pass alone\n",
               dump, pr->noDualPairs, pr->noDualTris, pr->noDualColour);
        printf("%s: stats: pipelines: %u made this run\n", dump, rd_pipeline_count());
        printf("%s: stats: bind cache: %u pipeline, %u bind group and %u state repeats skipped\n",
               dump, pr->pipelineBindsSkipped, pr->bindGroupBindsSkipped, pr->stateSetsSkipped);
        {
            /* the driver's recording time on the recording thread
               (rd_drv_share.h): the run's timed pictures so far (Vulkan) */
            RhiStats now, none;
            rhi_get_stats(&now);
            memset(&none, 0, sizeof(none));
            RdDrvSums drv;
            rd_drv_sums_of(&drv, &now, &none);
            char words[768];
            if (rd_drv_words(words, sizeof(words), &drv)) {
                printf("%s: stats: %s\n", dump, words);
            }
        }
        /* the attachment bytes the passes asked for (rhi_traffic.c, the
         * 10 s perf scene line's figures for one picture): a dump A/B's MB */
        printf("%s: stats: traffic: colour %.2f MB loaded %.2f MB stored, depth and stencil "
               "%.2f/%.2f MB loaded/stored, %.2f MB cleared, %.2f MB copied (each copy counted "
               "once: as many MB read as written), %u passes (%u with an attachment of no known "
               "format, at 4 bytes a texel)\n",
               dump, (double)pr->colorLoadBytes / 1048576.0,
               (double)pr->colorStoreBytes / 1048576.0, (double)pr->depthLoadBytes / 1048576.0,
               (double)pr->depthStoreBytes / 1048576.0, (double)pr->clearBytes / 1048576.0,
               (double)pr->copyBytes / 1048576.0, pr->renderPasses, pr->passUntracked);
        if (pr->backendWriteBytes) {
            printf("%s: stats: %s %llu bytes to the GPU\n", dump,
                   rhi_backend() == RHI_BACKEND_OPENGL_ES
                       ? "OpenGL ES's replacements uploaded" /* port/rhi/gl/gl_es_fall.c */
                       : "Direct3D 11 submits wrote",
                   (unsigned long long)pr->backendWriteBytes);
        }
        printf("%s: stats: %u destination-read draws, %u storage passes, %u pass switches for the "
               "exact blend; glow %u passes; snapshots %u copied, %u swapped; %u draws resampled "
               "above 1x\n",
               dump, pr->dstDraws, pr->storagePasses, pr->dstSwitches, pr->glowPasses,
               pr->snapshots, pr->snapSwaps, pr->a1xDraws);
        /* the GS-level textures' two filters and the UINT view's blur sprites
         * (RdPerfRecord.texaDraws, gridDraws, uintDraws) */
        printf("%s: stats: texa draws %u (TEXA per texel), %u GS-level draws on the GS's grid; "
               "%u staticBlur sprites through the UINT views\n",
               dump, pr->texaDraws, pr->gridDraws, pr->uintDraws);
        /* the dynamic state (rd_pipeline.c rd__set_pipeline): the depth and
         * blend commands the binds above needed, none where every state is
         * static; of them the blend equations for draws without blending
         * and those that replaced a dual-source one (vk_cmd.c
         * vkr_flush_dynamic, issues 146 and 154) */
        printf("%s: stats: %u dynamic state sets (dynamic depth %s, blend %s) (%u for draws "
               "without blending, %u of them replacing a dual-source one)\n",
               dump, pr->dynamicSets, g_rd.dynDepth ? "on" : "off", g_rd.dynBlend ? "on" : "off",
               pr->blendEqOffSets, pr->dualLeftovers);
        /* the present's box reduces (rd_present.c): the downsample to the
         * GS size (--downsample) and the reduce to the window's box */
        uint32_t rdn[4], rwn[4];
        if (pw && rd__last_present_reduce(rdn, rwn)) {
            char dn[64] = "off", wn[64] = "off";
            if (rdn[2]) {
                snprintf(dn, sizeof(dn), "%ux%u -> %ux%u", rdn[0], rdn[1], rdn[2], rdn[3]);
            }
            if (rwn[2]) {
                snprintf(wn, sizeof(wn), "%ux%u -> %ux%u", rwn[0], rwn[1], rwn[2], rwn[3]);
            }
            printf("%s: stats: present: downsample %s, window reduce %s\n", dump, dn, wn);
        }
        /* Upscaling: FSR 1.0 (--fsr1; rd_fsr1.c): the source EASU read and the box */
        uint32_t fsr[4];
        if (pw && s.upscale) {
            if (rd__last_present_fsr1(fsr)) {
                printf("%s: stats: present: fsr1 %ux%u -> %ux%u\n", dump, fsr[0], fsr[1], fsr[2],
                       fsr[3]);
            } else {
                printf("%s: stats: present: fsr1 off\n", dump);
            }
        }
        /* the scene's jitter (--jitter, [dev] jitter_test; rd_jitter.h): the
         * frame groups of the scene-class passes it moved */
        float jit[2];
        if (rd__frame_jitter_get(jit)) {
            printf("%s: stats: jitter %.4g, %.4g: %u frame groups\n", dump, (double)jit[0],
                   (double)jit[1], rd__frame_jitter_groups());
        } else {
            printf("%s: stats: jitter off\n", dump);
        }
        /* the upscale point (--upscale-test; rd_upscale.h) */
        if (rd__upscale_point_on()) {
            const RdUpscaleStats *us = rd__upscale_stats();
            float dx, dy;
            rd__display_scale(&dx, &dy);
            printf("%s: stats: upscale point: SCENE %ux%u -> UPSCALED %ux%u (render scale %gx%g, "
                   "display scale %gx%g), markers %u, dispatched %u, refused %u, reductions "
                   "remapped %u, edge guard %u columns %u rows, jittered presents %u; resets %u "
                   "(first %u, size %u, cut %u, keep run %u, camera %u, forgotten %u); display "
                   "layer %s: frames %u (draws %u, textured %u), keep frames held %u (keep copies "
                   "%u, no keep sprite %u), begun after a scene-class command %u, pre-upscale "
                   "reductions %u (read as DISPLAY by %u), refused %u\n",
                   dump, us->colorW, us->colorH, us->outW, us->outH, (double)g_rd.sceneSx,
                   (double)g_rd.sceneSy, (double)dx, (double)dy, us->points, us->dispatched,
                   us->refused, us->remapped, us->guardCols, us->guardRows, us->jittered,
                   us->resets, us->resetsBy[RD_UPSCALE_RESET_FIRST],
                   us->resetsBy[RD_UPSCALE_RESET_SIZE], us->resetsBy[RD_UPSCALE_RESET_CUT],
                   us->resetsBy[RD_UPSCALE_RESET_KEEP], us->resetsBy[RD_UPSCALE_RESET_CAMERA],
                   us->resetsBy[RD_UPSCALE_RESET_FORGOTTEN], rd__layer_on() ? "on" : "off",
                   us->layerFrames, us->layerDraws, us->layerTextured, us->keepHeld, us->keepCopies,
                   us->keepNoSprite, us->layerLate, us->preReductions, us->preLent,
                   us->layerRefused);
        } else {
            printf("%s: stats: upscale point off\n", dump);
        }
        /* FSR 3.1 (--fsr3; rd_fsr3.c): the dispatches that ran, the
         * contexts, the validation layer's errors so far (Vulkan) */
        if (s.upscale == RD_UPSCALE_FSR3) {
            const RdFsr3Stats *fs = rd__fsr3_stats();
            const uint32_t verr =
                rhi_backend() == RHI_BACKEND_VULKAN ? rhi_vk_validation_error_count() : 0u;
            if (rd__upscale_by_fsr3() || fs->dispatched) {
                printf("%s: stats: upscale: fsr3 ran %u presents (context render %ux%u -> "
                       "display %ux%u, phase count %d, made %u, refused %u, failed %u, resets "
                       "%u, FidelityFX %s, GPU memory %.1f MB, %u FidelityFX messages), "
                       "validation errors %u\n",
                       dump, fs->dispatched, fs->renderW, fs->renderH, fs->displayW, fs->displayH,
                       (int)fs->phases, fs->made, fs->refused, fs->failed, fs->resets,
                       fs->version[0] ? fs->version : "-", fs->memoryMb, fs->messages, verr);
            } else {
                printf("%s: stats: upscale: fsr3 off (%s)\n", dump,
                       rd_upscale_temporal_why()[0] ? rd_upscale_temporal_why() : "not in force");
            }
        }
        /* the tiler passes (rd_replay.c: DATE through the stencil bit, the
         * fog's local read, the blur pairs folded) */
        printf("%s: stats: DATE snapshots %u, DATE stencil draws %u (%u setups); fog local draws "
               "%u (fog path %s); blur pairs folded %u\n",
               dump, pr->dateSnapshots, pr->dateStencilDraws, pr->dateStencilTakes,
               pr->fogLocalDraws, rd__fog_path_name(g_rd.fogPath), pr->blurFolds);
        /* DATE's passes without the depth and the snapshots by why
         * (rd_date_cut.c; rd_date_cut_ab reads this line) */
        printf("%s: stats: DATE cut %s: %u passes begun without the depth (%u draws, %u runs, "
               "%.2f MB of depth and stencil each way at most), %u begun again with it, %u draws "
               "kept it; snapshots taken: %s %u, %s %u, %s %u, %s %u, %s %u; reused %u\n",
               dump, rd__date_cut_on() ? "on" : "off", pr->dateCutPasses, pr->dateCutDraws,
               pr->dateCutRuns, (double)pr->dateCutTexels * 5.0 / 1048576.0, pr->dateCutAgain,
               pr->dateCutKept, rd__date_retake_word(RD_DATE_RETAKE_FIRST),
               pr->dateRetakeWhy[RD_DATE_RETAKE_FIRST], rd__date_retake_word(RD_DATE_RETAKE_TARGET),
               pr->dateRetakeWhy[RD_DATE_RETAKE_TARGET],
               rd__date_retake_word(RD_DATE_RETAKE_WRITTEN),
               pr->dateRetakeWhy[RD_DATE_RETAKE_WRITTEN], rd__date_retake_word(RD_DATE_RETAKE_AREA),
               pr->dateRetakeWhy[RD_DATE_RETAKE_AREA], rd__date_retake_word(RD_DATE_RETAKE_TOUCHED),
               pr->dateRetakeWhy[RD_DATE_RETAKE_TOUCHED], pr->dateSnapReused);
        /* the shadow count's resolves (rd_replay.c doShadowResolve), the
         * one draw's pass and the count target's colour passes the store
         * plan left neither loaded nor stored (rd_store_plan.c) */
        printf("%s: stats: shadow count: %u in one draw, %u in seven draws (profile %s), %u in "
               "the MSAA epoch",
               dump, pr->shadowOne, pr->shadowSeven,
               g_rd.profile.shadowOne ? "one draw" : "seven draws", rd__msaa_shadow_counts());
        if (pr->shadowOne) {
            const double mb = 1.0 / 1048576.0;
            printf("; the one draw's pass: colour %ux%u not loaded, stored (%.1f MB), no depth "
                   "attachment; the stencil read as a texture, %ux%u (%.1f MB), %s",
                   pr->shadowOneW, pr->shadowOneH,
                   (double)pr->shadowOneW * pr->shadowOneH * 4.0 * mb, pr->shadowReadW,
                   pr->shadowReadH, (double)pr->shadowReadW * pr->shadowReadH * mb,
                   pr->shadowGathered == pr->shadowOne ? "four texels a gather" : "a texel a load");
        }
        printf("; the count target's colour neither loaded nor stored in %u passes",
               pr->shadowColorDropped);
        if (pr->shadowColorDropped) {
            printf(" (%ux%u, %.1f MB each way)", pr->shadowColorW, pr->shadowColorH,
                   (double)pr->shadowColorW * pr->shadowColorH * 4.0 / 1048576.0);
        }
        printf("\n");
        /* the store plan (rd_replay.c storePlanScan): the depth stores (and
         * loads) dropped where no later command touches the depth */
        printf("%s: stats: stores: %u depth and %u colour stores dropped a replay of %u passes "
               "(%u with a depth; store plan %s)\n",
               dump, pr->storeDepthDropped, pr->storeColorDropped, pr->storePasses,
               pr->storeDepthPasses,
               pr->storePlanMode == 2   ? "all"
               : pr->storePlanMode == 1 ? "on"
                                        : "off");
        {
            char sc[512]; /* the stencil outside the shadow window (rd_stencil_selftest.c) */
            rd__stencil_cut_stats(pr, sc, sizeof sc);
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_box_stats(pr, sc, sizeof sc); /* rd_shadow_box.c */
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_box_clip_stats(sc, sizeof sc); /* the triangles clipped */
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_tile_stats(pr, sc, sizeof sc); /* rd_shadow_tile.c */
            printf("%s: stats: %s\n", dump, sc);
            rd__no_volume_stats(pr, sc, sizeof sc); /* rd_no_volume.c */
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_fine_stats(pr, sc, sizeof sc); /* rd_shadowres.c */
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_fine_drawn(pr, sc, sizeof sc);
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_fine_tent_stats(pr, sc, sizeof sc); /* the tent's forms */
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_fine_step_stats(pr, sc, sizeof sc); /* the first step's form */
            printf("%s: stats: %s\n", dump, sc);
            rd__shadow_count_stats(pr, sc, sizeof sc); /* rd_shadow_count.c */
            printf("%s: stats: %s\n", dump, sc);
        }
        /* a cleared source read as its colour (rd_const_read.c) */
        printf("%s: stats: constant reads %s: %u sprites drawn in a cleared source's colour, %u "
               "target reads kept (the source drawn since its clear, or not cleared this "
               "replay)\n",
               dump, rd__const_reads_on() ? "on" : "off", pr->constReads, pr->constKept);
        /* the fades fold (rd_fades_fold.c) */
        printf("%s: stats: fades fold %s: %u sprites folded into the reduction\n", dump,
               rd__fades_fold_on() ? "on" : "off", pr->fadesFolded);
        /* the present from SCENE (rd_present_scene.c): the reduction not
           drawn, the present reading SCENE, DISPLAY drawn on demand */
        printf("%s: stats: present from SCENE %s: %u reductions not drawn, %u presents from "
               "SCENE, %u kept%s%s%s, %u drawn on demand%s%s%s\n",
               dump, rd__present_scene_on() ? "on" : "off", pr->presentSceneSkipped,
               pr->presentSceneShown, pr->presentSceneKept, pr->presentSceneKept ? " (" : "",
               pr->presentSceneKept ? rd__present_scene_why_text((int)pr->presentSceneWhy) : "",
               pr->presentSceneKept ? ")" : "", pr->presentSceneDrawn,
               pr->presentSceneDrawn ? " (" : "",
               pr->presentSceneDrawn ? rd__present_scene_why_text((int)pr->presentSceneDrawWhy)
                                     : "",
               pr->presentSceneDrawn ? ")" : "");
        /* the glow's mask computed in its reduction (rd_glow_fold.c) */
        printf("%s: stats: glow: WORK2 fold %s: %u folded (%u reading the sun's fans' WORK2), %u "
               "kept%s%s%s\n",
               dump, rd__glow_fold_on() ? "on" : "off", pr->glowFolded, pr->glowFoldRead,
               pr->glowKept, pr->glowKept ? " (" : "",
               pr->glowKept ? rd_glow_fold_why_text(pr->glowWhy) : "", pr->glowKept ? ")" : "");
        /* the glow drawn only where it can add light (rd_glow_light.c) */
        {
            const uint64_t lzn[4] = {
                (pr->glowLightLazyWhich >> 0) & 1u, (pr->glowLightLazyWhich >> 1) & 1u,
                (pr->glowLightLazyWhich >> 2) & 1u, (pr->glowLightLazyWhich >> 3) & 1u};
            char lz[160];
            rd__glow_light_lazy_text(lz, sizeof(lz), lzn);
            printf("%s: stats: glow: light plan %s: %s%s%s%s; %u passes in the chain, lazy "
                   "clears drawn: %s\n",
                   dump, rd__glow_light_on() ? "on" : "off", rd_glow_light_text(pr->glowLight),
                   pr->glowLight == RD_GLOW_LIGHT_WHOLE ? " (" : "",
                   pr->glowLight == RD_GLOW_LIGHT_WHOLE ? rd_glow_light_why_text(pr->glowLightWhy)
                                                        : "",
                   pr->glowLight == RD_GLOW_LIGHT_WHOLE ? ")" : "", pr->glowLightPasses, lz);
        }
        /* the late passes on SCENE (rd_late_pass.c) */
        printf("%s: stats: late pass %s: %u crack fills held into a paste pass (%u the glow's; "
               "%.2f MB of colour not loaded and as many not stored), %u drawn early in a pass "
               "of their own%s%s%s; %u glow pastes in the aura's paste pass (%.2f MB of colour "
               "not loaded and as many not stored), %u drawn early; %u list 11 draws joined the "
               "open pass without SCENE's depth (%u passes not begun, %.2f MB of colour at most "
               "each way); %u draws more for the border's blocks; %u fills not held (no paste "
               "in the frame takes them)\n",
               dump, rd__late_pass_bits_text(rd__late_pass_bits()), pr->latePassHeld,
               pr->latePassGlowHeld, (double)pr->latePassTexels * 4.0 / 1048576.0,
               pr->latePassFlushed, pr->latePassFlushed ? " (" : "",
               pr->latePassFlushed ? rd__late_pass_why_text((int)pr->latePassWhy) : "",
               pr->latePassFlushed ? ")" : "", pr->latePassDeferred,
               (double)pr->latePassDeferTexels * 4.0 / 1048576.0, pr->latePassDeferEarly,
               pr->latePassJoined, pr->latePassJoinPasses,
               (double)pr->latePassJoinTexels * 4.0 / 1048576.0, pr->latePassBlockDraws,
               pr->latePassNoLand);
        /* the lamps' glow for less (rd_lamps.c): the lamps' pass on WORK2
         * with an area and the bytes it saved against the whole pass, or
         * why it was whole; WORK2_PAD's bands left lazy (and its size) */
        {
            const char *tw = NULL;
            (void)rd__lamps_test_state(&tw);
            const RdTargetRec *w2 = rd__target_rec(rd_target(RD_TARGET_WORK2).id);
            const RdTargetRec *pad = rd__target_rec(rd_target(RD_TARGET_WORK2_PAD).id);
            const RdTargetRec *w0 = rd__target_rec(rd_target(RD_TARGET_WORK0).id);
            const char *f4w = NULL;
            (void)rd__blur_fold4_test_state(&f4w);
            printf("%s: stats: lamps %s (self-test %s): %u passes with the lamps' area (%ux%u at "
                   "%d,%d of %ux%u: %u of %u texels; %u bytes not cleared, %u colour bytes not "
                   "stored, %u depth bytes not loaded, %u not stored), %u whole%s%s%s; %u bands "
                   "left lazy (WORK2_PAD %ux%u); %u WORK0 alpha sprites owed (WORK0 %ux%u); %u "
                   "passes of two blur pairs (fold of two pairs %s, self-test %s)%s%s%s%s\n",
                   dump, rd__lamps_bits_text(rd__lamps_bits()), tw, pr->lampsAreas, pr->lampsAreaW,
                   pr->lampsAreaH, pr->lampsAreaX, pr->lampsAreaY, w2 ? w2->tw : 0u,
                   w2 ? w2->th : 0u, pr->lampsAreaTexels, pr->lampsTexels, pr->lampsSavedClear,
                   pr->lampsSavedColorStore, pr->lampsSavedDepthLoad, pr->lampsSavedDepthStore,
                   pr->lampsWhole, pr->lampsWhole ? " (" : "",
                   pr->lampsWhole ? rd__lamps_why_text((int)pr->lampsWhy) : "",
                   pr->lampsWhole ? ")" : "", pr->lampsPads, pad ? pad->tw : 0u, pad ? pad->th : 0u,
                   pr->lampsOwed, w0 ? w0->tw : 0u, w0 ? w0->th : 0u, pr->lampsFold4,
                   (rd__lamps_bits() & RD_LAMPS_FOLD4) ? "on" : "off", f4w,
                   pr->lampsFold4Why ? "; a pair alone: " : "",
                   pr->lampsFold4Why ? rd__lamps_f4_why_text((int)pr->lampsFold4Why) : "",
                   pr->lampsBoxWhy ? "; a lamp's box not known: " : "",
                   pr->lampsBoxWhy ? rd__lamps_box_why_text((int)pr->lampsBoxWhy) : "");
            uint64_t bp = 0, bk = 0, bc = 0;
            rd__lamps_box_counts(&bp, &bk, &bc);
            printf("%s: stats: lamps boxes: every lamp's box known in %llu of %llu lamps "
                   "pictures (%llu with a lamp behind the eye, its box from its triangles "
                   "clipped at WORK2's edges)\n",
                   dump, (unsigned long long)bk, (unsigned long long)bp, (unsigned long long)bc);
        }
        /* the lamps' glow at the GS frame's size above 1x (rd_lamps.h
         * RD_LAMPS_LOWRES): the run's draws into WORK2 on its own depth, the
         * fills of that depth from SCENE's, the draws that went without one */
        {
            uint64_t ld = 0, lf = 0, lx = 0;
            rd__lamps_lowres_counts(&ld, &lf, &lx);
            const RdTargetRec *w2 = rd__target_rec(rd_target(RD_TARGET_WORK2).id);
            const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
            uint64_t mp = 0, ms1 = 0;
            rd__lamps_ms_counts(&mp, &ms1);
            printf("%s: stats: lamps lowres %s: WORK2 %ux%u under SCENE %ux%u, %llu draws into "
                   "WORK2 on its own depth, %llu depth fills, %llu draws without a depth; "
                   "lowresms %s: %llu passes with 4 samples resolved in the pass, %llu "
                   "single-sampled\n",
                   dump, rd__lamps_lowres_on() ? "on" : "off", w2 ? w2->tw : 0u, w2 ? w2->th : 0u,
                   sc ? sc->tw : 0u, sc ? sc->th : 0u, (unsigned long long)ld,
                   (unsigned long long)lf, (unsigned long long)lx,
                   rd__lamps_lowres_ms() ? "on" : "off", (unsigned long long)mp,
                   (unsigned long long)ms1);
        }
        /* the crack fill in the paste's pass (rd_lamps.h RD_LAMPS_FILLPASTE) */
        {
            uint64_t fl = 0, ff = 0;
            rd__lamps_fillpaste_counts(&fl, &ff);
            printf("%s: stats: lamps fillpaste %s: %llu crack fills drawn in the paste's pass by "
                   "the swap, %llu flushed before a paste\n",
                   dump, rd__lamps_fillpaste_on() ? "on" : "off", (unsigned long long)fl,
                   (unsigned long long)ff);
        }
        /* the glow's blur pairs in two passes (rd_glow_blur.c): this
         * replay's chain drawn so (1) or not (0) and its pairs, why not;
         * the run's chains, pairs and chains drawn as recorded */
        {
            uint64_t gc = 0, gp = 0, gr = 0;
            int gw = 0, rw = 0;
            uint32_t rc1 = 0, rp = 0;
            rd__glow_blur_counts(&gc, &gp, &gr, &gw);
            rd__glow_blur_replay(&rc1, &rp, &rw);
            printf("%s: stats: glow blur %s: %u chains in two passes (%u pairs)%s%s; the run: "
                   "%llu chains in two passes (%llu pairs), %llu drawn as recorded\n",
                   dump, rd__glow_blur_on() ? "on" : "off", rc1, rp,
                   rw ? ", drawn as recorded: " : "", rw ? rd__glow_blur_why_text(rw) : "",
                   (unsigned long long)gc, (unsigned long long)gp, (unsigned long long)gr);
        }
        /* the glow's paste by its own entry (rd_paste_spec.c): this replay's
         * premultiplied adds drawn by fx_paste_ps of those seen; the run's,
         * and the last reason one kept fx_frame_ps */
        {
            uint64_t pt = 0, ps = 0;
            int pw = 0;
            uint32_t rt = 0, rs = 0;
            const char *ptw = NULL;
            rd__paste_spec_counts(&pt, &ps, &pw);
            rd__paste_spec_replay(&rt, &rs);
            (void)rd__paste_spec_test_state(&ptw);
            printf("%s: stats: paste spec %s (self-test %s): %u pastes by fx_paste_ps of %u; the "
                   "run: %llu of %llu%s%s\n",
                   dump, rd__paste_spec_on() ? "on" : "off", ptw, rt, rs, (unsigned long long)pt,
                   (unsigned long long)ps, pt < ps ? ", last kept on fx_frame_ps: " : "",
                   pt < ps ? rd__paste_spec_why_text(pw) : "");
        }
        /* the reduction by its own entry at scale 1 (rd_reduce_spec.c): this
         * replay's reductions drawn by fx_reduce_ps of those seen; the run's,
         * and the last reason one kept fx_sprite_ps */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__reduce_spec_counts(&qt, &qs, &qw);
            rd__reduce_spec_replay(&rt, &rs);
            (void)rd__reduce_spec_test_state(&qtw);
            printf("%s: stats: reduce spec %s (self-test %s): %u reductions by fx_reduce_ps of %u; "
                   "the run: %llu of %llu%s%s\n",
                   dump, rd__reduce_spec_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                   (unsigned long long)qs, qt < qs ? ", last kept on fx_sprite_ps: " : "",
                   qt < qs ? rd__reduce_spec_why_text(qw) : "");
        }
        /* the reduction above 1x by its own entry (rd_reduce_hw.c) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__reduce_hw_counts(&qt, &qs, &qw);
            rd__reduce_hw_replay(&rt, &rs);
            (void)rd__reduce_hw_test_state(&qtw);
            printf("%s: stats: reduce hw %s (self-test %s): %u reductions above 1x by "
                   "sprite_reduce_ps of %u; the run: %llu of %llu%s%s\n",
                   dump, rd__reduce_hw_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                   (unsigned long long)qs, qt < qs ? ", last kept on sprite_ps: " : "",
                   qt < qs ? rd__reduce_hw_why_text(qw) : "");
        }
        /* the motion blur by its own entry (rd_mblur_spec.c), and the swaps'
         * passes left unloaded (rd_replay.c blurSwapTarget) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__mblur_spec_counts(&qt, &qs, &qw);
            rd__mblur_spec_replay(&rt, &rs);
            (void)rd__mblur_spec_test_state(&qtw);
            printf("%s: stats: mblur spec %s (self-test %s): %u motion blurs by fx_mblur_ps of "
                   "%u; the run: %llu of %llu%s%s; %llu passes after a swap not loaded\n",
                   dump, rd__mblur_spec_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                   (unsigned long long)qs, qt < qs ? ", last kept on fx_sprite_ps: " : "",
                   qt < qs ? rd__mblur_spec_why_text(qw) : "",
                   (unsigned long long)rd__swap_loads_cut());
        }
        /* the motion blur's forms (rd_mblur_forms.c) */
        {
            uint64_t fd = 0, fs = 0, f2 = 0, f1 = 0;
            uint32_t rd = 0, rs = 0;
            const char *w0 = NULL, *w2 = NULL, *w1 = NULL;
            rd__mblur_forms_counts(&fd, &fs, &f2, &f1);
            rd__mblur_forms_replay(&rd, &rs);
            (void)rd__mblur_forms_test_state(RD_MBF_DIRECT, &w0);
            (void)rd__mblur_forms_test_state(RD_MBF_TWO, &w2);
            (void)rd__mblur_forms_test_state(RD_MBF_ONE, &w1);
            printf("%s: stats: mblur forms direct %s (self-test %s), two taps %s (self-test %s), "
                   "one tap %s (self-test %s): %u motion blurs by fx_mblur_forms_ps of %u; the "
                   "run: %llu of %llu, %llu with two taps, %llu with one\n",
                   dump, rd__mblur_forms_on(RD_MBF_DIRECT) ? "on" : "off", w0,
                   rd__mblur_forms_on(RD_MBF_TWO) ? "on" : "off", w2,
                   rd__mblur_forms_on(RD_MBF_ONE) ? "on" : "off", w1, rd, rs,
                   (unsigned long long)fd, (unsigned long long)fs, (unsigned long long)f2,
                   (unsigned long long)f1);
            char gt[320];
            rd__mblur_gather_text(gt, sizeof(gt)); /* its three gathers (rd_mblur_gather.c) */
            printf("%s: stats: %s\n", dump, gt);
        }
        /* the alpha-test splits and the depth-first form (rd_zfirst.c) */
        {
            char zt[640];
            (void)rd__zf_stats_text(zt, sizeof(zt));
            printf("%s: stats: %s\n", dump, zt);
            (void)rd__f2b_stats_text(zt, sizeof(zt)); /* rd_f2b.c */
            printf("%s: stats: %s\n", dump, zt);
        }
        /* list 0's no-planes passes by lean entries (rd_vu_lean.c) */
        {
            char vl[1024];
            (void)rd__vl_stats_text(vl, sizeof(vl));
            printf("%s: stats: %s\n", dump, vl);
            (void)rd__vpm_stats_text(vl, sizeof(vl)); /* rd_vu_pm.c */
            printf("%s: stats: %s\n", dump, vl);
            (void)rd__vez_stats_text(vl, sizeof(vl)); /* rd_vu_early.c */
            printf("%s: stats: %s\n", dump, vl);
            (void)rd__zc_stats_text(vl, sizeof(vl)); /* rd_zero_cut.c */
            printf("%s: stats: %s\n", dump, vl);
            (void)rd__sadd_stats_text(vl, sizeof(vl)); /* rd_sheet_add.c */
            printf("%s: stats: %s\n", dump, vl);
            (void)rd__fold_dead_stats_text(vl, sizeof(vl)); /* rd_fold_dead.c */
            printf("%s: stats: %s\n", dump, vl);
            (void)rd__sadd_plan_text(vl, sizeof(vl));
            printf("%s: stats: %s\n", dump, vl);
        }
        /* the softening's composite by the lean sprite entry (rd_soft_hw.c) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__soft_hw_counts(&qt, &qs, &qw);
            rd__soft_hw_replay(&rt, &rs);
            (void)rd__soft_hw_test_state(&qtw);
            printf("%s: stats: soft hw %s (self-test %s): %u softening composites by "
                   "sprite_reduce_ps of %u; the run: %llu of %llu%s%s\n",
                   dump, rd__soft_hw_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                   (unsigned long long)qs, qt < qs ? ", last kept on sprite_ps: " : "",
                   qt < qs ? rd__soft_hw_why_text(qw) : "");
        }
        /* an untextured screen draw (the pause menu's dim) by its own entry
         * (rd_flat_hw.c) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__flat_hw_counts(&qt, &qs, &qw);
            rd__flat_hw_replay(&rt, &rs);
            (void)rd__flat_hw_test_state(&qtw);
            printf("%s: stats: flat hw %s (self-test %s): %u untextured screen draws by "
                   "sprite_flat_ps of %u, %u of them with a Z write or a part mask; the run: "
                   "%llu of %llu%s%s\n",
                   dump, rd__flat_hw_on() ? "on" : "off", qtw, rt, rs, rd__flat_hw_replay_ext(),
                   (unsigned long long)qt, (unsigned long long)qs,
                   qt < qs ? ", last kept on sprite_ps: " : "",
                   qt < qs ? rd__flat_hw_why_text(qw) : "");
        }
        /* the glow's mask by its own entry (rd_mask_spec.c) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__mask_spec_counts(&qt, &qs, &qw);
            rd__mask_spec_replay(&rt, &rs);
            (void)rd__mask_spec_test_state(&qtw);
            printf("%s: stats: mask spec %s (self-test %s): %u glow masks by fx_mask_ps of %u; "
                   "the run: %llu of %llu%s%s\n",
                   dump, rd__mask_spec_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                   (unsigned long long)qs, qt < qs ? ", last kept on fx_frame_ps: " : "",
                   qt < qs ? rd__mask_spec_why_text(qw) : "");
        }
        /* a screen draw above 1x by its own entry (rd_a1x_hw.c) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__a1x_hw_counts(&qt, &qs, &qw);
            rd__a1x_hw_replay(&rt, &rs);
            (void)rd__a1x_hw_test_state(&qtw);
            printf(
                "%s: stats: a1x hw %s (self-test %s): %u screen draws above 1x by sprite_a1x_ps of %u; "
                "the run: %llu of %llu%s%s\n",
                dump, rd__a1x_hw_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                (unsigned long long)qs, qt < qs ? ", last kept on sprite_ps: " : "",
                qt < qs ? rd__a1x_hw_why_text(qw) : "");
        }
        /* a blur sprite without a blend by its own entry (rd_fx_plain.c) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__fx_plain_counts(&qt, &qs, &qw);
            rd__fx_plain_replay(&rt, &rs);
            (void)rd__fx_plain_test_state(&qtw);
            printf(
                "%s: stats: fx plain %s (self-test %s): %u sprites without a blend by fx_plain_ps of %u; "
                "the run: %llu of %llu%s%s\n",
                dump, rd__fx_plain_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                (unsigned long long)qs, qt < qs ? ", last kept on fx_sprite_ps: " : "",
                qt < qs ? rd__fx_plain_why_text(qw) : "");
        }
        /* a blended blur sprite with its destination read by its own entry
         * (rd_fx_blend.c) */
        {
            uint64_t qt = 0, qs = 0;
            int qw = 0;
            uint32_t rt = 0, rs = 0;
            const char *qtw = NULL;
            rd__fx_blend_counts(&qt, &qs, &qw);
            rd__fx_blend_replay(&rt, &rs);
            (void)rd__fx_blend_test_state(&qtw);
            printf(
                "%s: stats: fx blend %s (self-test %s): %u blended sprites by fx_blend_ps of %u; "
                "the run: %llu of %llu%s%s\n",
                dump, rd__fx_blend_on() ? "on" : "off", qtw, rt, rs, (unsigned long long)qt,
                (unsigned long long)qs, qt < qs ? ", last kept on fx_sprite_ps: " : "",
                qt < qs ? rd__fx_blend_why_text(qw) : "");
        }
        /* the glow's reduction at fixed taps (rd_fx_box.c): the run's */
        {
            uint64_t bt = 0, bs = 0, bi = 0, br = 0;
            int bw = 0;
            const char *btw = NULL;
            rd__fx_box_counts(&bt, &bs, &bi, &br, &bw);
            (void)rd__fx_box_test_state(&btw);
            printf("%s: stats: fx box %s (self-test %s): %llu glow reductions at fixed taps of "
                   "%llu by fx_plain_ps, %llu texels by fx_box9x13_ps, %llu beside them%s%s\n",
                   dump, rd__fx_box_on() ? "on" : "off", btw, (unsigned long long)bt,
                   (unsigned long long)bs, (unsigned long long)bi, (unsigned long long)br,
                   bt < bs ? "; last kept whole: " : "", bt < bs ? rd__fx_box_why_text(bw) : "");
        }
        /* the straight-line entries (rd_fx_straight.c): the run's, a line
         * an entry */
        for (int e = 0; e < RD_FXS_COUNT; e++) {
            char ft[640];
            rd__fx_straight_text(e, ft, sizeof(ft));
            printf("%s: stats: %s\n", dump, ft);
        }
        /* the crack fill's straight-line entries (rd_crack_straight.c) */
        {
            char ct[640];
            rd__crack_straight_text(ct, sizeof(ct));
            printf("%s: stats: %s\n", dump, ct);
            rd__fog_straight_text(ct, sizeof(ct)); /* rd_fog_straight.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__fog_zt_text(ct, sizeof(ct)); /* rd_fog_ztest.c */
            printf("%s: stats: %s\n", dump, ct);
            for (int e = 0; e < RD_GLS_COUNT; e++) {
                rd__glow_straight_text(e, ct, sizeof(ct)); /* rd_glow_straight.c */
                printf("%s: stats: %s\n", dump, ct);
            }
            rd__aa0_rows_text(ct, sizeof(ct)); /* rd_aa0_rows.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__aura_rows_text(ct, sizeof(ct)); /* rd_aura_rows.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__aura_alpha_text(ct, sizeof(ct)); /* rd_aura_alpha.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__aura_lerp_text(ct, sizeof(ct)); /* rd_aura_lerp.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__mlean_text(ct, sizeof(ct)); /* rd_menu_lean.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__count_straight_text(ct, sizeof(ct)); /* rd_count_straight.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__glow_box_text(ct, sizeof(ct)); /* rd_glow_box.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__depth_alone_text(ct, sizeof(ct)); /* rd_depth_alone.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__snap_tile_text(ct, sizeof(ct)); /* rd_snap_tile.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__shadow_rects_text(ct, sizeof(ct)); /* rd_shadow_rects.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__glow_cleanup_text(ct, sizeof(ct)); /* rd_glow_cleanup.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__date_area_text(ct, sizeof(ct)); /* rd_date_area.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__sheet_half_text(ct, sizeof(ct)); /* rd_sheet_half.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__tail_depth_text(ct, sizeof(ct)); /* rd_tail_depth.c */
            printf("%s: stats: %s\n", dump, ct);
            for (int e = 0; e < RD_PL_COUNT; e++) {
                rd__post_lean_text(e, ct, sizeof(ct)); /* rd_post_lean.c */
                printf("%s: stats: %s\n", dump, ct);
            }
            rd__l0p_text(ct, sizeof(ct)); /* rd_l0_price.c */
            printf("%s: stats: %s\n", dump, ct);
            for (int vl = 0; vl < 2; vl++) {
                char vt[2048];
                if (rd__vtxp_text(vl, vt, sizeof(vt)) > 0) { /* rd_vtx_price.c */
                    printf("%s: stats: %s\n", dump, vt);
                }
            }
            rd__mblur_axis_text(ct, sizeof(ct)); /* rd_mblur_axis.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__glow_band_text(ct, sizeof(ct)); /* rd_glow_band.c */
            printf("%s: stats: %s\n", dump, ct);
            rd__glow_rows_text(ct, sizeof(ct)); /* rd_glow_rows.c */
            printf("%s: stats: %s\n", dump, ct);
        }
        /* the screen sprites', the fold's and the present's straight-line
         * entries (rd_sprite_straight.c): a line a group */
        for (int g = 0; g < RD_SSTR_G_COUNT; g++) {
            char st[640];
            rd__sstr_text(g, st, sizeof(st));
            printf("%s: stats: %s\n", dump, st);
        }
        /* the fog inside SCENE's pass (rd_fog_early.c): this replay's fogs
         * drawn held (the depth copied at an earlier pass's begin), here
         * (copied at the fog, the depth bound after it) and as before */
        {
            uint32_t fh = 0, fe = 0, fk = 0;
            int fw = 0;
            uint64_t th = 0, te = 0, tk = 0;
            const char *ftw = NULL;
            rd__fog_early_replay(&fh, &fe, &fk, &fw);
            rd__fog_early_counts(&th, &te, &tk);
            (void)rd__fog_early_test_state(&ftw);
            printf("%s: stats: fog early %s (self-test %s): %u of %u fogs in SCENE's pass (%u "
                   "held, %u with the depth bound after its copy), %u as before%s%s; the run: "
                   "%llu held, %llu here, %llu as before\n",
                   dump, rd__fog_early_on() ? "on" : "off", ftw, fh + fe, fh + fe + fk, fh, fe, fk,
                   fk ? ", the last: " : "", fk ? rd__fog_early_why_text(fw) : "",
                   (unsigned long long)th, (unsigned long long)te, (unsigned long long)tk);
            /* the fog's depth read in place (rd_fog_ro.c): this replay's */
            uint32_t rh = 0, re = 0, rk = 0;
            int rw = 0;
            const char *rtw = NULL;
            rd__fog_ro_replay(&rh, &re, &rk, &rw);
            const int rs = rd__fog_ro_test_state(&rtw);
            printf("%s: stats: fog in place %s (self-test %s): %u held, %u here, %u by a copy or "
                   "its own pass%s%s\n",
                   dump, rd__fog_ro_on() ? "on" : (rs == 2 ? "not applicable" : "off"), rtw, rh, re,
                   rk, rk ? ", the last: " : "", rk ? rd__fog_ro_why_text(rw) : "");
            char rst[256];
            (void)rd__ro_stencil_text(rst, sizeof(rst)); /* rd_ro_stencil.c */
            printf("%s: stats: %s\n", dump, rst);
        }
        /* the motion blur in SCENE's open pass (rd_mblur_pass.c): this
         * replay's motion blurs by the constant blend and kept, the run's */
        {
            uint32_t md = 0, mk = 0;
            int mw = 0;
            uint64_t td = 0, tk = 0;
            const char *mtw = NULL;
            rd__mblur_pass_replay(&md, &mk, &mw);
            rd__mblur_pass_counts(&td, &tk);
            (void)rd__mblur_pass_test_state(&mtw);
            printf("%s: stats: mblur pass %s (self-test %s): %u of %u motion blurs in SCENE's "
                   "open pass by the constant blend%s%s; the run: %llu of %llu\n",
                   dump, rd__mblur_pass_on() ? "on" : "off", mtw, md, md + mk,
                   mk ? ", the last kept: " : "", mk ? rd__mblur_pass_why_text(mw) : "",
                   (unsigned long long)td, (unsigned long long)(td + tk));
        }
        /* the aura at the shadow break (rd_aura_move.c): this replay's auras
         * moved and kept, the run's */
        {
            uint32_t am = 0, ak = 0;
            int aw = 0;
            uint64_t tm = 0, tk = 0;
            const char *atw = NULL;
            rd__aura_move_replay(&am, &ak, &aw);
            rd__aura_move_counts(&tm, &tk);
            (void)rd__aura_move_test_state(&atw);
            /* the break the range ran at (rd_aura_move.h RD_AM_BREAK_*):
             * the shadow resolve or a TARGET binding SCENE after small passes */
            int bl = -1;
            uint32_t bi = 0;
            const int bk = rd__aura_move_replay_break(&bl, &bi);
            char brk[96] = "";
            if (bk >= 0) {
                snprintf(brk, sizeof(brk), "; the range after list %d command %u (%s)", bl, bi,
                         bk == RD_AM_BREAK_SMALL ? "small passes" : "the resolve");
            }
            printf("%s: stats: aura move %s (self-test %s): %u of %u auras moved to the shadow "
                   "break%s%s; the run: %llu of %llu%s\n",
                   dump, rd__aura_move_on() ? "on" : "off", atw, am, am + ak,
                   ak ? ", the last kept: " : "", ak ? rd__aura_move_why_text(aw) : "",
                   (unsigned long long)tm, (unsigned long long)(tm + tk), brk);
        }
        /* the motion blur on the local read by its own entry
         * (rd_mblur_local.c): this replay's motion blurs on the local read
         * taken and seen, the run's */
        {
            uint32_t lt = 0, ls = 0;
            int lw = 0;
            uint64_t rt = 0, rs = 0;
            const char *ltw = NULL;
            rd__mblur_local_replay(&lt, &ls, &lw);
            rd__mblur_local_counts(&rt, &rs);
            (void)rd__mblur_local_test_state(&ltw);
            printf("%s: stats: mblur local %s (self-test %s): %u of %u motion blurs on the local "
                   "read by fx_local_mblur_ps%s%s; the run: %llu of %llu\n",
                   dump, rd__mblur_local_on() ? "on" : "off", ltw, lt, ls,
                   lt < ls ? ", the last kept: " : "", lt < ls ? rd__mblur_local_why_text(lw) : "",
                   (unsigned long long)rt, (unsigned long long)rs);
        }
        /* the present turned whole (rd_turn_all.c): the run's presents on a
         * turned image drawn in one pass and kept, the last reason */
        {
            uint64_t af = 0, ak = 0;
            int aw = 0;
            const char *atw = NULL;
            rd__turn_all_counts(&af, &ak, &aw);
            (void)rd__turn_all_test_state(&atw);
            printf("%s: stats: turn all %s (self-test %s): %llu presents turned in one pass, %llu "
                   "kept the turn pass%s%s\n",
                   dump, rd__turn_all_on() ? "on" : "off", atw, (unsigned long long)af,
                   (unsigned long long)ak, ak ? ", the last: " : "",
                   ak ? rd__turn_all_words(aw) : "");
        }
        /* the softening applied in the reduction (rd_soft_fold.c): this
         * replay's pictures with the softening folded of those with it; the
         * run's, the last reason one kept its pass, SCENE's owed softenings
         * drawn */
        {
            uint64_t ft = 0, fs = 0, fd = 0;
            int fw = 0;
            uint32_t rt = 0, rs = 0;
            const char *ftw = NULL;
            rd__soft_fold_counts(&ft, &fs, &fw, &fd);
            rd__soft_fold_replay(&rt, &rs);
            (void)rd__soft_fold_test_state(&ftw);
            printf("%s: stats: soft fold %s (start-up check %s): %u softenings applied in the "
                   "reduction of %u; the run: %llu of %llu%s%s; %llu owed softenings of SCENE "
                   "drawn\n",
                   dump, rd__soft_fold_on() ? "on" : "off", ftw, rt, rs, (unsigned long long)ft,
                   (unsigned long long)fs, ft < fs ? ", last drawn in its own pass: " : "",
                   ft < fs ? rd__soft_fold_why_text(fw) : "", (unsigned long long)fd);
        }
        /* the constant fold's alpha alone by its own entry (rd_const_spec.c):
         * this replay's alpha-alone sprites drawn by fx_const_ps of those
         * seen; the run's, and the last reason one kept fx_sprite_ps */
        {
            uint64_t ct = 0, cs = 0;
            int cw = 0;
            uint32_t rt = 0, rs = 0;
            const char *ctw = NULL;
            rd__const_spec_counts(&ct, &cs, &cw);
            rd__const_spec_replay(&rt, &rs);
            (void)rd__const_spec_test_state(&ctw);
            printf("%s: stats: const spec %s (self-test %s): %u alpha-alone sprites by fx_const_ps "
                   "of %u; the run: %llu of %llu%s%s\n",
                   dump, rd__const_spec_on() ? "on" : "off", ctw, rt, rs, (unsigned long long)ct,
                   (unsigned long long)cs, ct < cs ? ", last kept on fx_sprite_ps: " : "",
                   ct < cs ? rd__const_spec_why_text(cw) : "");
        }
        /* the crack fill in the fog's pass (rd_fog_one.c): this replay's
         * fogs that drew it first in their pass of those seen; the run's,
         * and the last reason one did not; the tile-based fog order */
        {
            uint64_t ft = 0, fs = 0;
            int fw = 0;
            uint32_t rt = 0, rs = 0;
            const char *ftw = NULL;
            rd__fog_fill_counts(&ft, &fs, &fw);
            rd__fog_fill_replay(&rt, &rs);
            (void)rd__fog_fill_test_state(&ftw);
            printf("%s: stats: fog fill %s (self-test %s): %u fogs with the crack fill in their "
                   "pass of %u; the run: %llu of %llu%s%s; fog depth path %s\n",
                   dump, rd__fog_fill_on() ? "on" : "off", ftw, rt, rs, (unsigned long long)ft,
                   (unsigned long long)fs, ft < fs ? ", last without: " : "",
                   ft < fs ? rd__fog_fill_why_text(fw) : "", rd__fog_path_name(g_rd.fogPath));
        }
        /* the shadow volumes' stencil-only entry (rd_volume_fs.c): this
         * replay's volume draws by date_clear_ps of those seen; the run's,
         * and the last reason one kept sprite_ps */
        {
            uint64_t vt = 0, vs = 0;
            int vw = 0;
            uint32_t rt = 0, rs = 0;
            const char *vtw = NULL;
            rd__volume_fs_counts(&vt, &vs, &vw);
            rd__volume_fs_replay(&rt, &rs);
            (void)rd__volume_fs_test_state(&vtw);
            printf("%s: stats: volume fs %s (self-test %s): %u volume draws by date_clear_ps of "
                   "%u; the run: %llu of %llu%s%s\n",
                   dump, rd__volume_fs_on() ? "on" : "off", vtw, rt, rs, (unsigned long long)vt,
                   (unsigned long long)vs, vt < vs ? ", last kept on sprite_ps: " : "",
                   vt < vs ? rd__volume_fs_why_text(vw) : "");
        }
        /* the shadow composites and levels by their own entry
         * (rd_comp_spec.c): this replay's draws of the two forms by
         * sprite_comp_ps of those seen; the run's, and the last reason one
         * kept sprite_ps */
        {
            uint64_t ct = 0, cs = 0;
            int cw = 0;
            uint32_t rt = 0, rs = 0;
            const char *ctw = NULL;
            rd__comp_spec_counts(&ct, &cs, &cw);
            rd__comp_spec_replay(&rt, &rs);
            (void)rd__comp_spec_test_state(&ctw);
            printf("%s: stats: comp spec %s (self-test %s): %u composites and levels by "
                   "sprite_comp_ps of %u; the run: %llu of %llu%s%s\n",
                   dump, rd__comp_spec_on() ? "on" : "off", ctw, rt, rs, (unsigned long long)ct,
                   (unsigned long long)cs, ct < cs ? ", last kept on sprite_ps: " : "",
                   ct < cs ? rd__comp_spec_why_text(cw) : "");
            /* this replay's split: the draws by it under DATE by the
             * snapshot and in another command's run, the kept by flag */
            uint32_t cd = 0, cj = 0, cf[RD_COMP_SPEC_FLAG_COUNT];
            rd__comp_spec_replay_split(&cd, &cj, cf);
            printf("%s: stats: comp spec split: %u under DATE by the snapshot, %u in another "
                   "command's run; kept for a flag:",
                   dump, cd, cj);
            for (int i = 0; i < RD_COMP_SPEC_FLAG_COUNT; i++) {
                printf(" %s %u%s", rd__comp_spec_flag_text(i), cf[i],
                       i + 1 < RD_COMP_SPEC_FLAG_COUNT ? "," : "\n");
            }
        }
        /* the aura's paste as the alpha alone (rd_aura_paste.c) */
        printf("%s: stats: aura paste %s: %u split (%u rows as the alpha alone, %u band rows), %u "
               "drawn whole%s%s%s\n",
               dump, rd__aura_paste_on() ? "on" : "off", pr->auraPasteSplit, pr->auraPasteRows,
               pr->auraPasteBand, pr->auraPasteKept, pr->auraPasteKept ? " (" : "",
               pr->auraPasteKept ? rd__aura_paste_why_text((int)pr->auraPasteWhy) : "",
               pr->auraPasteKept ? ")" : "");
        /* the aura's read in two passes (rd_aura_box.c) */
        printf("%s: stats: aura box %s: %u feedback reads in two passes\n", dump,
               rd__aura_box_on() ? "on" : "off", pr->auraBoxDraws);
        /* the passes' render areas (rd_pass_area.c), and why the others
         * on a target with its own depth were whole (rd.h RD_AREA_WHY_*) */
        uint64_t areaWhy[RD_AREA_WHY_COUNT], lastWhy[RD_LAST_WHY_COUNT];
        for (int k = 0; k < RD_AREA_WHY_COUNT; k++) {
            areaWhy[k] = pr->passAreaWhy[k];
        }
        for (int k = 0; k < RD_LAST_WHY_COUNT; k++) {
            lastWhy[k] = pr->lastStoreWhy[k];
        }
        char whyText[512];
        rd_perf_why_text(whyText, sizeof whyText, 0, areaWhy, 1.0);
        printf("%s: stats: pass area %s: %u passes with an area (%u of their %u tiles loaded), "
               "%u ended early%s%s\n",
               dump, rd__pass_area_on() ? "on" : "off", pr->passAreas, pr->passAreaTiles,
               pr->passAreaTargetTiles, pr->passAreaEnds, whyText[0] ? "; " : "", whyText);
        /* the passes cut (rd_pass_cut.c), and why a last touch's pass kept
         * its store (rd.h RD_LAST_WHY_*) */
        rd_perf_why_text(whyText, sizeof whyText, 1, lastWhy, 1.0);
        printf("%s: stats: pass cut: clear carry %s: %u clears taken by the next pass; clear skip "
               "%s: %u clears skipped; last store %s: %u depth stores dropped at the last "
               "touch%s%s\n",
               dump, rd__pass_cut_on(RD_CUT_CARRY) ? "on" : "off", pr->clearsCarried,
               rd__pass_cut_on(RD_CUT_SKIP) ? "on" : "off", pr->clearsSkipped,
               rd__pass_cut_on(RD_CUT_LAST) ? "on" : "off", pr->storeLastDropped,
               whyText[0] ? "; " : "", whyText);
        /* the shadow volumes in the scene's pass (rd_shadow_merge.c) */
        printf("%s: stats: shadow volumes in the scene's pass %s: %u of %u counts, %u passes "
               "armed; %u count targets' clears not drawn\n",
               dump, rd__shadow_merge_on() ? "on" : "off", pr->shadowMerged,
               pr->shadowOne + pr->shadowSeven, pr->shadowMergeArmed, pr->shadowClearSkipped);
        /* the pixel diet (rd_alpha_plan.c, rd_fx_plan.c, rd_pixel_plan.c) */
        printf("%s: stats: pixel diet: alpha plan %u one-pass, %u opaque; fx plan %u constant, %u "
               "additive, %u local (%u post sprites' DATE by local read); vu no-planes %u; "
               "sprite no-planes %u\n",
               dump, pr->alphaOnePass, pr->alphaOpaque, pr->fxConstant, pr->fxAdditive, pr->fxLocal,
               pr->fxLocalDate, pr->vuNoPlanes, pr->spriteNoPlanes);
        /* the VU vertex and triangle pre-passes (rd_replay_vu.c rd__vu_prepass):
         * each mesh and grid vertex and triangle and each sprite once, before
         * the lists */
        printf("%s: stats: VU pre-pass %s: %u passes, %u vertices in %u draws; %u mesh and grid "
               "draws the old way; %u sprites, %u triangle slots; %u VU draws with the ticks' "
               "cameras\n",
               dump, g_rd.vuPrepass ? "on" : "off", pr->vuPrePasses, pr->vuPreVertices,
               pr->vuPreDraws, pr->vuPreFallbacks, pr->vuPreSprites, pr->vuTriSlots,
               pr->vuTickDraws);
        /* how the record was written (rd_vu_record.h) and the frames [dev]
         * vu_prepass_min skipped */
        {
            uint32_t minSlots = 0, maxSlots = 0;
            const uint32_t skipped = rd_vu_prepass_skips(&minSlots, &maxSlots);
            printf("%s: stats: VU record %s: %s; pre-pass skipped %u frames under %u slots "
                   "(the largest %u)\n",
                   dump, rd_vu_record_mode(), g_rdRec.why, skipped, minSlots, maxSlots);
        }
        /* the index compaction (rd_vu_compact.h): every copy's counts after a
         * full wait, the replays so far (the A/B's counts, rd_vu_compact_ab) */
        {
            RdVuCmpCounts cc;
            if (rd_vu_compact_counts_now(&cc)) {
                printf("%s: stats: VU index compaction %s: %llu of %llu list 0 triangles left "
                       "out (drop %llu, outside %llu); the other lists %llu of %llu; %u "
                       "pictures\n",
                       dump, rd_vu_compact_state(),
                       (unsigned long long)(cc.drop[0] + cc.outside[0]),
                       (unsigned long long)(cc.drop[0] + cc.outside[0] + cc.kept[0]),
                       (unsigned long long)cc.drop[0], (unsigned long long)cc.outside[0],
                       (unsigned long long)(cc.drop[1] + cc.outside[1]),
                       (unsigned long long)(cc.drop[1] + cc.outside[1] + cc.kept[1]), cc.pictures);
            } else {
                printf("%s: stats: VU index compaction %s: not run\n", dump, rd_vu_compact_state());
            }
        }
        /* the region rule's mode: under region_rule = ps2 the side bands
         * (rd_replay_vu.c vuDropMode, vuSource): the draws that had them and
         * carried card verdicts, whose cards stay off the sides (issue
         * 189); under the camera rule its draws; and those without either
         * for want of facing data */
        {
            uint32_t nf = 0;
            for (int k = 0; k < RD_VU_NOFACE_COUNT; k++) {
                nf += pr->vuBesideNoFacing[k];
            }
            if (rd__region_camera()) {
                /* the camera rule ([dev] region_rule = camera): the draws
                 * that drew the PS2's drops facing the eye
                 * (RdPerfRecord.vuCameraDraws); the triangles are
                 * --region-stats' "drawn by the camera rule" */
                printf("%s: stats: region rule: the camera's: %u VU draws drawn by the camera "
                       "rule, %u draws without facing data (the PS2's drops kept)\n",
                       dump, pr->vuCameraDraws, nf);
            } else {
                printf("%s: stats: side bands: %u draws with cards (kept off the sides), %u "
                       "draws without facing data\n",
                       dump, pr->vuBesideCards, nf);
            }
            if (g_rd.vuNoBeside) {
                /* the device's plain set (rd_plain_camera.h, issue 123):
                 * the meshes and grids the camera rule held, the skinned
                 * draws that kept the PS2's drops (issue 163) */
                printf("%s: stats: plain set: %u static and grid draws by the camera rule, %u "
                       "skinned draws kept the PS2's drops\n",
                       dump, pr->vuPlainCamera, pr->vuPlainKept);
            }
        }
        /* the draw-merge count (rd_replay_vu.c vuMergeNote): how many VU
         * draws could join the draw before them (same pipeline, textures,
         * DrawCB bytes, scissor and FrameCB, one pass, no DATE stencil,
         * storage pass or skin), counting only; and the pre-pass's batches */
        {
            uint32_t md = 0, mr = 0;
            char per[13 * 28];
            size_t pn = 0;
            per[0] = '\0';
            for (int l = 0; l < RD_LIST_COUNT; l++) {
                md += pr->vuMergeDraws[l] + pr->vuMergeRuns[l];
                mr += pr->vuMergeRuns[l];
                pn +=
                    (size_t)snprintf(per + pn, sizeof(per) - pn, "%s%d:%u/%u", l ? " " : "", l,
                                     pr->vuMergeDraws[l] + pr->vuMergeRuns[l], pr->vuMergeRuns[l]);
            }
            printf("%s: stats: VU merge: %u draws in %u runs (mean %.1f a run); blocked by "
                   "pipeline %u, texture group %u, DrawCB %u, split/DATE/dst %u, scissor/FrameCB "
                   "%u; per list: %s\n",
                   dump, md, mr, mr ? (double)md / (double)mr : 0.0, pr->vuMergeBlocked[0],
                   pr->vuMergeBlocked[1], pr->vuMergeBlocked[2], pr->vuMergeBlocked[3],
                   pr->vuMergeBlocked[4], per);
            printf("%s: stats: VU pre-pass batches: %u distinct (stage, frame, stream, bones) of "
                   "%u draws\n",
                   dump, pr->prepassBatches, pr->vuPreDraws);
            /* the draw merge as drawn (rd_replay_vu.c rd__replay_vu_flush;
             * g_rd.vuMerge): the merge builds' draws and the GPU draws they
             * took */
            printf("%s: stats: VU merge: %u draws in %u GPU draws (%u merged into %u, %u alone; "
                   "merge %s)\n",
                   dump, pr->vuMergeIn + pr->vuMergeAlone, pr->vuMergeGpu + pr->vuMergeAlone,
                   pr->vuMergeIn, pr->vuMergeGpu, pr->vuMergeAlone, g_rd.vuMerge ? "on" : "off");
            /* the VU plans kept by their every input word (rd_cmd_skip.h), the
               cut rule's bound, the VU blocks' copies: the run's so far */
            {
                RdCmdSkipTotals ck;
                rd_cmd_skip_totals(&ck);
                uint64_t vuReplays = 0, vuBytes = 0, vuStack = 0;
                rd_walk_cost_vu_totals(&vuReplays, &vuBytes, &vuStack);
                const int mode = rd__cmdskip_mode();
                printf("%s: stats: VU plans: %llu asked, %llu kept from an equal key, %llu "
                       "checked, %llu differ (%s); the cut rule's bound %llu looked up (%llu loop "
                       "steps left out); the VU blocks' copies outside the ring %llu bytes over "
                       "%llu replays\n",
                       dump, (unsigned long long)ck.asked, (unsigned long long)ck.kept,
                       (unsigned long long)ck.checked, (unsigned long long)ck.differ,
                       mode == RD_CMDSKIP_CHECK ? "check"
                       : mode == RD_CMDSKIP_OFF ? "off"
                                                : "on",
                       (unsigned long long)ck.cutAsks, (unsigned long long)ck.cutSteps,
                       (unsigned long long)vuBytes, (unsigned long long)vuReplays);
                /* the VU passes' DrawCBs kept by their every input word
                   (rd_walk_keep.h) and the VU blocks' copies against the
                   walk's form with a copy of the command's VuCB a draw */
                RdWalkKeepTotals wk;
                rd_walk_keep_totals(&wk);
                uint64_t cpReplays = 0, cp = 0, cpStack = 0;
                rd_walk_cost_vu_copy_totals(&cpReplays, &cp, &cpStack);
                printf("%s: stats: VU DrawCBs: %llu asked, %llu in the memo's reach, %llu kept "
                       "from an equal key, %llu checked, %llu differ (%s); the commands' VuCB "
                       "copies %llu of the copying form's %llu over %llu replays\n",
                       dump, (unsigned long long)wk.asked, (unsigned long long)wk.reach,
                       (unsigned long long)wk.kept, (unsigned long long)wk.checked,
                       (unsigned long long)wk.differ, rd__walk_keep_tag(), (unsigned long long)cp,
                       (unsigned long long)cpStack, (unsigned long long)cpReplays);
                if (g_rhiFoldOn) {
                    /* the tests' command fold (rhi_fold.h, ICO_RHI_FOLD=1) */
                    RhiFoldSums fo;
                    rhi_fold_take(&fo);
                    printf("%s: stats: command fold %016llx over %llu calls, bytes fold %016llx "
                           "over %llu bytes\n",
                           dump, (unsigned long long)fo.cmdFold, (unsigned long long)fo.cmdCalls,
                           (unsigned long long)fo.byteFold, (unsigned long long)fo.bytes);
                }
            }
            /* the shared vertices (rd_vu_share.h): the run's draws so far */
            char share[384];
            (void)rd__vu_share_stats_text(share, sizeof(share));
            printf("%s: stats: %s\n", dump, share);
            /* the draw joins (rd_drawjoin.h): this replay's */
            char joins[512];
            (void)rd__dj_stats_text(pr, joins, sizeof(joins));
            printf("%s: stats: %s\n", dump, joins);
            /* the zero-area cull (rd_vu_zero.h): the run's draws and checks
               so far, every check read first */
            char zero[640];
            (void)rd__vu_zero_stats_text(zero, sizeof(zero));
            printf("%s: stats: %s\n", dump, zero);
            /* the plain path's evaluator against the GPU's record (rd_plain_ab.h,
               the tests' ICO_RD_PLAIN_AB=1), every copy read first */
            if (rd_plain_ab_on()) {
                char plain[1536];
                (void)rd_plain_ab_stats_text(plain, sizeof(plain));
                printf("%s: stats: %s\n", dump, plain);
            }
            rd_plain_check_flush(); /* the in-play record check's last pictures */
            if (rd_plain_draw_mode() != RD_PLAIN_DRAW_OFF) {
                char pd[4096]; /* the line with its threads and reasons */
                (void)rd_plain_draw_stats_text(pd, sizeof(pd));
                printf("%s: stats: %s\n", dump, pd);
            }
            /* the native draw (rd_native.h, the tests' ICO_RD_NATIVE_DRAW;
               "native draw: off" where its check turned it off) */
            if (rd_native_draw_mode() != RD_NATIVE_DRAW_OFF || getenv("ICO_RD_NATIVE_DRAW")) {
                char nat[8192];
                (void)rd_native_draw_stats_text(nat, sizeof(nat));
                printf("%s: stats: %s\n", dump, nat);
            }
            /* the discard-free twins (rd_nodiscard.h): the run's passes
               through them and refused */
            char nd[640];
            (void)rd__nd_stats_text(nd, sizeof(nd));
            printf("%s: stats: %s\n", dump, nd);
            /* the fast pixel build (rd_fastps.h) */
            char fps[640];
            (void)rd__fps_stats_text(fps, sizeof(fps));
            printf("%s: stats: %s\n", dump, fps);
            /* the one-pass blend (rd_onepass.h): the run's pairs in one pass
               and kept, the code 36 commands unfused */
            char op[768];
            (void)rd__op_stats_text(op, sizeof(op));
            printf("%s: stats: %s\n", dump, op);
            /* the shadow composites' pairs of it (rd_onepass_comp.h) */
            (void)rd__opc_stats_text(op, sizeof(op));
            printf("%s: stats: %s\n", dump, op);
            /* their alpha passes not drawn (rd_alpha_drop.h) */
            (void)rd__adrop_stats_text(op, sizeof(op));
            printf("%s: stats: %s\n", dump, op);
            /* the other screen draws' and the fog's pairs (rd_onepass_screen.h) */
            (void)rd__ops_stats_text(op, sizeof(op));
            printf("%s: stats: %s\n", dump, op);
            /* the two-pass blend's pairs and draws by module (rd_nodual_count.h) */
            {
                char ndc[4096];
                (void)rd__ndc_stats_text(ndc, sizeof(ndc));
                printf("%s: stats: %s\n", dump, ndc);
            }
            /* the in-play judge (rd_ab_run.h): the replays at each arm (five
               subjects) */
            char ab[768];
            (void)rd__ab_stats_text(ab, sizeof(ab));
            printf("%s: stats: %s\n", dump, ab);
            /* code 36's cut and kick pairs (rd_replay_vu.c vuFuseVerdict;
             * g_rd.vuFuse): fused, kept apart by reason, under one pipeline
             * already */
            uint32_t kept = 0;
            for (int k = 0; k < RD_VU_FUSE_WHY_COUNT; k++) {
                kept += pr->vuFuseKept[k];
            }
            printf("%s: stats: VU fuse: %u pairs fused, %u kept apart (blend form %u, plans "
                   "differ %u, passes %u, dst/DATE %u, no planes %u, no merge build %u, fuse off "
                   "%u), %u under one pipeline already; fuse %s\n",
                   dump, pr->vuFusePairs, kept, pr->vuFuseKept[RD_VU_FUSE_BLEND],
                   pr->vuFuseKept[RD_VU_FUSE_PLANS], pr->vuFuseKept[RD_VU_FUSE_PASSES],
                   pr->vuFuseKept[RD_VU_FUSE_DST], pr->vuFuseKept[RD_VU_FUSE_PLANES],
                   pr->vuFuseKept[RD_VU_FUSE_BUILD], pr->vuFuseKept[RD_VU_FUSE_OFF], pr->vuFuseSame,
                   g_rd.vuFuse ? "on" : "off");
        }
        /* the crack filler above 1x (rd_crack_fill.c): its count read back */
        rd__crack_fill_wait();
        RdCrackCounts cc;
        rd__crack_fill_counts(&cc);
        printf("%s: stats: crack fill %s: %u passes, %llu pixels filled (%llu replays counted; "
               "scale %.4gx%.4g, reach %ux%u texels; %llu fogged replays above 1x not filled; "
               "%llu fills after lists 4-6; %llu fills after the MSAA resolve; %llu fills in "
               "the aura's paste pass; %llu fills after the glow's alpha)\n",
               dump, cc.enabled ? "on" : "off", pr->crackFillPasses, (unsigned long long)cc.pixels,
               (unsigned long long)cc.counted, (double)cc.sx, (double)cc.sy, cc.rx, cc.ry,
               (unsigned long long)cc.skipped, (unsigned long long)cc.late,
               (unsigned long long)cc.afterMsaa, (unsigned long long)cc.pasted,
               (unsigned long long)cc.afterAlpha);
        /* FILLSWAP and CRACKTAP (rd_crack_fill.c) */
        {
            const int t = rd__crack_swap_test();
            printf(
                "%s: stats: crack fill swap %s (self-test %s): %u snapshots by the swap (%.2f MB "
                "of colour not copied and as many not loaded), %u copied%s%s%s; early leave "
                "%s: %u draws (self-test %s); gathers %s (self-test %s): %llu draws\n",
                dump, rd__crack_swap_on() && t == 1 ? "on" : "off",
                t == 1   ? "passed"
                : t == 2 ? "failed"
                         : "not run",
                pr->crackSwaps, (double)pr->crackSwapTexels * 4.0 / 1048576.0, pr->crackSwapCopied,
                pr->crackSwapCopied ? " (last: " : "",
                pr->crackSwapCopied ? rd__crack_swap_why_text(pr->crackSwapWhy) : "",
                pr->crackSwapCopied ? ")" : "", rd__crack_tap2_on() ? "on" : "off", pr->crackTap2,
                tpWord(rd__crack_early_test()), rd__crack_gather_on() ? "on" : "off",
                tpWord(rd__crack_gather_test()), (unsigned long long)rd__crack_gather_draws());
        }
        /* FILL11: the fill drawn in list 11's pass (rd_fill11.c) */
        {
            char f11[1024];
            rd__fill11_stats(f11, sizeof(f11));
            printf("%s: stats: %s\n", dump, f11);
        }
        /* the scene draws' visibility test (rd_vis.c rd__vis_frame): the VU
         * draw commands walked, those replayed as NOPs, and those it did not
         * test (particles, clip mode none, lists 11 and 12, no target: exempt;
         * no bound or a layout it does not read: unbounded) */
        {
            RdVisCounts vc;
            rd__vis_counts(&vc);
            printf("%s: stats: cull %s: %u of %u scene draws skipped (%u frustum, %u occluded), "
                   "%.3f ms; not tested: %u exempt, %u unbounded; skipped beyond the left %u, "
                   "right %u, top %u, bottom %u, behind the eye %u; occlusion: %u occluder "
                   "triangles (%u past the budget), %llu cells, %u draws tested, %u resets, "
                   "%.3f ms\n",
                   dump, rd__vis_mode_name(rd__vis_mode()), pr->cullSkipped, pr->cullDraws,
                   pr->cullFrustum, pr->cullOccluded, pr->cullMs, vc.exempt, vc.unbounded,
                   vc.byVerdict[RD_VIS_LEFT], vc.byVerdict[RD_VIS_RIGHT], vc.byVerdict[RD_VIS_TOP],
                   vc.byVerdict[RD_VIS_BOTTOM], vc.byVerdict[RD_VIS_NEAR], vc.hizTris,
                   vc.hizOverBudget, (unsigned long long)vc.hizCells, vc.hizTested, vc.hizResets,
                   vc.hizMs);
            /* one reason a command, every reason named (the sum is M) */
            uint32_t why[RD_VIS_WHY_COUNT];
            rd__vis_why(why);
            printf("%s: stats: cull why:", dump);
            for (int k = 0; k < RD_VIS_WHY_COUNT; k++) {
                printf("%s %s %u", k ? ";" : "", rd__vis_why_name(k), why[k]);
            }
            printf("\n");
            /* the occlusion test (full): the occluder candidates of list 0
             * by the rule that refused them, the occludee candidates by
             * why they were kept */
            uint32_t hz[RD_VIS_HZ_COUNT];
            rd__vis_hiz_why(hz);
            printf("%s: stats: cull occlusion:", dump);
            for (int k = 0; k < RD_VIS_HZ_COUNT; k++) {
                printf("%s %s %u", k ? ";" : "", rd__vis_hiz_why_name(k), hz[k]);
            }
            printf("\n");
            /* the occlusion test's time by part and its vertex pass
             * (rd_vis.h RdVisCounts' hiz fields; docs/port/RENDER.md,
             * "Culling", the occlusion test's cost) */
            printf("%s: stats: cull occlusion cost: collect %.3f ms (settle %.3f, alpha %.3f, "
                   "vertices %.3f ms: %u in full, %u for the screen box alone; %u triangles "
                   "read, %u kept, %u left by their batch's box, %u by their own; cache %u of "
                   "%u draws), raster %.3f ms, test %.3f ms; fast %s, check: %u checked, %u "
                   "wrong\n",
                   dump, vc.hizCollectMs, vc.hizSettleMs, vc.hizAlphaMs, vc.hizVertMs, vc.hizVerts,
                   vc.hizCheapVerts, vc.hizTrisRead, vc.hizTrisKept, vc.hizTrisBatch,
                   vc.hizTrisArea, vc.hizCacheHits, vc.hizCacheDraws, vc.hizRasterMs, vc.hizTestMs,
                   rd__vis_hiz_fast() ? "on" : "off", vc.hizChecked, vc.hizWrong);
        }
        uint32_t satDraws = 0;
        const uint64_t sat = satZVertices(rf, RD_VU_CLIP_REGION, &satDraws);
        printf("%s: stats: VU corners with a saturated GS Z: %llu vertices of region-mode meshes "
               "in %u draws (in a GPU-clipped triangle at their GS position: %s)\n",
               dump, (unsigned long long)sat, satDraws,
               rd__vu_extended() ? "yes, not out of the box" : "no, out of the box");
        const uint64_t sat36 = satZVertices(rf, RD_VU_CLIP_SCISSOR, &satDraws);
        printf("%s: stats: VU corners with a saturated GS Z: %llu vertices of code 36's meshes in "
               "%u draws (one with a scissor flag: GPU-clipped at its true depth)\n",
               dump, (unsigned long long)sat36, satDraws);
    }
    if (replayed && passDir) {
        /* One frame, every target: the renderer keeps each target's contents
         * after the replay (the readback of --target does the same), so
         * the one replay serves them all.  The present picture is another
         * replay, in a fresh context (output size, a retained target that a
         * frame with keep reads back as the first replay left it), so each
         * picture equals the one a process of its own would write. */
        rc = 0;
        int written = 0;
        for (int k = 0; k < (int)(sizeof(kNames) / sizeof(kNames[0])); k++) {
            if (kNames[k][0] == '\0') {
                continue;
            }
            char name[1024];
            snprintf(name, sizeof(name), "%s/%s.png", passDir, kNames[k]);
            /* each readback may open a command list for its barrier and the
             * Vulkan backend allows 8 a frame (VKR_MAX_CMD_LISTS): a new
             * frame slot per target (the targets keep their contents) */
            rhi_wait_frame();
            if (writeTarget(k, name)) {
                written++;
            } else {
                fprintf(stderr, "%s: readback or PNG write failed\n", kNames[k]);
                rc = 1;
            }
        }
        printf("%s: frame %u, %d targets -> %s (%u commands skipped)\n", dump, f.number, written,
               passDir, rd__not_implemented_count());
        if (pw) {
            rd__frame_free(&f);
            rd__frame_free(&pf);
            rd_shutdown();
            s.outputWidth = ow;
            s.outputHeight = oh;
            if (!rd_init(gw, gh, &s, NULL)) {
                fprintf(stderr, "no usable device for the present\n");
                return 1;
            }
            rd__set_not_implemented_fatal(false);
            if (gameSelftests) {
                /* the game window's start-up self-tests again, as the first
                 * context ran them: without them the present's replay drew
                 * with the paths no self-test had checked (the fog's first
                 * path read in place even where ICO_RD_FOG_SABOTAGE=inplace
                 * made the first context's self-test refuse it, and no
                 * crack fill in the fog's pass), so PRESENT was not the
                 * picture of the targets beside it */
                (void)rd_blend_selftest();
                (void)rd_vuprepass_selftest();
                (void)rd_fog_selftest();
            } else {
                (void)rd__crack_swap_selftest(); /* the new renderer's (rd_crack_fill.c) */
                (void)rd__turn_fold_selftest();  /* the new renderer's (rd_turn_fold.c) */
                if (getenv("ICO_RD_TURN_ALL") != NULL) {
                    (void)rd__turn_all_selftest(); /* the new renderer's (rd_turn_all.c) */
                }
                if (getenv("ICO_RD_VOLUME_FS") != NULL) {
                    (void)rd__volume_fs_selftest(); /* the new renderer's (rd_volume_fs.c) */
                }
                if (getenv("ICO_RD_COMP_SPEC") != NULL) {
                    (void)rd__comp_spec_selftest(); /* the new renderer's (rd_comp_spec.c) */
                }
            }
            if (overlay) {
                rd_set_present_overlay(overlayTest, NULL);
            }
            rf = prepareFrame(dump, &pf, &f);
            if (!rf) {
                return 1;
            }
            char name[1024];
            snprintf(name, sizeof(name), "%s/PRESENT.png", passDir);
            if (!rd__replay_frame(rf, (int)rf->keep, true) ||
                !writePresent(name, ow, oh, want, pw, ph)) {
                fprintf(stderr, "PRESENT: readback or PNG write failed\n");
                rc = 1;
            }
        }
    } else if (replayed) {
        uint32_t w = 0, h = 0;
        size_t cap = pw ? (size_t)pw * ph * 4 : (size_t)4096 * 4096 * 4;
        uint8_t *px = malloc(cap);
        bool ok = false;
        if (pw) {
            ok = writePresent(png, ow, oh, want, pw, ph);
            w = pw;
            h = ph;
        } else if (px) {
            ok = rd__read_target(rd_target((RdTargetId)target), px, cap, &w, &h) &&
                 rd_write_png(png, px, w, h, w * 4, 1);
        }
        if (ok) {
            printf("%s: frame %u, %ux%u -> %s (%u commands skipped)\n", dump, f.number, w, h, png,
                   rd__not_implemented_count());
            rc = 0;
        } else {
            fprintf(stderr, "readback or PNG write failed\n");
        }
        free(px);
    }
    if (replayed && stats && rhi_timestamps_supported()) {
        /* a record's GPU times come in RHI_FRAMES_IN_FLIGHT replays later:
           replays of the same frame after the picture was read, the last
           complete record printed (a warm replay) */
        RdPerfRecord pr, last;
        bool have = false;
        static RdPerfPass passes[RHI_MAX_TIMESTAMPS];
        uint32_t passCount = 0;
        memset(&last, 0, sizeof(last));
        rd__set_perf_passes(passTimes);
        /* --gpu-repeat K: the warm records past the first replay after the
           picture's (whose replay id is g_rdPerf's now) */
        const uint32_t pictureReplay = g_rdPerf.replay;
        double *repTotal = gpuRepeat > 1 ? calloc((size_t)gpuRepeat + 4, sizeof(double)) : NULL;
        double *repList0 = gpuRepeat > 1 ? calloc((size_t)gpuRepeat + 4, sizeof(double)) : NULL;
        double *repPre = gpuRepeat > 1 ? calloc((size_t)gpuRepeat + 4, sizeof(double)) : NULL;
        int repN = 0;
        for (int k = 0; k < RHI_FRAMES_IN_FLIGHT + 1 + gpuRepeat; k++) {
            rd__replay_frame(rf, (int)rf->keep, pw != 0);
            while (rd_perf_pop(&pr)) {
                if (pr.gpuValid) {
                    if (repTotal && repList0 && repPre && pr.replay > pictureReplay + 1u &&
                        repN < gpuRepeat + 4) {
                        repTotal[repN] = pr.gpuMs;
                        repList0[repN] = pr.gpuListMs[0];
                        repPre[repN++] = pr.gpuPrepassMs;
                    }
                    last = pr;
                    have = true;
                    const RdPerfPass *pp;
                    const uint32_t pn = rd_perf_passes_of(pr.replay, &pp);
                    if (pn) {
                        memcpy(passes, pp, (size_t)pn * sizeof(passes[0]));
                    }
                    passCount = pn;
                }
            }
        }
        if (have) {
            printf("%s: gpu: %.3f ms: uploads %.3f; lists", dump, last.gpuMs, last.gpuUploadMs);
            for (int l = 0; l < RD_LIST_COUNT; l++) {
                printf(" %.3f", last.gpuListMs[l]);
            }
            printf("; effects:");
            for (int p = 0; p < RD_PERF_POST_COUNT; p++) {
                printf("%s %s %.3f", p ? "," : "", rd_perf_post_name(p), last.gpuPostMs[p]);
            }
            printf("%s; display wait %.3f; present %.3f; VU pre-pass %.3f\n",
                   last.gpuPostPartial ? " (not all timed apart)" : "", last.gpuDisplayWaitMs,
                   last.gpuPresentMs, last.gpuPrepassMs);
            if (gpuRepeat > 1) {
                printf("%s: gpu median of %d replays: total %.3f ms, list 0 %.3f ms, VU pre-pass "
                       "%.3f ms\n",
                       dump, repN, medianOf(repTotal, repN), medianOf(repList0, repN),
                       medianOf(repPre, repN));
            }
            if (passTimes) {
                /* the warm replay pass by pass, then the window's texts */
                static RdPerfPassAgg agg;
                char label[32], text[1024];
                double kinds[RD_PERF_PASS_KIND_COUNT], effects[RD_PERF_POST_COUNT];
                for (uint32_t k = 0; k < passCount; k++) {
                    const RdPerfPass *q = &passes[k];
                    rd_perf_pass_label(q, label, sizeof(label));
                    char area[48] = ""; /* the pass's render area (rd_pass_area.c) */
                    if (q->aw) {
                        snprintf(area, sizeof(area), " area %ux%u at %u,%u", (unsigned)q->aw,
                                 (unsigned)q->ah, (unsigned)q->ax, (unsigned)q->ay);
                    }
                    printf("%s: pass %u: %s %s %ux%u%s, list %d, %u draws, %u pipeline binds, "
                           "GPU %.1f us, CPU %.1f us\n",
                           dump, k, label, rd_perf_target_name(q->target), (unsigned)q->w,
                           (unsigned)q->h, area, (int)q->list, q->draws, q->pipelineBinds,
                           (double)q->gpuUs, (double)q->cpuUs);
                }
                rd_perf_pass_agg_reset(&agg);
                rd_perf_pass_agg_add(&agg, passes, passCount);
                rd_perf_pass_agg_text(&agg, 5, text, sizeof(text));
                printf("%s: gpu top passes: %s%s\n", dump, text,
                       last.passPartial ? " (more passes than stamps: the last timed together)"
                                        : "");
                for (int k = 0; k < RD_PERF_PASS_KIND_COUNT; k++) {
                    kinds[k] = last.passKinds[k];
                }
                for (int k = 0; k < RD_PERF_POST_COUNT; k++) {
                    effects[k] = last.passEffects[k];
                }
                rd_perf_pass_kinds_text(kinds, effects, 1.0, text, sizeof(text));
                printf("%s: passes %s\n", dump, text);
            }
        } else {
            printf("%s: gpu: no timestamps came back\n", dump);
        }
        free(repTotal);
        free(repList0);
        free(repPre);
    }
    if (rc == 0 && timeN > 0 && !timeReplays(dump, &pf, &f, rf, timeN, pw != 0)) {
        rc = 1;
    }
    if (rc == 0 && traffic && !rd_replay_traffic(dump, rf, pw != 0)) {
        rc = 1;
    }
    if (rc == 0 && benchK > 0 &&
        (interpPrev || rd_bench_tool(&f, benchK, pw != 0, benchPics, dump) != 0)) {
        rc = 1; /* the rc bench (rd_bench_run.h); not over an --interp frame */
    }
    if (rc == 0 && liveDir &&
        (interpPrev || pw == 0 || rd_bench_live_tool(&f, liveDir, dump) != 0)) {
        rc = 1; /* the live picture check (rd_bench_live.h); not over an --interp frame */
    }
#if ICO_DIAG179
    if (rc == 0 && diagSpec && (interpPrev || rd_diag179_tool(&f, diagSpec) != 0)) {
        rc = 1; /* issue 179's test build's spec (rd_diag179_tool.h) */
    }
#endif
    if (occFailed || regionFailed || skinFailed || velFailed || fsr3Failed || fineFailed) {
        rc = 1;
    }
    if (rd__present_one_linear(-1) > 0) {
        fprintf(stderr, "present: %u read linear at one texel a pixel\n",
                rd__present_one_linear(-1));
    }
    rd__frame_free(&f);
    rd__frame_free(&pf);
    rd_shutdown();
    return rc;
}
