# Test programs: port/render/test, continued (3)

The renderer's test programs, one entry each, continued from
[TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md) (the repo keeps every file under 256
KiB): the untextured screen draws' own entry (`rd_flat_hw.c`) with its bench row and its failed
self-test's probe, the OpenGL back end's second-source guard, the replay tool's layers word,
the start-up screen as the renderer draws it, and three entries the first page has no room for
(`rd_draw_pattern.cmake`, `rd_diag_notes_test.c`, `rd_ledger_test.c`). The entries read as [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)'s do
([Reading the entries](TESTING_PROGRAMS.md#reading-the-entries)).

- `rd_flat_hw_test.c` (`rd_flat_hw`; `rd_flat_hw.cmake`): an untextured screen draw by its own
  entry's pure parts: the key's form taken (a LERP blend, none, a depth neither tested nor written,
  the two-pass blend's colour and alpha passes), the second form (a Z write under Z ALWAYS, any
  colour mask) and each field that refuses either (another depth test, the alpha test, ...); a textured DrawCB
  and each held flag refused, the run-time words free; the twin; the start-up set's twins (the
  blended and the unblended key with a stand-in module, the blended key's pair and the unblended
  key's pass without dual-source blending, none for another key); the note (a textured draw not
  seen, an untextured one kept for want of the module, off on the loss ladder's rung, by the
  switch's 0 and by the bench's force; the second form by the bench's variant, the first not), the
  unnoted bind untouched; `ICO_RD_FLAT_HW`'s words, every reason's text; the gate of the rc
  bench's row over a refused self-test (`rd__flat_hw_refused_gate`: the module made, the unit
  wanted, the self-test run and failed by its bytes, a fresh failure's words or a kept one's
  "failed on <date>"; not a pass, a test not run or one without words), and no refusal without a
  device.
- `rd_flat_hw_ab.cmake` (`rd_flat_hw_ab`, `rd_flat_hw_sabotage`; `rd_flat_hw.cmake`): the paused
  fixtures of `test/fixtures/lists/flat_hw.txt`, `ICO_RD_FLAT_HW=0` against `=1`, at the Pixel 4
  XL's Enhanced window, Original 1x, Enhanced 2x, without dual-source blending and with the fades
  fold off (`nofold`: the letterbox's bars drawn with their Z write): every PNG the same bytes, the
  same draws and passes, arm 1 on with at least one untextured draw by `sprite_flat_ps` and none
  more than seen; the path ran (`flat_hw_seen`, `flat_hw_taken`, at `nofold` `flat_hw_ext`);
  `_sabotage` at the Pixel 4 XL's setting with and without dual-source blending: the self-test
  refuses (`failed at texel`), arm 1 off with the same bytes.
- `rd_flat_hw_row.cmake` (`rd_flat_hw_row`; `rd_flat_hw.cmake`): the rc bench's row "v125:
  untextured sprites by sprite_flat_ps where its self-test refused it (exact)" (`rd_try_rows.h`
  `RD_TR_V125_FLAT_REFUSED`; `rd_flat_hw.c` `rd__flat_hw_refused`) on `fx-phone-4657`, whose list 4
  draws the fog's offset sprite, at Original 4:3 1x through `rd_replay_tool --pass-dump --stats`
  in three arms: `ICO_RD_FLAT_HW=0` (`sprite_ps` draws it); `=sabotage` (the self-test refuses a
  sound entry by its bytes, as a driver's wrong reference draw does: off); the refusal with the
  row in force (the tests' word `ICO_RD_TRY_ROW=<the row's index>`, which `rd_flat_hw.cmake`
  holds and the script checks by the row's name). Both refused arms say `failed at texel`; the
  first two are off with 0 draws by the entry; the third is on with every untextured draw seen
  drawn by it (at least one: the path ran), the row named in force and its first draw's line; the
  same draws and passes in the three arms; every PNG of the pass dump the same bytes in the three
  ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-lamps-exact-cuts-looked-for-and-the-opengl-es-gap)).
  No device: SKIP.
- `rd_flat_hw_probe.cmake` (`rd_flat_hw_gles_probe`; `rd_gles.cmake`, llvmpipe's OpenGL ES, labels
  `gl` and `gles`): the flat entry's failed self-test's probe (`rd_flat_hw.c` `fhProbe`) with the
  second source lost in every `sprite_ps` draw (`ICO_GL_FAKE_DUAL_LOST=sprite_ps`), on
  `fx-phone-4657` through `rd_replay_tool --stats` at Original 4:3 1x: the self-test fails at
  texel 0; the probe's four lines (the twins' arm drawn first, every band with a depth attached,
  each arm drawn twice with the second read, after a list of its own not waited for) each say
  bands 0 to 2 apart, since this fake follows the module whatever the order, the pass or the
  draw's turn; the verdict line says it is not the first pass's fault alone and the entry stays
  refused; the entry is off with no draw by it; the state audit's line for a dual-source blend's
  first draw names the fragment module and whether its pass has a depth. So a module's own fault
  never asks for the guard. No device: SKIP.
- `rd_first_pass.cmake` (`rd_first_pass_gles`; `rd_gles.cmake`, llvmpipe's OpenGL ES, labels `gl`
  and `gles`): a command list's first render pass blending by the first output where it has no
  depth, faked (`ICO_GL_FAKE_FIRST_PASS_DUAL`, `port/rhi/gl/gl_cmd.c`), and the back end's
  second-source guard (`rhi.h` `rhi_guard_dual_no_depth`) as the flat self-test asks for it, on
  `fx-phone-4657` through `rd_replay_tool --stats --game-selftests` at Original 4:3 1x in three
  arms. `=1f` (every level makes a list's first pass right; a pass on a target 1100 to 1600
  texels wide is wrong anywhere in its list below level 3): the flat self-test fails drawn once,
  the probe's four lines and its verdict "the first pass's fault", the guard on at level 1 with
  the cases drawn once the same bytes, the softening's fold's check failing under level 1 and the
  guard raised to level 3 (llvmpipe draws a pass that is given a depth a level apart at a few
  texels, so the flat cases do not hold under level 2 there and it is passed over), level 3's
  first pass given its depth, the entry drawing, and no second way run by the fold's check or
  list 11's. `=5` (no level makes it right): each level's "does not make it right" line, the
  guard off, the flat self-test passed with each arm drawn twice, the fold's check and list 11's
  check each run a second time. `=0`: no probe line, no guard line, the flat self-test's plain
  pass. In all three the fold's check holds its gate; the `=5` arm's fold numbers are the
  unfaked arm's; the final pictures of the three are the same bytes
  ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-lamps-exact-cuts-looked-for-and-the-opengl-es-gap)).
  No test prints the guard's 10 s line (it needs presents) or runs the guard's bench rows on a
  device. No device: SKIP.
- `rd_layers_tag_test.c` (`rd_layers_tag`, CPU): the word `rd_replay_tool --layers` records with
  each draw (`port/render/tools/rd_layers_tag.h`: the list and the walk's ordinal of the command
  that drew it): every list 0 to 12 with ordinals 0, 1, a frame's worth and the largest the word
  holds give back their list and, with the frame's list counts, the index `--list` numbers; a
  lamps frame's list counts (398, 119, 477 and 76 commands in lists 0 to 3) put ordinal 27 at
  0:27, 398 + 16 at 1:16, 517 + 32 at 2:32 and 517 + 477 + 15 at 3:15; an ordinal at a list's
  count (a run flushed at the list's end) gives the count, printed `L:end`; a list below 0 or
  past 15 and an ordinal past the word's bits give -1, and -1 gives no list and no command; a
  replay that starts at list 11 counts from list 11, and a list before the first is refused
  ([RENDER_PERF_4.md](RENDER_PERF_4.md#the-lamps-shadow-strips-and-list-0s-layers-by-object)).
- `start_screen_present_test.c` (`start_screen_present`, lavapipe, 77 without a device; about a
  second): the start-up screen drawn by the renderer (`port/platform/start_screen_draw.c`) through
  `rd_present_blank`, its presented output read back (`rd_read_presented`). At 800x600 (4:3) and
  at 1280x576 (20:9) with a safe-area inset at the left and the bottom, the bar at a half: the
  overlay drew exactly the rectangles `start_screen_rects` gives for that layout (the ones the
  shaderless OpenGL screen clears), every pixel of the fill and of the rest of the track its
  colour, the word "ICO" lit inside the centre box, no other pixel lit. A 64 x 16 picture offered
  (`start_screen_offer_picture`) is drawn in place of the word at the place
  `start_screen_picture_rect` gives, nothing lit outside it and the bar; one offered from another
  thread (the title letters' worker's way) is drawn there at the next present; with the draw's
  clock a picture new after the word is at half its weight half of `START_PICTURE_FADE_NS` in and
  whole at the fade's end; a line under the centre is lit inside its box only; the music's
  speaker, On and Off, is lit inside its box and no pixel is lit beside it (the screen has no
  volume control); the change's look
  has its title lit inside the title box, its own bar and no word in the centre
  ([PLATFORM.md](PLATFORM.md) has the screen). The program links the music's symbol's drawer
  (`start_symbol_draw.c`) and has no case for it: `start_symbol_draw` checks the symbol on the
  CPU.
- `rd_mesh_test.c`, the `letters_disc` case (a shard of `rd_mesh`; its entry is in
  [TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md)): the start-up screen's title letters
  read from a disc image through `Packet.c`'s strip order (`port/platform/start_letters_disc.c`
  `start_letters_read_disc`): a picture comes back, within `START_LETTERS_MAX_W` by
  `START_LETTERS_MAX_H`, with some and not all of its pixels lit; the line names the pack the
  models came from and how many of the three the title's animation placed.
  `ICO_START_LETTERS_PACK` names the pack, `ICO_START_LETTERS_PNG=<path>` writes the picture.
  SKIP without a disc image.
- `rd_draw_pattern.cmake` (`rd_draw_pattern_mali`, `rd_draw_pattern_powervr`,
  `rd_draw_pattern_adreno`, `rd_draw_pattern_desktop`; `rd_draw_pattern.cmake`; issue 179): the
  draw pattern gate ([TESTING.md](TESTING.md#the-draw-pattern-gate)): the fixtures of
  `test/fixtures/lists/draw_pattern.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)) once each
  under the profile's fakes with `rd_replay_tool --stats --game-selftests`, every count of each
  fixture's line in `test/draw_pattern/<profile>.txt` equal (the GPU draws and passes, the VU draw
  merge's draws, GPU draws, merged and alone, code 36's pairs fused, kept apart and each reason,
  under one pipeline already, the two-pass blend's draws drawn twice, their VU triangles and its
  colour pass alone, the pipelines made); a change fails with each count's old and new value and
  the sentence to update the table and name the change in the release's device checklist; a table
  marked `ungenerated` fails with the command that writes it (the target `rd_draw_pattern_tables`,
  `-DWRITE=1`). The path ran: the profile's fakes in each run's log, the game self-tests' line,
  every count's line, each fixture's declared `prepass_vertices` under `mali` and `desktop`, the
  two-pass blend's draws over the list under `mali`; SKIP without a device.

- `rd_diag_notes_test.c` (`rd_diag_notes`; `rd_diag_notes.cmake`, CPU): the display line's width
  note and the upload ring's grow words (`rd_diag_notes.c`, issue 179): the line at the start, the
  frame's width changed alone written once more with ` (written again: the frame's width changed
  from 512)`, later changes alone not, a change with another reason written without the words;
  the ring's words with no ring before, made and never used, made and used (`; the 32 MB ring it
  replaces was made 41.2 s before, last used 0.08 s before for 31 MB`), a new ring's note; short
  buffers cut and ended.
- `rd_ledger_test.c` (`rd_ledger`; `rd_ledger.cmake`, CPU; [SCENE_LEDGER.md](SCENE_LEDGER.md)):
  the scene ledger's tally and text from synthetic scenes. A model left out by each reason in
  ten ticks, twice in each, five of them between ticks: its row reads `never drawn; left out by
  <the reason's words> in 10 ticks (5 with the cameras between ticks), 20 draws or parts` (the
  port's tests in pictures, between ticks; the whole object's box `times`), and the header's
  counts. A model built and never drawn nor left out reads `never drawn, no reason recorded, 1
  mesh built`, before the drawn rows, counted in the header; carried into the next stage it reads
  `built before the stage began` while a drawn or left out row is not carried. A drawn row reads
  back with `sscanf` as put in (831 ticks, 1662 draws, two a tick counted as one tick). The
  replay's half added into the game's (one row a name). The table full: 256 rows in order, five
  names past it counted, a known name still found, stray rows and reasons ignored; a long name cut
  to 23 bytes, no name `(no name)`. The effects line (`none`; fog's last strength, shadow
  volumes' triangles). The text's bounds: 58 rows, 48 listed and `10 more models not listed`,
  every line the ledger's and under 1500 bytes, a 40-byte buffer cut and ended, no buffer
  nothing. The kept stages: the last four, oldest first, then the stage in play. The cost: a
  draw's tally over 4 million calls under 40 ns on average or within six times a control loop of
  the same additions in the same run. One model one row from the call sites' name sources (the
  mesh's name cut to 23 bytes, a model pack's `<model> part 12` cut inside `part`, the box cull's
  and the hide's whole name, for names of 10, 18 and 30 bytes); the row cache looked up only at a
  new id or epoch. A row hidden by the game's flag reads `hidden by the game's flag (its display
  flag off) in 3 ticks` and the header counts it apart from rows with no reason; a drawn row's
  triangles hidden by the content table and drawn over an overlap; an unnamed `(a grid)` row of
  the draw filter. The rows listed (issue 221): past 60 rows the game hid, a model built in the
  stage and never drawn (10790 triangles, then one of 12) and a model left out at times are
  listed, in that order before the hidden ones, and 15 rows counted. Textures: the counts line, the failed ones by name with why, the replaced ones
  by name, the table bounded at 256. The cost of a busy tick (3000 draws of 300 meshes, 60 box
  drops, 100 skips) over 2000 ticks, printed and under 250 us.
- `rd_switch_mem_test.c` (ctest `rd_switch_mem`, 3 s; Linux with glibc, not under a sanitizer): what
  the process holds over Graphics API switches (issue 243). The renderer made and ended on Vulkan
  (lavapipe) and OpenGL (llvmpipe) in turn, twice, with the start-up pipeline set, through the
  switch's own calls (`rhi_create_backend`, `rd_resume`, `rd_suspend`, `ico_mem_give_back`). After
  each end the allocator has no more in use than after the first (3 MB of room), and the anonymous
  resident memory is under a third of what it was with the renderer up. 77 without a software device.
- `rd_start_lost_test.c` (`rd_first_draw.cmake`): a graphics device lost in the start-up checks
  leaves nothing behind: the pre-pass's self-test on a device taken as lost, then the fog's and the
  checks after it, the rate card and the start-up set write neither results file and make no
  pipeline (`rd_start_lost_lost`); a loss inside the rate card leaves its file at `measuring`
  (`rd_start_lost_inside`); on a sound device both files hold results (`rd_start_lost_sound`).
- `rd_first_draw_layout`, `_tex`, `_fog`, `_selftest` (`rd_first_draw.cmake`): the renderer's own
  checks on llvmpipe taken as a virtual device whose driver compiles at a program's first draw, at
  OpenGL 4.3 without buffer storage: every pipeline drawn with when made, none left out, no GL error.
- `rd_upload_count_test.c` (`rd_upload_count`, `rd_upload_count_gl`; `rd_upload.cmake`): the texture
  uploads a picture makes, counted as the device's copies between settled pictures (issue 243). Two
  128x128 textures rewritten each picture in the Original preset: one upload each without
  mipmapping, four each under a TEX1 of MXL 3; the same bytes given again: none, also as a store of
  the same authored GS levels, and one for another level; the fog's table: one when it changes, none
  while it does not; another aspect, Original to Custom and back, two textures rewritten beside each
  change: those two alone; a texture stored under the TEX1 of its draws: nothing at its first draw;
  a texture bound before a mipmapped one keeps one level; levels that find no memory are none. No
  device: 77.
- `rd_upload_grow.cmake` (`rd_upload_grow`, `rd_upload_grow_gl`; `rd_upload.cmake`):
  `rd_upload_count_test --grow`, a texture drawn plain, then at MXL 1, at MXL 3, plain, at two MXL in
  one frame and rewritten, against the same with every chain made whole at once
  (`ICO_RD_FAKE_ALL_LEVELS=1`): SCENE after every frame the same bytes, each frame unlike the one
  before (its level was drawn), and the levels made growing 1, 2, 4. No device: SKIP.
- `rd_upload_ab.cmake` (`rd_upload_levels_ab`, `rd_upload_form_ab`, `rd_upload_form_storage_ab`,
  `rd_upload_trial_ab`;
  `rd_upload.cmake`): the fixtures of `test/fixtures/lists/upload.txt` in the Original preset twice,
  every PNG of the pass dump the same bytes: every mip chain whole (`ICO_RD_FAKE_ALL_LEVELS=1`)
  against the levels the draws reach, at the picture that uploads every texture and at the one after
  it, with fewer copies; the pixel unpack buffer against client memory on llvmpipe's OpenGL
  (`ICO_GL_FAKE_UPLOAD_MS`), without buffer storage (a 4.3 context) and with it, each run's line
  naming the form kept; `rd_upload_trial_ab` the same without buffer storage with desktop OpenGL's
  trial from the first upload (`ICO_GL_FAKE_UPLOAD_TRIAL=0`) and its line. No device: SKIP.
