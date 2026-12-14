# Test programs: port/render/test, continued (3)

The renderer's test programs, one entry each, continued from
[TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md) (the repo keeps every file under 256
KiB): the untextured screen draws' own entry (`rd_flat_hw.c`) with its bench row and its failed
self-test's probe, the OpenGL back end's second-source guard, the replay tool's layers word, and
the start-up screen as the renderer draws it. The entries read as [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)'s do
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
  whole at the fade's end; a line under the centre is lit inside its box only; the change's look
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
