# Test programs: port/render/test, continued

The renderer's test programs, one entry each, continued from
[TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md) (the repo keeps every file under 256 KiB):
the store plan, the pass cuts, the late pass, the lamps, the glow and shadow families and the pacing
tests, from `rd_store_plan_test.c` to `rd_glow_light_ab.cmake`. The entries read as that page's do
([Reading the entries](TESTING_PROGRAMS.md#reading-the-entries)).

- `rd_store_plan_test.c` (`rd_store_plan`, lavapipe, 77 without a device): the store plan's keep
  (`rd_store_plan.c`, [WORK_BUFFERS.md](WORK_BUFFERS.md#the-store-plan)) at Enhanced 16:9 2x: after
  the start's self-tests (`rd_fog_selftest`: DATE, the fx local read, the shadow count, the fog) and
  again at a new scene size (`rd_reset_scene`), SCENE's depth is not kept (the shadow count's frame
  reads it with no clear of its own and once kept it for the whole run); a new SCENE
  (`clearPending`) read in list 3 before any clear is not kept, and the next frame (list 0's clear
  and a Z-tested draw, then list 7 on WORK3 and on SCENE without touching the depth) drops at least
  one depth store; a frame reading SCENE's depth with no clear keeps it, the cleared frame then drops
  none and its record says `storeKept` 1, SCENE, since that frame and the reason
  `RD_STORE_WHY_KEEP`; no validation error. Between those, the PowerVR phone's frame 5354 in shape
  (list 0's Z-tested draws, the fog's touch in a pass of its own, the aura's passes on WORK3, list
  11's two screen sprites on SCENE without a Z test or Z write) with [video] effects_depth on and no
  effects program, as on the phone: exactly one depth store dropped (list 11's SCENE pass), as a whole
  frame and as a keep frame; with `rd__force_effects_depth` (an effects program's stand-in) none, the
  record's reason `RD_STORE_WHY_EFFECTS`, and no keep left after it; replayed with its presents,
  every record `rd_perf_pop` returns holds the drops its replay counted and `rd_perf_backend_text`
  says `stores: 1 depth` (with the effects depth `stores: 0 depth` and `nothing dropped in N
  replays, N of them: kept for an effects program`). The drops' bytes are `rd_store_plan_ab`'s
  (next).
- `rd_pass_cut_test.c` (`rd_pass_cut`, lavapipe, 77 without a device): the passes cut
  (`rd_pass_cut.c`, [WORK_BUFFERS.md](WORK_BUFFERS.md#passes-cut)) at Enhanced 16:9 2x under
  `ICO_RD_STORE_POISON=1`, each forced on against off (`rd__pass_cut_force`): a clear of WORK3 then
  a sprite on it textured from WORK2 (drawn just before): the clear taken by WORK3's pass
  (`clearsCarried` 1, one walk pass fewer), WORK3 and WORK2 byte for byte; the clear skip's
  decision on a frame's scan (AURA_WORK cleared, WORK0's sprite reading it, the constant read's note
  for it): skipped, but not with a later read, a depth or the cut off; after a skip a read of
  AURA_WORK shows the clear's colour (its green fill gone), a later replay drawing its left half
  leaves the right half the clear's colour, a later replay clearing it first leaves that clear; the
  last store: list 0 clears SCENE and draws Z-tested, list 4 draws on WORK3, then on SCENE a sprite,
  the depth's last touch and another sprite: `storeLastDropped` 1 on, 0 off, one depth store more
  dropped, SCENE byte for byte; a copy or a draw on another target between: 1 (the pass begun at
  the touch), a DATE draw between: 0 with one last store counted as kept for a DATE draw
  (`lastStoreWhy`, its words `1 last stores kept (1 a DATE draw)`), none counted for the others; a
  draw textured from WORK3 between while WORK3 is not readable: 1 (the pass begun at that draw); the
  pass's first draw and one between textured from WORK3 (readable from the first on): 1, the pass
  begun at the first draw, and the guard's frame after it drops it again; post sprites
  (`cellPost`): the glow's `cleanUpFB` pair into SCENE (constant fold; the second Z GEQUAL at Z 1,
  the depth's last touch in a pass of its own) drops that pass's store (1 on, 0 off, no reason
  counted), the same pair as a motion blur's keeps it (0, one reason: a post sprite), the aura's
  DATE sprite (TEST 0x34000) after a Z GEQUAL screen sprite leaves that sprite the last touch (1,
  no reason), SCENE byte for byte in each; the pass area forced on:
  list 0's pass (it takes SCENE's clear) and list 4's (full-frame sprites, one the frame's height)
  counted as kept whole (`passAreaWhy`: `2 passes kept whole (1 a clear as its load, 1 its draws
  cover the picture)`), none with the area off, SCENE byte for byte; no validation error.
- `rd_pass_cut_ab.cmake`: the fixtures of `test/fixtures/lists/pass_cut.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); the word `phone` marks the PowerVR phone's frames;
  an absent one FAILS) replayed with `--pass-dump --stats` under
  `ICO_RD_BLEND=fixed`, `ICO_RD_STORE_PLAN=1`, `ICO_RD_STORE_POISON=1` and `ICO_RD_FADES_FOLD=0`
  (list 11's sprites drawn, as the gate draws them: with the fold list 11's pass goes and the
  reduction's DISPLAY clear has no barrier left to be carried past) five times: every cut off
  (`ICO_RD_CLEAR_CARRY=0`, `ICO_RD_CLEAR_SKIP=0`, `ICO_RD_LAST_STORE=0`), each alone on, all on; at
  the phone's Resolution Auto with its paths (`ICO_RD_VU_PREPASS=0`, `ICO_RD_FOG_PATH=local`,
  `ICO_RD_DATE_PATH=stencil`; a narrower dump skips it) and at Enhanced 2x 4:3: every PNG
  (`PRESENT.png` and every named target) byte for byte against the off run, the off run cutting
  nothing, the same draws, the passes fewer by the clears carried and skipped, the depth stores
  dropped more by those at the last touch and fewer by at most one a clear carried or skipped (a
  cleared pass whose depth store the plan dropped goes with its carry: queen rd-00100 at Enhanced
  2x, 2 dropped with every cut off and 1 with its two clears carried); over the phone's frames at
  its setting each cut must cut something, the last touch counted on two more runs of those frames
  with `ICO_RD_CRACK_FILL=0` (every cut off, the last store alone on; compared byte for byte with
  each other), as the crack fill's read of SCENE's depth at list 7 keeps the fog's pass's depth
  store wherever it is drawn. The path ran: each fixture's declared `clear_carried` and
  `clear_skipped` on the all-on run, `last_store_dropped` on the `lastnf` run of a phone frame and
  on the all-on run of any other; a fixture no setting checked fails (`rd_pass_cut_ab`). No
  device: SKIP.
- `rd_date_cut_test.c` (`rd_date_cut`, lavapipe, 77 without a device after its CPU cases): DATE's
  passes without the depth (`rd_date_cut.c`, `rd_date_cut.h`): the rule on made-up commands (the
  shadow's three composites then a mesh draw: two depth-free runs, the third undecided; a draw that
  tests the depth between two DATE draws; a DATE draw after no alpha write in the run; a post
  sprite, a copy, a VU draw elsewhere; no run without a depth target, a depth-using or AA1 draw;
  integer scales only, `rd_date_cut_scale_ok`);
  every screen-family key with an unused depth has its no-depth twin in the start-up set; a frame in
  the composites' shape and two variants (a Z GEQUAL draw after the third composite in its pass, one
  between the first two) (`ICO_RD_DATE_PATH=snapshot`, `ICO_RD_BLEND=fixed`,
  `ICO_RD_STORE_POISON=1`) with the cut off and on (`rd__date_cut_force`): SCENE byte for byte, the
  scan's runs by ordinal (`rd__date_cut_last_runs`: 2, 2 and 1), a pass without the depth a run,
  none begun again, the same passes, 3 snapshots (1 the first, 2 after an alpha write) and store-plan
  drops, the passes with a depth fewer by the runs, the depth and stencil bytes asked lower by 4 to 5
  bytes a texel each way of each cut pass, the 10 s text's `; DATE: 2.0 passes`; no validation error.
- `rd_aura_paste_test.c` (`rd_aura_paste`, CPU): the aura's paste split's row proof
  (`rd_aura_paste.c`): the kernels' taps (nearest, bilinear with a fraction of 0 and 8, the B-spline,
  the box), the GS's V truncated toward 0, the addressing (CLAMP, REPEAT, the backing clamp), and the
  chain on the Pixel frame's geometry: WORK0 rows 0-111 carried into FEED128 rows 0-111 (CLAMP; 1-111
  under REPEAT), the paste's rows [0, 1062) of 1080 (CLAMP both), [11, 1062) (the paste on REPEAT),
  [21, 1062) (command 47 on REPEAT), the measured band rows 1072-1079 inside the band.
- `rd_aura_paste_ab.cmake` (`rd_aura_paste_ab`): the fixtures of
  `port/render/test/fixtures/lists/aura_paste.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a
  listed fixture that is absent FAILS) with `ICO_RD_AURA_PASTE=0` and `1`,
  `--pass-dump --stats`, `ICO_RD_VU_PREPASS=0`, at the phone's Resolution Auto and Enhanced 2x 4:3
  (both `ICO_VK_FAKE_LIMITS=moltenvk`), a desktop 16:9 window and issue 179's Mali-G52 at 1x into
  1612x720 (the `mali` profile of [TESTING.md](TESTING.md): no local read, so the split by the
  band's snapshot): every PNG byte for byte, the same passes and attachment MB (at the Mali's
  setting the MB stored and the depth's; the MB copied may grow by the band's copy, and SCENE's
  colour loaded by one SCENE, the load the whole paste's swap skips for the pass begun after it,
  which the band's pass keeps), the off run
  splitting nothing; at the phone's setting each fixture's declared `aura_paste_split` (the path
  ran: 1 on the PowerVR phone's, the Pixel's, issue 164's, issue 179's and issue 163's frames, 0 on
  a 4:3 capture whose paste is drawn whole) and every split with at most 32 band rows; at least one
  split over the list; at the Mali's setting at least one split, each by the band's snapshot (its
  once line in the run's log) and shading at most a quarter of SCENE's rows (the rows the paste
  shades with the split and without, printed). No device: SKIP.
- `rd_late_pass_test.c` (`rd_late_pass`, CPU, record-only): the late passes' predicate
  (`rd_late_pass.c` `rd__late_pass_class`) on made-up commands: state, NOPs, overlay text, a clear
  or copy of another target, a sprite into another target (untextured, from another target, the
  glow's mask from SCENE in the alpha-only form) and a sprite on SCENE the light plan skips (or, in
  the scan, may skip) wait; the upscale point, a clear or copy of SCENE, SCENE's colour or depth view
  sampled otherwise, DATE, SCENE's depth written, a drawn sprite on SCENE, the reduction, the fog, a
  screen prim, a VU draw and a shadow command do not, each with its reason; the aura's paste lands.
  The store plan's scan (`rd__late_pass_scan`, `rd__late_pass_scan_end`) over a DARK room's order:
  the fill's read at the aura's paste held (the plan ignored, `RD_LATE_ANY_PLAN`), at the band with
  no DARK plan and switched off, at the walk's end with no paste, at a screen prim before the
  paste; `rd__fx_alpha_only`.
- `rd_crack_held` (`rd_crack_test 2 held`, `ICO_VK_FAKE_LIMITS=moltenvk`; registered by
  `rd_late_pass.cmake`): the glow's `cleanUpFB`, a sprite into WORK0 (the fill's snapshot there), the
  glow's mask (SCENE's alpha into WORK2: SCENE's border repeat before it on the 640 GS pixel frame)
  and the aura's paste, with a crack 1/16 GS pixel wide at GS x 2.5 (texel 5 at 2x, the repeat's
  source column); the late pass forced with the plan ignored: one fill held into the paste's pass,
  none early, no fill pass of its own; against the late pass off (`rd__late_pass_force(0)`) SCENE's
  colour and depth byte for byte, one render pass fewer, the crack filled and each copy the repeat
  laid of it the filled texel's bytes; the main checks leave out the repeat's outer columns.
- `rd_crack_heldglow` (`rd_crack_test 2 heldglow`, the same fakes): `rd_crack_held`'s frame with a
  sprite into WORK2 under a Z GEQUAL test of SCENE's depth after the mask (a lamp's stand-in, no Z
  write) and the glow's paste (WORK0 added over SCENE, Cs * FIX + Cd at FIX 128, the fx plan's
  premultiplied add) in place of the aura's: the fill held into the glow's paste pass
  (`latePassGlowHeld` 1), the same checks.
- `rd_crack_defer` (`rd_crack_test 2 defer`, the same fakes): `rd_crack_heldglow`'s frame with the
  aura's paste (list 8) after the glow's, and the aura's own sprite into WORK1 between them (without
  it the late pass off draws both pastes in one pass on SCENE): the glow's paste deferred to the aura's paste pass
  (`latePassDeferred` 1, none early) and the fill held on to it (`latePassHeld` 1, none in the
  glow's pass), the same checks with two render passes fewer than the late pass off.
- `rd_crack_join` (`rd_crack_test 2 join`, `ICO_VK_FAKE_LIMITS=moltenvk`; `rd_late_pass.cmake`; its
  untextured flat sprites at 2x come out the same bytes, the dumps' textured menu text within
  [DIVERGENCES.md](DIVERGENCES.md) VD-31's bound):
  `rd_crack_aura`'s frame with two list 11 commands after the paste (a blended sprite each into
  SCENE, Z ALWAYS, no Z write, right of the slit): with the late pass both drawn in the paste's pass
  without SCENE's depth (2 draws, 1 pass joined); against the join off
  (`rd__late_pass_force(RD_LATE_FILL)`) SCENE's colour and depth byte for byte, one render pass
  fewer.
- `rd_late_pass_ab.cmake` (`rd_late_pass_ab`, `rd_late_pass_gl`): the fixtures of
  `port/render/test/fixtures/lists/late_pass.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a
  listed fixture that is absent FAILS; after a name `heldN` and `joinN`, re-derived from a run of the
  fixture, and `none` for a fixture the late pass must leave alone) with `ICO_RD_LATE_PASS=0` and `1`, `--pass-dump --stats`, `ICO_RD_VU_PREPASS=0`, at the
  PowerVR phone's Resolution Auto (2364x1080, Full height and pixel) and at Enhanced 2x 4:3, both under
  `ICO_VK_FAKE_LIMITS=moltenvk`; the `_gl` twin the phone's setting on OpenGL (llvmpipe, the aura's
  paste through a snapshot: no fill held in a DARK room, one held into the glow's paste pass in a
  LAMPS room, no list 11 join). Each pair: every PNG byte for
  byte, the same draws but the border's block draws the stats name, the passes fewer by exactly the fills held, the glow pastes deferred to the
  aura's pass and the passes list 11's draws joined, the crack fill's own passes by the fills held, the colour MB loaded and stored each fewer
  by at least the MB the stats name for the held fills and the deferred pastes and at most that and
  the joined passes' MB
  (within 0.02), the depth and stencil MB loaded not higher, stored not higher but by up to 1.25
  times the held fills' MB where a fill went into the glow's paste pass (the lamps' pass keeps its
  depth store), the same without a join or a glow pass fill, the copy MB the same,
  the off run holding and joining nothing; the fixtures the list marks hold that many fills at the
  phone's setting (on OpenGL none held or drawn early) and join as many passes (`joinN`); where the
  on run joined a pass, SCENE, DISPLAY and PRESENT may
  differ by at most 3 levels on at most 800 pixels (`png_level_diff.py`; [DIVERGENCES.md](DIVERGENCES.md)
  VD-31, measured at most 537 pixels and 3 levels), every other target the same bytes; at least one
  fill held and one pass joined over the list on Vulkan. The path ran: on the on run of every pair
  the fixture's declared `crack_pixels` (the cracks are where the generated geometry leaves gaps, so
  each fixture declares the fill drawn at the settings it runs at), at the phone's setting the late
  pass acting on every fixture (a fill held or drawn early, a glow paste deferred or a pass joined;
  none at all on a `none` fixture), a fixture the phone's setting (OpenGL: its one setting) did not
  replay failing. No device: SKIP.
- `rd_lamps_test.c` (`rd_lamps`; `rd_lamps.cmake`, CPU): the lamps' glow for less's pure parts
  (`rd_lamps.c`): `ICO_RD_LAMPS`'s words, the class's default (the band everywhere, the area on the
  PowerVR and desktop classes under Vulkan with the pass area, never another class, a faked phone
  vendor, OpenGL or D3D), the rects' union and 32 x 32 tiles, a GS box's texels on the boot
  corpus's 512 x 512 frame at 2364 x 1080 and on the phone's 848 x 448 frame under Full pixel's
  crop (every texel centre of the box inside the rect, a box off the target none), a lamp's box
  from its stream's bound through an orthographic and a perspective matrix
  (`rd__vis_hiz_occludee`, then the texels: every vertex's and every point's between two vertices
  inside; a corner behind the eye refused), the switch's words (owed, wholepad, fold4, lowres,
  fillhold; lowres and fillhold outside `1` and `all`) and the defaults (the band, owed and wholepad
  everywhere, fillhold nowhere; the fold of two pairs nowhere since the phone's 2026-11-12 measurement;
  lowres asked for by its word alone), the lamps' per-vertex box (`rd__lamps_vertex_box`: a
  diagonal stream whose bound's corner is behind the eye, which the corners' box refuses, boxed
  with every point between its vertices inside; a vertex behind the eye and a lane not finite
  refused), and the area's pick (the region unknown, nothing lit, WORK2 but a tile, the tiles
  round both).
- `rd_lamps_ab.cmake` (`rd_lamps_ab`, `rd_lamps_gl`; `rd_lamps.cmake`): the fixtures of
  `port/render/test/fixtures/lists/lamps_ab.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a
  listed fixture that is absent fails: the title's castle with its lamps, 512 x 512 GS, and the
  Pixel's opening lamps frame, 848 x 448, both with the lamps generated on WORK2 by the placement
  rules; the title with the sun off the picture and the opening's dark room; the title's and the
  opening's sun; the visibility test at its default), each
  replayed twice in one run (`--repeat 2`: the first lamps replay of a renderer is whole, the area
  from the second) with `ICO_RD_LAMPS=0` and with the parts on (the Mali and OpenGL rows' "on" the
  class's defaults as `ICO_RD_LAMPS=noglowblur`: the glow blur, on by default, is not
  byte-identical and has its own A/B), `--pass-dump --stats`, at the
  PowerVR phone's profile (`ICO_VK_FAKE_LIMITS=moltenvk`, `ICO_RD_VU_PREPASS=0`,
  `ICO_RD_LATE_PASS=1`, Enhanced 2364x1080, Full height and pixel, `ICO_RD_LAMPS=1`), the same
  under `ICO_RD_LAMPS_POISON=1` and `ICO_RD_STORE_POISON=1`, lavapipe's desktop profile at
  Enhanced 2x 4:3 (`ICO_RD_LAMPS=1`) and the Mali fakes (`ICO_VK_FAKE_LIMITS=mali`,
  `ICO_VK_FAKE_VENDOR=0x13B5`, the class's default: no area); and two sequences on the title's
  frames, named by the list's `seq=` words (`--prev` the whole frame, then the lamps frame twice;
  `--prev` the lamps frame `--prev` the dark frame, then the lamps frame: the area on the last
  replay of each); the
  `_gl` twin the desktop setting on OpenGL (llvmpipe, the area off, the band lazy). Each pair:
  every PNG byte for byte, the same draws, the passes fewer by the bands left lazy exactly, the
  colour loaded the same, the colour stored and cleared fewer by the stats' saved bytes and the
  bands' (WORK2_PAD's texels x 4), the depth and stencil loaded and stored fewer by the saved
  bytes (two hundredths of a MB; not under the poison), the saved colour bytes 4 x the texels the
  area left; the off run no area and no band; one planned lamps pass a lamps replay, never whole
  for the region unknown; an area at least once at the phone, poison and desktop settings and in
  both sequences, none at the Mali and OpenGL settings, a band at every setting; the path ran:
  each fixture's declared `glow_plan`, `lamps_bands_lazy` and `lamps_owed` on the run with the
  parts on at every setting, and its `lamps_area_passes` where the area is on. The dark and whole
  frames: the passes fewer also by the dark
  plan's WORK0 alpha sprites owed and by the passes of two blur pairs (`fx_blur4_ps`), the same
  pairs folded as the off run, four passes of two where the off run folded nine pairs (at the
  phone, poison, desktop settings and the sequences; none at Mali and OpenGL), the colour loaded
  fewer by a WORK0 a pass of two pairs and stored fewer by that and the owed sprites' WORK0, an
  owed sprite at every setting. No device: SKIP.
- `rd_lamps_fillpaste_ab.cmake` (`rd_lamps_fillpaste_ab`; `rd_lamps.cmake`): the crack fill drawn
  in the glow's paste pass against a pass of its own, on the fixtures of
  `port/render/test/fixtures/lists/lamps.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed
  fixture that is absent fails; the word `nocull` after a name replays it with `ICO_RD_CULL=off`
  in every arm, which keeps the generated lamps in the glow's chain), `--pass-dump --stats` at the
  PowerVR phone's profile (`ICO_VK_FAKE_LIMITS=moltenvk`, `ICO_RD_VU_PREPASS=0`,
  `ICO_RD_LATE_PASS=1`, `ICO_RD_CRACK_SWAP=1`, Enhanced 2364x1080, Full height and pixel) with
  `ICO_RD_LAMPS=pad+owed+wholepad+lowres`, the same `+fillpaste`, and that under
  `ICO_RD_LAMPS_POISON=1`: every PNG byte for byte, each fill drawn in the paste's pass one pass
  fewer or (in an aura's paste pass) at least 9 MB of colour less loaded, never more colour
  loaded; the path ran: each fixture's declared `lamps_fillpaste_fills` on the `+fillpaste` run
  (`>=1` on the three lamps frames, `=0` where the chain is drawn whole), at least one fill landed
  over the list. No device: SKIP.
- `rd_glow_blur_test.c` (`rd_glow_blur`; `rd_glow_blur.cmake`, CPU): the glow's blur in two
  passes, its pure parts (`rd_glow_blur.c`): the word `glowblur` of `ICO_RD_LAMPS` (alone, with
  others, not in `1`), its text, the default bits by `RD_GLOW_BLUR_DEFAULT`, every reason's text;
  the operator of the ten pairs as recorded at 4:3 (the boot corpus's `rd-00400`, WORK0 256 x 128)
  and on the phone's 848 x 448 (`v3677`, 424 x 128): rows summing to 1, offsets within 8 texels,
  nothing above 1 % left out of a row's taps, the gains (139/128)^10, (136/128)^10,
  (132/128)^10 and 1, the texel itself on the top row and (4:3) the left column, a spread above
  1 texel somewhere, the table's round trip; the two passes emulated as the shader computes them
  (the table decoded, hardware bilinear with 8-bit fractions, the across pass stored to 8 bits,
  the gains and the loss) against the chain in the GS's integers on a fixed picture of lamp-like
  blobs: WORK0's RGB at most 25 levels apart and 0.40 on average, alpha at most 8 (the evidence's
  Python mirror gave 21, 0.12 and 5); the refusals (a pass 1's colour, a pass 2 not covering
  WORK0, one pair, a constant added).
- `rd_glow_blur_ab.cmake` (`rd_glow_blur_ab`, `rd_glow_blur_gl`; `rd_glow_blur.cmake`): the glow's
  blur in two passes (DIVERGENCES.md VD-33) on the fixtures of `test/fixtures/lists/glow_blur.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): two frames with the sun's fans, a white ribbon; two lamps rooms replayed with the cull off, the list's
  `nocull` word, whose chain carries no light; four dark frames),
  `ICO_RD_LAMPS=pad+owed+wholepad` against `...+glowblur`, `--pass-dump --stats`,
  `ICO_RD_VU_PREPASS=0 ICO_RD_LATE_PASS=1`, at the phone's Resolution Auto under
  `ICO_VK_FAKE_LIMITS=moltenvk`, Enhanced 2x, 3x and 4x at 4:3, the Mali fakes (no blur fold),
  Original 4:3 at 1x (`--aspect 4:3`), Enhanced 1x and the poison; a fixture the phone's setting leaves as recorded is checked there (every
  PNG the same bytes) and not run at the others. Where a chain was drawn in two passes: the passes
  fewer by the chain's as today draws them less two (2 P less the pairs folded), SHADOW0..2 and
  WORK2_PAD the same bytes, WORK0 within 48 levels of today's, WORK3 within 36, DISPLAY and PRESENT
  within 26 (RGB; the bounds are the game's frames', the sun frame v2278 46, 34 and 23; printed per fixture, `glow blur measure:`, and as each setting's maxima), the
  shimmer at the phone's setting, 2x, Original 1x and Enhanced 1x (WORK3's change under `--jitter 0.5,0.5`) at most 5/4 of
  today's + 4 (every scale takes it, Original 1x included); the poison every PNG the
  same bytes; a chain in two passes over the list at each measured setting. The path ran: at every
  measured setting it runs at, the glowblur arm shows each fixture's declared `glow_chains` (on the
  fixture or its list line); a fixture no setting checked fails. `rd_glow_blur_gl`:
  the phone's setting on OpenGL (llvmpipe). No device: SKIP.
- `rd_paste_spec_test.c` (`rd_paste_spec`; `rd_paste_spec.cmake`, CPU): the glow's paste by its own
  entry (`port/render/rd_paste_spec.c`): the bits `fx_paste_ps` holds and reads; the gate on the
  phone's paste DrawCB taken, with any TFX, FBA, the As form, AREF without ATE and an unset source
  scale; each held flag, TEXFMT not RGBA32, ATE, a scaled or cropped source refused with its reason;
  a key with a depth, the subtract, another entry, format or sample count refused; the general key
  `rd__fx_enumerate`'s premultiplied add, its twin added by the module's stand-in (one key more);
  `ICO_RD_PASTE_SPEC`'s words; the attempt ledger's row through its decider.
- `rd_paste_spec_ab.cmake` (`rd_paste_spec_ab`, `rd_paste_spec_sabotage`, `rd_paste_spec_gl`;
  `rd_paste_spec.cmake`): the fixtures of `test/fixtures/lists/paste_spec.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): three frames with the sun's fans, two lamps rooms
  replayed with the cull off, three dark frames),
  `ICO_RD_PASTE_SPEC=0` against `=1`, `--pass-dump --stats`, at the phone's Resolution Auto under
  `ICO_VK_FAKE_LIMITS=moltenvk` with `ICO_RD_LATE_PASS=1`, Enhanced 2x at 16:9 and
  Original 4:3 at 1x: every PNG the same bytes, the same draws and passes and pastes seen, arm 0 off,
  arm 1 on with its self-test passed, at least one paste by `fx_paste_ps` at the phone's setting and
  2x. The path ran: at the phone's setting arm 1 shows each fixture's declared `paste_spec_seen` and
  `paste_spec_taken` (on the fixture or its list line); a fixture that setting did not check fails.
  `_sabotage`: the phone's setting with `=sabotage`: the self-test failed at a
  texel, no paste by it, the same bytes, the declared `paste_spec_seen` shown. `_gl` (label gl): the
  phone's setting on OpenGL: off (the module is Vulkan's alone), the same bytes, the declared
  `paste_spec_seen` shown.
- `rd_reduce_spec_test.c` (`rd_reduce_spec`; `rd_reduce_spec.cmake`, CPU): the reduction by its
  own entry at scale 1 (`port/render/rd_reduce_spec.c`): the bits `fx_reduce_ps` holds and reads;
  the gate on `fx-mali-frame`'s reduction DrawCB taken, with the fades fold's words, any TFX, FBA,
  TEXA and AREF words without ATE and an unset source scale; each held flag, the black sprite (no
  TEXTURED), TEXFMT not RGBA32, ATE, a scaled or cropped source refused with its reason; a key
  with a depth, a colour mask, the UINT twin, another entry, format or sample count refused; the
  general key the blur family's own (`rd__enumerate_reachable_blur`), its twin added by the
  module's stand-in (one key more) and not by the bench's variant off; another post sprite neither
  taken nor counted, the reduction counted and kept without the module; the loss ladder's rung
  (`ICO_LOSS_ROW=1` at init: off, no key, the reduction counted as off; unset: asked again);
  `ICO_RD_REDUCE_SPEC`'s words.
- `rd_reduce_hw_test.c` (`rd_reduce_hw`; `rd_reduce_hw.cmake`): the reduction above 1x by its
  own entry's pure parts: a key of the reduction's form taken (both sprite vertex entries, the
  `_nodual` pass) and each field that picks another module or state refused (the other nodual
  bits, another fragment entry, a destination read, a UINT or depth format, a blend, a mask, a
  stencil, AA1, MSAA, the alpha test's split, lines); each held flag refused, the run-time ones
  free; the twin; the start-up set's twins (none without the module, one for a key of the form
  with a stand-in); the note and the turn (nothing outside the window, counted and kept without the
  module inside it); the loss ladder's rung; `ICO_RD_REDUCE_HW`'s words.
- `rd_reduce_hw_ab.cmake` (`rd_reduce_hw_ab`, `rd_reduce_hw_sabotage`; `rd_reduce_hw.cmake`): the
  fixtures of `test/fixtures/lists/reduce_hw.txt`, `ICO_RD_REDUCE_HW=0` against `=1`,
  `--pass-dump --stats`, at the PowerVR phone's setting (Enhanced 2364x1080, full height, Full
  pixel, the tile class's fakes), Enhanced 2x and 3x at 4:3 at full height, and the phone's
  setting without dual-source blending: every PNG the same bytes, the same draws and passes, arm 0
  off, arm 1 on with its self-test passed and every reduction above 1x by `sprite_reduce_ps`, at
  least one at each setting; the path ran at the phone's setting (`reduce_hw_seen`,
  `reduce_hw_taken`); the sabotage twin refused at the phone's setting.
- `rd_mblur_spec_test.c` (`rd_mblur_spec`; `rd_mblur_spec.cmake`): the motion blur by its own
  entry's pure parts: the motion blur's DrawCB taken, each held flag and each missing fixed one
  refused with its reason, the run-time ones free, an alpha test and another key (the UINT twin, a
  depth, a mask) refused; the twin key; no start-up key without the module; the draw counted and
  kept without the module, another post kind not counted; the loss ladder's rung;
  `ICO_RD_MBLUR_SPEC`'s words.
- `rd_mblur_local_test.c` (`rd_mblur_local`; `rd_mblur_local.cmake`): the motion blur on the
  local read by its own entry's pure parts: the gate on the motion blur's DrawCB and key (the
  run-time flags free; each flag the entry holds clear or set, an alpha test, another key
  refused); the 10 s line's text.
- `rd_mblur_local_ab.cmake` (`rd_mblur_local_ab`, `rd_mblur_local_sabotage`;
  `rd_mblur_local.cmake`): the fixtures of `test/fixtures/lists/mblur_local.txt` under the tile
  class's fakes with lavapipe's local read (`ICO_VK_FAKE_LIMITS=moltenvk`) at the PowerVR phone's
  setting and at Original 1x, `ICO_RD_MBLUR_LOCAL=1` against `=0`: every PNG of `--pass-dump`
  (PRESENT.png among them at the phone's setting; Original 1x has no `--present`, so its
  targets alone) the same bytes, the same draws and passes, arm 1's self-test passed
  and every motion blur on the local read drawn by `fx_local_mblur_ps` (the fixture's declared
  `mblur_local_seen`, `mblur_local_taken` at the phone's setting); `_sabotage`: the self-test
  refuses ("failed at texel"), none drawn by the entry, the PNGs byte for byte.
- `rd_mblur_spec_ab.cmake` (`rd_mblur_spec_ab`, `rd_mblur_spec_sabotage`; `rd_mblur_spec.cmake`):
  the fixtures of `test/fixtures/lists/mblur_spec.txt`, `ICO_RD_MBLUR_SPEC=0 ICO_RD_SWAP_LOAD=1`
  against `ICO_RD_MBLUR_SPEC=1`, `--pass-dump --stats`, at the Pixel 4 XL's Enhanced window
  (3040x1440, full height, the tile class's fakes without the local read, as its driver: with it
  the fx plan draws the motion blur by `fx_local_ps`), Original 1x, Enhanced 2x at 4:3 and the
  Pixel 4 XL's setting without dual-source blending (Original and 2x in lavapipe's class, whose UINT
  views arm 0 draws through): every PNG the same
  bytes (the swap's pass unloaded in arm 1), the same draws and passes, arm 0 off, arm 1 on with its
  self-test passed and every motion blur by `fx_mblur_ps`; the path ran (`mblur_spec_seen`,
  `mblur_spec_taken`); the sabotage twin refused.
- `rd_soft_hw_test.c` (`rd_soft_hw`; `rd_soft_hw.cmake`): the softening's composite by the lean
  entry's pure parts: the composite's key taken (a LERP blend, a depth neither tested nor written,
  the `_nodual` pass, the two-pass blend's colour and alpha passes) and each field that refuses it;
  the held flags; which command's note a bind takes (inside a screen run and outside one); the
  start-up set's twins (one for the blended key with a stand-in module, two without dual-source
  blending, none for the reduction's own form or another key); no note outside the softening's
  pass, the unnoted bind untouched; `ICO_RD_SOFT_HW`'s words.
- `rd_soft_hw_ab.cmake` (`rd_soft_hw_ab`, `rd_soft_hw_sabotage`; `rd_soft_hw.cmake`): the fixtures
  of `test/fixtures/lists/soft_hw.txt`, `ICO_RD_SOFT_HW=0` against `=1`, at the Pixel 4 XL's
  Enhanced window, Original 1x, Enhanced 2x and without dual-source blending: every PNG the same
  bytes, the same draws and passes, arm 1 on with every composite draw by `sprite_reduce_ps` (each
  pass of the pair without dual-source blending); the path ran (`soft_hw_seen`, `soft_hw_taken`);
  `_sabotage` at the Pixel 4 XL's setting with and without dual-source blending: the self-test
  refuses (`failed at texel`), arm 1 off with the same bytes.
- `rd_flat_hw_test.c` (`rd_flat_hw`; `rd_flat_hw.cmake`): an untextured screen draw by its own
  entry's pure parts: the key's form taken (a LERP blend, none, a depth neither tested nor written,
  the two-pass blend's colour and alpha passes) and each field that refuses it; a textured DrawCB
  and each held flag refused, the run-time words free; the twin; the start-up set's twins (the
  blended and the unblended key with a stand-in module, the blended key's pair and the unblended
  key's pass without dual-source blending, none for another key); the note (a textured draw not
  seen, an untextured one kept for want of the module, off on the loss ladder's rung, by the
  switch's 0 and by the bench's force), the unnoted bind untouched; `ICO_RD_FLAT_HW`'s words.
- `rd_flat_hw_ab.cmake` (`rd_flat_hw_ab`, `rd_flat_hw_sabotage`; `rd_flat_hw.cmake`): the paused
  fixtures of `test/fixtures/lists/flat_hw.txt`, `ICO_RD_FLAT_HW=0` against `=1`, at the Pixel 4
  XL's Enhanced window, Original 1x, Enhanced 2x and without dual-source blending: every PNG the
  same bytes, the same draws and passes, arm 1 on with at least one untextured draw by
  `sprite_flat_ps` and none more than seen; the path ran (`flat_hw_seen`, `flat_hw_taken`);
  `_sabotage` at the Pixel 4 XL's setting with and without dual-source blending: the self-test
  refuses (`failed at texel`), arm 1 off with the same bytes.
- `rd_mask_spec_test.c` (`rd_mask_spec`; `rd_mask_spec.cmake`): the glow's mask by its own
  entry's pure parts: the mask's DrawCB taken (every free bit), each held flag refused, a DrawCB
  without TEXTURED or ALPHA_ONLY refused, a key of another entry, format, destination read or
  sample count refused; the twin; the start-up set's twin of the alpha-alone `fx_frame_ps` key
  (none for its premultiplied form or another entry); the draw counted and kept for want of the
  module, off on the loss ladder's rung, by the switch's 0 and the bench's force;
  `ICO_RD_MASK_SPEC`'s words.
- `rd_mask_spec_ab.cmake` (`rd_mask_spec_ab`, `rd_mask_spec_sabotage`; `rd_mask_spec.cmake`): the
  fixtures of `test/fixtures/lists/mask_spec.txt`, `ICO_RD_MASK_SPEC=0` against `=1`, at the Pixel 4
  XL's Enhanced window with and without dual-source blending (the tile class's fakes: the fx plan
  on, the glow fold off): every PNG the same bytes, the same draws and passes, arm 1 on with every
  mask by `fx_mask_ps`; the path ran (`mask_spec_seen`, `mask_spec_taken`); `_sabotage`: the
  self-test refuses (`failed at texel`), arm 1 off with the same bytes.
- `rd_a1x_hw_test.c` (`rd_a1x_hw`; `rd_a1x_hw.cmake`): a screen draw above 1x by its own entry's
  pure parts: the key's form and the fields that refuse it; TEXTURED and ABOVE1X wanted, each held
  flag refused, the pairs and the clamps free; the twin; the start-up set's twins; the note (a draw
  not above 1x not seen, one above 1x kept for want of the module, off on the loss ladder's rung,
  by the switch's 0 and the bench's force); `ICO_RD_A1X_HW`'s words.
- `rd_a1x_hw_ab.cmake` (`rd_a1x_hw_ab`, `rd_a1x_hw_sabotage`; `rd_a1x_hw.cmake`): the fixtures of
  `test/fixtures/lists/a1x_hw.txt`, `ICO_RD_A1X_HW=0` against `=1`, at the Pixel 4 XL's Enhanced
  window, the same with the box's pairs (`ICO_RD_AA0_PAIRS=1`), Enhanced 2x and without
  dual-source blending: every PNG the same bytes, the same draws and passes, arm 1 on with at least
  one draw by `sprite_a1x_ps` and none more than seen; the path ran (`a1x_hw_seen`,
  `a1x_hw_taken`); `_sabotage` at the Pixel 4 XL's setting and without dual-source blending: the
  self-test refuses, arm 1 off with the same bytes.
- `rd_fx_plain_test.c` (`rd_fx_plain`; `rd_fx_plain.cmake`): a blur sprite without a blend by its
  own entry's pure parts: the free bits taken (above 1x, without the kernel, untextured), each held
  flag refused, a key of another entry (the UINT twin, `fx_frame_ps`, the twin), format,
  destination read or sample count refused; the twin; the start-up set's twin of the unblended
  key alone; a draw another entry took not counted; the counts (no module, the loss ladder's rung,
  the switch's 0, the bench's force); `ICO_RD_FX_PLAIN`'s words.
- `rd_fx_plain_ab.cmake` (`rd_fx_plain_ab`, `rd_fx_plain_sabotage`; `rd_fx_plain.cmake`): the
  fixtures of `test/fixtures/lists/fx_plain.txt`, `ICO_RD_FX_PLAIN=0` against `=1`, at the Pixel 4
  XL's Enhanced window, Original 1x, Enhanced 2x and without dual-source blending: every PNG the
  same bytes, the same draws and passes, arm 1 on with at least one sprite by `fx_plain_ps` and
  none more than seen; the path ran (`fx_plain_seen`, `fx_plain_taken`); `_sabotage`: the
  self-test refuses, arm 1 off with the same bytes.
- `rd_fx_blend_test.c` (`rd_fx_blend`; `rd_fx_blend.cmake`): a blended blur sprite with its
  destination read by its own entry's pure parts: ABE and DST with the free bits taken (above 1x,
  without the kernel, untextured), ABE or DST alone and neither refused, each held flag refused, a
  key of another entry (the UINT twin, `fx_frame_ps`, `fx_plain_ps`, `fx_mblur_ps`, the twin),
  format, the local read or sample count refused; the twin; the start-up set's twin of the key
  without a hardware blend alone; a draw another entry took not counted; the counts (no module,
  the loss ladder's rung, the switch's 0, the bench's force); `ICO_RD_FX_BLEND`'s words.
- `rd_fx_blend_ab.cmake` (`rd_fx_blend_ab`, `rd_fx_blend_sabotage`; `rd_fx_blend.cmake`): the
  fixtures of `test/fixtures/lists/fx_blend.txt` (the word `pastewhole`: both arms with
  `ICO_RD_AURA_PASTE=0`), `ICO_RD_FX_BLEND=0` against `=1`, at the Pixel 4 XL's Enhanced window,
  Original 1x, Enhanced 2x and without dual-source blending: every PNG the same bytes, the same
  draws and passes, arm 1 on with at least one sprite by `fx_blend_ps` and none more than seen;
  the path ran (`fx_blend_seen`, `fx_blend_taken`), some seen over the list at the two settings
  without the local read; `_sabotage`: the self-test refuses, arm 1 off with the same bytes.
- `rd_fx_box_test.c` (`rd_fx_box`; `rd_fx_box.cmake`): the glow's reduction at fixed taps' pure
  parts: the box's most taps an axis (9 across up to step 257, 13 down up to 385); the gate (the
  glow's DrawCB, flags 0x2179 and steps 240 x 360, taken under `fx_plain_ps`'s key; another key, a
  multisampled one, a blend, the destination read, DATE, the fades fold, at 1x, untextured, a TEXA
  format, steps past the window or not the box refused); `rd__fx_box_inside` on the self-test's two
  cases and the Pixel 4 XL's glow with Full pixel's crop: every texel of the inside has its whole
  window inside the source and its TEX0 size under both roundings of U s and either neighbour of the
  crop's round (a C mirror of `fx_sprite_ps`'s su and the first tap), and the inside holds all but a
  few edge columns and rows; a source too small has none; `rd__fx_box_rest` tiles the scissor with
  the inside, each texel once; `box_fixed.hlsli`'s 9 x 13 window and `common.hlsli`'s box bounds.
- `rd_fx_box_ab.cmake` (`rd_fx_box_ab`, `rd_fx_box_sabotage`; `rd_fx_box.cmake`): the fixtures of
  `test/fixtures/lists/fx_box.txt`, `ICO_RD_FX_BOX=0` against `=1`, at the Pixel 4 XL's Enhanced
  window, Original 1x, Enhanced 2x and without dual-source blending: every PNG the same bytes, the
  same passes and no fewer draws, arm 1 on with none more than seen; the path ran (`fx_box_seen`,
  `fx_box_taken`), taken over the list at the tile settings; `_sabotage`: the self-test refuses,
  arm 1 off with the same bytes.
- `rd_fx_straight_test.c` (`rd_fx_straight`; `rd_fx_straight.cmake`): the straight-line entries'
  pure parts: the switch's words; which entries each replaces (`fx_blend_ps` the aura's;
  `fx_mblur_ps`, `fx_mblur_gather_ps`, `fx_mblur_direct_ps` and `fx_mblur_forms_ps` with its direct
  taps the motion blur's); the gate (the phone's DrawCBs, flags 0x1099 with TEXA word 0x100 and
  ALPHA 0x64, and with RGBA32 and ALPHA 0x44, taken with CLAMP_S, CLAMP_T, PABE and FBA either way;
  ABOVE1X, DATE, DECAL, the fades fold, no TCC, another TEXA word or register, COLCLAMP off, the
  aura's alpha test, no source scale refused); `rd__fx_straight_inside` on the Pixel 4 XL's motion
  blur and aura paste (SCENE 3042 x 1440 at 3.75 x 3.214 with Full pixel's 9 texels cut) and the
  self-test's cases: every texel of the inside covered with both taps of each axis inside the source
  and its TEX0 size under a C mirror of the entry's float steps (the divide's result and two
  neighbours either way, both roundings of round()), all but a few edge columns and rows inside;
  none at 1x; the shader's words and no branch keyword in the entries' bodies.
- `rd_fx_straight_ab.cmake` (`rd_fx_straight_ab`, `rd_fx_straight_sabotage`; `rd_fx_straight.cmake`):
  the fixtures of `test/fixtures/lists/fx_straight.txt`, `ICO_RD_FX_STRAIGHT=0` against `=1`, at the
  Pixel 4 XL's Enhanced window with and without the local read, Enhanced 2x and without dual-source
  blending: every PNG the same bytes, the same passes and no fewer draws, the same sprites seen,
  arm 0 off with none split, arm 1 on with none more than seen; over the list each entry split at
  least once at the Pixel 4 XL's setting; `_sabotage`: both self-tests refuse, none split, the same
  bytes.
- `rd_crack_straight_test.c` (`rd_crack_straight`; `rd_crack_straight.cmake`): the crack fill's
  straight-line entries' pure parts and a C mirror: the switch's words; the entries for the reaches
  2 x 2 and 3 x 2 (the Pixel 4 XL's at 3.75 x 3.214 and 5.938 x 2.512) and none for 1 x 1, 3 x 3,
  2 x 3, 0 x 0; the gate (the phone's fill, COPY KEEP_A EARLY GATHER, with the whole mask and RGB
  alone, taken; the count's and `crack_fill1_ps`'s keys, a depth attached, a multisampled key,
  without COPY or EARLY, a reach of 0 or not whole, a border block's column refused);
  `rd__crack_straight_inside` at SCENE 3042 x 1440 (3036 x 1434 and 3034 x 1434), clipped to a
  scissor, none on the edge, every tap inside; `crack_at` (with `crack_depth`'s clamp and the early
  leave) against the straight form in C over six random depths at both reaches, the same verdict
  and end at every inside texel with cracks and early leaves among them; no branch keyword after the
  early leave in the shader's text, no discard.
- `rd_crack_straight_ab.cmake` (`rd_crack_straight_ab`, `rd_crack_straight_sabotage`;
  `rd_crack_straight.cmake`): the fixtures of `test/fixtures/lists/crack_straight.txt`,
  `ICO_RD_CRACK_STRAIGHT=0` against `=1`, at the Pixel 4 XL's Enhanced window without the local
  read, the PowerVR phone's setting and Enhanced 3x: every PNG the same bytes, the same passes, at
  most 4 draws more a split, the same fills seen, arm 0 off with none split, arm 1 on with none more than seen; over
  the list each entry split at least one fill; `_sabotage` (the Pixel 4 XL's setting): the
  self-test refuses, none split, the same bytes.
- `rd_fog_straight_test.c` (`rd_fog_straight`; `rd_fog_straight.cmake`): the fog's straight-line
  entry's pure parts and a C mirror: the switch's words; the gate (the game's fog, Z GEQUAL,
  MODULATE with TCC, PABE 0, LERP As, no alpha test, PSMZ32 on a float depth above 1x, taken with
  FBA and C1_DST either way and with the early fog's depth bound; the buffer, local, per-sample and
  crack fog entries, the two-pass build, a destination read, MSAA, Z ALWAYS or GREATER, D24S8's
  scale or steps, the reads sabotaged, 1x, DECAL, no TCC, PABE, FIX, the premultiplied form, the
  alpha test refused); `fog_lut_ps`'s `fog_gs_z`, `gs_z_to_depth` and GEQUAL test against the
  entry's selects over 2,000,000 depths (the top band, sprite Zs past 0xFFFF0000), the same Z and
  verdict; the entry's text: one branch, no alpha test, no flag the gate fixes read.
- `rd_fog_straight_ab.cmake` (`rd_fog_straight_ab`, `rd_fog_straight_sabotage`;
  `rd_fog_straight.cmake`): the fixtures of `test/fixtures/lists/fog_straight.txt`,
  `ICO_RD_FOG_STRAIGHT=0` against `=1` (`--repeat 2`), at the Pixel 4 XL's window without the
  local read, Enhanced 3x and without dual-source blending: every PNG the same bytes, the same
  draws and passes, the same fogs seen, arm 0 off with none drawn by the entry, arm 1 on with none more than seen
  (none where its self-test did not pass); over the list at least one fog drawn by the entry at the
  Pixel 4 XL's setting; `_sabotage`: the self-test refuses, none drawn by it, the same bytes.
- `rd_sprite_straight_test.c` (`rd_sprite_straight`; `rd_sprite_straight.cmake`): the sprites'
  straight-line entries' pure parts: the switch's words; the cases of the screen planner's passes for
  the fixtures' draw kinds (the reduction and a level TEX, the softening's composite TEX_FIX, the
  shadow composite DATE_GT, the untextured LERP As, LERP As 7, LERP FIX and unblended sprites) with
  dual-source blending and as the two-pass blend's colour and alpha passes (the one-pass colour pass
  the same case, the discard-free build none); every flag the entries hold otherwise, another texel
  format, an alpha test on TEX or FLAT, another compare or an AFAIL split on DATE_GT, pass bits on a
  dual-source key and other two-pass builds refused; which cases have a dual-source and a `_nodual`
  module; the fold's cases (one composite, two) and the present's, and their refusals; the slots,
  names and layouts, no key added while every entry is off; the shaders' text (no loop, the discard
  the one branch, the constants the C side assumes).
- `rd_sprite_straight_ab.cmake` (`rd_sprite_straight_ab`, `rd_sprite_straight_sabotage`;
  `rd_sprite_straight.cmake`): the fixtures of `test/fixtures/lists/sprite_straight.txt`,
  `ICO_RD_SPRITE_STRAIGHT=0` against `=1`, at the Pixel 4 XL's Enhanced window, without the local
  read, with the softening in the reduction, Enhanced 2x and without dual-source blending, with
  `--present`: every PNG the same bytes (PRESENT.png among them), the same passes and draws, the same
  draws seen a group, arm 0 off with none turned, arm 1 on with none more than seen; over the list
  each group turned at least once at its setting; `_sabotage`: the sprites' and the present's
  self-tests refuse, none turned, the same bytes.
- `rd_glow_straight_test.c` (`rd_glow_straight`; `rd_glow_straight.cmake`): the glow's paste, mask
  and constant fold's straight-line entries: the switch; the slots; the gate (the fixtures' paste and
  mask taken with FBA, CLAMP, FIX, AREF either way; DECAL, no TCC, nearest, another register or
  texel format, no or another alpha test, no source scale refused); `rd__glow_straight_cover` under
  a mirror of the float steps; the inside on the phone's forms; fx_premul for 0x68 for every Cs and
  FIX; one branch in the mask's text, none in the others'.
- `rd_glow_straight_ab.cmake` (`rd_glow_straight_ab`, `_sabotage`): `lists/glow_straight.txt`,
  `ICO_RD_GLOW_STRAIGHT=0` against `=1` at the Pixel 4 XL's window with and without the local read,
  2x and without dual-source blending: the same bytes, passes, sprites seen, no fewer draws; each
  entry split at least once over the list; `_sabotage`: refused, none split, the same bytes.
- `rd_aa0_rows_test.c` (`rd_aa0_rows`), `rd_aa0_rows_ab.cmake` (`rd_aa0_rows_ab`, `_sabotage`):
  [RENDER_PERF_2.md](RENDER_PERF_2.md#the-softenings-decimation-in-two-steps).
- `rd_aura_rows_test.c` (`rd_aura_rows`), `rd_aura_rows_ab.cmake` (`rd_aura_rows_ab`, `_sabotage`):
  [RENDER_PERF_2.md](RENDER_PERF_2.md#the-auras-rows-at-fixed-taps).
- `rd_fog_early_test.c` (`rd_fog_early`; `rd_fog_early.cmake`): the fog inside SCENE's pass's pure
  parts: the scan (the last command that may write SCENE's depth before the frame's first fog and
  its list for each command kind: a draw or post sprite with the write on, a clear of the depth, a
  copy, an exact blend; another target's depth, a colour clear and state commands left alone; a
  second fog left alone; a fog reading another depth or drawing into another target refused);
  when the copy is due (after the write, in a later list, not after the fog, SCENE's depth); the
  10 s line's text; the keys with SCENE's depth bound; the reasons' words.
- `rd_fog_early_ab.cmake` (`rd_fog_early_ab`, `rd_fog_early_sabotage`; `rd_fog_early.cmake`): the
  fixtures of `test/fixtures/lists/fog_early.txt`, `ICO_RD_FOG_EARLY=0` against `=1`, at the Pixel
  4 XL's Enhanced window and Original 1x under the tile fakes without the local read, Enhanced 2x
  with the depth copied and without dual-source blending, each replayed twice (`--repeat 2`: the
  run's first fogged replay takes the fog's probe and edge read, which end the pass after the fog):
  every PNG the same bytes, the same draws, fewer passes in the second replay (one or two a fog
  held, none or one a fog drawn here), arm 1 on with every fog in SCENE's pass; the
  path ran (`fog_early_seen`, `fog_early_inpass`, `fog_early_held`); `_sabotage` at the Pixel 4
  XL's setting with and without dual-source blending: the self-test refuses (`failed at texel`),
  arm 1 off with the same bytes and passes.
- `rd_turn_all_test.c` (`rd_turn_all`; `rd_turn_all.cmake`): the present turned in one pass's
  pure parts: the reasons in their order (the scaled blit and the overlay none of them), a 12.4
  point turned for each quarter turn against the turn pass's pixel table, its range, the gate's
  counts and verdicts (one level, a wide line, a 2 x 2 wide block, too many differing), the 10 s
  line's text, the tie nudge against brute force, and the texture coordinates taken back by the
  nudge (a sprite's and a slanted triangle's u and v at points inside read what the unmoved
  triangle gave, a line's along it, none moved without a nudge).
- `rd_turn_all_ab.cmake` (`rd_turn_all_ab`, `rd_turn_all_sabotage`; `rd_turn_all.cmake`): the
  fixtures of `test/fixtures/lists/turn_all.txt` through the headless twin at 90, 180 and 270
  degrees at the PowerVR phone's window, 1x at 640x480 and with `--overlay-test`,
  `ICO_RD_TURN_ALL=1` against `=0`: the self-test passed, the present drawn turned in one pass,
  the pictures held to the gate (`tools/png_dirs_diff.py --gate`, the numbers read from
  `rd_turn_all.h`); `_sabotage`: the self-test refuses and the pictures are byte for byte.
- `rd_aa0_pairs_test.c` (`rd_aa0_pairs`; `rd_aa0_pairs.cmake`): the softening's SCENE into AA0
  with the area box's x axis by bilinear pairs (`rd_aa0_pairs.h`; `sprite.hlsl` `sprite_above1x`'s
  `DF_A1X_PAIRS` path written out in C) against the box of `test/above1x_ref.c`, over images of
  random bytes at every fifth and third phase: the box's bytes where the filter returns the pair's
  exact mean, within `RD_A0P_GATE_LEVELS` (1) where it rounds the mean down, up or to the nearest
  level (and apart somewhere at the Pixel 4 XL's steps, x 240 and 239, y 206), at those steps and
  a sweep of box steps; at the Pixel 4 XL's steps under three quarters of the box's loads (the
  counts printed). CPU only.
- `rd_aa0_pairs_ab.cmake` (`rd_aa0_pairs_ab`; `rd_aa0_pairs.cmake`): the fixtures of
  `port/render/test/fixtures/lists/aa0_pairs.txt` (a listed fixture that is absent FAILS) at the
  Pixel 4 XL's setting, `ICO_RD_AA0_PAIRS=0` against `=1`: A off with no draw by the pairs, B's
  self-test passed and the pairs drawn (the path ran), AA0 within the gate (one
  level, `tools/png_dirs_diff.py --gate`, the gate read from `rd_aa0_pairs.h`). No device: SKIP.
- `rd_aa0_quads_test.c` (`rd_aa0_quads`; `rd_aa0_quads.cmake`): the softening's SCENE into AA0
  with the area box's whole-weight 2 x 2 blocks by bilinear quads (`rd_aa0_quads.h`;
  `sprite.hlsl` `sprite_a1x_quads` written out in C) against the box of `test/above1x_ref.c`, over
  images of random bytes and single-texel stripes of 0 and 255 at every fifth and third phase:
  within `RD_A0Q_GATE_LEVELS` (1) with the filter's mean exact, floored, ceiled, rounded, and each
  axis's lerp truncated or rounded to a level in turn (apart somewhere at the Pixel 4 XL's steps),
  at those steps and a sweep; under half the box's loads at the phone's steps (the counts
  printed); the shader's `A1X_QUADS` word read from `sprite.hlsl`. CPU only.
- `rd_aa0_quads_ab.cmake` (`rd_aa0_quads_ab`, `rd_aa0_quads_sabotage`; `rd_aa0_quads.cmake`): the
  fixtures of `port/render/test/fixtures/lists/aa0_quads.txt` at the Pixel 4 XL's setting,
  `ICO_RD_AA0_QUADS=0` against `=1`: A off with no draw by the quads, B's self-test passed and the
  quads drawn (the path ran), AA0 within the gate (one level, `tools/png_dirs_diff.py
  --gate`, the gate read from `rd_aa0_quads.h`); `_sabotage` (`ICO_RD_AA0_QUADS=sabotage`): B's
  self-test failed, no quads drawn, A's bytes. No device: SKIP.
- `rd_aa0_fixed_test.c` (`rd_aa0_fixed`; `rd_aa0_fixed.cmake`): each fixed-taps entry
  (`sprite.hlsl` `ICO_A1X_FORM` `A1XF_FIXED` written out in C: 240 x 206 in 9 x 8 taps, 239 x 180 in
  9 x 7, 380 x 161 in 13 x 6) against the box of `test/above1x_ref.c`: the window holds the box's
  count at every c16; every texel the box's bytes, the window at the box's first texel and moved
  inside the image at its edges (each texel its clamped overlap), over images of random bytes and
  single-texel stripes with sample points past every edge, some texels at the edge; every offset
  inside -8 .. 7; the shader's row lists read from `sprite.hlsl`. CPU only.
- `rd_aa0_fixed_ab.cmake` (`rd_aa0_fixed_ab`, `rd_aa0_fixed_sabotage`; `rd_aa0_fixed.cmake`): the
  fixtures of `port/render/test/fixtures/lists/aa0_fixed.txt` at the Pixel 4 XL's setting,
  `ICO_RD_AA0_FIXED=0` against `=1`, both with `ICO_RD_AA0_PAIRS=0` and `ICO_RD_AA0_QUADS=0`: A off
  with no draw by a fixed-taps entry, B's self-test passed (which draws each entry on the device),
  the two pictures byte for byte (a draw by an entry reported where a fixture's steps are one's);
  `_sabotage` (`ICO_RD_AA0_FIXED=sabotage`): B's self-test failed, none drawn, A's bytes. No
  device: SKIP.
- `rd_a1x_form_ab.cmake` (`rd_a1x_form_ab`, `rd_a1x_form_sabotage`; `rd_a1x_form.cmake`): the same
  fixtures and setting, `ICO_RD_A1X_FORM=0` against `=1`, both with the pairs, quads and fixed taps
  off: A off with no draw by an entry, B's self-test passed and a draw by an entry (the loads
  entry: the path ran), the pictures byte for byte; `_sabotage` (`ICO_RD_A1X_FORM=sabotage`): off
  for the run, none drawn, A's bytes. No device: SKIP.
- `rd_zfirst_test.c` (`rd_zfirst`; `rd_zfirst.cmake`): an alpha-test split by depth first
  (`rd_zfirst.h`): a pixel model over every sequence of up to four fragments at four depths (each
  passing or failing the alpha test, its own colour) and every start depth, the split's two passes
  against the form's three: the same colour and depth under GEQUAL and ALWAYS, a difference under
  GREATER and without the failing pass (the sabotage); the planner's own split of list 0's world
  state taken, A, B and C as `rd_zf_expand` makes them (B on pass 2's key); blended, RGB_ONLY,
  ZB_ONLY, GREATER, the path, KEEP and Z write off refused or not splits; the form off leaves the
  plan as it is; the counts' `--stats` words. CPU only.
- `rd_zfirst_ab.cmake` (`rd_zfirst_ab`, `rd_zfirst_sabotage`; `rd_zfirst.cmake`): the fixtures of
  `port/render/test/fixtures/lists/zfirst.txt` at the Pixel 4 XL's setting, `ICO_RD_ZFIRST=0`
  against `=1` with `--stats`: A off with no split drawn by the form, B's self-test passed and its
  splits drawn by it (the line once and the stats' count above 0: the path ran), the two pictures
  byte for byte; `_sabotage` (`ICO_RD_ZFIRST=sabotage`): B's self-test failed, no split drawn by
  the form, A's bytes. No device: SKIP.
- `rd_vu_lean_test.c` (`rd_vu_lean`; `rd_vu_lean.cmake`): list 0's lean pixel entries
  (`rd_vu_lean.h`): the entry a pass takes at its DrawCB (no test on an exact native draw nd,
  elsewhere s; GREATER split 1 and AFAIL KEEP a; split 2 b; each by FBA), the words read at run
  time leaving it, every refusal in its order, the passes the entries do not exist for, the CPU's
  checked bits against the shader's own `VU_LEAN_FIXED_MASK` and `VU_LEAN_FIXED` lines
  (`port/shaders/common.hlsli`, argv[1]), the words. CPU only.
- `rd_vu_lean_ab.cmake` (`rd_vu_lean_ab`, `rd_vu_lean_selftest`, `rd_vu_lean_sabotage`;
  `rd_vu_lean.cmake`): the fixtures of `port/render/test/fixtures/lists/vu_lean.txt` at the Pixel
  4 XL's setting with the native draw (`ICO_RD_NATIVE_DRAW=1`), with dual-source blending and
  `ICO_RD_NO_DUAL=1`: `ICO_RD_VU_LEAN=0` against `=1` (`--repeat 2`), the pictures byte for byte and the stats' passes through
  the entries above 0 over the list (the path ran); `_selftest`: `=held` under `--game-selftests`,
  the self-test passed, the same bytes; `_sabotage`: refused, nothing through the entries, the same
  bytes. No device: SKIP.
- `rd_vu_lean_order.cmake` (`rd_vu_lean_order`; `rd_vu_lean.cmake`): `fx-mali-frame` under
  `--game-selftests` with `ICO_RD_NATIVE_DRAW=held`, at the Pixel 4 XL's setting and at 1x, three
  runs each (`ICO_RD_VU_LEAN=0`, `=held`, `=leak`): the native draw's verdict line the same words
  with the unit asked as without it, its check passed; 0 passes through the entries during the
  other start-up checks; the mutant `=leak` counted above 0 (the test catches a leak); the held run
  with `ICO_RD_VU_LEAN_TWOWAY=1` prints the two-way line (the native draw's check without and with
  the entries' modules made). No device: SKIP.
- `rd_start_checks_test.c` (`rd_start_checks`; `rd_start_checks.cmake`): the start-up checks'
  registry without a device (`rd_start_checks.h`): a round in the table's order with nothing out
  of order, a check begun after a later one counted and said, a new round after a round's end; the
  units' modules by name (exact, with `_nodual`, by prefix, the exact name first) and their
  pipelines by pixel entry and the native draw's vertex shaders, the general modules no unit's;
  with `ICO_RD_CHECKS_WATCH=1` a unit's module made outside every check before its turn counted
  outside, one made or drawn during another unit's check counted during and said once a unit and
  check, the lean entries' pipeline during the native draw's check between their own two checks,
  a unit's own inside its check and anything after its last check not counted, nested checks; the
  round's three lines and the second round's word for word; the watch off counts nothing; a line
  the bench's switches repeat written once, with its note once. Its lines go to the file of
  argv[1]. CPU only.
- `rd_start_checks_order.cmake` (`rd_start_checks_order`; `rd_start_checks.cmake`):
  `fx-mali-frame` under `--game-selftests` at the Pixel 4 XL's setting with
  `ICO_RD_NATIVE_DRAW=held` and `ICO_RD_CHECKS_WATCH=1`, two runs: `ICO_RD_VU_LEAN=held`, its round
  line with 0 out of order and 0 made or drawn by a unit during another's check, its times line
  naming the blend's, the VU skin check's, the native draw's, DATE's, the crack fill swap's, the
  lamps', fog, fog fill, mblur axis, tail depth and vu early checks, no "never begun" line, its
  line of what was made before a unit's turn (printed); `=leak` (the mutant), a line naming the lean entries during another check. No device:
  SKIP.
- `rd_mblur_forms_test.c` (`rd_mblur_forms`; `rd_mblur_forms.cmake`): the motion blur's forms on
  the CPU (`rd_mblur_forms.h`; `fx_sprite.hlsl` `ICO_FX_MB_FORMS` written out in C): the gate on
  the motion blur's DrawCB (the Pixel 4 XL's motion blur's flags 0x1099, TEXA word 0x100, FIX 36 take both hardware forms;
  AEM, a 16-bit texel, nearest and untextured none; RGBAQ or FIX above 128 and PABE over an RGBA32
  alpha the two taps alone); `fx_axis` the identity on both taps wherever the direct taps apply
  (CLAMP, REPEAT and a crop); the two taps' across step the GS's for every a, b and fraction, the
  filter off by 1/64 of a level either way; the one tap within a level of `gs_bilerp` over 400000
  random and edge texels with the filter off by a quarter of a level, and the texture function and
  the blend the gate admits moving by a level at most; the shader's `MB_FORM_*` words read from
  `fx_sprite.hlsl`; no device, the loss rung, the switches' words. CPU only.
- `rd_mblur_forms_ab.cmake` (`rd_mblur_forms_ab`, `rd_mblur_forms_sabotage`;
  `rd_mblur_forms.cmake`): the fixtures of `port/render/test/fixtures/lists/mblur_forms.txt` at the
  Pixel 4 XL's setting without the local read, Enhanced 2x and without dual-source blending, four
  arms (every form off; the direct taps; and the two taps; and the one tap): the same draws,
  passes and motion blurs in every arm; every motion blur by `fx_mblur_forms_ps` with the direct
  taps (at least one) and every PNG arm 0's bytes; the two taps drawn where their self-test passed
  and the same bytes either way; the one tap drawn where its self-test passed and within the gate
  (`tools/png_dirs_diff.py --gate`, read from `rd_mblur_forms.h`); `_sabotage`: each form's
  self-test sabotaged in turn at the Pixel 4 XL's setting, refused, nothing drawn by it, the same
  bytes. No device: SKIP.
- `rd_mblur_gather_test.c` (`rd_mblur_gather`; `rd_mblur_gather.cmake`): the motion blur's three
  gathers on the CPU (`rd_mblur_gather.h`): the gate (RGB24 also under AEM, LINEAR, textured; not
  RGBA32, a 16-bit texel, nearest or untextured); the gathers' corner (x + 1) / n in float32
  flooring to x half a texel from the footprint's edges for every n up to 4096 and the large powers
  of two; no device, the pipe hook leaving the draw, the loss rung, the switch's words, the
  `--stats` text. CPU only.
- `rd_mblur_gather_ab.cmake` (`rd_mblur_gather_ab`, `rd_mblur_gather_sabotage`;
  `rd_mblur_gather.cmake`): the fixtures of `port/render/test/fixtures/lists/mblur_forms.txt` at
  the Pixel 4 XL's setting without the local read, Enhanced 2x and without dual-source blending,
  the gathers off against on (the forms' hardware taps off in both): the same draws and passes,
  none by `fx_mblur_gather_ps` off, every motion blur it could take by it on where its self-test
  passed (at least one), every PNG the same bytes; `_sabotage`: its self-test sabotaged at the
  Pixel 4 XL's setting, refused, none by it, the same bytes. No device: SKIP.
- `rd_aura_move_test.c` (`rd_aura_move`; `rd_aura_move.cmake`): the aura at the shadow break's
  pure parts: the paste's reasons; the GS's floor against the blender with a = min(As, 128) / 128
  under three arithmetic models (every Cs, Cd and As within 1 level, 0 and 128 exact); the
  feedback loop through FEED128 on the CPU (12 pictures: within `RD_AM_DRIFT_LEVELS` for As up to
  96, the same bytes at 128); the plan's walk on hand-built frames (moved with its range, paste
  and state at the shadow break; at the glow's break, SCENE bound again after list 7's WORK0,
  with a Z write before it; a SCENE depth write between, WORK0 drawn after the last break, a mesh
  in the range, no break, the paste with PABE refused; no aura not counted); the paste's
  pipeline: the blend state its key is made with (`rd__key_blend_state`: ONE / ONE_MINUS_SRC_ALPHA,
  the alpha by the constant) applied to `fx_frame_ps`'s output by an 8-bit blender (the sum
  rounded once, or each product rounded), every Cs, Cd and As within 1 level and the alpha As, and
  the key without its constant-lerp bit (SRC_ALPHA: the premultiplied term weighted twice)
  giving the self-test's bytes a phone refused on; the 10 s line's text.
- `rd_aura_move_ab.cmake` (`rd_aura_move_ab`, `rd_aura_move_sabotage`; `rd_aura_move.cmake`): the
  fixtures of `test/fixtures/lists/aura_move.txt` without the local read
  (`ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1`), `ICO_RD_AURA_MOVE=1` against `=0`: at the
  Pixel 4 XL's setting one picture within 1 level, as many passes (the paste's own pass: the move
  saves none on these frames) and every aura moved (at the
  glow's break in list 7 for `fx-adreno`: `aura_move_break_list`); at 1x with
  `--repeat 12` the last picture within `RD_AM_DRIFT_LEVELS` (`tools/png_dirs_diff.py --gate`, the
  numbers read from `rd_aura_move.h`); `_sabotage`: the self-test refuses and the pictures are
  byte for byte.
- `rd_mblur_pass_test.c` (`rd_mblur_pass`; `rd_mblur_pass.cmake`): the motion blur inside
  SCENE's pass's pure parts: the state's reasons, the GS's floor against the blender's rounding
  under a table of blender models (every Cs, Cd and FIX 1 to 64 within one level, FIX 0 and 128
  exact), the drift bound and the feedback loop run 300 pictures on the CPU within it, the 10 s
  line's text, the self-test's shown case (the tint's arithmetic; under every model the
  self-test's cells within the gate on SCENE but 2 levels apart after the tint, so it refuses),
  the ready rule.
- `rd_mblur_pass_ab.cmake` (`rd_mblur_pass_ab`, `rd_mblur_pass_sabotage`;
  `rd_mblur_pass.cmake`): the fixtures of `test/fixtures/lists/mblur_pass.txt` without the local
  read, `ICO_RD_MBLUR_PASS=bench` (drawn as the rc bench's row draws it: its self-test's
  shown-picture case refuses it) against `=0`: at the Pixel 4 XL's setting one picture within 1
  level, as many passes (the sprite's own pass: the form saves none on these frames) and every
  motion blur drawn by the blend; at 1x with `--repeat 300` the
  last picture within 2 levels (`tools/png_dirs_diff.py --gate`, the numbers read from
  `rd_mblur_pass.h`); a self-test that passed where the picture is outside the gate is an error.
  Expected to fail on `fx-cards-189` and `fx-lightning-0300` (up to +3 on the presented picture)
  while the form is as it is. `_sabotage`: the self-test refuses and the pictures are byte for
  byte.
- `rd_soft_fold_test.c` (`rd_soft_fold`; `rd_soft_fold.cmake`): the softening in the reduction
  without a device: the lerp against a model of the fixed-function blender (the factor FIX / 128
  held as an 8-bit level, one rounding of the sum) and the GS's floor for every Cs, Cd and FIX, the
  exact quotient a level up on a quarter of FIX 64's pairs; the start-up check's two FIX pairs
  over every level of SCENE and both composites; the composite's map against `rd_post.c`'s corners
  worked by hand (at 2.5 with the snap and the sample shift, at 1 without), a sprite short of the
  target and a degenerate one refused, and against the snapped sprite's line at every texel centre
  at the phones' scales (SCENE 3042x1440 for 816x448 GS, 2366x1080 for 848x448, 3040x1440 and
  2364x1080 for 512x512); the gate's levels and its mean; the plan on frames recorded through
  `rd_post` (both composites with their FIX, ordinals, maps and the offset (1, 0); AA0 alone; no
  softening; a menu sprite between; a clear of SCENE after the reduction; FIX above 0x80; scale 1;
  a keep frame); `ICO_RD_SOFT_FOLD`'s words.
- `rd_soft_fold_ab.cmake` (`rd_soft_fold_ab`, `rd_soft_fold_sabotage`, `rd_soft_fold_drift`,
  `rd_soft_fold_gl`;
  `rd_soft_fold.cmake`): the fixtures of `test/fixtures/lists/soft_fold.txt`, `ICO_RD_SOFT_FOLD=0`
  against `=1`, `--pass-dump --stats`: at the Pixel 4 XL's Enhanced window (the tile class's fakes
  without the local read) and the same without dual-source blending, the softenings applied
  (`soft_fold_seen`, `soft_fold_taken`), fewer passes and draws, every PNG and the presented
  picture within 3 levels (2 on the softened texel, the fixtures' reduction tints up to 156 / 128);
  at Original 1x and Enhanced 2x nothing folded, every PNG the same bytes (Original 1x has no
  `--present`: its targets alone, no PRESENT.png);
  `_sabotage`: the start-up check refuses (`failed in case`), arm 1 off with the same bytes;
  `_drift`: the fixtures with a motion blur at the Pixel 4 XL's setting with `--repeat 12`, every
  PNG within 6 levels; `_gl`: `_ab`'s rules at the Pixel 4 XL's resolution on OpenGL (llvmpipe: the
  AA targets at t2 and t3 sampled through s1, the GLSL's combined samplers).
- `rd_reduce_spec_ab.cmake` (`rd_reduce_spec_ab`, `rd_reduce_spec_sabotage`;
  `rd_reduce_spec.cmake`): the fixtures of `test/fixtures/lists/reduce_spec.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): issue 179's two frames, the sun, a dark plan, a
  shadow at 21:9, the main gate), `ICO_RD_REDUCE_SPEC=0` against `=1`, `--pass-dump --stats`, at
  the Mali-G52's setting (TESTING.md's mali profile, Original 1x at half height, presented at
  1612x720), Original 4:3 at 1x and at full height, each with `ICO_RD_UINT_VIEW=0` (lavapipe keeps
  the desktop class, whose SCENE would draw the reduction by the UINT twin): every PNG the same
  bytes, the same draws and passes and reductions seen, arm 0 off, arm 1 on with its self-test
  passed and every reduction by `fx_reduce_ps`, at least one at each setting. The path ran: at the
  Mali's setting arm 1 shows each fixture's declared `reduce_spec_seen` and `reduce_spec_taken`; a
  fixture no setting ran fails. `_sabotage` (the mutation): the Mali's setting with `=sabotage`:
  the self-test failed at a texel, no reduction by it, the same bytes, the declared
  `reduce_spec_seen` shown.
- `rd_alpha_drop_test.c` (`rd_alpha_drop`; `rd_alpha_drop.cmake`, CPU): the shadow composites'
  alpha passes not drawn (`port/render/rd_alpha_drop.c`): `fx-mali-frame`'s aura paste an
  overwrite of SCENE's alpha (also under ATE ALWAYS, AFAIL FB_ONLY, Z ALWAYS with a depth, no
  blend with an Ad form); not one without the colour mask's A, with FBMSK's alpha bits, AFAIL
  KEEP, a Z test, a short scissor or rect; DATE the top bit; an Ad blend, SCENE as a texture or a
  post source, the fog, a resolve into SCENE and the upscaler's point readers with their reasons;
  a draw on another target nothing; the composite's top-bit form; the proof (three composites,
  top-bit readers, the overwrite: all dropped, the top-bit rule noted; an unsafe form refused by a
  top-bit reader; a reader, the end, a second target refusing; an unopened ord unplanned);
  `ICO_RD_ALPHA_DROP`'s words.
- `rd_alpha_drop_ab.cmake` (`rd_alpha_drop_ab`, `rd_alpha_drop_sabotage`; `rd_alpha_drop.cmake`):
  the fixtures of `test/fixtures/lists/alpha_drop.txt` under TESTING.md's mali fakes at 1x into
  1612x720, `ICO_RD_ALPHA_DROP=0` against `=1`, on the whole frame, the frame cut after list 3
  (`--nop` of lists 4 to 12: the end-of-frame SCENE holds what the composites stored) and the
  whole frame with the one-pass blend on (`ICO_RD_ONEPASS=plain`): every PNG the same bytes, the
  same passes, the draws fewer by exactly the drops, arm 0 dropping nothing, the cut frame
  dropping nothing with every pair refused at the replay's end, each fixture's declared
  `alpha_drop_dropped` or `alpha_drop_fog` on the whole frame, a drop over the list. `_sabotage`
  (the mutation): the cut frame with `=sabotage`: every pair dropped and some target apart on each
  fixture with a volume (`shadow_volume_draws>=1`).
- `rd_const_spec_test.c` (`rd_const_spec`; `rd_const_spec.cmake`, CPU): the constant fold's
  alpha alone by its own entry (`port/render/rd_const_spec.c`): the flags `fx_const_ps` holds
  clear (TEXTURED, ABE, DST, DATE; FBA not among them); the gate on `fx-mali-frame`'s aura paste
  drawn as the alpha alone taken, with every unread flag, a TEXA, AREF and alpha test word without
  ATE, ATE with ATST ALWAYS and an attached depth; each held flag, ATE with another test, a key of
  the whole colour, the UINT twin, another entry, format, destination read or sample count refused
  with its reason; the general key of the colour mask A; its twin added by the module's stand-in
  for the general key alone of a mixed set, the seven of `rd__fx_enumerate`'s alpha-alone keys in
  the blur family's set each twinned, none by the bench's variant off; the whole colour's constant
  fold neither taken nor counted, the alpha alone counted and kept without the module; the loss
  ladder's rung (`ICO_LOSS_ROW=1` at init: off, no twin, the alpha alone counted as off; unset:
  asked again); `ICO_RD_CONST_SPEC`'s words.
- `rd_const_spec_ab.cmake` (`rd_const_spec_ab`, `rd_const_spec_sabotage`; `rd_const_spec.cmake`):
  the fixtures of `test/fixtures/lists/const_spec.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md):
  `rd_aura_paste_ab`'s frames whose paste splits), `ICO_RD_CONST_SPEC=0` against `=1`,
  `--pass-dump --stats` with `ICO_RD_VU_PREPASS=0`, at the Mali-G52's setting (TESTING.md's mali
  profile, Original 1x at half height, presented at 1612x720, the split by the band's snapshot:
  `ICO_RD_AURA_PASTE=band`, `ICO_RD_UINT_VIEW=0`) and the PowerVR phone's (moltenvk fakes, the
  split by the local read): every PNG the same bytes, the same draws and passes and alpha-alone
  sprites seen, arm 0 off, arm 1 on with its self-test passed and every alpha alone by
  `fx_const_ps`, at least one at each setting. The path ran: at the setting each line names (the
  word `mali`, else the phone's) arm 1 shows the declared `const_spec_seen` and
  `const_spec_taken`; a fixture its setting did not run fails. `_sabotage` (the mutation): both
  settings with `=sabotage`: the self-test failed at a texel (its alpha written through the mask,
  held by the readback), none by it, the same bytes, the declared `const_spec_seen` shown.
- `rd_fog_one_test.c` (`rd_fog_one`; `rd_fog_one.cmake`, CPU): the fog in one pass
  (`port/render/rd_fog_one.c`, the tile-based order in `rd_fog_path.c`): the order's switch (in
  place first; `ICO_RD_FOG_TILER=0` and `ICO_LOSS_ROW` the copy first, each with its words); the
  switches' words; the fill's gate in its order (the switch, the modules, the depth path, the
  self-test); the self-test's slits against the rasteriser (each leaves one to ceil(sx / 2) texel
  centres uncovered, one of them sx / 32 texels from both edges) at the phones' start and play
  scales and crops and every sixteenth from 1.0625 to 16 with crops 0 to 12 texels; `fog_crack_ps`'s twin of fog_DrawFog's keys (the fast and discard-free bits
  cleared, nothing else changed; another key kept); the start-up set's twins with the module's
  stand-in (once each), none without it, after a lost start or with the switch off; a fog kept
  out before the self-test passed, counted with its reason, no replay touched; the DrawCB words.
- `rd_fog_one_ab.cmake` (`rd_fog_one_ab`, `rd_fog_one_sabotage`; `rd_fog_one.cmake`): the
  fixtures of `test/fixtures/lists/fog_one.txt` (frames whose list 4 fogs SCENE, read from their
  commands) at the Pixel 4 XL's setting (moltenvk fakes without the local read,
  `ICO_VK_FAKE_NO_DST=1`, Enhanced at 3040x1440 full height, `--game-selftests --pass-dump
  --stats`, `ICO_RD_VU_PREPASS=0`). `_ab`: the copy first (`ICO_RD_FOG_TILER=0`, which gives the
  tile-based order with the copy first on any device: no fake gives lavapipe a tile row) against the
  depth read in place, every PNG the same bytes, the same draws, at most as many passes, each
  arm's fog self-test seen taking its path; the crack fill in the fog's pass
  (`ICO_RD_FOG_FILL=bench`, as the rc bench's row draws it) against its own pass within the gate
  (`rd_fog_one.h` `RD_FOG_FILL_GATE_*`, `tools/png_dirs_diff.py --gate`), its self-test passed or
  failed only in its case with a draw after the fog, and every fog seen drawn with the fill (the
  path ran). Expected to fail on `fx-phone-4657` (14 pixels, the largest 118, a 2 x 2 block) until
  the form holds the gate: the open defect the self-test's second case refuses
  ([RENDER_PERF.md](RENDER_PERF.md#the-fog-in-one-pass)). `_sabotage`: `ICO_RD_FOG_SABOTAGE=inplace` refused by
  the fog's self-test (the copy taken), `ICO_RD_FOG_FILL=sabotage` refused by its own (none drawn
  so), both pictures the copy's byte for byte.
- `rd_volume_fs_test.c` (`rd_volume_fs`; `rd_volume_fs.cmake`, CPU): the shadow volumes' stencil-only entry (`rd_volume_fs.c`): the gate's reasons in order, the `date_clear_ps` twin (the fragment entry alone differs), the volume key without a device (`sprite_ps`, seen, none taken), no twin in the start-up set there, `ICO_RD_VOLUME_FS`'s words, the bench's force, the ledger's row.
- `rd_comp_spec_test.c` (`rd_comp_spec`; `rd_comp_spec.cmake`, CPU): the composites' own entry (`rd_comp_spec.c`): the planner's composite and level keys take their forms, each held field refused alone; the DrawCB's flags (each one `sprite_ps` reads refused, the others taken, the two-pass bits among them, the TEXA word); the twin; the two-pass blend's passes (`g_rd.noDual` by hand): the composite's colour and alpha passes and the level's pass take their forms with `gs.nodual` 1, every other nodual bit, a Z write, the other pass's mask refused, the twin keeps `gs.nodual`, a note on a class without the row kept for the device; no device: seen, kept, none taken, no twin; the words; the ledger.
- `rd_comp_spec_ab.cmake` (`rd_comp_spec_ab`, `rd_comp_spec_sabotage`; `rd_comp_spec.cmake`): the fixtures of `test/fixtures/lists/comp_spec.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); the frames of `rd_volume_fs_ab`), `ICO_RD_COMP_SPEC=0` against `=1` at the phone's setting, Enhanced 2x 16:9, the Mali profile at 1x (the two-pass blend's passes by `sprite_comp_ps_nodual` against `sprite_ps_nodual`), MSAA 4x and the Pixel 4 XL's Enhanced 3040x1440 without the local read (`ICO_VK_FAKE_NO_DST=1`: DATE by the snapshot), with and without dual-source blending, then `lists/comp_spec_join.txt`'s `fx-vu-3112` (its list 11 sprites join a run; the line declares the quantities): every PNG, draws, passes and traffic the same, arm 1 on, a draw by it at the phone on each fixture whose run shows volume draws, and over the list at the phone, the desktop, the Mali and both Pixel 4 XL settings; the split line (`stats: comp spec split:`) 0 and 0 in arm 0, at the Pixel 4 XL settings a composite under DATE by the snapshot by the entry on each fixture whose run takes a snapshot, and at least one draw in another command's run over the list. The path ran: at the phone's setting arm 1 shows each fixture's declared (or its list line's) `shadow_volume_draws`, `comp_spec_seen`, `comp_spec_taken` and `comp_spec_joined`; a fixture the phone's setting did not check fails. `_sabotage`: the phone's, the Mali's and the Pixel 4 XL's settings: refused, the same bytes, the declared `shadow_volume_draws` and `comp_spec_seen` shown. `rd_comp_spec_selftest`, `_selftest_sabotage`: as the volumes'. `rd_comp_spec_selftest_mali`, `_selftest_mali_sabotage`: the same under the Mali fakes, the self-test's arms through the two-pass blend: its passed line with the two-pass words, nine passes, four alpha passes and the DATE band's under DATE by the snapshot (the Mali fakes have no local read) and the entry on (`ICO_RD_COMP_SPEC=1`); sabotaged, SCENE differs and it stays off. `rd_comp_spec_selftest_date_sabotage`: the Pixel 4 XL's class without the local read, the second arm's DATE band with DATM 1 (`ICO_RD_COMP_SPEC=sabotage-date`): SCENE differs and the entry stays off.
- `rd_volume_fs_ab.cmake` (`rd_volume_fs_ab`, `rd_volume_fs_sabotage`; `rd_volume_fs.cmake`): the fixtures of `test/fixtures/lists/volume_fs.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): a character's shadow at 21:9, the opening's lamps view with no volume, the opening's sun, the Mali-G52's frame, the main gate at 32:9; an absent one FAILS), `ICO_RD_VOLUME_FS=0` against `=1` at the phone's setting, Enhanced 2x 16:9, the Mali class at 1x and MSAA 4x at 2x: every PNG, the draws, passes and traffic the same, arm 1's self-test passed, every single-sampled volume draw by `date_clear_ps`. The path ran: at the three single-sampled settings arm 1 shows each fixture's declared `shadow_volume_draws` (none on the lamps view) and `volume_fs_taken`; a fixture no setting checked fails. `_sabotage`: the phone's setting: refused, the same bytes, the declared `shadow_volume_draws` shown. `rd_volume_fs_selftest` and `_selftest_sabotage` (`test/rd_shadow_selftest.cmake` through `rd_fog_selftest_test`): the device self-test's passed line and the entry on; sabotaged, the Z ALWAYS frame differs and it stays off.
- `rd_vu_compact_test.c` (`rd_vu_compact`; `rd_vu_compact.cmake`, CPU): the index compaction's pure
  parts (`rd_vu_compact.c`): the plan's places (two calls one after the other in the plane, their
  workgroups), its raises (the first call's values from 0, the next one's past them, mod 2^32),
  its refusals (an empty list, a count not of triangles, no list, the plane's room for the lists
  and a counts texel a workgroup, the device's largest index value raised and not), 65 triangles
  two workgroups, the counts' base (the texel after the lists); the counts summed by list
  (`w` 1 list 0) and a picture with no workgroup; the window's line word for word, cut in a short
  buffer, 0 % with nothing judged; `ICO_RD_VU_COMPACT` unset, 0, `off`, 1, `on` and another word;
  the Mali-G52's form ([PIPELINES.md](PIPELINES.md#the-mali-g52s-form)): its lists as the CPU
  writes them (raised mod 2^32), its own test's read-back check of each kind of triangle (as
  written, the filler, mixed, a filler never written, a value of neither, fillers past the
  workgroup's count, counts not its triangles, against the test's geometry both ways, 65 triangles
  two workgroups) and its words, the window's line's CPU clause (KB and ms a picture).
- `rd_vu_compact.cmake`'s self-test rows (`rd_vuprepass_selftest_compact`, `_compact_refused`,
  `_compact_mali`, `_compact_stores`; `test/rd_vuprepass_selftest.cmake`, lavapipe): the start-up
  self-test with the record by compute (`ICO_RD_VU_RECORD=compute`) passes with the compaction, the
  frame's copy of the prelit mesh past the target's right edge named in the verdict and the
  compaction's line `on: passed its start-up self-test`; with `ICO_RD_VU_COMPACT_SABOTAGE=1` the run
  with it fails, the run without it passes and the compaction is refused, the pre-pass on with the
  compute record; under the phone's limits and Arm's vendor id (`ICO_VK_FAKE_LIMITS=mali
  ICO_VK_FAKE_VENDOR=0x13B5`, `ICO_VK_FAKE_NO_DYNAMIC=1`, synchronisation validation with the
  submit-time checks) the Arm class alone (`ICO_RD_VU_COMPACT_ARM=1`,
  `_compact_mali_default`) is off by default (its define 0: its line names the class and the
  define, no own test, nothing tried, no mark written); with its default taken as on
  (`ICO_RD_VU_COMPACT_ARM=form`) it takes its own form: the record's
  frame without the copy, its own test passing (6 replays, 193536 triangles read back as written or
  as fillers where the GPU counted them, the pictures byte for byte, every stamp written), on after
  it, its mark `counting` with the tests' version; with the vertex stores the compaction is not applicable and the
  frame has no copy. The verdict's compaction words name the play record's rows, the fourth
  plane's value the lists began at and the test's pictures whose stamps were all written. The
  form's ways back, each asserted taken: `_compact_mali_lists` (`ICO_RD_VU_COMPACT_SABOTAGE=lists`:
  the CPU's lists written one triangle off; refused by the lists' check, values neither the CPU's nor a
  filler in replay 1's centre draw, the ledger's refusal, the mark `failed`),
  `_compact_mali_readback` (`=readback`: one filler of the read-back taken back to its corner 0;
  refused, 1 mixed and 1 filler write missing in replay 1's draw past the edge at triangle 0, the
  third cause named), `_compact_mali_stamps` (`ICO_RD_HEALTH_FAKE=selftest`: refused by the stamps
  with the lists and the pictures right), `_compact_mali_unchecked` (`=unchecked`: its lists never
  copied back; not checked, off for the run, the ledger's "could not check it", the mark removed).
- `rd_health.cmake`'s self-test row (`rd_vuprepass_selftest_compact_stamps`; lavapipe): with
  `ICO_RD_HEALTH_FAKE=selftest` every record collected inside the compaction's run reads as a hang,
  so the record's test with it fails (`the GPU's own sign of a reset in N of the test's M
  pictures`), again without it passes, the compaction refused for the run, the pre-pass on.
- `rd_health_test.c` (`rd_health`; `rd_health.cmake`, CPU): the picture-health report's rule
  (`rd_health.c`) fed the four logs' patterns: issue 179's two Mali-G52 runs meet it at replay 164,
  once (restarts alone too, at the 16th); its earlier run, the Adreno 740's 13 isolated hangs and 13
  restarts in 16,300 pictures, an idle GPU's restarts and unjudged pictures never do; every other
  picture unfinished meets it at the 31st (15 of 32 never, the 16th does).
- `shadow_clip_test.c` (`shadow_clip`; `shadow_clip.cmake`, CPU, no game code): the box the shadow
  volumes' edges are clipped to (`port/include/ico_shadow_clip.h`; [GS.md](GS.md#primitives-and-shadows)):
  each disc's own box at the 4:3 frame (512 by 448 or 512 on the European, Japanese, Korean and
  Asian discs, 768 by 672 or 768 on the North American disc and the two 2001 previews); at every
  native width from 512 to 2560 the box across is the width times 1 or 3 / 2, at most 2046, never
  inside the disc's own, never inside the width itself, past the picture's side, not narrower than
  at the width before, and an end moved onto it passes `Shadow.c`'s range test on both axes; the
  widths of 16:9, 32:9 and 48:9; a number that is no row of `config/regions.txt` takes the European
  disc's box.
- `rd_inames_test.c` (`rd_inames`; `rd_inames.cmake`, CPU): the draws left at their tick's position by name (`rd_inames.h`): the tally by name and reason, the top five of each reason and `interp names: ...` word for word, a NULL or empty name `a draw`, a name cut to the record's 23 bytes, the table of 128 names full and the rest counted, a short buffer; the line counted at each frame's first present; the stair test's verdict bits (moved every other tick over ten ticks: 9 judged, 5 moved, a step at each of the four still ticks after a move, alternating at the six ticks from the fourth judged one; two keys of a name summed and the window zeroing the counts, not the keys; moved every tick or never: no step, no alternation; stopped once: one; a key twice in a tick judged once; a skipped tick not judged and the run broken; the table emptied at three quarters); the line's cadence `[moved 5 of 9, alternating 6]`; the name hash (NULL and empty `a draw`, a long name cut); the tick before's rows carried to this tick's view (`rd_inames_carry`, `rd_inames_moved`: the camera's motion cancels, a model moved 2 units moves, the bound at 2^-17 of the row's larger lane: 1 apart at 131072 still and 2 apart moved, the GS Z lane left out, an axis turned moved, the kept carry the same, a singular view none). An unmatched name's texture scroll beside its count (`cage 5 [scroll 3]`; a name not in the table nothing).
- `rd_interp_pair_test.c` (`rd_interp_pair`; `rd_interp_pair.cmake`, CPU, record only): what an
  in-between picture keeps from its tick pair ([RENDER.md](RENDER.md#what-a-tick-pair-keeps)). The
  kept turn (`rd__turn_prep`, `rd__turn_apply`) against `rdcb_blend_affine_turn` bit for bit on 600
  random bone pairs (turns of 0 to 250 degrees either way, stretches, a mirror, singular and
  non-affine matrices, with and without a pivot, no memory, the short way's, the long way's and a
  stray turn) at seven t from 0 to 1, failures included; the kept pose the tick's own; the keep a
  hit only for the same bytes, none under `ICO_RD_PAIR_EVERY`. One recorded scene of four ticks
  (keyed sprites, one twice by its ordinal, an unkeyed one, a key in one tick only; a rigid mesh
  turning 25 degrees a tick; two instances of one key, one still and one moving, swapped in the list
  at the last tick so the pairing by place crosses them; a skinned draw whose four bones turn 10, 40,
  100 and 135 degrees a tick), each pair built at alphas 0.3 (its first picture), 0, 0.5, 0.75,
  0.999, 0.3 and 1 with the full path (`rd__pair_set_every(1)`) and kept: the 21 frames the same
  bytes (lists, payload, camera, blocks, ticks' cameras, start state) and the same stats, the scene
  covering turns, the pairing by place and a turn over the snap; 18 pairings for 18 blended pictures
  the full way, 3 for 18 kept (`rd__pair_counts` and the CPU phases' window), bones' turns and rigid
  centroids kept. No pairing made or kept across a camera cut, a keep frame or a dropped history; a
  new tick, a shutdown between two pictures, frames with no serial and a paused game's repeated tick
  each pair again. The mutation (`rd__pair_test_stale`: a kept pairing replayed for another pair of
  as many keyed draws) gives other bytes than the full path. A rigid centroid kept on the second ask
  and made again after `rd_update_vu_mesh`. The bones' polar decompositions kept by matrix
  (`polarKept`): `rd__turn_pose` against the same steps through `rdcb_polar_rotation` bit for bit
  over 14000 asks of 5000 matrices (more than the table's 4096; singular ones among them), each
  matrix's second ask kept; a chain of three ticks' bones whose second pair takes the first pair's
  tick (2 asked, 1 kept) and turns as `rdcb_blend_affine_turn` bit for bit; nothing asked under
  `ICO_RD_PAIR_EVERY` (`rd__polar_counts`). 64 skinned meshes' pivots made at one present and all
  kept, the same doubles, at the next (the old table of 32 places could not keep them all), the
  values the vertices' weighted centroid, a rewritten stream made again (`rd__interp_pivot_counts`).
- `rd_list_draws_test.c` (`rd_list_draws`; `rd_list_draws.cmake`, CPU): a list's draws by fragment entry and DATE mode (`rd_list_draws.h`, issue 179's list 3 in the deja scene): the stencil modes' DATE words (the tests of DATE 0 and DATE 1 with their pairs and tile twins, the set-ups and clears, none), the table with the out-of-range look-ups counted apart, the list picked (the most expensive, not list 0, none above 0, list 0 first among equals), the line word for word (four replays: `vu_ps no DATE in the key 62.0, sprite_ps DATE 0 by the stencil 21.0, ...`, an entry without a name `entry 9`), the rest summed past eight kinds, a list with nothing counted, a short buffer.
- `rd_glow_offset_test.c` (`rd_glow_offset`; `rd_glow_offset.cmake`, CPU): how far the held glow's camera is from the present's (`rd_glow_offset.h`, issue 123's right wall): a screen-view of focal 512 against itself 0, a yaw of tan 0.75 384 GS pixels, its eye moved alone 0, a pitch of tan 0.25 128, the centre direction behind the other's eye and a view with none refused; the median and largest over the held presents with the refused counted, the line word for word, past the window's 512 every one counted.
- `rd_vu_compact_play.cmake` (`rd_vu_compact_play`; `rd_vu_compact.cmake`): the Mali-G52 form's
  way back in play ([PIPELINES.md](PIPELINES.md#the-mali-g52s-form)): issue 179's Mali-G52 fixture
  under the Arm fakes and the class (`ICO_RD_VU_COMPACT_ARM=1 ICO_RD_VU_COMPACT=1`), `--repeat 6`,
  with `ICO_RD_HEALTH_FAKE=play`: the line `off for the run (in play: ...)`, the stats line's state
  refused, the mark file `failed`; the same replay without the fake: on, the mark not failed.
- `rd_vu_compact_ab.cmake` (`rd_vu_compact_ab`, `rd_vu_compact_ab_pixel`; `rd_vu_compact.cmake`):
  the index compaction ([PIPELINES.md](PIPELINES.md#the-index-compaction)) on against off,
  `ICO_RD_VU_COMPACT=1` against `=0`, the record by compute in both (`ICO_RD_VU_RECORD=compute`),
  `--pass-dump --stats`, on every fixture of `port/render/test/fixtures/lists/vu_flat0.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed fixture that is absent FAILS): the corpus
  profile (Original 4:3 at 1x, Enhanced 16:9 at 2x, at 16:9 with MSAA 4x, at 16:9 and 1280x720),
  the Arm fakes on issue 179's two Mali-G52 frames at their settings (with the Mali-G52's class,
  `ICO_RD_VU_COMPACT_ARM=1`: its form, the lists written by the CPU first), the Pixel's three opening
  frames at its setting; with the draw merge, and without it at the first two corpus settings and
  the phones'. Every target's PNG the same bytes, the off run's `stats: VU index compaction off by
  default: not run`, the on run's `stats: VU index compaction on: N of M list 0 triangles left out
  (drop D, outside O)` with M above 0 on the phones' frames and N above 0 on the Mali's; every
  pair's counts equal to its line of `port/render/test/fixtures/lists/vu_compact_counts.txt`
  (fixture, profile, setting, merge, then N M D O, each re-derived from a run of the fixture): a
  pair without a line prints it (`rd_vu_compact_ab: count ...`) and fails, a line no pair took
  fails. The path ran: `vu_compact_left_out` (N) and `region_rule_draws` against each fixture's
  declared bounds on every on run compared; a fixture with no pair compared under one of its
  profiles fails. `rd_vu_compact_ab_pixel`: rd_pixel's frames (a list of build-tree names), the
  corpus profile, the counts printed. No device: SKIP.
- `rd_vu_audit.cmake` (`rd_vu_audit`; `port/render/rd_vu_audit.cmake`): the VU record path's bounds
  audit (`ICO_RD_VU_AUDIT=1`, `port/render/rd_vu_audit.h`; issue 179) on committed fixtures
  (`test/fixtures/lists/vu_audit.txt`, [TESTING_FIXTURES.md](TESTING_FIXTURES.md)): the reporter's
  two loss dumps' frames of 2026-11-14 (`fx-mali-loss`, `fx-mali-loss-before`) and two captures of 2026-11-12
  (`fx-mali-frame`, `fx-mali-slow541`) under
  the Arm fakes at the reporter's settings (21:9, presented at 1612x720, the record by compute made at
  start-up, the volumes' stencil-only entry), four replays each, the compaction on (merged and not)
  and off: every recorded command's slots and index values, every compacted list read back after its
  fence (each triangle its source raised, or the filler) and every draw of the fourth plane (offset,
  range, values) checked on the CPU; 0 violations in every run, the run lines printed. The Arm
  estimate (a render pass's indexed VU draws' index ranges summed, in vertices, times 164 bytes a
  vertex and Arm's 64, against Mali's 180 MB intermediate geometry region: Khronos Vulkan-Samples
  [memory_limits.adoc](https://github.com/KhronosGroup/Vulkan-Samples/blob/main/docs/memory_limits.adoc))
  is printed for the worst pass of each run; the compaction's arms must not pass the off arm's
  worst pass sum, nor its largest span over a draw's indices, by more than 1 %. The path ran, per
  fixture: every run's declared `vu_audit_entries` and `vu_audit_violations`, the on arms'
  `vu_audit_lists` and `vu_audit_plane_draws`. The slow captures 195621 and 195651 are not
  carried (`fx-mali-slow541` is the heaviest of the three). No device: SKIP.
- `rd_plain_eval_test.c` (`rd_plain_eval`; `rd_plain_path.cmake`, CPU): the plain path's CPU
  evaluation of the prelit vertices (`port/render/rd_plain_eval.h`,
  [PIPELINES.md](PIPELINES.md#the-plain-path)): `vu1_test`'s normal_c trace vertices in codes 32
  and 34 (h, p, GS X, Y and Z, STQ, RGBA, the region verdict and the twelve record words, every
  division by a power of two); code 36's `pos.w` and the six clip flags of `mem[20..23]`; the
  shader's edges (`vu_ftoi` at +-2^31 and NaN, `vu_rcp` of 0, -0 and denormals, no GS position
  behind the eye or with Z saturated, a vertex past the stream read as zeros, the batch
  addressing); h and the region verdict bit for bit against `vu1_ref`'s card test on 2,000 random
  vertices; against `vu1_ref`'s normal_c program in codes 32, 34 and 36 (the PS2's divider): every
  word the same where `ps2_div(1, w)` is the IEEE quotient, within the bound elsewhere (the two
  counts printed); `rd_plain_prelit_records` from the entry's first vertex in round to nearest,
  the caller's mode put back; the comparison's classes, counts by field, first difference and the
  gate under `RD_PLAIN_EXACT`; the triangle's slots A and B (`rd_plain_tri.c`) on hand triangles
  under a 640 x 448 FrameCB (the flags in each clip mode, the anchor's colour and place, the colour
  and STQ planes worked out exactly, the photo camera's CLIP, the content and later marks, the card bit, the chain plane's planes and
  PAST, no planes without the exact viewport, the bound, a rule bit apart past it); the region
  rule's cut path (`rd_plain_rule.c`) on hand triangles with a corner outside, every value worked
  out exactly (the picture and the frame in clip space, `gs_depth`, a drop reaching into the
  picture kept, by the side band and by the camera rule, a clip wholly beside the picture, the card
  test's STRIP, a corner behind the eye through the z cut and its homogeneous form, the tick
  cameras' slot C, the verdict from the words, slot C in the compare); the corner the main vertex
  shader outputs (`rd_plain_corner.c`): positions, depth, colour, STQ, the flat planes at corner 0
  alone, a culled corner, a corner behind the eye, the `VU_F_EXTENDED` snap, clip mode none's wrap,
  the later bias, the chain plane's distance, the fused pair in the merge builds alone; the plain draw's worker count (`rd_plain_workers_for`); the structure-of-arrays evaluator (`rd_plain_prelit_soa`, four lanes a step: SSE2, NEON or C) against the scalar one, every record word, GS X and Y, the clip flags, the wrap and snap bits and the chain plane's distance bit for bit, on hand, edge (zero, denormal and NaN w) and 4000 random vertices in clip modes 32, 34 and 36 with and without batches, over whole groups, an odd start and tails of one to three vertices; the arrays' and the marks' reads kept in their buffers (a stream and mark bytes ending exactly at a page made unreadable with `mprotect`, a range whose last group runs past the stream's end: an over-read faults; POSIX hosts); the triangles' flags four at a time (`rd_plain_tri_words_soa`) against `rd_plain_tri_word` on random strips of small triangles with jumps outside the region, behind the eye and to a saturated GS X, every flags word and slot C's lanes bit for bit in clip modes 32, 34 and 36 under the chain plane, the hide and later marks (in the stream, apart, the draw's alone, the last mark qword's clamp), the card bits, the zero-area test, the tick cameras and the photo camera, with every one of the card, zero-area, past, later and hidden flags seen; the plain draw's ring forms (`rd_plain_corner_record` read back by `rd_plain_record_decode`: `rd_plain_corner`'s lanes bit for bit for every corner of the hand triangles, every form taken; a dense record the vertex's; `rd_plain_tri_flags` the flags of `rd_plain_tri`).
- `rd_plain_eval_ab.cmake` (`rd_plain_eval_ab`; `rd_plain_path.cmake`): the plain path's CPU
  evaluation against the GPU's record (`ICO_RD_PLAIN_AB=1`, `port/render/rd_plain_ab.h`) on the
  fixtures of `test/fixtures/lists/plain_eval.txt` (issue 179's five Mali-G52 frames) under the Arm
  fakes at the reporter's settings (21:9, presented at 1612x720, the record by compute made at
  start-up), and three frames made with `@scene drops` and `@scene cards` whose drop sheets every
  triangle has a corner outside the region (`fx-drops-mali` at the reporter's settings,
  `fx-drops-maingate` and `fx-cards-189` at the aspect named after them on the line); two replays each: every prelit vertex the pre-pass
  recorded compared word for word, and every prelit triangle's slots A and B and, under the tick
  cameras, slot C's lanes.
  Each fixture's line is printed (the differing words by field, the vertices past the bound); the
  gate (`RD_PLAIN_EXACT`) must pass on every fixture. The path ran: each fixture's declared
  `plain_ab_vertices`, `plain_ab_triangles` and `plain_ab_cut` (the triangles the region rule's cut
  path decided, at least 1 on `fx-drops-mali`; the list's total printed), and more than 0 vertices over the list. No device:
  SKIP.
- `rd_plain_cost.cmake`, `rd_plain_cost_test.c` (`rd_plain_cost`; `rd_plain_path.cmake`): the plain
  draw's CPU cost on one thread, lavapipe idle: each fixture of `test/fixtures/lists/plain_cost.txt`
  replayed once under the Arm fakes with `ICO_RD_PLAIN_DRAW=1 ICO_RD_PLAIN_WORKERS=0
  ICO_RD_PLAIN_CAPTURE=...` (its first replay's prelit commands written out), then the workers'
  job over each capture 50 times (`rd_plain_cost_file`): the cost a picture, a vertex, a kept
  triangle, and a vertex by stage (the vertices, the triangles' flags, the verdicts, the records
  and lists); the render thread's own parts measured the same way (adding the commands with their
  draws' reserves and the list block, a command; finding every draw's build, a draw, every one
  found; placing the lists between the phases); the lanes' implementation, the vertices four at a
  time and the lanes past the commands' ends, the triangles' flags four at a time and by the scalar
  rule; fails over 50 ns a vertex or on a draw that fails to build. No device for the
  capture: SKIP.
- `rd_plain_draw_ab.cmake` (`rd_plain_draw_ab`; `rd_plain_path.cmake`): the plain path's draw
  (`ICO_RD_PLAIN_DRAW=1`, `port/render/rd_plain_draw.h`: the recorded prelit mesh draws from the
  CPU's corners through `plain_corner_vs`) against the record path's (`ICO_RD_PLAIN_DRAW=count`)
  on the fixtures of `test/fixtures/lists/plain_draw.txt` under the Arm fakes, one
  `--pass-dump --stats` replay each: every target the same pixel for pixel
  (`tools/png_dirs_diff.py`: a differing image's count of differing pixels, the first one's place
  and values); printed for both paths the GPU's draws and passes, the prelit draws, triangles
  submitted, index values and varying bytes a vertex, and the plain path's triangles left out,
  corners written and shared, ring bytes a picture against the unshared form's and draws kept on
  the record path, the evaluation's workers, wall and CPU ms, the commands evaluated none of whose
  draws took the plain path, the records by form and cause; the path ran: each fixture's
  `plain_draws`; where no draw was kept on the record path, no command was evaluated for nothing.
  A difference is bisected over `ICO_RD_PLAIN_DRAW_MAX` to the first plain draw that makes it,
  whose place (replay, pass, list, mesh, vertices) is printed. No device: SKIP.
- `rd_native_ab.cmake` (`rd_native_ab`; `rd_native.cmake`): the native draw
  (`ICO_RD_NATIVE_DRAW=1`, `port/render/rd_native.h`: the prelit mesh draws from the meshes' own
  streams through `vu_native_prelit_vs` and the pixel shaders' no-planes builds, codes 34 and 36
  and code 32 proved inside the region window, code 36's batch once) against the reference path's
  (`ICO_RD_NATIVE_DRAW=count`) on the fixtures of `test/fixtures/lists/native_draw.txt` under the
  Arm fakes, one `--pass-dump --stats` replay each (a line with `nodual` under
  `ICO_VK_FAKE_NO_DUAL=1` too, both runs of the pair: the Mali-G52's blend without dual-source
  blending; `dualtoo` also with it: the Mali frames and fx-drops-mali so, fx-mali-17008 both
  ways): every target within the native draw's gate
  (`RD_NATIVE_GATE_*`, read from the header: the shown targets DISPLAY and SCENE with no wide pixel,
  the work targets with the wide allowance, each class's numbers apart; `tools/png_dirs_diff.py --gate`: a line every image, the pixels
  that differ, the largest channel difference, the wide pixels and whether a 2 x 2 block of them is
  wide); printed for both paths the GPU's draws and passes, the draws the native path takes, their
  triangles, index values, vertex invocations at most and varying bytes a vertex, and for the
  native run the code 36 batches drawn once, the exact cut form's commands and draws and code 36
  by form (batches, triangles and invocations proved uncut, once within the gate, twice; the line
  must have that part), the draws in the marks form (the hide and later
  marks read per triangle) with their triangles, invocations and shader words (the SPIR-V words
  times invocations weigh each form by its own shader), its uniform bytes a picture, the shared lists made
  for it, the vertex shader's SPIR-V words against the reference's, the
  draws kept by why, the render thread's time in its decisions a replay and a draw, and its
  pipeline lookups' time apart; the native path takes the draws the reference counted (less a pipeline it could not
  make); by kind (prelit, lit, skinned, grid) for both runs the draws, triangles and invocations
  and the commands the frame has of each kind, and over the list which fixtures have each kind
  and how many native draws it made, and both runs' coverage (what the pre-pass still records a
  replay by kind and why, in entries and vertices, and the draws kept on the reference path by
  kind and why, in draws and triangles); a kind the path takes that the list has drew a native draw,
  and the list has every kind the path takes; the path ran: each fixture's `native_draws`, more
  than 0 over the list; the coverage floors and ceilings a line states (`native_tris`,
  `native_kept`, `native_prepass`) and, on the lines with `native_le_ref` (the Mali-G52 frames),
  the native run's GPU draws and SPIR-V words times invocations at most the reference run's, and
  the GPU draws' ceiling a line states (`draws<=`, `draws_dual<=` for a `dualtoo` line's
  dual-source run); on the lines with `keys` both runs' `rd_replay_tool --keys` (the native run
  asks for no key the start-up set lacks that the reference run has, and its set carries the
  native keys under the cache's bound); on the lines with `twice` the pair again under
  `ICO_RD_NATIVE_TWICE=1` in both blend modes, within the gate, the two-draw form drawn (code 36
  commands twice, cut draws and kick draws above 0); on the lines with `splitexact` the pair again
  under `ICO_RD_NATIVE_SPLIT_EXACT=1` in both blend modes, within the gate, split commands drawn a
  batch at a time above 0. A failure is
  bisected over `ICO_RD_NATIVE_DRAW_MAX` to the first native draw that makes it, whose place
  (replay, pass, list, mesh, triangles, the vertex shader that names its form) is printed; so is
  a wide pixel inside the gate (the first draw that brings one, against a strict gate of the same
  levels and no wide pixel, with the pixel's place and both values). No device: SKIP.
- `rd_native_modes.cmake` (`rd_native_modes`; `rd_native.cmake`): the native draw
  (`ICO_RD_NATIVE_DRAW=1`) against the reference path (`=count`) in the modes `rd_native_ab` does
  not draw, under the Arm fakes: the in-between pictures of the two-tick pairs fx-gate-prev/fx-gate
  and fx-adreno-prev/fx-adreno at alpha 0.25, 0.5 and 0.75 (`--interp T PREV`), the motion blur
  after the tick before (`--prev PREV`, Original and `--motion-blur smooth`), the velocity pass
  (`ICO_RD_VELOCITY=1`, as the upscaler turns it on), and fx-mali-17008 under the Enhanced preset at
  2x and 3x and under Full pixel; for each, both paths' targets and PRESENT within the native
  draw's gate, at least one native draw and no late refusal; and under `ICO_VK_FAKE_NO_DUAL=1`
  fx-gate's in-between picture at 0.5, its motion blur Original and Smooth, fx-mali-17008 at 4:3
  and at Enhanced 2x; under `ICO_RD_UBER=on` (GS state as shader data) fx-mali-17008, fx-gate and
  fx-adreno (each at its dump's own aspect), the attachment read on, no late refusal, the
  textured TEXA native passes through it printed. No device: SKIP.
- `rd_native_selftest.cmake` (`rd_native_selftest`; `rd_native.cmake`): the native draw's own
  start-up check through `rd_replay_tool --game-selftests --stats` on `fx-mali-frame` under the Arm
  fakes, six runs: `ICO_RD_NATIVE_DRAW=1` (its line "native draw: on (start-up check: N draws
  native, K in the marks form, L lit, S skinned, G grid, X in the exact cut form, U fused, the order case P pixels beyond the gate's levels, the largest by D of its bound B, the split case S beyond, the blend order case E beyond, the largest by Q of its bound R, the gate held: ..., 0 where the later triangles' order differs)"
  with N at least its fourteen cases, X at least two or U at least one (the cut case: a code 36
  sliver of texel alpha 0x20 across the clip window beside a triangle inside it, opaque, drawn by
  its cut and kick draws or the one fused draw) (and the mixed cases' two), L, S and G at least one (the lit case, a normal_l mesh, the
  skinned case, a cluster mesh of two bones, and the grid case, two strips of a payload grid) and
  K at least
  one: the later case, a quad's second
  triangulation over its first in a far colour, drawn in the marks form, and no pixel where one
  replay shows the later pair on top and the other the earlier), `=held` (the same line, and the
  frame drawn natively after the check passed), `=1` with `ICO_VK_FAKE_NO_DUAL=1` (the check
  passes without dual-source blending, at least its cases) and `=held` with
  `ICO_RD_NATIVE_SELFTEST_SABOTAGE=missing` (its native replay leaves a case out: "native draw: off
  for the run (start-up check: the gate failed: ..." and the run's line "native draw: off"), `=1`
  with `ICO_VK_FAKE_NO_DUAL=1` again (`onepass`: the one-pass blend's check puts the plain class in
  use, then the native check's one-pass arm passes with at least one pair: "one-pass blend: native
  draws: on (start-up check: N pairs of native draws in one pass, the same bytes as their two
  passes, ...)") and with `ICO_RD_ONEPASS_SABOTAGE=native` (`opsabotage`: the arm differs, "one-pass
  blend: native draws: off for the run (start-up check: ... pixels differ", the native draw itself
  on) and
  `=held` with `ICO_RD_VU_SKIN_CHECK=1` and `=2` (the skin check on, as on an Adreno with a
  window: the check passes, its skinned case not held as the skin check's draw), `=held` with
  `ICO_LOSS_ROW=1` (a start after a lost one: "native draw: off for this start: the
  loss ladder ..."); the held run also logs the 10 s line (`rd: native draw: on: ...`, the
  game's own log line) with the parts by kind, the commands seen by kind, the pre-pass left and the
  draws kept by kind and why; `=1` with `ICO_RD_NATIVE_TWICE=1`, with and without dual-source
  blending (the check passes with its cut case in the exact cut form's two draws: X at least 2, U
  0); and `rd_replay_tool --keys` with `=1`, with and without dual-source blending (the start-up
  set's native keys line, the set under the cache's bound with them). No device: SKIP.
- `rd_native_proof_test.c` (`rd_native_proof`; `rd_native.cmake`, CPU): the native draw's region
  proof on hand boxes under a hand matrix (inside; a corner behind the eye; X just past 0 and just
  inside it; X and Y within the quarter-pixel margin of 4094; w past the bound; a NaN; an empty and
  an inverted box), its soundness on 20,000 random cameras and boxes (every corner and 56 random
  points of each proved box pass the region test as the shader computes it in float; at least 200
  proved), code 36's cut rule (the lerp's worst difference; its closed form against the loop over
  every difference at every As, and every range As by As, past 255 and empty, against the loop's
  maximum, the look-ups and the loop form's steps counted; the arms, an order-free blend with Z
  write on refused), the exact cut form (each corner's two neighbours; every combination of three
  6-bit clip flags in the cut draw, the kick draw, the fused kick draw and the one fused draw given the reference's fate
  from each corner's view; a cut triangle of texel alpha 0x20 beside a kicked one beyond the gate
  drawn opaque and exact in the form; the one fused draw's residual over an earlier kick (128 - As)
  / 128 of the kick's difference from the background, to a level), the uncut proof (`rd__native_scissor_proof`) on hand boxes (inside; past the left plane at the
  box's near end, the right plane, the near plane, behind the eye; empty)
  and its soundness on 20,000 random clip matrices and boxes (no point of a proved box with a clip
  flag; at least 200 proved), the pixel shaders' no-planes builds, the gate (`rd_native_gate`) on hand pictures
  (identical, nine pixels a level apart, four single wide pixels, a fifth, a 2 x 2 block, 550 a
  million a level apart) and the refusals' names.
- `rd_vu_flat0_test.c` (`rd_vu_flat0`; `rd_vu_flat0.cmake`, CPU): the main vertex shader's flat
  outputs at the provoking corner, its pure parts (`rd_vu_flat0.c`): `ICO_RD_VU_FLAT0` unset, empty
  and 1 the shipped build, 0 the twins, any other word the shipped build and named; the start line
  in both forms (`VU flat outputs: provoking corner only (9 loads a corner-0 invocation, 4 at the
  others`, `VU flat outputs: every corner (ICO_RD_VU_FLAT0=0` naming both twins) and with a twin
  that could not be made, cut in a short buffer; the counts (corner 0 the 3 + 1 + 5 loads every
  corner read before, the others 5 fewer).
- `rd_vu_flat0_ab.cmake` (`rd_vu_flat0_ab`, `rd_vu_flat0_ab_pixel`, `rd_vu_flat0_gl`;
  `rd_vu_flat0.cmake`): `vu_main_vs` and `vu_merge_main_vs` reading the planes at corner 0 alone
  ([PIPELINES.md](PIPELINES.md#flat-outputs-at-the-provoking-corner)) and returning after the
  drop verdict on a culled triangle ([the drop verdict first](PIPELINES.md#the-drop-verdict-first))
  against their twins with every corner computing them and no early return but the hidden flag's
  (the shader before both), `ICO_RD_VU_FLAT0=1` against `=0`, `--pass-dump --stats`, each with
  the draw merge and without it (`ICO_RD_VU_MERGE=0`), on every fixture of
  `port/render/test/fixtures/lists/vu_flat0.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); each
  line a fixture, its profiles and its properties; a listed fixture that is absent FAILS): the
  corpus profile (Original 4:3 at 1x, Enhanced 16:9 at 2x) on a Mac reporter's 16:9 frame and issue
  179's two Mali-G52 frames; those two again under the Arm fakes (`ICO_VK_FAKE_LIMITS=mali
  ICO_VK_FAKE_VENDOR=0x13B5`, the record by compute, 1x, 21:9, half height); the Pixel's three
  opening frames at its setting (`ICO_VK_FAKE_LIMITS=moltenvk`, Enhanced 2364x1080, full height,
  full pixel). Every target's PNG (SCENE and DISPLAY among them) the same bytes, each run's line
  (`rd: VU flat outputs: every corner`, `... provoking corner only (9 loads ...`), `merge on)` or
  `merge off)`, a frame drawing nothing through the record (no `stats: VU pre-pass on: [1-9]`)
  skipped, a 4:3 frame the 16:9 setting cannot show skipped, targets compared under every profile
  with a frame. The path ran: the fixture's `prepass_vertices` (the mesh and grid vertices the
  record holds, every one drawn by the provoking corner's shader) against its declared bound on
  every `=1` run compared; a fixture with no pair compared under one of its profiles fails.
  `rd_vu_flat0_ab_pixel`: rd_pixel's `rd_pixel_vu`, `rd_pixel_vu36` and `rd_pixel_frame` (a list of
  build-tree names; every machine; CI's Direct3D 11 job runs the same on WARP,
  `tools/ci_d3d11_warp.sh`, `-DBACKEND=d3d11`, the debug layer's errors failing it).
  `rd_vu_flat0_gl`: the list on OpenGL (llvmpipe), every fixture at the corpus settings (the fakes
  are Vulkan's). No device: SKIP.
- `rd_vu_share_test.c` (`rd_vu_share`; `rd_vu_share.cmake`, CPU): shared vertices for clip-mode-none
  strips, the pure parts (`rd_vu_share.c`, synthetic meshes): `ICO_RD_VU_SHARE` unset, empty and 1
  on, 0 and `off` off. A strip of four triangles gets its hand-worked shared list (six distinct
  values of twelve) and two batches get each batch's distinct count. Every list keeps the invariants
  that make it exact: the same vertex at every place, a triangle's first value its own, every value
  a kick of its batch. No list for three separate triangles, a kick twice, a corner outside its
  batch, corners out of order, batches not back to back, or a sheet. A draw's verdict: shared with
  its saved count; kept on the original list for the form, a chain plane, the later mark, the hide
  mark, a probe draw, a range off the batches, rule modes region and scissor (named first) and a
  draw the pre-pass did not record; no candidate for a skinned command; the joined and flip marks
  change nothing. The device bytes are the original list, then the shared one. The run's stats
  line word for word (its draws by every reason), the block's text and its return to zero, the
  block's kept triangles a picture by reason word for word (each verdict's own triangles, the
  compaction's after a shared verdict that draw's, none after a command that is no mesh, in
  thousands past 10 000) and their return to zero, cut in a short buffer. The list only where a draw can take it: none
  for a lit or a skinned mesh, none made for a command that is no candidate (skinned, lit, prelit
  at codes 32 and 36, a chain plane) or for a scratch mesh, made once for a candidate with its
  device copy marked for upload. The marks are decided once: 1000 draws scan none. The ring's
  estimate of a mesh covers both upload paths' writes at their worst alignment, the same before
  the list is made (the estimate runs first) and after.
- `rd_vu_share_native_test.c` (`rd_vu_share_native`, `rd_vu_share_native_off`; `rd_vu_share.cmake`,
  CPU): the native draw's shared lists of the skinned meshes and of the later batches
  ([NATIVE_DRAW.md](NATIVE_DRAW.md#shared-vertices-of-the-skinned-and-later-marked-meshes)), under
  `ICO_RD_NATIVE_DRAW=1` (and `ICO_RD_NATIVE_SHARE=0` for the second).
  - A skinned strip: a list only under the new forms, every place naming its own vertex, no
    filler, 6 distinct values of 12, no flag.
  - A prelit strip with a later and a hidden triangle: the hand-worked list (a plain triangle's
    values name plain triangles, the later one its own three, the hidden one its corner 0's three
    times), 12 distinct values; the old rule's values without the new forms; a plain batch the
    same under both.
  - A batch hidden whole: flagged, `rd__vu_share_fillers_only` true for it alone only.
  - 2000 random meshes of the three layouts: every run of batches the native draw may take from
    the shared list starts at a multiple of 4 and is not fillers alone; no skinned filler; every
    later batch's plain values name plain triangles; the walk meets each shape.
  - The decision and the bench's force, and the line's part word for word.
- `rd_native_share_ab.cmake` (`rd_native_share_ab`; `rd_native.cmake`): the native draw's shared
  vertices of the skinned and later-marked meshes against each corner's own value
  (`ICO_RD_NATIVE_SHARE=0`), `--pass-dump --stats`, under the Arm fakes with the record by compute
  and the volumes' stencil-only entry, with and without dual-source blending and the draw merge, on
  every fixture of `port/render/test/fixtures/lists/native_share.txt`.
  - Every target's PNG must be the same bytes.
  - The own values' run says `shared vertices of the skinned and later-marked meshes: off (the
    tests' ICO_RD_NATIVE_SHARE=0): 0 draws`; the other `...: on: D draws (S skinned, L in the
    marks form), T triangles, I vertex invocations of V index values`.
  - The native line's vertex invocations at most the own values', and below them where D is above
    0; over the list D and S above 0 (the path ran).
  - No device: SKIP.
- `rd_vtx_pos_test.c` (`rd_vtx_pos`, `rd_vtx_pos_off`; `rd_vtx_pos.cmake`, CPU): the native draw's
  position-only stream and its grids' shared vertices
  ([NATIVE_DRAW.md](NATIVE_DRAW.md#the-position-only-stream-and-the-grids-shared-vertices)), under
  `ICO_RD_NATIVE_DRAW=1` (and `ICO_RD_VTX_POS=0` for the second).
  - The layouts: 1 qword a prelit or lit vertex, 2 a skinned one, none for another; the stream at
    the qword after the lists.
  - The copy: every vertex's position (and a skinned vertex's weights) the stream's own words,
    read where the shader reads them (`vu_rec.z + v * vu_rec.y`); the sabotage moves every
    position one vertex on and keeps the weights.
  - The grids' shared list for strips of 3 to 9 vertices: every value a multiple of 4 naming its
    corner's own vertex, the smallest 8, each vertex of a strip once; the sabotage stays in the
    strip.
  - The bound range: the copy read only where the stream's group binds the whole buffer and the
    copy lies inside it, cut to the device's storage range.
  - A mesh record: considered once, its lists then the copy, the ring's estimate covering it, a
    draw's VuCB words from a device copy and without one, the counts' text word for word.
- `rd_native_vtxpos_ab.cmake` (`rd_native_vtxpos_ab`; `rd_vtx_pos.cmake`): the position-only
  stream and the grids' shared vertices against the whole vertex and each grid corner's own value
  (`ICO_RD_VTX_POS=0`), `--pass-dump --stats`, under the Arm fakes with the record by compute and
  the volumes' stencil-only entry, with and without dual-source blending and the draw merge, on
  every fixture of `port/render/test/fixtures/lists/vtx_pos.txt`.
  - Every target's PNG must be the same bytes.
  - The whole vertex's run: `...: off (the tests' ICO_RD_VTX_POS=0): 0 draws through the position
    stream`, its position stage's reads equal to the whole vertex's, no grid draw through shared
    values; the other: `...: on: D draws through the position stream`, the whole vertex's reads
    the same as the first run's, the position stage's below them where D is above 0, a grid's
    invocations below its index values.
  - The native line's vertex invocations at most the whole vertex run's, and below them where a
    grid drew through shared values; over the list both parts drew (the path ran).
  - No device: SKIP.
- `rd_native_vtxpos_sabotage.cmake` (`rd_native_vtxpos_sabotage`; `rd_vtx_pos.cmake`): on
  `fx-mali-frame`, `ICO_RD_VTX_POS=sabotage` (the copies one vertex on, the grids' values a
  neighbour's) against `=0`: its start line, draws through the stream, and `SCENE.png` differing.
  No device: SKIP.
- `rd_native_vtxpos_selftest.cmake` (`rd_native_vtxpos_selftest`; `rd_vtx_pos.cmake`): their part
  of the native draw's start-up check through `rd_replay_tool --game-selftests` on
  `fx-mali-frame` without dual-source blending: forced, the check's `...: on (start-up check: the
  same bytes ...: D draws through the position stream, G grid draws through shared values)` with D
  at least 3 and G at least 1 and the frame's draws through the stream after it; under
  `ICO_RD_NATIVE_SELFTEST_SABOTAGE=vtxpos`, `...: off for the run (start-up check: the picture
  through them differs ...` with the native draw's own check passed and the frame drawn natively,
  none through the stream; a start after a lost one, the rung's line. No device: SKIP.
- `rd_vu_share_ab.cmake` (`rd_vu_share_ab`, `rd_vu_share_gl`; `rd_vu_share.cmake`): shared vertices
  for clip-mode-none strips ([PIPELINES.md](PIPELINES.md#shared-vertices-for-clip-mode-none)).
  Compares `ICO_RD_VU_SHARE=1` against `=0` with `--pass-dump --stats`, each with the draw merge
  and without it (`ICO_RD_VU_MERGE=0`), on every fixture of
  `port/render/test/fixtures/lists/vu_share.txt` (issue 179's stage 42 capture, `fx-mali-slow541`,
  under the corpus settings and the Arm fakes with the record by compute at 1x and 21:9; a listed
  fixture that is absent FAILS).
  - Every target's PNG must be the same bytes.
  - Each run's line must show: `stats: VU shared vertices off (ICO_RD_VU_SHARE=0): 0 triangles`,
    or `stats: VU shared vertices on: ` on the `=1` runs; and `merge on)` or `merge off)`.
  - The path ran: the triangles drawn with shared vertices meet the fixture's declared
    `vu_shared_triangles` on every `=1` run compared.
  - `rd_vu_share_gl`: the list on OpenGL (llvmpipe), at the corpus settings.
  - No device: SKIP.
- `rd_vu_zero_test.c` (`rd_vu_zero`; `rd_vu_zero.cmake`, CPU): the zero-area cull's pure parts
  ([PIPELINES.md](PIPELINES.md#the-zero-area-cull)): the lattice word of the run's targets (1x, 2x
  and 3x at 16:9, the field's half line, an odd width, the Full pixel crop at an even and an odd
  width, a smaller viewport limit) worked out by hand, and every refusal with its reason; the test
  against a brute-force rasteriser on three lattices (3,000 random small triangles each, every
  corner moved by every combination of -1, 0 and 1 sixteenth, every point on an edge covered): no
  culled triangle covers a sample point, some are culled, some kept by the margin; the self-test's
  cases at 1x and the half line; the record check (an agreeing record, a flipped flag, a flag
  without a word, a corner without its GS position, the region and scissor modes); `vu_ftoi4`'s
  edges; the run's state (held until the self-test, `ICO_RD_VU_ZERO` 0 and 1, the loss ladder over
  both, an install's mark that leaves `=1` on with its words unchanged (a record, never a gate), a
  failed self-test kept at a renderer made again), the words a
  velocity, skinned or probe entry gives up, and the VU line's clause word for word, its reset and a
  short buffer.
- `rd_vu_zero_ab.cmake` (`rd_vu_zero_ab`, `rd_vu_zero_gl`, `rd_vu_zero_fault`; `rd_vu_zero.cmake`):
  the zero-area cull on every fixture of `port/render/test/fixtures/lists/vu_zero.txt`
  (`fx-mali-slow541`, `fx-adreno`; a listed fixture that is absent FAILS). `ICO_RD_VU_ZERO=1` (on,
  every entry of every replay checked) against `=0` with `--pass-dump --stats`, each with the draw
  merge and without it, under the corpus settings (4:3 at 1x, Enhanced 16:9 and 4:3 at 2x, 4:3 with
  `--velocity` and its picture), the Arm fakes with the record by compute at 1x and 21:9, and the
  same at 16:9 with half height.
  - Every target's PNG must be the same bytes, the motion vectors' included.
  - The lines: `stats: VU zero-area cull off (ICO_RD_VU_ZERO=0)`, and on the `=1` runs `stats: VU
    zero-area cull on (ICO_RD_VU_ZERO=1): C of S triangle slots culled over P pictures checked, 0
    differ` with P at least 1; `merge on)` or `merge off)`.
  - Each `=1` run's cull line is printed (slots culled, draws culling, refusals by reason), and each
    fixture's profile its sums over its runs.
  - The path ran: each fixture's profile's culled slots, summed over its runs, meet the fixture's
    `vu_zero_culled` (one lattice may find nothing in a frame: 2x samples twice as finely as 1x),
    and at least one slot is culled at 2x (the Enhanced runs) over the list.
  - `rd_vu_zero_gl`: the list on OpenGL (llvmpipe), at the corpus settings.
  - `rd_vu_zero_fault`: each fixture once under the Arm fakes (a fixture not listed for them: the
    corpus 4:3 setting) with `ICO_RD_VU_ZERO_SABOTAGE=check`:
    `rd: VU zero-area cull: off for the run: the GPU's answer differs from the CPU's` logged and
    the stats line off.
  - No device: SKIP.
- `rd_drv_share_test.c` (`rd_drv_share`; `rd_drv_share.cmake`, CPU): the driver's recording time's
  words and block (`rd_drv_share.c`; [RHI.md](RHI.md#the-drivers-recording-time)) from made-up
  sums: nothing with no picture seen, `none of the N pictures timed` with none timed; two timed
  pictures of 16 word for word (each kind's milliseconds a picture with the timer's own cost a call
  taken off each call, a kind faster than the timer at 0.00, a kind without calls left out, the
  calls a picture and the time a call); the text cut to fit and ended; the change of two reads and
  a new device's counts taken whole; two replays' notes summed into the block's words and the block
  cleared after them.
- `rd_occ_pay_run_test.c` (`rd_occ_pay_run`; `rd_occ_pay.cmake`, CPU): the renderer's half of the
  occlusion test's rule (`rd_occ_pay_run.c`, with `rd_occ_pay.c`): records summed into the 10 s
  window by `rd__occ_pay_add` and decided at `rd__occ_pay_block`. The bridge's costly records left
  out at the second block (its line); the same records without the play bit, without the rule bit,
  without the ran bit, and over two stages in one window: not measured, the test on, no line; a
  window whose walk saving pays kept on, and left out without the walk's time; a paying block
  ending the row of costly ones; a pause block then two costly ones left out at the third (the
  window cleared at each block's end); the block's sums, not its last record. Each case decides the
  other way under the window's mutations (the play, rule and ran bits ignored, the stage never
  mixed, the walk not summed, the window not cleared, the last record's time). Each stage's verdict
  kept: left out in 22, a block of 23 runs the test there while 22 stays left out; 22 again
  restored at once with its line, measured again on its schedule (17 more blocks of play) and back
  on when that measure pays. `rd__occ_pay_forget`: every stage runs the test at once, the next
  block's line names the change and its window is not measured (one costly block after it still
  on), a test's start takes a pending ask. The table's last row (127) kept over a stage change,
  128 forgotten as before the table. Each of these fails under its mutation (the restore never
  taken, the stage left keeping nothing, the render side reading no kept bit, the forget not
  clearing the render side, never taken or its window measured, a test's start keeping an ask).
- `rd_vis_cost_test.c` (`rd_vis_cost`; `rd_vis_cost.cmake`, CPU): the visibility test's early
  verdict and its render CPU line ([RENDER_PERF.md](RENDER_PERF.md#culling)):
  - fixed draws through an orthographic block over a 512 x 448 frame: a box inside decided at its
    first corner of 8 (of 16 under code 36's w range), one 3 GS pixels left of the frame skipped
    after all 8, one straddling the left side kept at its second corner; a skin of 3 slots inside
    decided at its first corner of 24, one left of the frame skipped after all 24, a bone not
    finite in its w lane (no corner reads it) kept after all 24 by the tolerance pass, one not
    finite in a lane the corners read kept at that slot's first corner;
  - 40000 random cameras and boxes over four frame sizes, a quarter under code 36, and 6000
    random skins of 2 to 40 bone slots (a weights' error up to 0.4, a bone not finite now and
    then): every verdict the same as with every corner worked out (`rd__vis_every_corner`), every
    verdict seen, the corners worked out never more than the full test's and fewer over the draws,
    the full test's count the same both ways;
  - `rd_vis_cost_text` to the byte with the hints off, on and not on the system, the clock known
    and not, no walk in the block, the box proofs' clause, and cut short in a 24-byte buffer; the
    proofs' counts through `rd__vis_proof_count` and `rd_vis_cost_take` (taken, then zeroed);
  - the pre-pass's pipelines' memo (`rd_walk_cost.h` `rd_pre_memo_made`) against the loop of
    look-ups it stands for, over a fake pipeline cache (a key made at its first look-up, failed or
    gathered by its id, hit after, a hit handing its pipeline to the pass ring) and 60 rounds of
    random entries over 41 tuples, a gathering round in five and one round whose rule stage
    changes: every entry's answer, the pass ring's newest pipeline after each entry, the keys made
    and gathered and their order the same both ways, the look-ups made and answered summing to the
    loop's and those made under a quarter of them; fixed asks: a tuple's second ask makes no
    look-up and names its last pipeline, a failed key named at the first ask only, a new pre-pass
    asks again;
  - the walk's clauses (`rd_walk_cost_text`: the pre-pass's parts, the VU blocks' copies, the VU
    plans and the cut rule's look-ups, the pipeline look-ups, the commands' VuCB copies, the VU
    DrawCBs) to the byte, and their sums through `rd_walk_cost_prepass`, `rd_walk_cost_vu`,
    `rd_walk_cost_plans`, `rd_walk_cost_pipes`, `rd_walk_cost_vu_copies`, `rd_walk_cost_cbs` and
    `rd_vis_cost_take` (taken, then zeroed).
- `rd_cmd_skip_test.c` (`rd_cmd_skip`; `rd_cmd_skip.cmake`, CPU): a VU draw's plan kept by its
  every input word ([RENDER_PERF.md](RENDER_PERF.md#the-walks-cpu)), the planners' own answers
  without a device:
  - the memo against the planner: 40,000 calls drawn from a pool of 100 random calls (the state,
    the program and vertex shader, the clip plane, the As range, the targets' formats and scales, a
    texture's record, the renderer's and the replay's words), each through `rd__cmdskip_plan` and
    `rd__cmdskip_plan_compute`: the same pass count, every field of every pass, the planner's
    counts added the same; a third at least kept; none differing under the check mode; none kept
    with the memo off;
  - the words the key leaves out (the UV offset, the targets' ids, the GS size, the offset, the
    scissor, IIP, AA1, TEX1's mipmap fields, FBMSK, the texture's id without TME) changed at random
    under 3,000 calls: the same plans;
  - each key word the plan reads (the draw state's six words, the vertex shader, the As range, the
    colour and depth formats, the scale's x and y, the texture's source format and GS levels, no
    dual-source blending, the exact blend's mode, the preset, the open pass's target's format and
    usage): a hand pair of calls whose keys differ in that word alone and whose plans differ, and
    with that word left out of the key (`rd__cmdskip_set_drop`, the mutation) the check mode finds
    the kept plan differing; kept, nothing differs.
- `rd_cmd_skip_ab.cmake` (`rd_cmd_skip_ab`; label `mali`): every fixture of `fixtures.txt` at the
  replay tool's defaults with the plans' memo on and off (`ICO_RD_CMDSKIP=0`), and the Mali-G52
  fixtures of `lists/cmdskip.txt` under a phone's limits without dual-source blending
  (`ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DUAL=1`), two pictures a run, on, off and checked
  (`ICO_RD_CMDSKIP=check`), all with the cull off and the tests' command fold
  ([RHI.md](RHI.md#the-tests-command-fold)): every target byte for byte, the command fold and the
  bytes fold the same (every run timing each replay pass by pass, its note required; both runs made
  again where they differ: each side the same again fails, a side whose fold moved is a host whose
  stream is not steady and is named with that side; one fixture at least must compare steady),
  the plans asked the same and none kept off, the VU blocks' copies the same, the check's 0
  differ, each Mali fixture's kept plans at least its line's `vu_plans_kept`, and `fx-mali-frame`
  with key word 2 (ABE and the blend) left out of the key (`ICO_RD_CMDSKIP_DROP=2`) found
  differing by the check. No device: SKIP.
- `rd_walk_keep_test.c` (`rd_walk_keep`; `rd_walk_keep.cmake`, CPU): a VU pass's DrawCB kept by
  its every input word ([RENDER_PERF.md](RENDER_PERF.md#the-walks-cpu)), `fillDrawCB`'s own
  answers without a device:
  - the loss ladder's rung: `ICO_LOSS_ROW` 1 at the first read turns it off for the start, its tag
    `off: the loss ladder`, every DrawCB filled;
  - the memo against `fillDrawCB`: 40,000 passes drawn from a pool of 100 random passes (the state,
    the texture's record, the draw's setup, the pass, the preset, the filter's upgrade; a fifth out
    of the memo's reach: another pixel shader, a target or font texture, a Full pixel crop), each
    through `rd__walk_keep_draw_cb` and `rd__replay_fill_draw_cb`: the same DrawCB byte for byte,
    the counts added the same (the GS grid's, the TEXA filter's, the no-planes passes'); a third of
    those in reach at least kept, none out of reach; none differing under the check mode;
  - the words the key leaves out (the UV offset, the targets' ids, the GS size, the offset, the
    scissor, IIP, AA1, the TEST fields, FBMSK, the setup's other words, the pass's key but its pixel
    shader) changed at random under 3,000 passes: the DrawCB `fillDrawCB` fills;
  - each key word `fillDrawCB` reads (the four state words, TEX1's mipmap fields, the texture's pack
    flag, the setup's words, the pass's six, the preset, the filter's upgrade): a hand pair whose
    keys differ in that word alone and whose DrawCBs differ, and with that word left out of the key
    (`rd__walk_keep_set_drop`, the mutation) the check mode finds the kept DrawCB differing; kept,
    nothing differs;
  - the start's check: the sabotage arm's DrawCB (a flag bit flipped) refused at its first hit,
    `off: the start's check`, every DrawCB the filled one; forgotten, on again;
  - the modes' counts and the bench's force.
- `rd_walk_keep_ab.cmake` (`rd_walk_keep_ab`; label `mali`): the Mali-G52 fixtures of
  `lists/walkkeep.txt` under a phone's limits without dual-source blending, two pictures a run, the
  DrawCBs' memo on, off (`ICO_RD_WALKKEEP=0`) and checked (`ICO_RD_WALKKEEP=check`), and the list's
  `plain` fixtures (other suites', two of them blended pictures) at the replay tool's defaults on
  and off, all with the cull off and the tests' command fold
  ([RHI.md](RHI.md#the-tests-command-fold)): every target byte for byte, the command fold and the
  bytes fold the same (as `rd_cmd_skip_ab` compares them), the DrawCBs asked the same and none kept
  off, the check's 0 differ, each Mali fixture's kept DrawCBs at least its line's `vu_cbs_kept`, the
  commands' VuCB copies the same on and off and below the copying form's; `fx-mali-frame` with key
  word 14 (the pass's flags) left out of the key (`ICO_RD_WALKKEEP_DROP=14`) found differing by the
  check, and with the sabotage arm (`ICO_RD_WALKKEEP_SABOTAGE=1`) refused by the start's check, its
  targets the memo-off run's. No device: SKIP.
- `rd_occ_pay_test.c` (`rd_occ_pay`; `rd_occ_pay.cmake`, CPU): the occlusion test measured in play
  ([RENDER_PERF.md](RENDER_PERF.md#culling)) over made-up windows of the 10 s block:
  - the measure: cost, hidden draws, the GPU's and the walk's rate a draw and the saving from the
    window's sums; no verdict out of play, over two stages, under 30 replays with the test or under
    three quarters of the window's, without GPU times or list-0 draws timed, with the test left out;
    each side of the margins (10.01, 9.99, 5.01 and 4.99 times);
  - issue 230's bridge block (3.02 ms, 6 hidden, 0.83 + 1.01 ms of GPU and 1.91 ms of walk over 515
    draws): left out at the second window, the line and the 10 s state word for word;
  - many hidden draws: the elevator's best block (2.85 ms, 56 hidden) 100 times, still on; 56 hidden
    for 0.4 ms pays;
  - no flapping: 200 windows alternating costly and paying, and costly and even, no change; costly,
    not measured, costly: left out (the row counts measured windows); 20000 random windows of one
    stage: at most two changes in any 21 in a row;
  - measured again after 18 windows of play (a pause's not counted), a pause in the measure
    window, still costly or even there: left out again with no line; paying: back on, its line;
  - each stage's verdict kept for the run: another stage on with its line while the stage left
    keeps its verdict; back in it, left out at once with the line and the numbers it was made
    from, its count towards the next measure going on (13 more windows after 5; a pause not
    counted), measured on that schedule and flipped back on by a paying measure; a measure due when
    the stage was left taken in its first window back (still costly: left out again; paying: back
    on, both in one line); a window over 23 that ends in 22 changes nothing; 20000 windows of three
    stages visited at random: at most two changes in any 21 of a stage's windows;
  - `rd_occ_pay_forget`: every verdict and the row of costly windows forgotten, the line with the
    number of stages left out, no line when none was;
  - stages outside the table (128 and over): another stage back on at once with its line, judged as
    the new stage's first; the stage before again from 0; a window over two stages or a cutscene of
    another stage: back on; the table's last row (127) kept, 128 not;
  - windows outside the rule change nothing; the state text empty before any window.
- `rd_vis_test.c`'s `pay` case (`rd_vis`): under the default `full`, two blocks of the bridge's
  numbers through the renderer's own window (`rd__occ_pay_add`, `rd__occ_pay_block`) leave the test
  out in stage 22 (the line logged, the 10 s state); a replay of stage 22 then runs no occlusion
  work (every count and time 0, the record's bit clear) and its shadow and reasons are the frustum
  mode's byte for byte; stage 23 runs the test; the test's hook (`rd__occ_pay_set_forced`) both
  ways; with `ICO_RD_CULL=full` set by hand the test runs in the stage the rule left it out in and
  the record's rule bit is clear, and out of play its play bit is clear. Its `forget` case, last:
  left out in stage 22 each time, then through the renderer's own entries a preset change, an
  anti-aliasing change, a resolution change (`rd_set_settings` and `rd_begin_frame`), a scene size
  change (`rd_reset_scene`), a save state's load (`rd_drop_vu_meshes`), the GPU's reset sign
  (`rd__ab_collect`) and a renderer made again (`rd__init_record_only`): each runs the test in
  stage 22 at once and the next block logs the line with its words; a vsync change and the same
  scene size forget nothing. Removing any one of those calls fails it.
- `rd_ab_test.c` (`rd_ab`; `rd_ab.cmake`, CPU): the in-play judge
  ([PIPELINES.md](PIPELINES.md#the-zero-area-cull-timed-in-play)) over made-up streams of replays
  whose GPU times come back two or three replays later, each span from its arm:
  - the verdicts: 5 % cheaper with the attempt on (the early verdict line word for word), 3 %
    dearer off, no difference off at 32 pairs, 40 % of the pictures 3 to 5 times as long with a
    5 % saving still on (pairs dropped by a long picture), the work rising 1 % a picture with a
    fixed part no false on (and a 5 % saving still found), three pictures in flight;
  - the trial's cost: the early verdict's eight replays without the attempt (and the two begun
    before it came back); with no pair to make (the work swinging 30 %) the trial ends at 600
    replays, at most 300 of them without it, no verdict, no more trials in the stage;
  - the stages: no trial before 2 s into a stage or before the subject had work there, a keep
    frame left out of the trial at the on arm, the arms with, without, without, with, a stage that
    ends mid-trial not judged (timed again in the next stage); the run's one verdict taken by a
    later stage where the other arm would be faster, with no new trial, and by the judged stage
    again; trials with no answer in each next stage up to the 12-trial cap and its line;
  - a fake second subject: one trial at a time (the other at its default or its verdict), each its
    own verdict; a subject not allowed or never in use never tried;
  - the way back: `rd_ab_stop` mid-trial: every later replay at every subject's off arm, keep frames
    too, no trial, its line word for word, once;
  - the modes `on`, `off` and `alt` (with, without, without, with) with no stage, their stats line;
    the judge with no stage never trying; the start line; the registry's bound; a short buffer;
  - the measure: the scene's GPU work (the span less the present's pass and the display wait,
    `rd_ab_scene_ms`): a stream held by the display (every span 40 ms, the wait taking up what
    the scene saves) judged on with it, off with the whole span; the verdict line's words;
  - a renderer made again (`rd_ab_forget`): a second subject's trial past 16 pairs ended
    unjudged, every verdict forgotten, a record of the earlier renderer not measured, the trials
    run still counted, the subject timed again on the new renderer;
  - once a run, in scenery (`rd_ab_set_scenery`): no trial in 20 s of the title and the logo; in
    the opening's stage none before 2 s of scenery (the stage's first pictures still the title's
    count for nothing), the cull's trial at them and its verdict; the boat stage, where the other
    arm would be faster, on the run's arm with no trial; a second subject with work only in a later
    stage: its one trial there, then both judged, no trial running and none after; a renderer made
    again: both verdicts forgotten, both timed once more and judged again;
  - the boot logo and title's stage (`rd_ab_scenery_of`): never scenery on any layout, the
    opening and the boat scenery, a menu not; 4 s of that stage on the scene layout start no trial
    with the renderer's word, and do start one with the layout's word alone (the case of issue
    179's report, which the test refuses);
  - the scenery ending mid-trial: a trial past 16 pairs ends with no verdict and its line word
    for word, no verdict kept for the stage; back in scenery none before 2 s, then the trial and
    its verdict in the same stage; the broken trial not counted toward the run's 12 (0 counted
    and 1 begun after the break, 1 and 2 at the end);
  - the scenery broken during trials (`testSceneryBreaks`): the renderer's five subjects with
    work, the one-pass blend last; 15 pauses each 2.32 s into play (more than the cap): no trial
    counted, the subject on trial going round them in turn (the fewest trials begun first), each
    with 3 begun; then a long stretch: all five judged, the one-pass blend too, 5 trials counted
    and no cap line;
  - the twins' camera rule class (`RD_AB_ND_CAMERA`) beside the twins: the four subjects in the
    renderer's order and a fifth place; no trial of the class in a stage where it had no work, its
    own trial where it had; its verdict and the twins' independent both ways (twins on, class off
    and the reverse), each later replay with only the class judged off at its off arm;
  - the rate requirement, 72 cases (the registry full, five subjects, the others without work): a GPU-bound stream at a 40 ms tick for 60 s, pictures of 33,
    37.5, 48 and 60 ms, the attempt saving or costing 3, 5 and 10 %, in one stage, in four stages
    of that effect and in four stages whose effect changes sign each stage; each case beside its
    two fixed-arm runs, restated for one verdict a run: the target is the arm faster in the first
    stage (where both present alike, the arm the judge chose), its run's pictures the target's
    count; the verdict is that arm; the judge at least the target's less the pictures its
    undecided time cost (its other-arm pictures before the verdict and in the trial, at the two
    runs' rates), less 1; after the verdict, the target's pictures over the same span within 1;
    for the streams of one sign also at least the worse fixed arm. Each case's numbers and bound
    are printed.
- `rd_ab_zero_ab.cmake` (`rd_ab_zero_ab`, `rd_ab_zero_stop`; `rd_ab.cmake`): the judge's two arms
  of the zero-area cull on every fixture of `port/render/test/fixtures/lists/vu_zero.txt` under its
  profiles (corpus at 4:3 1x and Enhanced 4:3 2x; the Arm fakes with the record by compute at 1x
  21:9 and at 16:9), `ICO_RD_VU_ZERO=1` and `ICO_RD_AB=on`, `off` and `alt` at `--repeat 2`, `on`
  and `alt` at `--repeat 4`:
  - every target's PNG the same bytes across the three at 2 and the two at 4;
  - both arms ran: the judge's stats line (`stats: A/B (alt): zero-area cull: N replays with it, M
    without`) with N above 0 for `on` and `alt`, M above 0 for `off` and `alt`, 0 for the arm the
    mode leaves out; the cull's draws refused for the `trial` above 0 on `off` and `alt`, 0 on
    `on`, no slot culled on `off`; every check 0 differ; the alternating runs of each fixture and
    profile culled at least one slot;
  - `rd_ab_zero_stop`: each fixture once at its first profile's first setting with `ICO_RD_AB=alt`
    and `ICO_RD_AB_FAKE_LOSS=1`, `--repeat 4`: `rd: A/B: every trial stopped for the run
    (ICO_RD_AB_FAKE_LOSS` logged, every replay without the cull, its trial refusals, no slot culled;
  - No device: SKIP.
- `rd_vuprepass_selftest_zero`, `_zero_plain`, `_zero_mali`, `_zero_lattice`, `_zero_missing`,
  `_zero_lossrow`, `_zero_never`, `_zero_refused`, `_zero_picture`, `_zero_switch`
  (`rd_vu_zero.cmake`, through
  `rd_vuprepass_selftest_test` and `test/rd_vuprepass_selftest.cmake`): the zero-area cull's
  start-up self-test after the pre-pass's (which must still be on), each run's start line saying
  what of it exists: on in the extended variant (Enhanced 16:9 at 2x, Full pixel), the plain one
  and under the Arm fakes with the record by compute, its line naming the culled slots and the
  lattice, one module and one pipeline; off for the run with the zero build given a lattice half a
  texel off (the answers differ) and with no record copied (no answer read back), the module and
  pipeline released; off for this start after a lost one (`ICO_LOSS_ROW=1`) and off by `ICO_RD_VU_ZERO=0`, no
  module or pipeline of it made and no try logged; a refusal by the settings (`ICO_RD_VU_OFFGRID=1`:
  no lattice) not tried, no module made and the install's mark (`ICO_VU_ZERO_MARK` in the build
  folder) not written; the picture compare's way back (`ICO_RD_VU_ZERO_SABOTAGE=picture`): off,
  released, the mark `failed <the test's version>`; the renderer made again in the process as a Graphics API
  switch makes it (`switch`: `rd_suspend`, `rd_resume`, the self-test again): on both times, its
  read back buffers made again for the second try and none alive after either, the mark `counting
  <the test's version>` after each.
- `rd_fastps_test.c` (`rd_fastps`; `rd_fastps.cmake`, CPU): the fast pixel build's pure part
  ([PIPELINES.md](PIPELINES.md#the-fast-pixel-build)): the eligibility of a pass at its DrawCB (the
  set's forms through it: opaque, the two-pass lerp's passes, the premultiplied forms, FIX, FBA,
  PABE, C1_DST, bits vu_ps never reads, a discard-free twin's key, TEXA's mode with an RGBA32
  texel, any atst, split and AREF with the test off, scale.z -0; every refusal in its order:
  texture (untextured, DECAL, TCC off), texel, levels (GS levels, nearest, the grid), DATE (DATE,
  DATM, DATE_DST), plane, alpha, crop; the tests' sabotage letting DECAL through), the passes it
  does not exist for (vu_texa_ps, vu_np_ps, sprite_ps, destination reads, nodual 0, a fast key
  already, the discard-free bit alone), the held bits against `common.hlsli`'s own
  `VU_FAST_FIXED_MASK` and `VU_FAST_FIXED` lines (its argument) and each of the 32 bits flipped
  alone, the reasons' and modules' names, the judge's use of a replay, and the run's state
  without a device (held, on after a passed self-test, `ICO_RD_VU_FASTPS=0` and `=1`, the loss
  ladder over `=1`, an install's mark that leaves `=1` on with its words unchanged, a failed self-test kept off for the run, a short buffer
  cut).
- `rd_fastps_ab.cmake` (`rd_fastps_ab`, `rd_fastps_ab_gl`; `rd_fastps.cmake`): every fixture of
  `port/render/test/fixtures/lists/fastps.txt` under its profiles (corpus at 4:3 1x, mali at 21:9,
  mali169 at 16:9, desktop: the corpus device at 4:3 without dual-source blending) replayed with
  the build off (`ICO_RD_VU_FASTPS=0`) and on without its self-test (`=1`), `--pass-dump --stats
  --repeat 2`: every target byte for byte, nothing of it on the run without it, on the run with it
  the second replay drawing every pass the first asked for, above 0 passes through it over the list
  under each profile without dual-source blending (each fixture's count printed), and under corpus
  0 passes and "not applicable here". `rd_fastps_ab_gl`: the same on OpenGL at the corpus setting
  without dual-source blending. `rd_fastps_ab_nd`: the same frames with the discard-free twins on in
  both runs (`ICO_RD_VU_NODISCARD=1`, `--repeat 3`), so `vu_ps_nodual_fast_nd` is compared against
  `vu_ps_nodual_nd` byte for byte, above 0 passes through it over the list under each profile
  without dual-source blending (the stats line counts them apart: `(N of them through
  vu_ps_nodual_fast_nd)`). A profile that drew no frame fails. No device: SKIP.
- `rd_vuprepass_selftest_fastps`, `_fastps_sabotage` (`rd_fastps.cmake`, through
  `rd_vuprepass_selftest_test` and `test/rd_vuprepass_selftest.cmake`, the Mali fakes without
  dual-source blending, the mark in a file of each test's own): the self-test's on line (at least
  six passes through `vu_ps_nodual_fast`, the refusals counted, the colours and the depth byte for
  byte, its pipelines released), the start line and the mark `counting` with the test's version; the sabotage
  (`ICO_RD_VU_FASTPS_SABOTAGE=decal`) caught: the pictures differ, off for the run, released, the
  mark `failed`.
- `rd_onepass_test.c` (`rd_onepass`; `rd_onepass.cmake`, CPU): the one-pass blend's pure part
  and its run's state without a device ([PIPELINES.md](PIPELINES.md#the-one-pass-blend)): the
  blender model (the carried alpha against the alpha pass's for every As 0..255 at 13 precisions of
  the source, the constant and the product, rounded to nearest: equal for As 0..128, 128 above; the
  directed-rounding models that differ printed), the proof on the planner's own pair and each
  refusal alone (As 129, FBA, PABE, LERP FIX, Cd*FIX + Cs, Z GREATER with Z write, another format, a
  destination read, two samples, a pass taken already), the classes (a plain draw, a cut and a kick
  drawn apart, a fused kick, a fused command's cut) and the classes in use from the arms' verdicts
  (the plain class wherever A passes, whatever B and C say; A fails: nothing; never the cut class),
  the draws the plain class may take (`rd_op_safe_draw`: clip mode none and a kick drawn apart,
  a camera rule draw only when proven in front of the eye, never particles or a cut), the run's choice under `ICO_RD_ONEPASS=full` and
  `=plain` and under the check's arms (the alpha pass dropped, the passes after it moved down; REF
  and B take nothing; the unfuse under each arm; without a device the check's pipelines not made,
  counted for its retry), the native draws' pairs (`rd__op_take_native` under `=plain`: taken on
  their native keys where every corner is at its GS position, the plan, keys and pipelines
  rewritten together, one the GPU clips, the cut class and As 129 kept, counted as native draws';
  not forced: held until the native draw's check, a failed arm off for the run with the reference
  path's state kept; the bench's candidate takes nothing), the fast pixel build taking a one-pass
  key and the dynamic blend state folding its bit, the ways back (held, `=0`, the loss ladder over `=full`, an install's mark that
  leaves `=full` on with its words unchanged, a background fault kept off for the run), the 10 s clause's and the stats line's words.
- `rd_drawjoin_test.c` (`rd_drawjoin`; `rd_drawjoin.cmake`, CPU): the draw joins' pure parts
  ([VU1_PROGRAMS.md](VU1_PROGRAMS.md#the-two-pass-runs-drawn-pass-by-pass)): the switch's choice
  from `ICO_RD_PASS_JOIN`, `ICO_LOSS_ROW` (1 and 3: the loss ladder's words and plural; 0 on) and
  the sabotage, to the byte; the Vulkan sets' switch on, the bench's force off and back; the 10 s
  clause on fixed sums with and without the Vulkan calls, with no replay, cut short in a short
  buffer; the pipeline changes counted once each, the depth-state-only ones apart from a mask
  change; the bind groups made alike to one of the two replays before that made groups, another
  texture, offset or layout not; the block's sums of two records and their clearing; the stats
  line's words that `rd_drawjoin_ab` reads.
- `rd_drawjoin_ab.cmake` (`rd_drawjoin_ab`; `rd_drawjoin.cmake`): every fixture of
  `port/render/test/fixtures/lists/drawjoin.txt` (the Mali-G52 reporters' frames) under the Mali
  fakes without dual-source blending, with every state in the pipeline keys and with lavapipe's
  dynamic state: both joins off (`ICO_RD_PASS_JOIN=0 ICO_RHI_BIND_JOIN=0`) against both on, every
  target byte for byte, the same draws, the runs that could join the same count, the off run's
  pipeline binds less the on run's equal to the binds the on run says the joins left out, its sets
  in no more calls than sets; under every state in the keys the two mutations
  (`ICO_RD_PASS_JOIN_SABOTAGE=drop`, `ICO_RHI_BIND_JOIN=sabotage`) each with a target that differs
  on some fixture, and on the first fixture `ICO_LOSS_ROW=1` with both off, no run joined, a call a
  set and the loss ladder's words in both start lines; runs joined and sets bound together over the
  list. No device: SKIP.
- `rd_onepass_ab.cmake` (`rd_onepass_ab`; `rd_onepass.cmake`): every fixture of
  `port/render/test/fixtures/lists/onepass.txt` (the Mali-G52's two frames with every VU texture
  `date_split`) under the Mali fakes with every state in the pipeline keys and with lavapipe's
  dynamic blend state, every pair in two passes (`ICO_RD_ONEPASS=0`) against both classes in one
  pass without the check (`=full`): every target byte for byte, the same traffic, pairs in one pass
  over the list at each setting with code 36's among them (each fixture's counts printed), none on
  the run without it; a third run with the in-play judge at its off arm on every replay
  (`ICO_RD_AB=off`): on, no pair in one pass, nothing unfused, every pair the second run took kept
  as "timed without it" (the judge's way back taken), every target the first run's. No device: SKIP.
  The same script with `-DMODE=native` (`rd_onepass_native_ab`): the native draw on
  (`ICO_RD_NATIVE_DRAW=1` under the Arm fakes) at the Mali's static keys alone, `=plain` in place of
  `=full`, lists 7 to 12 left out in every run (`--nop`: list 7's `cleanUpFB` rewrites SCENE's alpha
  over the whole frame before any target is read, and a pair in one pass differs from its two
  passes in the stored alpha alone, so with it a wrong one pass compares equal): every target byte
  for byte, and over the list at least one native draw's pair in one
  pass (the stats line's "N of the pairs native draws'"); with `-DMODE=native_mutation`
  (`rd_onepass_native_mutation_ab`) the same under `ICO_RD_ONEPASS_SABOTAGE=native`: at least one
  target must differ (the test catches a wrong one pass on the native draws). With `-DMODE=apart`
  (`rd_onepass_apart_ab`) at both settings, lists 7 to 12 left out as for native: `=plain` with
  `ICO_RD_ONEPASS_APART=0` (on, none of code 36 in one pass) against `=plain` (code 36's cuts and
  kicks drawn apart admitted under the plain class where safe, `rd_op_admit`): every target byte for
  byte, and over the list at least one code 36 pair in one pass.
- `rd_onepass_comp_test.c` (`rd_onepass_comp`; `rd_onepass_comp.cmake`, CPU): the shadow
  composites in one pass, its pure part: shadow.c's composite (with and without DATE and SCENE's
  depth) as the planner and the two-pass blend make it is a pair taken at every As bound 0 to 128;
  each refusal alone (As above 128, FBA, PABE, FIX, Z GREATER with Z write, two samples, the blend
  not in use, its pipelines not made, the judge's off arm); one pass or the passes the other way
  round is no pair; the one-pass key (mask RGBA, `RD_NODUAL_ONEPASS`) of the composites' own
  entry's form with its twin, the sabotage's key of none; the words; without a device the take
  leaves the pair, the clause and the stats line count nothing.
- `rd_onepass_comp_ab.cmake` (`rd_onepass_comp_ab`, `rd_onepass_comp_sabotage`;
  `rd_onepass_comp.cmake`): the fixtures of `test/fixtures/lists/comp_spec.txt` under the Mali
  fakes at 1x presented at 1612x720, the one-pass blend on without its check in both arms
  (`ICO_RD_ONEPASS=plain`), the composites' pairs left in two passes (`ICO_RD_ONEPASS_COMP=0`)
  against taken, the composites by their own entry (`ICO_RD_COMP_SPEC=1`) and by `sprite_ps`
  (`=0`), each on the whole frame and on the frame cut after list 3 (`--nop` on lists 4 to 12):
  every PNG byte for byte, the same passes and traffic, the draws fewer exactly where a composite
  was taken (by at most the run's count), arm 0 taking none, and over the list a composite in one
  pass at each setting and frame. The cut frame is the one that shows the alpha a composite
  stores, the only byte the one pass changes: on the whole frame the fog of list 4 (four of the
  five fixtures) or the effects of lists 7 and 8 store SCENE's alpha again before any target is
  dumped. `_sabotage` (`ICO_RD_ONEPASS_SABOTAGE=comp` in arm 1, the cut frame alone): some PNG
  differs on every fixture where a composite was taken, but a fixture without a volume
  (`shadow_volume_draws=0`: its levels hold no alpha, so the composites store nothing), and on
  one at least at each setting. No device: SKIP.
- `rd_onepass_screen_test.c` (`rd_onepass_screen`; `rd_onepass_screen.cmake`, CPU): the other
  screen draws' and the fog's pairs in one pass, its pure part: the entries whose alpha is As (the
  sprite entries and the fog's, not the text shaders, PRIM.AA1 or the VU entries); a screen
  sprite's LERP As pair (UI and world space, with and without depth) taken at every As bound 0 to
  128, each refusal alone (As above 128, FBA, PABE, FIX, Z GREATER with Z write, two samples, the
  blend not in use, a lean entry, its pipeline not made, the judge's off arm, a coverage entry);
  the fog's As bound against `gs_fog_channel` and the texture function, enumerated over tables,
  fractions, dither cells and vertex alphas; the two-pass blend's counts' roles and forms
  (`rd_nodual_count.h`); the words; without a device the take leaves a pair as it is, counted as
  the blend not in use.
- `rd_onepass_screen_ab.cmake` (`rd_onepass_screen_ab`, `rd_onepass_screen_sabotage`;
  `rd_onepass_screen.cmake`): the fixtures of `test/fixtures/lists/comp_spec.txt` without
  dual-source blending at 1x presented at 1612x720, at the Mali fakes (the fog from its copy) and at
  the PowerVR phone's class with the local read (the fog inside SCENE's pass), the one-pass blend
  on without its check in both arms (`ICO_RD_ONEPASS=plain`, the alpha drop off), the screen
  draws' and the fog's pairs left in two passes (`ICO_RD_ONEPASS_SCREEN=0`) against taken, each on
  the whole frame and on the frame cut after list 4 (`--nop` on lists 5 to 12, so SCENE.png shows
  the fog's stored alpha): every PNG byte for byte, the same passes and traffic, the two-pass
  blend's alpha passes (its `--stats` line) fewer by 1 to the pairs taken, arm 0 taking none, and
  over the list a pair in one pass at each setting and frame. `_sabotage`
  (`ICO_RD_ONEPASS_SABOTAGE=screen` in arm 1, the cut frame alone): some PNG differs on some
  fixture at each setting. No device: SKIP.
- `rd_vuprepass_selftest_onepass`, `_onepass_dynamic`, `_onepass_sabotage`, `_onepass_cut`,
  `_onepass_unchecked`, `_onepass_sliver`, `_onepass_readfail` (`rd_onepass.cmake`, through
  `rd_vuprepass_selftest_test` and `test/rd_vuprepass_selftest.cmake`, the Mali fakes without
  dual-source blending, the mark in a file of each test's own): the device check with every state
  in the pipeline keys and with dynamic blend state: a code 36 frame fused today and unfused under B and C with pairs in one pass (the reporter's
  pattern drawn), the code 32 frames refused for A (not proven in front of the eye) and the code
  34 frames taken, A and B the same bytes, C measured ("the same bytes" or "differs": its form is
  inexact by construction where a corner reaches the GPU behind the eye, lavapipe measures
  "differs" at case 7), arm D none, the plain class alone in use and the mark `counting`; a texel
  added to C on the frames today's drew nothing on (`sliver`): C differs first at case 5 at 36 (a
  frame empty through two passes, compared); the first reference read failed without a loss (`read`): A not
  checked, no verdict, the mark removed; the
  constant 127/255 in A and C caught: nothing in use, the mark `failed`; 127/255 in C alone: the
  plain class alone in use; every one-pass pipeline not made: A and C not checked, no verdict, the
  mark removed.
- `rd_vuprepass_selftest_attempts_lost` (`rd_onepass.cmake`, the same program, script and fakes):
  the device taken as lost before each attempt's start-up self-test (`ICO_RD_ATTEMPTS_FAKE_LOST=1`,
  [PIPELINES.md](PIPELINES.md#why-the-mali-g52-is-off-by-default)): the zero-area cull, the
  discard-free twins, the fast pixel build and the one-pass blend each skipped with `the graphics
  device was lost before it (not its verdict: tried again at the next start)`, none tried, none of
  their four marks written.
- `rd_nodiscard_test.c` (`rd_nodiscard`; `rd_nodiscard.cmake`, CPU): the discard-free twins' pure
  part ([PIPELINES.md](PIPELINES.md#the-discard-free-twins)): the eligibility of a VU pass (a vu_ps
  or vu_texa_ps pass through its *_nodual build given its twin; every refusal reason and the order
  they are taken in: plane by the draw's chain plane and by the pass's flag, DATE by the snapshot
  with either DATM and by the stencil bit, band at the region test and the scissor without
  `ICO_VU_NO_BESIDE` but never at clip mode none or for particles, alpha with the ate bit of
  AFAIL KEEP and of both split passes but not the ATST byte alone, clipped on every device for
  every clip mode but none (the camera rule's region test, the scissor) and for particles; the
  tests' sabotage letting the alpha
  test through; on a clean clipper verdict the forms table: prelit 32 and 36 under the camera
  rule, extended or not, the cut and the fused kick draws take the twin, and lit, skinned 24,
  lit 36, the drops kept, two-sided, mirrored, photo mode's free camera and the ticks' cameras are
  refused as `form`, every one `clipped` when not clean and given the twin at clip mode none;
  proven in front of the eye (EYEBOX, `inFront`) the checked forms take the twin clean or not
  (class "proven in front of the eye"), `box` without the proof when not clean, the other forms
  never past their own refusal, particles never, and plane, DATE, band and alpha still refused
  over the proof; each twin's class, `rd_nd_twin_class`), the passes no twin exists for (other entries, the planes' twins, no *_nodual
  build, a destination read by storage and by attachment), the reasons' and modules' names, the
  key bits in the key's one byte; the judge's use of a replay (in use only when a pass drew
  through a twin and none found its twin not made yet, in either order; the off arm with every
  twin made counts); the run's state without a device: held
  until the self-test (no 10 s clause; the stats line word for word), on after a passed one (the
  clause with every reason), `ICO_RD_VU_NODISCARD=0` and `=1`, the loss ladder over `=1`, an
  install's mark that leaves `=1` on with its words unchanged, a failed self-test kept off for the run through a renderer made again, a short
  buffer cut.
- `rd_nodiscard_ab.cmake` (`rd_nodiscard_ab`, `rd_nodiscard_ab_gl`; `rd_nodiscard.cmake`): every
  fixture of `port/render/test/fixtures/lists/nodiscard.txt` under its profiles (corpus at 4:3 1x;
  the Arm fakes with the record by compute and no dual-source blending, `ICO_VK_FAKE_NO_DUAL=1`,
  at 1x 21:9 and 16:9), `ICO_RD_VU_NODISCARD=0` and `=1` at `--repeat 2`: every target's PNG the
  same bytes; the run without them says off with 0 draws and 0 modules; the run with them says on
  with its draws through them printed and above 0 over the list under each Arm profile (they ran),
  and equal to its `not made yet` count (the first replay asks for every pass's twin, the second
  draws each through it: none found its twin not made there),
  and under corpus 0 draws and "not applicable here" (dual-source blending). `rd_nodiscard_ab_gl`:
  OpenGL (llvmpipe), every fixture at 4:3 1x with `ICO_GL_FAKE_NO_DUAL=1`, above 0 over the list.
  Without the self-test no clipper check runs (`not checked`, as a device measured not clean), so
  clip mode none and the camera rule's passes the CPU proved in front of the eye take a twin there
  ([PIPELINES.md](PIPELINES.md#the-discard-free-twins)); the run with them must have no draw of the
  clipper check's class, and under each Arm profile over the list draws proven in front of the eye
  through a twin and draws refused as `box` (both above 0: the proof's two outcomes), the targets
  byte for byte all the same on lavapipe, which is not clean. `rd_nodiscard_clean`: the clean verdict's path,
  the run with them under `ICO_RD_VU_NODISCARD_CLIPPER=clean` (lavapipe measures its clipper not
  clean), so the camera rule's passes of the checked forms take a twin: every target byte for byte (these
  fixtures hold no eye-crossing triangle whose pixels differ under Mesa 25.0.7, measured; another
  rasteriser may differ, and the test then names the target), and per fixture and profile at
  least its list line's `clean_min` of that class, and the judge's stats line counting the camera
  rule class (its own subject, `discard-free twins, camera rule`) at its on arm on every replay;
  without the clean verdict (`rd_nodiscard_ab`) that subject counts no replay at either arm. No
  device: SKIP.
- `rd_vuprepass_selftest_nodiscard`, `_nodiscard_clipper`, `_nodiscard_empty`,
  `_nodiscard_clean`, `_nodiscard_sabotage`, `_nodiscard_dual`,
  `_nodiscard_fallback`, `_nodiscard_nodynamic`, `_nodiscard_unchecked` (the clipper check: `_nodiscard` requires that it ran (cases 1 and 13's
  lines, its cost line), no frame undrawn (a frame counts as drawn through either entry), the
  trace (case 1's code 32 draw under the camera rule with a facing table, its code 36 draw the
  scissor), and either well-formed verdict with its consequence in the run's state (`clean`: the
  camera rule's class on; `not clean` naming the differing cases: off); whichever the
  rasteriser measures (Mesa 25.0.7: not clean at cases 2 and 5), the verdict and the cost are
  printed in the test's output; `_nodiscard_empty` its other positive control,
  `ICO_RD_VU_NODISCARD_SABOTAGE=empty` (the first case off the frame): case 1's line expected 0 and
  drawn 0 in all four frames and without the probe, every case still run (case 13's line), `not
  clean (drew nothing (not tested): case 1 at 32, 32t, 36, 36t...)`, clip mode none alone, the
  mark `counting`; `_nodiscard_clipper` its positive control, `ICO_RD_VU_NODISCARD_SABOTAGE=clipper`
  (the first case's picture through the twins with one byte altered): every case still run, case
  1's line with 1 texel differing at code 32, `not clean (... case 1 differs at 32 ...)`, clip
  mode none alone, the mark `counting`, never `failed`; `_nodiscard_clean` the verdict taken as
  clean, `ICO_RD_VU_NODISCARD_CLIPPER=clean`, logged as the tests' fake: the camera rule's class
  on, whatever was measured; `_nodiscard_nodynamic` the same check with every state in the
  pipeline keys, `ICO_VK_FAKE_NO_DYNAMIC=1` (`rd: pipelines: dynamic state: none`, as on every
  Android GPU): its cost line with above 0 twin pipelines made for it and 0 frames still without
  one, either measured verdict with its consequence, never `no pipeline of its twin` or `not
  checked` (the code before the one gathering around all frames said `not clean (case 1 at 36:
  no pipeline of its twin)` there and had no made count); `_nodiscard_unchecked` the third
  outcome, `ICO_RD_VU_NODISCARD_SABOTAGE=unmade`: all 52 frames drawn again and still without
  their twin, each logged `not checked`, case 1's line with 0 through the twins and 0 differing,
  the verdict `not checked (no pipeline of their twin after a retry: ...)` with clip mode none
  alone, never `not clean` or `a property of this device`, the camera rule's class off, the mark
  `counting`)
  (`rd_nodiscard.cmake`, through `rd_vuprepass_selftest_test` and
  `test/rd_vuprepass_selftest.cmake`; the Arm fakes without dual-source blending): the twins'
  start-up self-test after the cull's (the pre-pass still on), each run's start line saying what
  of them exists: on (the plain case through vu_ps_nodual_nd and a textured TEXA case through
  vu_texa_ps_nodual_nd, each counted, neither entry "drew nothing", each shown to draw by the frame
  without it differing; a prelit code 32 strip under the camera rule wholly in front of the eye
  through its twin by the proof alone, counted "proven in front of the eye"; the alpha test's (untextured
  and textured), the clip plane's and a code 32 eye-plane crossing's cases refused; the clipper
  check's frames in both entries, the rule refusing the band and DATE, the pictures byte for byte; 2 modules, its own
  pipelines released after it, none of the twins' alive; the mark `counting <the test's
  version>`); with the CPU's proof not looking at the
  alpha test (`ICO_RD_VU_NODISCARD_SABOTAGE=alpha`) the broken twin's picture caught: off for the
  run, the modules and pipelines released, the mark `failed <the test's version>`; a device with dual-source blending (lavapipe as it is): not applicable, nothing tried
  or made, the mark not written; the same device after the blend's self-test fell back to the
  two-pass blend (`_nodiscard_fallback`: `ICO_RD_BLEND_SABOTAGE=fixed`, under which
  `rd_vuprepass_selftest_test` runs `rd_blend_selftest` first as the game does): still not
  applicable, `the device has dual-source blending (the two-pass blend is its fallback)`, nothing
  tried or made, the mark not written.
- `rd_ratecard_test.c` (`rd_ratecard_rule`; `rd_ratecard.cmake`, CPU): the rate card's pure part
  ([RENDER_PERF.md](RENDER_PERF.md#the-rate-card)): the median, least and largest of synthetic
  timings (0 and NaN left out, an even count), a unit as the medians' difference over a count with
  its spread the measured frame's extremes against the subtracted frame's median (one slow replay of
  the subtracted frame does not widen it), too few times, nothing to divide by and a difference at
  or below 0 refused with their words, the ratio (its spread over the divisor's median, a divisor
  not measured); a new item without its line in the sample does not compile; the printed block word for word (a measured item in each unit, "not measured" with its
  reason), read back (`rd_rc_parse`: every item's numbers, unit and reason), a short buffer; the
  results file's decision: no file and another key measured, `done` reprinted with its lines and
  date, `measuring` and `blocked` skipped, a text it does not know or without its key line measured.
- `rd_ratecard.cmake` (`rd_ratecard_mali`, `rd_ratecard_lavapipe`, `rd_ratecard_end`;
  `test/rd_ratecard.cmake`, through `rd_vuprepass_selftest_test` on its plain variant, SCENE
  640x448 at 1x, `ICO_RD_RATECARD=1` and a results file of its own): `_mali` under the Arm fakes
  without dual-source blending and `_lavapipe` as lavapipe is: the head line (with the spread's
  words) and one item line an item of `rd_ratecard.h`'s enum (the script reads it), each a finite
  number in its unit with its min and max or "not measured (...)"; the shaded fragments of both
  builds, the hidden one with discard, a vertex, a triangle, the quad factor, the blended fragment
  and its ratio measured or "not measured (a difference not above 0)" (a loaded runner's noise),
  a pass measured; the twins' two (the hidden one against one layer through the twin) measured or
  not above 0 under the Arm fakes, never "did not draw through the twin", and "not measured (the
  twins ..." on lavapipe; the fast pixel build and the MB "not measured"; the file
  `done` with its key and block; a second run reprints the block "(from the run of <date>)",
  measures nothing and leaves the file as it was. Whether a hidden fragment costs less through the
  twin is not asserted: lavapipe tests depth early either way. `_end`: the first run ends inside
  the card (exit 87) with the file `measuring`, the next two say "rate card: skipped (the run of
  ..." and the file `blocked`. No device: SKIP.
- `rd_smallcuts_test.c` (`rd_smallcuts`; `rd_smallcuts.cmake`, CPU): the pure parts of the turn in
  the present's blit and the VU record by compute on the PowerVR class: `rd__turn_rect` for every
  quarter turn against `rd_prerotate.c`'s pixel table (every pixel of the rect lands inside the
  turned rect, the sizes swapped for odd turns) at the phone's window (2364x1080: the whole box, a
  4:3 box with bars, the border mask's inset) and odd sizes and corners, and the self-test's own
  90-degree case by value (7,5 11x7 in 48x30 is 18,7 7x11); `rd__turn_fold_why`'s reasons in the
  present's order (the CRT filter first, the box blit alone folds); `rd__vu_class_measured` (the
  Pixel's `PowerVR D-Series DXT-48-1536 MC1` yes; a B-Series, a Rogue and no name no) and
  `rd__vu_class_pick` through the ledger's decider (on by the build's default on the measured
  PowerVR, off by default on the rest of the class with its reason and with the define 0, on by
  `ICO_RD_VU_COMPUTE_CLASS=1`, off by `=0`, not applicable with a mode asked by name, without vertex
  stores or compute stores, or on another class).
- `rd_bench_test.c` (`rd_bench`; `rd_bench.cmake`, CPU): the rc bench's classes over a frame built
  by hand (a command of every class, list by list): `rd_bench_classify` against the test's table,
  `rd_bench_frame_classes` (the rc window's pick of a play picture with the effects) giving the
  frame's effects as the table has them, each class's mask making NOPs of exactly its commands, list 7's mask its seven actions and none of
  its state, the baseline's mask the lists whole again, and `rd_bench_variants` without a device
  (the baseline, the six lists, the parts in order with the shadow chain's count, level and
  composite rows, no switch); the rows' marks (`rd_bench_variant_marks`: a list's, list 0's and
  list 3's knock-outs pinned, an effect's not, every knock-out leaving work out, the families) and
  the pinned form (`rd_bench_pin_skips`: list 0's alpha-tested draws put back in the frame and
  marked, `rd_bench_skip.h`'s walk test true at exactly those until cleared).
- `rd_bench_ab.cmake` (`rd_bench_ab`; `rd_bench.cmake`): `rd_replay_tool --bench 1` on lavapipe over
  rd_pixel's dump (640x480) and the fixtures of `port/render/test/fixtures/lists/bench.txt` (the
  Pixel's opening lamps and sun frames at the phone's setting; a listed fixture that is absent
  FAILS): every variant ran (the path ran: each fixture's declared `bench_variants`), a baseline's presented picture after the bench byte for byte the one
  before it (unless two baselines before it already differ: a feedback effect, said so), and each
  variant line the list names. No device: SKIP.
- `rd_bench_hist_ab.cmake` (`rd_bench_hist_ab`; `rd_bench.cmake`): `rd_replay_tool --bench 1
  --bench-candidates` on lavapipe over the fixtures of
  `port/render/test/fixtures/lists/bench_hist.txt` (a motion blur reading DISPLAY; a listed fixture
  that is absent FAILS) at Original 4:3 with a 640x480 present and the tests' fake
  (`ICO_RD_BENCH_FAKE=1`): the picture check's history written back (its line names DISPLAY, its
  replays above 0), the baseline against itself 0 differing of at least 1, and every exact
  candidate but the fake 0 differing; the mutant `ICO_RD_BENCH_HIST=0` says it skipped the write
  back and shows a difference (the replay after the fake's reads the DISPLAY the fake left). No
  device: SKIP. Why: a frame whose picture reads the picture before (the motion blur's DISPLAY, the
  aura's FEED128 or FEED_HELD, DISPLAY_HELD, PRE_HELD) drew each compared replay over what the
  replay before left, so on the Pixel 4 XL 103 of 103 comparisons of such a frame differed on one
  pause, the baseline against itself included. `rd_bench_run.c` `histOn` reads those targets back
  once before the check (`rd_live_held.h` `rd_live_held_take`, at most 4) and the live check's
  write back (`rd_upload.c`) puts them back at the head of every replay of the check, the why's
  and the gated candidates', off before the last records. Its line: `bench: frame 2 | the picture
  check's history: 2 targets' bytes written back before each compared replay (DISPLAY 3040x1440,
  FEED128 256x128; 17216 KB), 412 replays started from them`, or `none (...)`, or `not written
  back (<why>): ...`.
- `rd_bench_lamp_undo_ab.cmake` (`rd_bench_lamp_undo_ab`; `rd_bench.cmake`): `rd_replay_tool
  --bench 1 --bench-candidates` on lavapipe over the fixtures of
  `port/render/test/fixtures/lists/bench_lamp_undo.txt` (the Pixel's opening lamps frame; a listed
  fixture that is absent FAILS) at the phone's setting with the lamps' 4-sample pass on
  (`ICO_RD_LAMPS=pad+owed+wholepad+lowresms`) and the tests' held bytes (`ICO_RD_BENCH_HELD_MB=8`):
  the lamp frames' five undoings offered (the pipelines made again without and with the driver's
  cache, the lamps' 4-sample ones at first use, the old arena's places, the held bytes once more;
  `rd_bench_pipes.h`), each the baseline's picture in the picture check, each one's line saying it
  did what it says (pipelines made, none failed, the cache's use as asked, binds turned; the lamps'
  keys counted; every mesh placed and put back; the bytes written), the frame reproducing its own
  picture, and the picture after the bench byte for byte the one before it. No device: SKIP.
- `rd_post_cost_ab.cmake` (`rd_post_cost_ab`; `rd_bench.cmake`): `rd_replay_tool --bench 1
  --bench-candidates` on lavapipe over the fixtures of
  `port/render/test/fixtures/lists/post_cost.txt` (a frame with the motion blur and the
  softening; a listed fixture that is absent FAILS) at the Pixel 4 XL's setting without the local
  read (`ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1`): every variant ran (the path ran:
  `bench_variants`), every row of the cost split offered (`rd_post_cost.h`: the motion blur's,
  the softening's knock-out rows by part and its one-tap decimation), each mode's `post cost:`
  line in the log (it changed a draw), the exact rows (the copy for the swap, the swap's
  pass loaded) the baseline's bytes where the baseline reproduces its own picture, and the
  picture after the bench the one before it. No device: SKIP.
- `rd_aura_cost_ab.cmake` (`rd_aura_cost_ab`; `rd_bench.cmake`): `rd_replay_tool --bench 1
  --bench-candidates` on lavapipe over the fixtures of
  `port/render/test/fixtures/lists/aura_cost.txt` (a play frame with the aura moved, the title's
  menu frame with list 11; a listed fixture that is absent FAILS) at the Pixel 4 XL's setting
  without the local read (`ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1`, the move's
  self-test run by `ICO_RD_AURA_MOVE=1`, the paste's split by `ICO_RD_AURA_PASTE=band`): every
  variant ran (the path ran: `bench_variants`), on a frame with the aura the move's three rows
  (`rd_aura_cost.h`) each offered with its `aura cost:` line (the unblended row's a change, the
  other two's a change or why not),
  on a frame with list 11 its knock-out row and its join row offered (whether the join took a
  draw reported, not required), and the picture after the bench the one before it. No device:
  SKIP.

- `rd_cost_split_ab.cmake` (`rd_cost_split_ab`; `rd_bench.cmake`): `rd_replay_tool --bench 1
  --bench-candidates` on lavapipe over the fixtures of
  `port/render/test/fixtures/lists/cost_split.txt` (a character's shadow at 21:9, the opening's
  sun, the boot's glow, the Pixel's opening lamps frame; a listed fixture that is absent FAILS)
  at the Pixel 4 XL's setting
  without the local read (`ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1`): every variant
  ran (the path ran: `bench_variants`), a row of each family the list line names offered
  (`list 3: `, `list 0: `, `the glow: `; `rd_cost_split.h`), each row that leaves commands out
  with `removed N` above 0, each mode row's `cost split:` line in the log (the textures' rows,
  list 0's extra break and the DATE snapshots held required; the glow blur's two passes where
  the run drew the blur as two passes; list 3's extra break reported), the baseline's traffic
  line with its total, and the picture after the bench the one before it; on a fixture with
  the word `glowpin` (a lamps frame) the log's `the rc bench's glow row keeps frame` (a glow row
  kept the frame's light plan, which the lamps' meshes left out would have made dark), the
  row `the glow: none of it drawn (priced)`, and the row `the glow: its draws into WORK3 from
  WORK0 not drawn (priced)` with no more passes than the baseline (the glow blur's two passes
  kept). No device: SKIP.

- `rd_floor_ab.cmake` (`rd_floor_ab`; `rd_bench.cmake`): `rd_replay_tool --bench 1
  --bench-candidates` on lavapipe over the fixtures of `port/render/test/fixtures/lists/floor.txt`
  (a character's shadow at 21:9, the deja vu scene; a listed fixture that is absent FAILS) at the
  Pixel 4 XL's setting without the local read (`ICO_VK_FAKE_LIMITS=moltenvk
  ICO_VK_FAKE_NO_DST=1`), the pass area on (`ICO_RD_PASS_AREA=on`) and the floor's rows alone
  (`ICO_RD_BENCH_ROWS=floor`; `rd_floor.h`,
  [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md#the-floor)): every variant ran
  (`bench_variants`), the rows `floor A` to `floor E` the list line names offered, each floor
  row's `floor: NAME:` line in the log (it took effect), floor A's actions passed over and floor
  D's draws left out at the RHI each above 0, each extra pass said and its picture the
  baseline's (`differing 0`), floor E with fewer passes than the baseline, the account's lines
  (`floor: the account of a picture`, the picture's and the passes'), and the picture after the
  bench the one before it. No device: SKIP.

- `rd_nodual_bench_ab.cmake` (`rd_nodual_bench_ab_local`, `rd_nodual_bench_ab_plain`;
  `rd_bench.cmake`): the rc bench's rows without dual-source blending (`rd_nodual_bench.h`;
  [RENDER_PERF.md](RENDER_PERF_2.md#the-scene-without-dual-source-blending-on-the-bench)) on
  lavapipe, which has the feature, over the fixtures of
  `port/render/test/fixtures/lists/nodual_bench.txt` (nine frames,
  [TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed fixture that is absent FAILS), at the PowerVR phone's class with the local read on (`local`:
  `ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_VENDOR=0x1010`, 2364x1080, "fx local read on": the
  two-pass blend with the open pass's local reads, which no shipped device combines) and
  without the destination and local read (`plain`: `ICO_VK_FAKE_NO_DST=1`, 1612x720). Per
  fixture `--bench 1 --bench-candidates` with `ICO_RD_BENCH_NODUAL_ONLY=1` (the baseline and
  the six rows), and three `--stats --repeat 2` runs: the device as it is, and
  `ICO_VK_FAKE_NO_DUAL=1` with the one-pass blend, the fast pixel build and the alpha drop off,
  then on without their checks; then the device as it is and the first faked run again with
  `--pass-dump`. Every variant ran (`bench_variants=7`), each row's timed line, counts line
  and picture check ("differing 0" where the baseline reproduces its own picture), the narrow
  row's draws between the one-pass row's and the plain row's, the rows' log line, the picture
  after the bench the one before it; every target the frame leaves the same bytes under the
  two-pass blend as under dual-source blending (SCENE's alpha, which the presented picture
  shows only where a later pass reads it: the glow's mask on the lamps frame); the plain and the whole form's
  draws and passes less the baseline's equal the faked device's less the device's own (the
  switch takes as on a device without the feature), the faked device's pictures the
  device's own bytes, its VU passes without the planes where the device's own has them
  (`rd__vu_np_made`). Over the list some draw drawn twice, some pair in one pass under the
  one-pass row, and the fast pixel build's modules made for the rows. No device: SKIP.
- `rd_turn_fold_ab.cmake` (`rd_turn_fold_ab`; `rd_smallcuts.cmake`): the present's turn drawn by its
  box blit (`ICO_RD_TURN_FOLD=1`) against the turn pass (unset) through the headless twin
  (`ICO_VK_FAKE_TRANSFORM=90`, `180`, `270`), rd_pixel's dump and the fixtures of
  `port/render/test/fixtures/lists/turn_fold.txt` (the Pixel's three opening frames, issue 179's two
  Mali-G52 frames, a 4:3 capture also at 1024x768 where it must fold; a listed fixture that is
  absent FAILS; the path ran: `turn_fold_cases` on every fold run, `turn_fold_turned` where a line
  declares the fold): the phone's setting
  (`ICO_VK_FAKE_LIMITS=moltenvk`, Enhanced 2364x1080, full height, full pixel) and a 16:9 window at
  its own resolution (1280x720, full pixel) fold or keep the turn pass for drawn text where the
  scene fills the box one texel a pixel, and keep it (`the box blit not one texel a pixel`) where
  the tool's display line says the frame is cropped (every listed dump) or its aspect is not the
  window's (rd_pixel's 4:3 frame); rd_pixel's dump at 1024x768, full pixel, folds; 640x480 at 1x
  keeps it; rd_pixel's dump with `--overlay-test` at 1024x768 keeps it (`the port's overlay or the
  deferred text drawn`); the fold's runs say its self-test passed
  (`6 cases`), the turn pass's runs never fold, every PNG pair the same bytes, at least one present
  folded. No device: SKIP.
- `rd_vuprepass_selftest_compute_class`, `_back`, `_off` (`rd_smallcuts.cmake`, through
  `test/rd_vuprepass_selftest.cmake`): the VU record by compute on the PowerVR class on lavapipe
  by the tests' switch: with `ICO_RD_VU_COMPUTE_CLASS=1` the rule's line (`the compute dispatches
  in place of the vertex stores (ICO_RD_VU_COMPUTE_CLASS=1: the tests' switch on another class`)
  and the self-test's `record compute`; under the stale sabotage the compute record goes back to the
  vertex stores first (`(the PowerVR class's compute record off: they failed the start-up
  self-test)`) before the verdict; with `=0` the rule's `the record as auto takes it` and no compute
  record.
- `rd_vurecord_ab_compute_class`, `_opening` (`rd_smallcuts.cmake`, through
  `test/rd_vu_env_ab.cmake`): `ICO_RD_VU_COMPUTE_CLASS=0` (the stores) against `=1` (the compute
  dispatches by the rule), every named target byte for byte, A's stats `VU record stores`, B's
  `VU record compute: ... (the PowerVR class's rule`, each fixture's `prepass_vertices` on both
  runs and `vu_record_dispatches` on B; on rd_pixel's dump and the fixtures of
  `port/render/test/fixtures/lists/vustage.txt`, and on those of `lists/vu_opening.txt` (the
  Pixel's opening: lamps, dark, sun; [TESTING_FIXTURES.md](TESTING_FIXTURES.md)). No device: SKIP.
- `rd_lamps_lowres_ab.cmake` (`rd_lamps_lowres_ab`; `rd_lamps.cmake`): the lamps' glow at the GS
  frame's size above 1x (`RD_LAMPS_LOWRES`, DIVERGENCES.md VD-32) on the fixtures of
  `test/fixtures/lists/lamps_lowres.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): two frames
  with the sun's fans and a lamps room replayed with the cull off; thirty settings a fixture, so the
  list is short and the test is in no merge check),
  `ICO_RD_LAMPS=pad+owed+wholepad` against `...+lowres`, `--pass-dump --stats`,
  `ICO_RD_VU_PREPASS=0`, `ICO_VK_FAKE_LIMITS=moltenvk`, at the phone's Resolution Auto
  (2364x1080, Full height and pixel; again with `lowresbox`, `lowresbias`, `lowreshy`, `lowres4` and `lowresp`,
  printed only) Enhanced 2x, 2.5x (1440x1280), 3x and 4x at 4:3 and the Full height on a 16:9 window (1920x1080), and each fixture once at Original 1x: the stats line
  `lamps lowres on|off`, no draw into WORK2 without a depth, a depth fill where a draw took
  WORK2's own, one such draw at least over the list at each setting, SHADOW0..2 and WORK2_PAD the
  same bytes; WORK3 (the glow the paste adds, one size at every scale) against Original 1x's
  (`lowres original: <setting> <fixture> WORK3 ...`): with lowres's default form no farther than
  today's in its largest level difference and texels apart (margin 2 levels, 16 texels and 5 %),
  FAILING otherwise at the phone's, 2x, 3x and 4x; DISPLAY and PRESENT against today printed per
  fixture (`lowres measure: ...`, `lowres maxima: ...`), no bound; at Enhanced 1x every PNG the
  same bytes and no draw on WORK2's own depth; at the phone's setting `...+lowres` against
  `...+lowres2x` (WORK2 at twice the GS size) at each of those settings against today's: WORK3
  at most 32 levels from today's (`lowres2x today: ...`), and at the phone's setting and 2x its
  WORK3's change under half a SCENE texel's shift (`--jitter 0.5,0.5`) at most twice today's plus 4
  levels (`lowres2x shimmer: ...`; at most 48 levels from today's and twice today's shimmer plus
  4), FAILING otherwise; `...+lowresms` (and `...+lowresms8` at the phone's
  setting and 2x) the same at the same settings
  on lavapipe's own desktop class (no fake), its stats `lowresms on` with a pass of 4 samples at
  least, and at Enhanced 1x and under `ICO_RD_LAMPS_POISON=1` every PNG the same bytes; the WORK3-against-Original lines printed for
  information only; at the phone's setting `...+lowres` against
  `...+lowres+fillhold` every PNG the same bytes with as many crack fills held at least (one
  more over the list), and `...+lowres` against it under `ICO_RD_LAMPS_POISON=1` every
  PNG the same bytes. The path ran: at every measured setting the lowres arm shows each fixture's
  declared `lamps_own_depth_draws` (on the fixture or its list line); a fixture no setting checked
  fails. No device: SKIP.
- `rd_crack_work_ab.cmake` (`rd_crack_work_ab`, `rd_crack_work_gl`; `rd_crack_work.cmake`): the
  crack fill's snapshot by the swap and its early leave (`rd_crack_fill.c` FILLSWAP, CRACKTAP). The
  fixtures of `port/render/test/fixtures/lists/crack_work.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md);
  a listed fixture that is absent FAILS; after each name `swapN` and `tapN`, re-derived from a run of
  the fixture)
  with `ICO_RD_CRACK_SWAP` and `ICO_RD_CRACK_TAP2` both `0` and both `1`, `--pass-dump --stats`,
  `ICO_RD_VU_PREPASS=0`, at the PowerVR phone's Resolution Auto (`ICO_VK_FAKE_LIMITS=moltenvk` and `ICO_RD_LATE_PASS=1`, the
  phone's default: the fake leaves `RhiLimits.tiler` false on lavapipe) and
  on lavapipe's own profile at 1344x1008, 3x and 4x (4:3; scales 2.1 to 4, the fill in a pass of its
  own); the `_gl` twin the phone's setting on OpenGL. Each pair: every PNG byte for byte, the same
  draws, passes, fill passes and pixels filled, the off run swapping and leaving early nothing, the
  swap's self-test passed in both runs where the fill drew, the colour MB copied and loaded each
  fewer by the swapped snapshots' MB (within 0.02), the rest the same; each fixture's swaps
  (`swapN`: 0 where the fill is held or its snapshot is an MSAA epoch's) and early-leave draws
  (`tapN`) at the phone's setting; at least one of each over the list. The path ran: on the on run
  of every pair the fixture's declared `crack_pixels` (the cracks are where the generated geometry
  leaves gaps, so each fixture declares the fill drawn at the settings it runs at), a swap or an
  early leave on every fixture over its settings, a fixture the phone's setting (OpenGL: its one
  setting) did not replay failing. No device: SKIP.
- `rd_crack_fill11`, `rd_crack_fill11_later`, `rd_crack_fill11_tiler`, `rd_crack_fill11_area`
  (`rd_crack_test 2 fill11`, `2 fill11z`, `2 fill11` under `ICO_VK_FAKE_LIMITS=moltenvk
  ICO_RD_PASS_AREA=0`, `2 fill11 area` under `ICO_VK_FAKE_LIMITS=moltenvk`; `rd_fill11.cmake`): the
  crack fill in list 11's pass (`rd_fill11.c`; the self-test's ctest twin). The fill's depth twins'
  start-up self-test is run (`rd__crack_swap_selftest` runs it) and must pass (its state line
  matched), then with the switch forced on (`rd__fill11_force(1)`) the frame draws the glow's
  `cleanUpFB`, a sprite into WORK0 (the fill's place, its snapshot there) and list 11's two blended
  sprites into SCENE under Z ALWAYS without a Z write (`fill11z`: a third with a Z write). Against the
  switch off: SCENE's colour and depth byte for byte, the off run with one fill pass and nothing held;
  `fill11` (lavapipe's desktop profile, and the tile class's fakes without the pass area): one fill
  drawn in list 11's pass (`RdFill11Counts.landed`), no fill pass of its own, one render pass fewer,
  the once line `drawn as the first draw of list 11's pass` matched; `fill11z` and `fill11 area`
  (the pass area on: list 11's pass would hold its sprites' tiles alone): the held fill drawn in a pass
  of its own at list 11's first draw (`RD_FILL11_WHY_LATER`, `RD_FILL11_WHY_AREA`), the same passes,
  the once line absent. Every `rd_crack_test` check of the filler holds too (the cracks filled, the
  count, the swap's `checkWork`).
- `rd_pass_objects_ab.cmake` (`rd_pass_objects_ab`; `rd_pass_objects.cmake`): the fixtures of
  `test/fixtures/lists/pass_objects.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): issue 163's
  lamps room, the Pixel's opening, issue 179's two Mali-G52 frames; an absent one FAILS) replayed
  with `--pass-dump --stats` twice: dynamic rendering (`ICO_VK_LEGACY_PASSES=0`) and lavapipe
  put on Qualcomm's driver row (`ICO_VK_FAKE_PASS_ROW=qualcomm`: every pass a `VkRenderPass` object),
  at the 123 tablet's setting (Enhanced 3x, Full height, Full pixel, 3048x2032; `ICO_VK_FAKE_VENDOR=
  0x5143`, `ICO_RD_VU_PREPASS=0`) and the 179 phone's (1x at 21:9, 2400x1080; the Arm fakes): every
  PNG byte for byte, the same draws and passes, each run's device line naming its path (`render
  passes dynamic`, `render passes legacy (Qualcomm's own driver`); a dump drawn narrower than a
  setting's aspect is skipped there; at least one target compared. No device: SKIP.
- `rd_fill11_ab.cmake` (`rd_fill11_ab`, `rd_fill11_gl`; `rd_fill11.cmake`): the fixtures of
  `port/render/test/fixtures/lists/fill11.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed
  fixture that is absent or listed twice FAILS; a line gives `phoneN`, `deskN` and `glN`, re-derived
  from a run of the fixture and required at each setting the fixture runs at, and may give
  `nop SPEC`, the tool's `--nop` for both runs)
  passes dynamic`, `render passes legacy (Qualcomm's own driver`); a fixture drawn narrower than a
  setting's aspect is skipped there; at least one target compared; the stats line `render passes:
  N begun, M as VkRenderPass objects` with M 0 on dynamic rendering and M = N on the row (a pass is
  counted begun only once `vkr_pass_begin` succeeded, and every begin on the legacy path is one
  object, `vk_renderpass.c`). The path ran: the row's run shows the `pass_objects` its list line
  declares; a fixture no setting checked fails.
  No device: SKIP.
- `rd_fill11_ab.cmake` (`rd_fill11_ab`, `rd_fill11_gl`; `rd_fill11.cmake`): the dumps of
  `tools/fill11_dumps.txt` (machine-local; a listed dump that is absent FAILS, a glob that matches none
  too; a line may give `phoneN`, `deskN`, `glN` and `nop SPEC`, the tool's `--nop` for both runs)
  with `ICO_RD_FILL11=0` against the switch on, `--pass-dump --stats`, `ICO_RD_VU_PREPASS=0`: at the
  PowerVR phone's Resolution Auto (2364x1080, Full height and pixel) under `ICO_VK_FAKE_LIMITS=moltenvk
  ICO_RD_LATE_PASS=1`, at Enhanced 2x 4:3 on lavapipe's own profile (both on runs with
  `ICO_RD_FILL11=1`: off by default in this release), and at the phone's setting on a Mali-G68's
  limits and an Arm phone's vendor (`ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5`: the on run
  sets nothing and must draw no fill in list 11's pass, its self-test not run); the `_gl` twin
  Enhanced 2x 4:3 on OpenGL (llvmpipe, `ICO_RD_FILL11=1`). Each pair: every PNG byte for byte, the same draws, the passes and the crack fill's own
  passes each fewer by the fills drawn in list 11's pass exactly, the colour MB loaded and stored each
  fewer by the MB the stats name for them (within 0.02), the depth and stencil MB not more, the copies
  the same, the off run drawing and holding nothing, the self-test passed in every run that ran it;
  each fixture's counts at each setting; at least one fill drawn in list 11's pass over the list
  (desk or gl). The path ran: on the on run of every pair the fixture's declared `crack_pixels`, and
  on every fixture at least one on run where the switch decided its fill (drawn in list 11's pass,
  in a pass of its own after all, or kept in its own pass: `rd_fill11.c` counts each); a fixture no
  setting replayed fails. No device: SKIP.
- `rd_date_cut_ab.cmake` (`rd_date_cut_ab`, `rd_date_cut_ab_gl`): the fixtures of
  `port/render/test/fixtures/lists/date_cut.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); each
  line a fixture and the passes the cut takes on it, re-derived from a run of the fixture; a listed
  fixture that is absent FAILS) with `ICO_RD_DATE_CUT=0` and `1`, `--pass-dump --stats`, under `ICO_RD_BLEND=fixed`,
  `ICO_RD_STORE_PLAN=1`, `ICO_RD_STORE_POISON=1`, `ICO_RD_DATE_PATH=snapshot`,
  `ICO_RD_VU_PREPASS=0`, `ICO_RD_DATE_ONE=0` (with one DATE set-up for the composites the cut has
  no run on them; `rd_date_one_ab` checks the two together), at the Mali-G52's setting (1x, 21:9, 1612x720; `ICO_VK_FAKE_LIMITS=mali`,
  `ICO_VK_FAKE_NO_DST=1`), the Adreno 740's (3x, 3:2, Full height and pixel, 3048x2032;
  `ICO_VK_FAKE_ADRENO=1`, `ICO_VK_FAKE_NO_DST=1`) and the PowerVR phone's Resolution Auto without
  its in-pass read (`ICO_VK_FAKE_NO_DST=1`: a fractional scale, 0 passes cut expected); the `_gl`
  twin the Mali's setting on OpenGL (llvmpipe).
  Each pair: every PNG byte for byte, the same draws, passes, snapshots, colour and copy MB; the
  off run cuts nothing, the on run begins no pass again, cuts the passes the list names (2 for the
  composites), and its depth and stencil MB loaded and
  stored each fall by 0.8 to 1.0 of the "at most" its stats line names; Vulkan also `--keys` at the
  Mali's present size without an aspect: the cut adds no key the start-up set lacks. The path ran:
  on the on run of every pair the fixture's declared `date_snapshots`, and `date_cut_passes` where
  the cut acts (not at the phone's setting); a fixture no setting could show fails. No device: SKIP.
- `rd_date_one_test.c` (`rd_date_one`, lavapipe, 77 without a device after its CPU cases): one
  DATE set-up for the shadow composites (`rd_date_one.c`, `rd_date_one.h`) and the empty
  composites (`rd_shadow_box.c` `rd__shadow_box_empty_skip`). CPU: the bound and the group rule on
  the retail stage data (shadowDepth 72 with blends 40/80/120, 80 with 90/100/128: two shared), the
  debug menu's 128 x 128 (0x80 at every composite: two refused; 128 with shadowBlend[1] alone: the
  SHADOW0 composite is the last, two shared), the bound rounded up, DATM 1, FBA 1, COLCLAMP 0's
  wrap and a draw in no composite form (none kept), no alpha written (kept), force; a draw or a
  composite without DATE between, another target; the 10 s clause and the `--stats` words. On the
  device (`ICO_RD_DATE_PATH=snapshot`, `ICO_RD_BLEND=fixed`, `ICO_RD_STORE_POISON=1`, 1x, 512x448)
  frames in the shadow's shape built by hand (list 0 SCENE's depth and the alpha's top bit over its
  left half; list 3 a reset, a rectangle's volume, the resolve, SHADOW0 from the count, three
  composites of SHADOW0 under 0x3400D; list 4 a Z GEQUAL sprite over the bottom eighth, clear of
  the composites' pixels): d1 (shadowDepth 72, blends 40/80/120)
  off against on (`rd__date_one_force`): SCENE byte for byte, snapshots 3 (1 first, 2 written) against
  1 with 2 shared and 2 reused, 4 render passes and 4 draws fewer (2 R8 draws; the three composites,
  here all reading SHADOW0, one screen run once no snapshot ends their pass: 2 screen draws fewer),
  the DATE cut's passes 2 against 0,
  none begun again, the shared texels 2 x SCENE's; d2 (128 x 128): on refuses both (3 snapshots, 2
  refused, SCENE byte for byte), forced past the bound 2 shared, 1 snapshot and SCENE different (the
  test sees a wrong share); d3 (no volume, one DATE set-up off) the empty composites off against on
  (`rd__shadow_box_empty_force`): SCENE byte for byte, 3 skipped with DATE, snapshots 3 against 0,
  5 passes and 3 draws fewer; no validation error.
- `rd_shadow_cuts_ab.cmake` (`rd_date_one_ab`, `rd_empty_skip_ab`, `rd_no_volume_break_ab` and their
  `_gl` twins, `-DITEM=dateone|emptyskip|novolbreak`): the fixtures of `lists/shadow_cuts.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): `fx-shadow-wide`, `fx-opening-dark`,
  `fx-opening-sun`, `fx-mali-frame` and `fx-mali-slow541`, each "volume", and `fx-lamps-novolume`,
  "novolume", with the Mali setting's passes fewer under the empty composites, 6; a listed
  fixture that is absent FAILS), each item
  off against on with the other two items and the no-volume window's open mode off in both runs,
  `--pass-dump --stats` under `ICO_RD_STORE_PLAN=1`, `ICO_RD_VU_PREPASS=0`. Settings: dateone the
  Mali-G52's (`ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1`, 1x), the Adreno
  740's (3x, Full height and pixel), the PowerVR phone's Resolution Auto without its in-pass read
  (fractional) each by the snapshot (`ICO_RD_DATE_PATH=snapshot ICO_RD_BLEND=fixed
  ICO_RD_STORE_POISON=1`), and the phone's stencil path (`ICO_VK_FAKE_LIMITS=moltenvk
  ICO_RD_LATE_PASS=1`); emptyskip the Mali's and the phone's; novolbreak the phone's, lavapipe 1x with
  `ICO_RD_DATE_PATH=stencil`, the phone's with `ICO_RD_NO_VOLUME_POISON=1` (every PNG but SHADOW0-2
  compared), the phone's with `--repeat 2` (the second replay's targets holding the first's zeros)
  and the Mali's (not taken); the `_gl` twins at 1x on OpenGL. Every pair: every PNG byte for byte;
  from the code: dateone: off shares nothing, on keeps none to its own, begins no pass again; by
  the snapshot S shared means S snapshots and S draws fewer, 2 S passes fewer, the colour loaded and
  stored each S x 5 bytes a texel of the shared targets fewer, the depth and stencil the same at the
  integer scales and 4 to 5 bytes a texel fewer at the fractional one; by the stencil bit S set-ups
  and 2 S draws fewer, the same passes and traffic; "volume" and "novolume" fixtures share 2;
  `--keys` at the Mali's: no key more missing; emptyskip: K skipped, D with DATE: by the snapshot D
  snapshots and draws fewer and D to 2 D passes fewer (`fx-lamps-novolume` at the Mali's: 6), by the stencil bit D
  set-ups and 2 D draws fewer, the passes the same or one fewer (a "novolume" fixture the same, and
  its traffic); "novolume" fixtures skip 3, "volume" none; novolbreak: the listed windows taken at
  the stencil settings, none by the snapshot; a taken window: the passes off's less 4 a window plus
  the zero clears it recorded, less the passes of the levels' chain at the scene's scale that off
  draws above 1x and on does not (the stats' "shadow levels: ... P passes"), at lavapipe 1x one fewer again (its fog reads the depth outside the pass:
  list 3's SCENE pass of the skipped composites is begun by nothing), the set-ups 3 fewer a
  "novolume" window, at `--repeat 2` no clear and
  the targets holding zero counted, none counted in a first replay; nothing taken: the same passes
  and traffic. The path ran (`rd_fixture_require`, the fixtures' declared properties): on the on
  run `date_one_shared`, `empty_composites_skipped` or (at the stencil settings)
  `no_volume_break_taken`, each with `shadow_volume_draws`; on the off run `date_snapshots` at the
  snapshot settings and `date_stencil_draws` at the stencil ones where the fixture declares them;
  a fixture no setting checked FAILS. Each item does something over the fixtures. No device: SKIP.
- `rd_shadow_tile_test.c` (`rd_shadow_tile` with `frames`, `rd_shadow_tile_selftest` with
  `startup` and `ICO_RD_SHADOW_TILE=1`; both `ICO_RD_DATE_PATH=stencil`, lavapipe; 77 without a
  device, DATE's stencil bit or the one-draw count, after the CPU words): the shadow tiles
  (`rd_shadow_tile.c`): the 10 s clause and the `--stats` words from a made-up record; at a 640x448
  Enhanced scale-2 Full pixel 16:9 scene, `frames` replays the self-test's frames (a shadow in a
  corner, shadows at the frame's edges, no shadow), each with the B-spline composites off and on:
  SCENE byte for byte with the tiles off and on (a later DATE DATM 1 sprite included), the corner's
  and the edges' composite over a mask with dead tiles; `startup` runs `rd_fog_selftest`, whose
  first run takes the tiles' self-test, and checks it passed; no validation error.
- `rd_shadow_tile_ab.cmake` (`rd_shadow_tile_ab`): the fixtures of
  `test/fixtures/lists/shadow_tile.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): a character's
  shadow at 21:9, the bridge capture, the main gate at 32:9, the PowerVR phone's F12 frame; an
  absent one FAILS) with `ICO_RD_SHADOW_TILE=0` and `1`, `--pass-dump --stats`,
  under `ICO_RD_STORE_PLAN=1`, `ICO_RD_VU_PREPASS=0`, at the PowerVR phone's profile
  (`ICO_VK_FAKE_LIMITS=moltenvk`), the Mali-G52's (`ICO_VK_FAKE_LIMITS=mali`, `ICO_VK_FAKE_NO_DST=1`:
  nothing tiled) and the B-spline composites at Enhanced 2x, 3x and 4x (`ICO_RD_SHADOW_BSPLINE=1`,
  `ICO_RD_DATE_PATH=stencil`). Each pair: every PNG byte for byte, `=0` off with nothing, the
  passes more by at most the masks; at the phone setting each fixture draws its list's 3 composites
  over the mask with its mask texels live under the list's bounds (from the fixture's own alpha
  boxes; the list says how). The path ran: the `=1` run at the phone setting shows each fixture's
  declared `shadow_volume_draws` and `shadow_tile_composites`; a fixture that setting could not
  show fails. No OpenGL twin: the path needs DATE's stencil bit. No device: SKIP.
- `rd_shadow_box_test.c` (`rd_shadow_box`, CPU): the shadows over the volumes' box
  (`rd_shadow_box.c`): the count's box from 12.4 vertices (margins, a clamped vertex, clipping);
  one axis through a sprite (the Pixel frame's level 0 across and down, its rows past the count's
  448 under a clamp, a repeated edge taken whole, a repeated axis inside, a box no UV reaches, a
  constant UV, a flipped sprite); a level's whole cover and one pixel short; a composite's box from
  SHADOW2 over the 848x448 frame, an empty source, the UV offset; union and clip; the 10 s clause
  and the `--stats` words from a made-up record.
- `rd_shadow_box_ab.cmake` (`rd_shadow_box_ab`, `rd_shadow_box_ab_gl`): the fixtures of
  `port/render/test/fixtures/lists/shadow_box.txt` (committed frames,
  [TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed fixture that is absent or does not expand
  to its pin FAILS: `fx-shadow-wide`, the Pixel's stage 4 frame with a character's shadow at 21:9,
  and `fx-lamps-novolume`, the opening's lamps frame, a shadow window with no volume) with
  `ICO_RD_SHADOW_BOX=0` and `1`, `--pass-dump --stats`, under `ICO_RD_STORE_PLAN=1`,
  `ICO_RD_VU_PREPASS=0`, `ICO_RD_EMPTY_SKIP=0` (with the box on an empty composite would be
  skipped, which the box off cannot; `rd_empty_skip_ab` checks the skip), at the PowerVR phone's
  profile (`ICO_VK_FAKE_LIMITS=moltenvk`, Enhanced 2364x1080, Full height and pixel), the
  Mali-G52's (`ICO_VK_FAKE_LIMITS=mali`, `ICO_VK_FAKE_NO_DST=1`), the B-spline composites at
  Enhanced 2x (`ICO_RD_SHADOW_BSPLINE=1`) and MSAA 4x at Enhanced 2x; the `_gl` twin at 1x on
  OpenGL (llvmpipe). Each pair: every PNG byte for byte, the same draws and passes (a fixture that
  declares no volume: the empty box only takes work away: never more draws or passes, fewer draws
  where it boxed the count, every boxed composite with nothing to draw, no texel boxed), `=0` off with
  nothing boxed, `=1` on; the path ran: on the `=1` replay at the phone setting (`_gl`: its one
  setting) each fixture's declared `shadow_volume_draws`, `shadow_box_counts` and
  `shadow_box_composites` hold (`fx-shadow-wide` at least one volume draw, count and composite
  boxed; `fx-lamps-novolume` no volume draw), every fixture is checked once, and the phone setting
  boxes at least one count and one composite over the fixtures. No device: SKIP.
- `rd_fixture_test.c` (`rd_fixture_format`, CPU; `rd_fixture.cmake`): the fixture format on a
  version 17 frame built in memory with pseudo-random art (a CPU-projected triangle, a sprite, an
  alpha-tested and an additive texture with a GS level, a prelit mesh with card verdicts and a
  facing table, a shadow volume, a text item): made, checked (no art), expanded twice to the same
  bytes and the pinned SHA-256; the head, lists (the mesh draw's size without its cards), sprite,
  VU block and materials kept byte for byte; the alpha ramp and the bright patch with its level at
  8x8, the mesh lattice at 2^-2 with its strip flags from the index list, the colour, `m0001`, the
  volume's front faces at the farthest Z and back faces at 0 with their tags, the text `xxxxx`, the
  cards and the facing bits zero; the window check clean (and full on the source against itself);
  art in a generated range and a changed pin refused; the file round trip with its notes; SHA-256 on
  FIPS 180-2's three vectors; exact float bits. `rd_fixtures_check` (`rd_fixture_tool check-dir`,
  CPU): every committed fixture holds no art, declares a property, expands to its pin, and
  `fixtures.txt` names exactly them with the same properties. `rd_fixtures_selfcheck`
  (`selfcheck-dir`): the window check against each source in `ICO_FIXTURE_SOURCES`; unset: SKIP.
- `rd_shadow_fine_test.c` (`rd_shadow_fine`, CPU): the shadow's levels at the scene's scale above
  1x (`rd_shadowres.c`): the count's scale (`tw / w`, or `sx` under Full pixel's crop), the levels'
  odd whole scale (3 at 2x, 2.41x and 3x, 5 at 4x and 4.82x, 1 at or under 1x), the step's box
  weights summing to 1, the tent (1 2 3 2 1 at 3, the identity at 1, S^2 at whole S), the step and
  the tent at scale 1 being the GS's sprite and the identity (at any whole or sub-texel offset of
  the sprite's map, CLAMP and REPEAT); a straight edge swept across one
  SHADOW2 texel in 24 phases at 2x, 2.41x, 2.8125x, 3x and 4x across with the rows at 1x (the
  non-uniform case), the three composites' darkening of the PS2-size chain against the fine one:
  the fine 10-90 width within 8 % of the PS2 chain's phase mean, its spread under 1 SCENE texel,
  its middle's wander under 1.5 texels and under half the PS2 chain's, its darkness within 1 %
  (a float model of the same arithmetic: 3 to 6 % under, 0.36 to 0.68, 0.43 to 0.98 against 2.6
  to 5.5, under 0.2 %); the recogniser over the 22 distinct real level sprites of the dumps
  (`test/rd_shadow_fine_vectors.h`); the cuts: the one-pass tent against the two passes at every
  texel (scales 1, 3, 5 each axis), the step's empty-area mask never skipping a nonzero texel (a
  sparse count at 2.8125 x 2.41 with a Full pixel crop), every nonzero texel of a full chain from a
  boxed count inside the step's and the tent's boxes (clamp and repeat, boxes at the corners), the
  render area over 200 pictures of moving boxes (0 outside each box, the draw's bytes inside, the
  area cleared alone or the whole); the
  10 s clause and the `--stats` words; the full-size count's forms (`rd_shadow_count.c`):
  the trial's order, the median, the choice by table (the margin: a marginal or noisy win keeps
  the stencil step), the check's texel comparison, list 3's time from a timed replay's pieces (an
  unstamped piece no sample), the `--stats` words.
- `rd_shadow_count_check.cmake` (`rd_shadow_count_check`, `rd_shadow_count_check_sabotage`):
  `fx-adreno` at the tablet's 3x path, four presented replays: the check drawn by the first and
  compared at the third, the line `the first level from the stencil equal to the full-size pass's
  at all N texels` (N > 0); with `ICO_RD_SHADOW_COUNT_SABOTAGE=1` `differs ... at N of M texels`
  (N > 0) and `the full-size pass for this run`. No device: SKIP. The pure half (`rd_shadowres_math.c`)
  links alone.
- `rd_shadow_uncap_ab.cmake` (`rd_shadow_uncap_ab`; `rd_shadowres.cmake`): the shadow levels at
  the scene's scale above the cap of 3 (the rc bench's priced candidate, `ICO_RD_SHADOW_FINE=uncap`;
  never a default) on `test/fixtures/lists/shadow_uncap.txt` at the PowerVR phone's setting (4.10 x
  2.41) and the Pixel 4 XL's (3040x1440 Full height): the default the cap (no shadow at the scene's
  scale, one refused for `scale`, the cap's line); lifted, one shadow at the scene's scale, none at
  the PS2's size, the levels' scale above 3 on an axis in the lifted line and the size line alike,
  more passes, SCENE not the default's bytes; the levels the CPU reference's (`--fine-check` with
  the tent in one pass and the step from the stencil); the rc bench's candidates at the phone's
  setting: every variant ran and the row `the shadow levels at the scene's scale above the cap of
  3` among them.
- `rd_shadow_fine_ab.cmake` (`rd_shadow_fine_ab`, `rd_shadow_fine_ab_gl`): the fixtures of
  `port/render/test/fixtures/lists/shadow_fine.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a
  listed fixture that is absent FAILS: issue 123's three main gate frames, the owner's three and
  three more of his from a later build), the default against `ICO_RD_SHADOW_FINE=0`, at the
  settings each fixture's line names (the tablet's 3x path, Enhanced and Original at 1x, the phone's
  4.10 x 2.41, MSAA 4x at 2x, the B-spline at 2x, the owner's Resolution window 2.8125 x 2.41071, 1 x 2,
  the owner's Pixel as its own settings run it (2364x1080 over the 848-wide frame, Full height, Full pixel,
  anisotropic: 2.79 x 2.41) on his two main gate captures, the forced chain at 1x; the `_gl` twin 1x
  and 2x on OpenGL): `=0` every PNG the goldens'
  (`port/render/test/fixtures/lists/shadow_fine_goldens.txt`: the release before's pictures of the
  fixtures, every golden of the list matched); at 1x the default the same bytes, passes and draws;
  above the release's cap of 3 (the phone's 4.10 x 2.41) the default the PS2's sizes: every PNG
  the same bytes, the same passes and draws, one shadow drawn at the PS2's size for `scale`, the
  cap's line; above 1x up to the cap
  one shadow at the scene's scale and none at the PS2's size on every fixture (any reason in the stats
  line fails; the path ran: the fixture's declared `shadow_levels` and `shadow_level_texels` on the
  default run, and on the forced run at 1x), its 9 or 10 passes and 9 draws and nothing else, the
  levels' scale the setting's, the change confined (with lists 4-12 left out) to within reach of
  the texels the PS2's levels darken (`test/shadow_fine_check.py`; the darkness ratio it prints is
  not judged: the PS2-size chain's darkness on a shadow a few texels thin swings with where its 2:1
  grid falls, 0.73 to 1.36 of its mean for a bar 2 GS rows tall, and the composites darken only the
  texels DATE lets them), the levels themselves the CPU reference's on the same count
  (`rd_replay_tool --fine-check`, `tools/rd_replay_fine.c`: every tent texel the reference's bytes,
  every step texel the reference's byte or the one beside it where the value lies within the float
  bound of a rounding boundary), the
  B-spline doing nothing to it, the cuts against `ICO_RD_SHADOW_FINE_CUTS=0` every PNG the same
  bytes (6 passes against 9), three replays in a row with and without the cuts the same presented
  bytes; the forced chain at 1x within a level of the default on SCENE
  (`test/png_level_diff.py`); the full-size count's three forms (check 9: where the count
  is the one draw above 1x, `ICO_RD_SHADOW_COUNT_FORM` `full`, `stencil`, `seven` and the default,
  every PNG the full-size pass's bytes, each form RAN by `--stats`' `shadow count above 1x:` line,
  the default (a `--pass-dump` replay: no check) the full-size pass, the passes and draws from the
  code; the guard's run
  `ICO_RD_SHADOW_COUNT_TOUCH=1` drawing the pass after all with the same bytes; `fx-123-blended`
  at the tablet's path for the forms alone, `forms`). No device: SKIP.
- `rd_shadow_skip_ab.cmake` (`rd_shadow_skip_ab`, `rd_shadow_skip_sabotage`;
  `rd_shadowres.cmake`): the fixtures of `test/fixtures/lists/shadow_skip.txt` (the main gate,
  the tablet's frame, the opening's sun, dark and lamps frames, a 21:9 shadow and a window with
  no volume) at the owner's Pixel (`ICO_VK_FAKE_LIMITS=moltenvk`, 2385x1080 with Full height: the
  levels at 3 x 3) and at issue 123's tablet (Custom 3x), each on the whole frame and on the frame
  cut after list 3 (`--nop` on lists 4 to 12), three arms: two passes (the default), the one pass
  (`ICO_RD_SHADOW_FINE_TENT=1`) and the one pass with the empty skip (and
  `ICO_RD_SHADOW_FINE_SKIP=1`), and the first step with its columns once
  (`ICO_RD_SHADOW_FINE_STEP=hoist`: the default's passes, draws and tents, its count at most the
  shadows). It asserts every PNG byte for byte against the default, the
  `stats: shadow tent:` counters (the default's tents in two passes, at most 3 a shadow and one at
  least where there is one; the masks as many as the tents with the skip), the default's passes
  above the one pass's by 1 to its tents in two passes, the skip's above the one pass's by 1 to
  its masks, the draws at most as many more, a fixture the list names with a setting drawing its
  shadow at the scene's scale there, and over the list a tent of each form at each setting and
  frame (the path ran); it prints each arm's passes, draws, traffic (MB loaded, stored, cleared)
  and the levels' texels.
  `_sabotage` (`ICO_RD_SHADOW_FINE_SKIP_SABOTAGE=1` in the skip arm, the cut frame alone): the one
  pass still the default's bytes, and some PNG of the skip arm differs on a fixture where a tent
  took the skip, at each setting
  ([WORK_BUFFERS.md](WORK_BUFFERS.md#the-shadow-levels-tent-the-empty-skip-and-two-passes)).
- `rd_even_test.c` (`rd_even`, CPU): the pictures' evenness line (`rd_even.c`): ten made-up
  presents with GPU ends at the middles of their quarter-ms bins (1, 2, 3, 5 and under half a
  refresh of 8 ms apart, one end a bound, one present with none, a frame number that went back),
  their content steps (one back), four handed over (the sample to the GPU's end 10, 18, 20 and 28
  ms, the hand-over to it 9, 16, 19 and 27, drains of 1, 2, 1 and 1 ms) and five present-clock notes (clamps below 0 and above 0.999,
  resets forward and back): the sums and the line word for word; a short buffer cut and
  terminated; taken twice: no line; one more present with the refresh unknown, word for word; the
  hand-over's stamps taken once; the steps over gaps not on the grid (2: mean 0.375, deviation
  0.125) and two re-base notes (the shift, the hold, both spreads) in the line; five content notes (a step
  equal to its gap, two repeats in a row, a step over twice its gap: 4 pairs, 2 repeats in 1 run,
  ratios 0 to 2.125, 3 outside 0.5 to 2). Linked with `rd_pace_gpu.c` for the line's last clause
  (left out with no picture as made).
- `rd_pace_gpu_test.c` (`rd_pace_gpu`, CPU): each in-between picture drawn for its GPU work's
  predicted end (`rd_pace_gpu.c`, `rd_pace_gpu_live.c`, `rd_pace_gpu.h`, with `rd_rebase.c`): the
  share and the median; the model's edges, each figure from the code: before its windows are full
  (0), an empty queue (q 0 and the shift 0 to the bit at every picture), one a tick with a full
  queue (0), two a tick with the second queued (q 3, shift 3), the mean's sixteenth, the bound from
  the latencies 24 to 33 (4.5), the ratio hold above (to twice the gap) and below (to half of it)
  after exact ends re-anchor the chain, a bound end, the prediction's error, the four restarts and
  a frame 8 on kept; 10 s simulations at 120 Hz (a frame every 33.37 ms; the window asks when the
  render thread is free, a further picture held when its reads would end past the next closing
  step; the GPU's start the later of the first submit and the end before; each end stamped where
  the render thread's slot wait for it blocked, collected at that wait) of the cage at two a tick,
  the brief's cage pattern (0.15-0.35 and max(0.506, that + 0.29-0.45) of a tick, the GPU 14.8-15.6
  ms), stages 3 and 5 at two to three a tick, three a tick, a GPU-bound one to two, one a tick and
  an idle GPU, the moments through `rd_rebase_raw` with and without the model: the same pictures
  and hand-overs, never back, no repeat, the mean shift within 16 times q's range over the
  pictures plus the held ones, every step's, the 2-refresh class's and the GPU's ends' deviation
  under half of today's (the cage .210 to .040, the brief's .149 to .068, stages 3 and 5 .101 to
  .039, three .119 to .048, one to two .170 to .066), one a tick and an idle GPU today's moments
  to the bit; the owner's cage log's runs (lines 3846-3851, 4109-4113 and 4275-4280 of its first candidate's log) (frame, alpha and GPU ms) after
  a warm cage: today's steps the log's alphas', the uneven two under half of today's distance from
  the GPU's ends, every step within the two shifts' bounds; the queue capped at one picture's G
  over unmeasured pictures; the renderer's side: paced (not applicable), 600 measurements without
  a clock (not applicable, the clause word for word), the ring's measurements, the row off by
  default (on under `ICO_RD_PACE_GPU=1`) with the shift drawn 0 and the model's computed, the
  clause word for word with an exact end's error of -2 ms and one shift at the bound, the block
  line's counts, a full ring's drop, the start line word for word and cut; the shipped defaults
  off Android (the screen's rule and the own timer not drawn), the rules picked as `presentRebase`
  does over 600 cage pictures, once with no display times and once with them faked on (a 120 Hz
  grid, the latch 2.5 ms after the predicted end, the times back three pictures late: the screen's
  rule fits and places, its row off by default with `not Android`): the hand-over rule's value to
  the bit both times (skipped under a tests' switch or on an Android build).
- `rd_as_made_timer_test.c` (`rd_as_made_timer`, CPU): the own timer (`rd_as_made_timer.c`): its
  edges (the first picture on the target, a steady interval exactly, the quarter pull, a held
  slot taken whole, an error over half a tick, the minimum step, the restarts, the decision
  `rd_as_made_timer_decide` (on by default on Android, the hand-over rule elsewhere, the define 0,
  the tests' switch both ways, each with its words) and the switch against it); 10 s
  simulations with a 120 Hz mailbox display of the cage, the brief's cage pattern, stages 3 and 5,
  three a tick, the GPU-bound opening, one a tick, two to three a tick and back, a 200 ms stall,
  the three rules over the same pictures (every step, clamps, largest step, speed against the
  hand-overs, the GPU's ends and the display): the timer never back, no repeat, no clamp, held in
  its frame's tick at most 20 times in 10 s, within half a tick of the hand-over rule, evener than
  the hand-over wherever two or more a tick; the owner's cage log's three runs.
- `rd_glass_test.c` (`rd_glass`, CPU): the on-glass line (`rd_glass.c`): a pair per rule against the
  display's gap, its class, the hand-overs and the GPU's ends, the shares; not steps; the join of
  pictures and display times by id in either order with a present never shown; the line word for
  word; the screen's rule's measure, its score (on it, late, early, further), its ring, the display's own figures; a tick that moves between two pictures (33.3667 then 33.4667 ms at frame 6000): the step in the newer picture's tick, 1.00 where each frame number times its own tick would read 19.9 (issue 123's deviations of 84 to 1040), a's tick or the default where b's is not known.
- `rd_pace_screen_test.c` (`rd_pace_screen`, CPU): the screen's predicted refresh (`rd_pace_screen.c`): the expected time on the glass, the latch's and the grid's fits, the score; the placement's edges and fall-backs (the value drawn otherwise to the bit); 10 s simulations of the owner's phone's regimes with a display model (grid, latch lead, mailbox, late times): the four rules' speed on the glass, the holds, never back, the content's rate over the glass; the log's later regimes (kept frames in runs, the cage's slow tail, a latch or GPU time that moves) with each refinement on in turn; the even cadence (`rd_pace_even.c`): N, its band, the hold, a late hand-over, the bias, and its simulations (shown a second, deviation, N's changes); the start lines (the screen's on and off, the even
  cadence's short off line and its full on line), the clauses, the ledger's rows (the screen's on by
  default on Android); `rd_pace_screen_decide` (on by default on Android only, the define 0, the
  tests' switch both ways, each with its words) and the switch against it; the even cadence off: no
  hold, no aim, no desired time, no clause, its row never on.
- `rd_cpu_phase_test.c` (`rd_cpu_phase`, CPU): the render thread's CPU phases (`rd_cpu_phase.c`):
  two pictures of one frame folded (2 pictures, 1 tick, 1 hashed, 6 clock reads, the look-ups
  folded once and `g_rdCpu` emptied, a pairing made and one kept: 1 for 2 blended pictures), taken
  twice (empty), no line without a picture, and the line's words from a made-up window, character
  by character.
- `rd_hash_test.c` (`rd_hash`, CPU): the per-draw lookups' hash (`rd_hash.c` `rd__hash_words`,
  the uniform blocks' cache and the pipeline index): seven values on a little-endian host worked
  from its steps (no bytes under two seeds, 3, 8, 15 with a seed, a DrawCB's 144 under two seeds;
  a big-endian host skips them), the same 144 bytes at every alignment 0..7 the same value, the
  bytes past the length never read (lengths 0..40), two seeds two values.
- `rd_no_volume_test.c` (`rd_no_volume`, CPU): a shadow window with no volume (`rd_no_volume.c`):
  the scan on the corpus title frame rd-00400's list 3 (taken; the three levels and three
  composites left undrawn, nothing else), a strip in the window (a volume), a foreign reader of
  SHADOW1, a sprite of the chain the box scan named neither a level nor a composite, a clear of
  SHADOW2 and a draw into the count target after the resolve, a level into a chain target twice
  (the chain); a draw inside the window, a second window, a resolve on another target, a window
  never resolved, a resolve with no reset, a level writing a depth (the form); a composite's DATE by
  the snapshot (DATE); an unknown command after the resolve (unknown) and before the window (no
  matter); SHADOW0 or the count target cleared before the window (the chain); no window; the gate
  (the class, `ICO_RD_NO_VOLUME=0|1`, MSAA, the pass window, the exact blend, GS state as shader
  data, DATE); the 10 s clause and the `--stats` words from made-up records.
- `rd_no_volume_ab.cmake` (`rd_no_volume_ab`, `rd_no_volume_ab_gl`): the fixtures of
  `lists/no_volume.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed fixture that is
  absent FAILS: `fx-boot-0400`, `fx-boot-0600` and `fx-lamps-novolume`, a window with no volume
  (declared `no_volume_kept>=1`), and `fx-boot-0200` and `fx-shadow-wide`, windows with volumes
  (`no_volume_kept=0`)) with `ICO_RD_NO_VOLUME=0` and
  `1`, `--pass-dump --stats`,
  under `ICO_RD_STORE_PLAN=1`, `ICO_RD_VU_PREPASS=0`, at the PowerVR phone's profile with its late
  passes (`ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_LATE_PASS=1`, Enhanced 2364x1080, Full height and
  pixel), lavapipe at 1x (DATE by the snapshot: not taken), lavapipe at 1x with
  `ICO_RD_DATE_PATH=stencil` (taken, the count target at scale 1) and the Mali-G52's
  (`ICO_VK_FAKE_LIMITS=mali`, `ICO_VK_FAKE_NO_DST=1`: not taken); the `_gl` twin at 1x on OpenGL
  (llvmpipe: not taken). Each pair: every PNG byte for byte; `=0` off with none kept; where nothing
  is taken the same passes and traffic figures; where a window is taken, from the code: a pass less
  a window at the phone setting (the count's, the three levels' and list 3's SCENE pass not begun,
  four zero clears begun) and two at the stencil row (the reset's own stencil pass too) less one a
  window whose composites `=0` skips as empty too (its fog reads the depth outside the pass: list
  3's SCENE pass begun in neither run), the colour stored down by the kept pass's W x H x 4 (not
  for those windows), the colour loaded by that and the levels' texels x 4,
  at the phone setting the cleared up by the levels' and the depth and stencil each way down by W x
  H x 5 (the Apple class loads and stores the stencil with the depth), each within the 0.01 MB
  rounding of two printed figures; the path ran (`rd_fixture_require` on the `=1` run): the
  declared `no_volume_kept` and `shadow_volume_draws` at the phone setting and the stencil row,
  `shadow_volume_draws` at the others; a fixture no setting checked FAILS; the phone setting takes
  at least one window. No device: SKIP.
- `rd_stencil_selftest_test.c` (`rd_stencil_selftest`, `rd_stencil_selftest_poison`, lavapipe with
  `ICO_RD_FOG_PATH=local` and `ICO_RD_STENCIL_PACKED=0`, the second also `ICO_RD_STORE_POISON=1`;
  77 without a device or the local read, after its CPU cases): the stencil outside the shadow window
  (`rd_stencil_selftest.c`): the 10 s clause and the `--stats` words from a made-up record; at a
  640x448 Enhanced scale-2 Full pixel 16:9 scene, `rd_fog_selftest` on the local path, the stencil
  self-test passed (its eight texels the GS arithmetic and the forced replay's), the stencil not
  forced, the cut's replay with 2 or more stencil stores and 1 or more loads not asked (each at most
  a SCENE of texels); the decision on the desktop class: `=1` forced, unset with the local path
  forced (not the PowerVR class), the in-place path not, the copy and buffer paths forced, `=0` not;
  no validation error.
- `rd_stencil_ab.cmake` (`rd_stencil_ab`): the fixtures of `lists/stencil.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a listed fixture that is absent FAILS:
  `fx-shadow-wide`, `fx-opening-dark`, `fx-opening-sun`, `fx-mali-frame`, `fx-maingate`, `fx-phone-4657`) with `ICO_RD_STENCIL_PACKED=1` and `0`,
  `--pass-dump --stats`, under `ICO_RD_STORE_PLAN=1`, `ICO_RD_STORE_POISON=1`,
  `ICO_RD_VU_PREPASS=0`, at the PowerVR phone's profile (`ICO_VK_FAKE_LIMITS=moltenvk`, Enhanced
  2364x1080, Full height and pixel) and the Mali-G52's (`ICO_VK_FAKE_LIMITS=mali`,
  `ICO_VK_FAKE_NO_DST=1`, 1x at 1612x720). Each pair: every PNG byte for byte, the same draws,
  passes, colour and copy MB; `=1` with the depth and nothing not asked; `=0` inside the window
  only; the depth and stencil MB stored and loaded fall by exactly the `=0` run's stats (MB
  stored, MB loaded) within two hundredths, the MB cleared rise by at most its MB loaded (the
  poisoned loads); the path ran (`rd_fixture_require` on the `=0` run, each setting): the declared
  `shadow_volume_draws` and `stencil_window_stores`; each setting that compared a pair leaves out
  a stencil store. No device: SKIP.
- `rd_store_plan_ab.cmake`: the fixtures of `port/render/test/fixtures/lists/store_plan.txt` (each
  dropping a depth store under the plan at every setting it shows) three times under
  `ICO_RD_BLEND=fixed` and `ICO_RD_STORE_POISON=1` (a depth or stencil load the plan leaves
  undefined clears to 0.5 and 0x5A instead: lavapipe keeps an attachment's contents whatever its
  load and store ops say, measured on Mesa 25.0.7, so without the poison a wrong plan draws the same
  bytes there): every depth store kept (`ICO_RD_STORE_PLAN=0`), the store plan, and every depth
  store dropped (`ICO_RD_STORE_PLAN=all`, a wrong plan), at three settings: the phone's profile
  (`ICO_RD_VU_PREPASS=0`, `ICO_RD_FOG_PATH=local`, `ICO_RD_DATE_PATH=stencil`, `--enhanced
  --resolution 2x --aspect 2.189 --present 2364x1080`; a narrower dump skips it) and the record at
  Enhanced 4:3 and 16:9 2x: with the plan every named target's PNG (and `PRESENT.png`) byte for
  byte against every store kept, `store plan off` with nothing dropped, `on` and `all` with the same
  passes and passes with a depth and the same colour stores dropped (the shadow count's colour,
  poisoned to 0x5A: no named target may show it), `all` dropping every depth store, the plan dropping some over the
  whole list, and the wrong plan changing at least one target over the whole list (the poison shows
  a dropped store that a later pass reads), each fixture's declared `store_depth_dropped` on the
  planned run; each run's counts printed (`rd_store_plan_ab`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#the-store-plan)). SKIP as `rd_vustage_ab`.
- `rd_cull_ab.cmake`: the fixtures of `test/fixtures/lists/cull.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): `fx-scene-gate102`, `fx-scene-4657`,
  `fx-scene-boot0200`, made with `@scene place`, and `fx-issue91-1279` as every family makes it)
  under `ICO_RD_BLEND=fixed` with `--pass-dump --stats`
  three times, `ICO_RD_CULL=off`, `frustum` and `full`, at Original 4:3 presented at 640x480,
  Enhanced 4:3 2x, Enhanced 2x at the frame's own aspect where `--no-device --list` says it is wider
  than 4:3, and with `--aa msaa4` (Enhanced 4:3 2x) on the first fixture and on the list's lines
  with the word `msaa` (issue 102's gate, whose MSAA epoch closes at list 3 by a read of SCENE):
  the path ran: on the full run at every setting the fixture's declared `frustum_culled` and
  `occluded` (`fx-issue91-1279`'s line: `occluded=0`) and at msaa `msaa_epoch_kept=0` (the
  epoch closes at list 3, after the lists the test walks), every named target's PNG (and
  `PRESENT.png`) of the frustum and the full runs byte for byte the off run's, the off run's `cull
  off: 0 of 0`, the frustum run's `cull frustum: N of M` with N at most M, the full run's `cull
  full: N of M (F frustum, O occluded)` with the frustum run's M, F its N and N = F + O, and draws
  skipped and draws hidden over the list; each run's counts printed;
  `-DMAX_DUMPS=n` takes the first n fixtures (`rd_cull_ab`, TIMEOUT 5400, and its OpenGL twin
  `rd_cull_ab_gl`; [RENDER.md](RENDER_PERF.md#culling)). SKIP without a device.
- `rd_vis_hiz_corpus.cmake`: the rows of `test/rd_vis_hiz_corpus.txt` (the fixtures of the
  visibility test, `fx-scene-gate102`, `fx-scene-4657`, `fx-scene-boot0200`, at Original 4:3
  640x480, Enhanced 4:3 2x and Enhanced 4:3 2x with `--repeat 3`, the last replay's counts, so
  the collect cache's; expanded into the build tree) through `rd_replay_tool --cull full --stats` under `ICO_RD_BLEND=fixed`, once with
  `ICO_RD_CULL_HIZ_FAST=0` (the plain pass) and once with the fast collect and
  `ICO_RD_CULL_HIZ_CHECK=1`: the 26 counts of `stats: cull full:` (draws skipped, walked, frustum,
  occluded, occluder triangles, past the budget, cells, tested, resets) and `stats: cull
  occlusion:` (the 17 reasons) of the fast run equal to the plain run's and to the table's,
  `stats: cull occlusion cost:`'s `check: N checked, 0 wrong`, `fast off` and `fast on` as set;
  each row's cull, occlusion and collect ms of both runs printed, and their sums (the table made by
  the plain pass; made again only when the culler's rules change)
  (`rd_vis_hiz_corpus`, TIMEOUT 1800; [RENDER.md](RENDER_PERF.md#culling)). SKIP as `rd_vustage_ab`.
- `rd_thread_ab.cmake`: the fixtures of `lists/thread.txt` (the VU family's and two phone frames)
  through `rd_replay_tool --render-thread off`, `sync` and `on` (every replay, the interpolation
  and the renderer's calls on a thread of the renderer's own, `port/render/rd_thread.h`), with
  `--pass-dump --stats` at Original (640x480) and Enhanced 4:3 2x (1280x960), and for the fixture
  whose list words name the tick before's (`fx-gate prev=fx-gate-prev`; an F12 zip in a list of
  paths) the blended present at 0.5 between its two frames: every target's PNG of `sync` and `on`
  byte for byte `off`'s, the threaded runs saying `render thread: sync` / `on`, and each fixture's
  declared `prepass_vertices` on the `on` run at both settings; the blended present is
  made three times in a row in every mode (`--repeat 3`), the `on` run handing the three over
  back to back as the window does, and must say `submit thread: ended (N` with N at least 3
  (their submit and present on the submit thread, `port/render/rd_submit_thread.h`) and, where
  the device says `rhi_vk: frame slots: apart`, `submit thread: the frame slots apart` (the second
  and third recorded while the one before is submitted, RHI.md "Frame slots and the submit
  thread"); the last picture's PNG byte for byte `off`'s
  (`rd_thread_ab`; [PLATFORM.md](PLATFORM.md#the-render-thread)). SKIP as `rd_vustage_ab`.
- `rd_constant_reads_ab.cmake`: the fixtures of `lists/constant_reads.txt` (the PowerVR phone's
  three frames marked `extra`, issue 164's Mali-G52 frame and the deja vu frame: the aura with no
  aura object) twice, every post sprite reading
  its source (`ICO_RD_CONSTANT_READS=0`) and a source holding only its clear drawn as its colour, at
  four settings under `ICO_RD_BLEND=fixed`: the phone's profile (`ICO_RD_VU_PREPASS=0`) at 2x
  (`--enhanced --resolution 2x --aspect 2.189 --present 2364x1080`) and at its Resolution Auto size
  (`--resolution 2364x1080 --full-height --full-pixel`, the same aspect and present; a narrower dump
  skips both), and the record at Enhanced 4:3 and 16:9 2x: every named target's PNG (and
  `PRESENT.png`) byte for byte, `constant reads off` with none served against `on`, the same target
  reads counted by both (served plus kept against the other's kept), every phone frame served at
  both phone settings, and each fixture's declared `constant_reads_served` on every default run;
  each pair's counts printed (`rd_constant_reads_ab`;
  [WORK_BUFFERS.md](WORK_BUFFERS.md#a-cleared-source-read-as-its-colour)). SKIP as `rd_vustage_ab`.
- `rd_fades_fold_ab.cmake`: the fixtures of `port/render/test/fixtures/lists/fades_fold.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): the PowerVR phone's F12 frame, issue 106's drained
  room, issue 164's paused frame, a 4:3 capture; the path ran: each fixture's declared
  `fades_folded` on every folded run), each first listed (`--list
  --no-device`: list 11's last twelve commands in the log, so it shows which dumps end with the
  fade, the letterbox or the brightness), then replayed with `--pass-dump --stats` with list 11's
  last full-frame lerp sprites drawn into SCENE (`ICO_RD_FADES_FOLD=0`, the tests' way to draw
  them as before) and with the fold (the default; its log line must name the GS's floor under the exact blend and the
  nearest level under the fixed-function one, and a reduction that did not take a planned fold
  fails), under
  `ICO_RD_BLEND=attachment` and `fixed`, at Original (`--present 640x480`), Enhanced 2x
  (`--present 1280x960`) and the phone's Resolution Auto (`--resolution 2364x1080 --full-height
  --full-pixel --aspect 2.189`, `ICO_RD_VU_PREPASS=0`; a narrower dump skips it): `fades fold off`
  with none folded against `on`; every target's PNG but SCENE's (which holds the picture without
  the sprites by design) byte for byte where nothing folded and under the exact blend where the log
  says the steps met SCENE's texels before the GS filter, elsewhere within two levels on every
  channel (the measured bound, [DIVERGENCES.md](DIVERGENCES.md) VD-27), the channels a level apart
  printed per target by `port/render/test/png_level_diff.py`;
  some fixture must fold (`rd_fades_fold_ab`; [RENDER_POST.md](RENDER_POST.md#the-fades-fold),
  [DIVERGENCES.md](DIVERGENCES.md) VD-27). SKIP as `rd_vustage_ab`.
- `rd_present_scene_ab.cmake`: the present from SCENE against the reduction drawn: the fixtures of
  `port/render/test/fixtures/lists/present_scene.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md):
  a character's shadow at 21:9, the PowerVR phone's frame, the bridge capture, and the main gate
  at 32:9, whose reduction is kept for its open border; a listed fixture that is absent fails) replayed by `--pass-dump --stats` with `ICO_RD_PRESENT_SCENE=0` and
  `=1` at the phone's Resolution Auto under its profile fakes (`ICO_VK_FAKE_LIMITS=moltenvk
  ICO_RD_VU_PREPASS=0`), a 16:9 window (1920 x 1080) and Enhanced 2x 4:3: every target's PNG but
  `PRESENT.png` byte for byte (DISPLAY drawn on demand for its read), `PRESENT.png` within two
  levels (`port/render/test/png_level_diff.py`, its counts printed), the off run `off` with none
  skipped, a run with the reduction not drawn one pass and some colour MB stored fewer, 2x kept;
  on the first fixture at the phone's setting the CRT filter, FSR 1.0, the test's temporal upscaler
  and Downsampling keep the reduction with their reasons and every PNG byte for byte, and the
  mirror takes it; the crack fill's swap as often in the on run as in the off run, and at the
  phone's setting some fixture with the reduction not drawn and the swap taken in one replay (the
  display layer's switch on, its default: the layer needs a temporal upscaler); the first fixture
  presented until the run spans 10 s (`--time 30`, then 120, then 480: the line is a clock's, a
  replay's time the machine's and its load's) prints the 10 s `present from SCENE: N a replay` line
  with N above 0; some run must leave it undrawn; the path ran: each fixture's declared
  `present_scene_skipped` on the `=1` run at the phone's setting
  (`rd_present_scene_ab`). SKIP without a device.
- `rd_present_scene_edges.cmake`: the present from SCENE against the present through DISPLAY
  column by column at the owner's Pixel's setting of release candidate 25 (the right side of the
  picture flashed there): the fixtures of `port/render/test/fixtures/lists/present_scene_edges.txt`
  presented by `rd_replay_tool <dump> <png> --enhanced --resolution 2364x1080 --full-height
  --full-pixel --aspect 2.189 --present 2364x1080 --stats` under the phone's profile fakes and
  `ICO_VK_FAKE_TRANSFORM=90` (the pre-rotated swapchain's turn pass, its twin read back), with
  `ICO_RD_PRESENT_SCENE=0` and `=1`, no target read before the present (so the on run's present is
  the window's: the box blit sampling SCENE); the path ran (the on run's `1 reductions not drawn,
  1 presents from SCENE` and `SCENE 2366x1080`, the off run's none, both turned); no column more
  than 2 levels apart (`png_level_diff.py --columns 2`, the first and last four columns' largest
  printed) (`rd_present_scene_edges`). SKIP without a device.
- `rd_crack_late_ab.cmake`: the crack fill after lists 4-6 on the fixtures of
  `port/render/test/fixtures/lists/crack_late.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); a
  fixture and its settings a line: `enh2x43`, the gate's Enhanced 2x 4:3, and `phone`, the PowerVR
  phone's Resolution Auto, 2364x1080 at 2.189 under its profile's fakes) replayed with `--pass-dump
  --stats` under `ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0 ICO_RD_GLOW_LIGHT=0 ICO_RD_CRACK_SWAP=0
  ICO_RD_CULL=off` (and `ICO_RD_SHADOW_FINE=0`, `rd_shadowres.cmake`): the stats line says `crack fill
  on: P passes` (P 0 where the fill was the first draw of the aura's paste pass, else 1) and `1 fills
  after lists 4-6`, the fixture's declared `crack_pixels` (the path ran); every PNG the release
  before's picture of the fixture byte for byte (`lists/crack_late_goldens.txt`, `<fixture>
  <setting> <png> <sha256>`, made by the release before's `rd_replay_tool` with the same environment
  and arguments through the script's `-DMAKE_GOLDENS=FILE`; a PNG without a golden, a golden no run
  wrote, a fixture no setting replayed: each a failure). Every run is replayed again with
  `ICO_RD_CRACK_PLACE=7` (the fill at the start of list 7, the place before `rd__crack_fill_place`
  moved it after the glow's `cleanUpFB` or into the aura's paste pass): every PNG that replay's
  bytes, the run's passes no more than its, and at the phone's setting a run whose stats place the
  fill later (`1 fills in the aura's paste pass` or `1 fills after the glow's alpha`) at least one
  pass fewer. The fill against the fill before the fog on the game's own frames is the measurement of
  [DIVERGENCES.md](DIVERGENCES.md) VD-20, not this test's. No device: SKIP.
- `rd_aura_box_ab.cmake`: the fixtures of `test/fixtures/lists/aura_box.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); an absent one FAILS) replayed with `--pass-dump
  --stats` under `ICO_RD_BLEND=fixed` with the aura's
  read of the picture into FEED128 in one pass (`ICO_RD_AURA_BOX=0`) and in two
  (`ICO_RD_AURA_BOX=1`, `rd_aura_box.c`), at the phone's Resolution Auto (`--enhanced --resolution
  2364x1080 --full-height --full-pixel --aspect 2.189 --present 2364x1080`,
  `ICO_RD_VU_PREPASS=0`; a narrower dump skips it) and at Enhanced 2x 4:3 (`--present 1280x960`):
  every PNG (FEED128, SCENE, `PRESENT.png` and the other named targets; ROWBOX is the renderer's
  own texture, never written) byte for byte, `aura box off: 0` against `on`, the two-pass run's
  passes and draws the other's plus one each a read in two passes; some fixture must read in two
  passes. The path ran: each fixture's declared `aura_box_reads` on the two-pass run of every
  setting it shows; a fixture no setting checked fails (`rd_aura_box_ab`). No device: SKIP.
- `rd_shadow_merge_ab.cmake`: the fixtures of `test/fixtures/lists/shadow_merge.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): the PowerVR phone's F12 frame of 2026-10-28, the
  main gate at 32:9, the bridge capture; an absent one FAILS) replayed with `--pass-dump
  --stats` under `ICO_RD_BLEND=fixed` and `ICO_RD_STORE_POISON=1` with the shadow volumes in a pass
  of their own (`ICO_RD_SHADOW_MERGE=0`) and in the scene's open pass (`=1`, `rd_shadow_merge.c`),
  at the phone's Resolution Auto under the MoltenVK fakes (a tile-based class) and at Enhanced 2x
  4:3: every PNG byte for byte (the count targets' clears the on run leaves undrawn are drawn with
  the poison's 0x5A there, so a reader would show), `shadow volumes in the scene's pass off: 0 of R
  counts, 0 passes armed; 0 count targets' clears not drawn` against `on: M of R`, the same draws,
  the on run's passes the off run's less M. The path ran: the on run of each setting shows each
  fixture's declared `shadow_volume_draws` and `shadow_merge_counts` (a reset taken, so one pass
  fewer); a fixture no setting checked fails (`rd_shadow_merge_ab`). No device: SKIP.
- `rd_pass_area_ab.cmake`: the fixtures of `test/fixtures/lists/pass_area.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md); the word `phone` marks the PowerVR phone's frames;
  an absent one FAILS) replayed with `--pass-dump --stats` under `ICO_RD_BLEND=fixed` with the
  passes' render areas off (`ICO_RD_PASS_AREA=0`) and on (`=1`, `rd_pass_area.c`, on whatever the
  device: lavapipe clips every draw to the area, so an area that misses a texel shows), at the
  phone's Resolution Auto (as `rd_aura_box_ab`) and at Enhanced 2x 4:3: every PNG byte for byte,
  `pass area off: 0 passes` against `on`, the same draws, the on run's passes the off run's plus
  at most its passes ended early; the phone's frames at the phone's setting must give some pass an
  area or name `its draws cover the picture` among the passes kept whole (the tool's `--stats`
  clause; the aura's paste and list 11's fades are full-frame sprites, so the stage 6 frames have
  no area to give); over the list some pass takes an area (`fx-pass-area`, the frame
  `rd_pass_area_frame` records: the game's frames measured take none). The path ran: each
  fixture's declared `pass_area_passes` and `pass_area_covered` on the on run of every setting it
  shows; a fixture no setting checked fails (`rd_pass_area_ab`). No device: SKIP.
- `rd_pass_area_frame.c` (`rd_pass_area_frame`; `rd_pass_area.cmake`, CPU, no device): records a
  frame without a device (`rd__init_record_only`, 512x448 GS) whose passes on SCENE take render
  areas by `rd_pass_area.c`'s rule: SCENE's clear taken by a full-frame flat sprite, a sprite on
  WORK0, two overlapping flat sprites on SCENE (one pass, their union's tiles), a sprite on WORK0
  again and one more on SCENE (a second pass); no texture, no art. It writes
  `rd_pass_area_frame.rddump` into its folder argument; `fx-pass-area` is made from that dump
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md)).
- `rd_glow_cheap_ab.cmake`: the glow's cheaper passes ([RENDER.md](RENDER.md#the-glows-passes):
  WORK2's fill in the mask's pass, cleanUpFB in the fog's) against the passes drawn without them:
  the fixtures of `test/fixtures/lists/glow_cheap.txt` ([TESTING_FIXTURES.md](TESTING_FIXTURES.md):
  three frames with the sun's fans, two without) replayed with `--pass-dump --stats` under
  `ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0` three times: a count run (`--stats` alone) with
  `ICO_RD_FX_PLAN=0 ICO_RD_CLEAR_CARRY=0` (the post sprites' plan and the clear carry off, what the
  two cuts ride on: cleanUpFB's sprites each a pass of their own, a pending fill flushed as one; the
  plan's own pictures differ by a few levels on a frame with the fans, so this run gives the passes
  only), the before run with `ICO_RD_CLEAR_CARRY=0` (the fill's pass back), and the defaults, at
  the PowerVR phone's profile on lavapipe (`ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0`,
  2364x1080, Full height, Full pixel, the frame's own aspect, presented at 2364x1080) and at
  Original and Enhanced 2x 4:3: every PNG of the before run the same bytes or within `-DBOUND` levels
  (0, `png_level_diff.py`), the `glow N passes` count at least two fewer than the count run's at the
  phone's setting (three on a frame without the fans, the fill's own pass, and one such run at least
  over the list) and no more at the others; each run's line prints the passes before and after
  and its largest difference. The run's own count meets the rule with the crack fill drawn (it
  is drawn after `cleanUpFB`'s two sprites, which stay in the fog's pass: [the fill's
  place](RENDER_POST.md#the-fills-place-after-list-7)), and at the phone's setting a run whose
  stats say the fill was drawn says `1 fills after the glow's alpha`. Those runs hold the glow's
  mask fold off (`ICO_RD_GLOW_FOLD=0`), and each fixture at each setting runs again with it on
  (`ICO_RD_GLOW_FOLD=1`, into `<name>-<setting>-fold`): every PNG but `WORK2.png` (which the fold
  leaves undrawn) the same bytes as the run without it, `PRESENT.png` too at the phone's setting;
  a run whose stats say `glow: WORK2 fold on: 1 folded` has at least one glow pass fewer, a kept
  one (only the lamps drawn into WORK2 after the mask may keep it: any other reason fails) as
  many; the folds reading the sun's fans' WORK2 counted; at each setting at least
  one run folded ([RENDER_POST.md](RENDER_POST.md#the-glows-mask-in-its-reduction)). Its runs
  set `ICO_RD_GLOW_LIGHT=0` (the chain drawn whole, as the cuts and the fold need it; so do
  `rd_crack_late_ab`'s). The path ran: at every setting the run at the defaults shows each
  fixture's declared `glow_passes` and the fold's run its `glow_fold_folded` (`rd_glow_cheap_ab`;
  SKIP without a device).
- `rd_glow_light_ab.cmake`: the glow's light plan
  ([RENDER_POST.md](RENDER_POST.md#the-glow-where-it-adds-light)) against the chain drawn whole
  (`ICO_RD_GLOW_LIGHT=0`) on the fixtures of `test/fixtures/lists/glow_light.txt`
  ([TESTING_FIXTURES.md](TESTING_FIXTURES.md): two frames with the sun's fans, the whole plan; four
  dark ones; two lamps rooms replayed with the cull off, the list's `nocull` word, the lamps
  plan), each replayed
  twice with `--pass-dump --stats` at the PowerVR phone's profile on lavapipe
  (`ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0`, 2364x1080, Full height, Full pixel,
  presented at 2364x1080), at Original 4:3 and at Enhanced 2x 4:3 presented at 1280x960, each pair
  with the other packages' pass-dependent switches pinned off in both runs (`ICO_RD_LATE_PASS`,
  `ICO_RD_AURA_PASTE`, `ICO_RD_CRACK_SWAP`, `ICO_RD_PRESENT_SCENE`, `ICO_RD_SHADOW_BOX`,
  `ICO_RD_STENCIL_PACKED` = 0: without the glow's chain another pass is open at list 11, so the late
  pass's join, VD-31, would apply in one run and not the other), plus the phone's setting with every
  switch at its default, where SCENE, DISPLAY and PRESENT may differ within VD-31's bound (3 levels,
  800 pixels) and every other target's RGB not at all: every
  PNG's RGB 0 levels apart (`png_level_diff.py --channels RGB`), the alpha 0 levels on DISPLAY,
  PRESENT and every target but WORK1, WORK2, WORK3, WORK3_HELD and SCENE, and on those too where
  the whole run's WORK2 holds no alpha 192 (`--count-alpha 192`: no fill the mask kept), at every
  row (Original 4:3 at 1x, Enhanced 1x at the phone's profile, Enhanced 1x under a Mali device's
  identity `ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_LIMITS=mali`, and an Original 1x row at the
  defaults with the VD-31 bound, besides the phone's and Enhanced 2x); at least one dark run at
  every row but the defaults'; under dark the stats' `N passes in the
  chain` at most 1 (WORK1's zero draw in a fresh renderer) and `glow N passes` fewer than the
  whole run's, one fewer under lamps, no more otherwise. The path ran: at every row the plan's run
  shows each fixture's declared `glow_plan` (on the fixture or its list line), and each of the five
  pinned rows has a dark, a lamps and a whole run (`rd_glow_light_ab`; SKIP without a device).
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
- `rd_shape_test.c` (ctest `rd_shape`; [CRASH_LOGS.md](CRASH_LOGS.md)): the draw shape audit's pure
  part with the shapes of issue 179's start: the compaction's own test (one merged compacted draw a
  pass at 0) and its coverage line word for word with nothing play drew that it did not; the
  twins' test's replay 28 (seven compacted draws in one pass at 0, 15 .. 90, five not a multiple
  of 4, two fillers alone read back, twin draw passes); play's frames (two passes of four draws,
  three misaligned each, one filler-only, zero-area cull draws) and the 10 s line word for word,
  emptied after; the ring's pass line word for word, the oldest of 37 passes dropped; the fillers
  from counts texels (a call keeping nothing counted, calls past the texels not read); replays of
  other frames numbered 0 in no tally; a test drawing a class makes it covered; every text cut
  at its buffer.
- `rd_loss_test_pick_test.c` (ctest `rd_loss_test_pick`; [CRASH_LOGS.md](CRASH_LOGS.md)): which
  start-up check copy a loss names: the wait's submission before the first open one, the newest
  stamped copy when the backend names none (an unstamped one never), none when it names another
  replay or there is no copy.
