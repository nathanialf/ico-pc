> Working note kept as the source that docs and code comments cite. Paths starting `scratch/`,
> `ico-dumps/` or `ico-pc-wt/` name the maintainer's local work files, frame dumps and
> worktrees, which are not in the repository (dumps hold disc content; logs describe testers'
> devices). The numbers quoted from them here are the record.

# The opening (title) scene and the heavy cage view on the Pixel: design (2026-11-12)

Read-only design. Nothing configured, built or committed. Code read on int/v0115 (worktree
ico-pc-wt/W10, head cf642f6c4). Replays: the int-built tool
build-host/int-linux-x64/port/render/rd_replay_tool (built 2026-11-11 22:28, code through CRACKWORK,
not rc13's), lavapipe, `ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0`, the phone recipe
`--enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080`, one at a time
under the replay lock. Outputs: scratch/v0115/evidence/opening/.

Tags: [measured] = a replay or the rc13 log; [read] = code or docs, file:line given; [inference] =
reasoned, not checked; [unverified] = a spec or device claim not checked against a file on this
machine; [estimate] = a number with its basis stated, not measured.

## Corrections to the brief's premises

1. **The "opening cutscene" block is the title menu**, not a cutscene [measured]. rc13
   ico-pc.log:681-756: `menu screen 55 -> 12` (16.4 s), `12 -> 20`, `20 -> 19`, `19 -> 21`
   (:697-706), the perf block :717 (`stage 1 scene (logo)`), then `21 -> 25` (:748) and
   `load: slot 0, stage 6` (:755). The owner was on the title's menus and loaded a save. Stage 1
   is the title's castle scene (meshes `st26a_near`, `fog1`, `cloud` in the corpus title dumps).
2. **The phone's title frame is 848x448 GS, not 512x512.** rc13:320 `crack fill: on above 1x
   (scale 2.812x2.411 ...)` after the stage switch (2366/2.812 = 841, 1080/2.411 = 448), and :718
   `after shadow 848x448`, :732 `after list 3 SHADOW2 106x64`. Every title dump on this machine
   is 512x512 GS (below), from builds of 2026-10-06.
3. **No dump of the phone's current title exists on this machine** [measured: searched
   ico-dumps (all 11 root dumps and the 163/164/189/maingate/phone/rc4 folders) and
   build-host/tmp (every v0115 rc2-rc8 dump is 848x448 bridge or cage; the 15 phone zips are
   stage 5/6)]. What I used instead: the corpus boot frames
   scratch/corpus/dumps/boot/rd-00200, rd-00400, rd-00600 (`rd: display: scene 1x1
   (512x512)`, list 0 meshes `st26a_near`: the title scene) and, for the menu text,
   scratch/e2e/run-title-on/dumps/rd-00550 (`OVERLAY_TEXT item "New Game"`). Their glow
   plans cover the three kinds the phone saw (rc13 :738 neighbourhood, `glow: light: 333 dark,
   134 lamps, 38 whole` of 505): rd-00600 DARK, rd-00400 LAMPS, rd-00200 WHOLE (the sun's fans).
   What the owner should capture: see B.5.
4. **The int tool's late pass is not the phone's** [measured]: without `ICO_RD_LATE_PASS`, the
   tool printed `late pass: join (not a tile-based GPU: list 11's join alone ...)` although the
   profile line says `tile-based GPU (Mesa, MoltenVK, Vulkan)` (stats_boot400.txt:31 and :54;
   LATEPASS.md:384-386 saw the same). Every A/B that should mirror the phone must set
   `ICO_RD_LATE_PASS=1`. My runs from s400_base.txt on do.

## Ranked list

| # | Change | Exact? | Saving (traffic, a picture where it applies) | Size | Risk | Verdict |
|---|--------|--------|------------------------------------------------|------|------|---------|
| 1 | **A1: a shadow window with no volume keeps SCENE's pass open** (the count, the three levels and the composites become owed zero clears; the list 0 / list 3 break is not made) | yes (argument below + the corpus A/B: every pass-dump target the same bytes) | colour 9.7 MB stored + 10.1 loaded, depth and stencil 12.2 loaded + 12.2 stored: **about 44 MB and 4 passes** [measured on rd-00400] | one new file (~350 lines), 3 hooks (rd_replay.c ~400 bytes), a 10 s counter | low (no new kind of GPU work; clears and fewer passes) | **this release**, if the owner accepts the gate in A1.6; the counter in A1.7 first in any case |
| 2 | **C1: the per-draw hashes word-wise** (uniform cache, pipeline cache) | yes (the hash only picks a slot; equality is memcmp / keyEqual) | 0 MB; CPU about 0.3-0.7 ms a picture in the cage at ~700-800 MHz [estimate, basis in C.2] | ~40 lines, 2 files | very low | **this release** |
| 3 | **C3: the counters that the CPU cuts need** (interp, upload and walk phases; uniform lookups) | log only | 0 | ~150 lines, new file + 3 timer hooks | very low | **this release** (needed before anything in C.3-C.5) |
| 4 | **B1: the crack fill and list 11 in one pass over a scratch depth** (DARK title frames) | yes by argument; needs a start-up self-test (a fill pipeline with a depth format) | colour 9.75 MB stored + 9.75 loaded a DARK title picture (0.66 of them: ~12.9 MB a picture on average) [measured sizes, share from rc13] | medium (~500 lines; the replay's pass tracking; RHI contract rhi.h:606 untouched) | medium | **next release** (and only after a phone title dump) |
| 5 | B2: LATEPASS's left-out item 5 (the fill held to list 11, list 11 joined without depth) | **no**: VD-31's join, now in frames where list 11 today draws with its depth | the same as B1 | small-medium | low | the owner's call (VD-31 is accepted, but the brief's rule is byte-identical) |
| 6 | C2: the interpolation's pairing memoized per tick | yes (a pure function of prev and cur) | CPU: the pairing share x (1 - ticks/presents): ~10 % of it in the cage (33-38 presents for 30 ticks), ~40 % in the title (51 for 30) [estimate] | medium | low | next release, after C3 says how large the pairing is |
| 7 | A2: removing the break where volumes exist | not possible (A.3) | - | - | - | rejected |

Ceiling on the title [inference]: A1 removes one full SCENE load and store of colour and depth in
the share of title pictures with no volume (A1.5: likely most of them); B1 removes one SCENE pass
in DARK pictures. The phone's per-pass time is not trustworthy (the brief), so no ms figure is
claimed; on this GPU a full-size pass with one draw and a 9.6 MB store costs 1.23 ms (the crack
fill's own pass, rc13:718), which is the order of what each removed pass may return.

## A. The split after list 0

### A.1 What the shadow chain draws into and reads [read]

The order in a frame (corpus rd-00200, which has volumes; list_boot_rd-00200.txt):
`3:0 TARGET colour 0x10014 depth SCENE` (the count target), `3:6 SHADOW_RESET`, `3:15/3:19
SHADOW_STRIP` (731/701 and 137/135 triangles), `3:21 SHADOW_RESOLVE`, the levels `3:32` (SHADOW0
256x256 from the count), `3:37` (SHADOW1 from SHADOW0), `3:42` (SHADOW2 from SHADOW1), then
`3:43 TARGET SCENE` and three composites `3:50/55/60` (full-frame sprites from SHADOW2, 1, 0:
`ate 1 atst 6 aref 0 ... abe 1 blend 4 ... date 1`), then lists 4-6 in the same SCENE pass (the
fog's post at 4:17 reads SCENE's depth, view 2; meshes with `ztst 2` = GEQUAL).

- The volumes: drawn in SCENE's open pass (rd_shadow_merge.c:1-60; rc13:734 `shadow volumes in
  the scene's pass: 1.0 of 1.0 counts, 1.0 passes armed`): INCR/DECR of stencil bits 0-5 under
  GEQUAL against list 0's depth, colour mask 0. The armed pass stores its stencil.
- The count (rd_shadow_one.c:196-295, rd_replay.c:4550-4568): **ends any open pass**
  (rd_shadow_one.c:223 `rd__replay_end_pass(r)`), then one draw into a target at the **GS size**
  (848x448 on the phone; `s_shadowRed`, rd_replay.c:4488-4503, when the count target is scaled)
  that reads the depth's stencil view as a **texture** (rd_shadow_one.c:228-240, the depth in
  RHI_STATE_DEPTH_READ :246) and box-averages every stencil texel of a GS pixel's footprint
  (rd__shadow_reduce_cb :121-136: `tw / w` = 2.79 x 2.41 texels on the phone; four texels a
  gather). With the shadow box (rd_shadow_box.c) the pass loads CLEAR (0,0,0,0) and the draw is
  scissored to the volumes' box (:253-259); an empty box draws the clear alone (:283-285).
- The levels: three 2:1 bilinear sprites, each into its own small target (SHADOW0-2), each
  covering its whole level (`levelForm`, rd_shadow_box.c:392-412). Three passes.
- The composites: three sprites on SCENE, ATST GREATER 0, AFAIL KEEP, Z write off, DATE on;
  scissored to the box (rd_shadow_box.c:712-731).

So the count reads, at every GS pixel, the stencil over a footprint of several SCENE texels; the
levels read their predecessors bilinearly; the composites read the levels bilinearly. Nothing in
the chain reads SCENE's colour; SCENE's colour is untouched from list 0's last draw to the first
composite.

### A.2 The traffic of the break [measured]

rc13:718 (title): `list 3 5.44 ms: 3.9 passes, 33 draws, colour 10.1/10.1 MB, depth 9.6/9.6 MB
loaded/stored`; the cage rc13:1129/1203: list 3 7.49-7.83 ms with the same traffic. rc13:734:
`stencil: 1.1 stores and 1.4 loads a replay not asked with the depth's (2.6/3.3 MB)`.

The break costs: list 0's colour store, its depth and stencil store, list 3's colour load and
depth and stencil load, and four small passes (count, SHADOW0-2).

### A.3 What Vulkan allows, and why no in-pass form exists where volumes exist

Spec text checked in ico-recomp/third_party/Vulkan-Headers/registry/validusage.json
(api 1.4.357):

- VUID-vkCmdPipelineBarrier2-dependencyFlags-07891: inside a render pass instance, a barrier
  whose source stages include framebuffer-space stages must use VK_DEPENDENCY_BY_REGION_BIT.
  So within one pass, a fragment's write is made visible only to the same framebuffer region:
  no draw in the open SCENE pass can read what another pixel's fragments wrote in it. The count
  needs exactly that (a footprint of ~2.8 x 2.4 stencil texels per GS pixel), and so do the
  levels and the composites (bilinear taps of the level below).
- Local read of depth/stencil exists: VkRenderingInputAttachmentIndexInfo's
  pDepthInputAttachmentIndex / pStencilInputAttachmentIndex (VUID-...-09520, -09521),
  RENDERING_LOCAL_READ layouts (VUID-VkImageMemoryBarrier2-srcQueueFamilyIndex-09550), and the
  port already binds SCENE's depth readable for the fog (rhi/vk/vk_cmd.c:1627-1641). An input
  attachment read returns the fragment's own location only [unverified on this machine: that is
  spec prose and SPIR-V `SubpassData` semantics, not in validusage.json]. So "depth or stencil as
  an input attachment" gives one texel per fragment: not the count's footprint.
- Feedback rules (VUID-vkCmdDraw-None-10796, -12339): a depth attachment written earlier in the
  pass (or by its load/store ops) may not be read other than as an attachment without feedback
  loop enabled; one read other than as an attachment may not be written by the draw. Even where
  allowed, a texture read of the attached depth inside the pass is not ordered against the same
  pass's earlier writes except by region (07891).
- Suspend/resume does not help: VUID-VkSubmitInfo-pCommandBuffers-06016 / VkSubmitInfo2-06012:
  no render pass instances between a suspended instance and the one that resumes it.
- An extra colour attachment in SCENE's pass (writing "stencil non-zero" per texel) would still
  have to be stored for the later gather (2.5 MB at RGBA8 R only, vs the stencil's 2.4 MB): no
  saving, and the count target is GS-sized (848x448), which cannot share a render area with
  2366x1080 anyway.
- A depth-only pre-pass of list 0 (so the volumes and the count could run before SCENE's colour
  pass and list 0 + list 3 become one colour pass): the depth would have to be bit-identical to
  list 0's (alpha-tested draws, DATE), list 0's 264-431 draws twice on the GPU and the CPU.
  Rejected (not exact by construction, and the CPU is already the cage's limit).
- Moving the composites later (after lists 4-6) is not exact: lists 4-6 blend over the shadowed
  colour (list_boot_rd-00400.txt 5:11-5:246, `abe 1 blend 0`).

So where volumes exist the minimum is today's: colour and depth stored and loaded once across the
break, the stencil stored once. Verdict A2: rejected.

### A.4 A1: a window with no volume keeps SCENE's pass open (exact)

**Observation** [measured]. Two of the three corpus title frames have a shadow reset and resolve
but **no RDC_SHADOW_STRIP at all** (rd-00400: 3:6 reset, 3:13 resolve, levels 3:24/29/34,
composites 3:42/47/52; rd-00600 the same), and the replay still makes the break:
s400_base.txt pass 1 `list 0 SCENE`, pass 2 `shadow count 512x512, 0 draws`, passes 3-5 the
levels, pass 6 `list 3 SCENE 2364x1080, 31 draws` (stats_boot400.txt:62 `shadow box: on ...
GS pixels 0..0 x 0..0`, :97 `3 with nothing to draw; 0 of 7659360 texels`). rd-00200 (volumes
present) has a box of the whole frame (s_rd-00200.txt `GS pixels 0..511 x 0..511`, `7659360 of
7659360 texels`).

**The measurement** [measured]: rd-00400 at the phone recipe with `ICO_RD_LATE_PASS=1`, as is
(pd400_base, s400_base.txt) and with `--nop 3:0-55` (the whole chain NOPed; pd400_nop3,
s400_nop3.txt):

| | base | chain NOPed | delta |
|---|---|---|---|
| passes | 48 | 44 | -4 |
| colour loaded | 50.90 MB | 40.83 | -10.07 |
| colour stored | 143.61 | 142.28 | -1.33 (see below) |
| depth and stencil loaded | 48.70 | 36.52 | -12.18 |
| depth and stencil stored | 60.87 | 48.70 | -12.17 |
| cleared | 107.28 | 116.02 | +8.74 |
| pass-dump targets (19 PNGs, SCENE, DISPLAY, PRESENT, SHADOW0-2, WORK*, ...) | | | all byte-identical |

The NOP run also loses the merge's "count target's clear as a new target not drawn"
(stats_boot400.txt:57; rd_shadow_merge.c:62-75): without a reset the count target's new-target
clear (9.74 MB) is drawn and stored, which A1 keeps undrawn. Corrected for it, the colour store
falls by 11.07 MB, of which 1.33 MB (the count and the levels: 1.0 + 0.25 + 0.06 + 0.02 MB at
512x512) comes back as A1's clears. **A1's saving where it applies: about 9.7 + 10.1 + 12.2 +
12.2 = 44 MB a picture and 4 passes less 1-4 tiny clear passes.** At the phone's 2366x1080 the
full-size terms are the same within 0.1 % (2366 x 1080 x 4 B = 9.75 MiB; D32F + S8 = 12.2 MiB).

**Exactness argument** [read, the shadow box's own argument, rd_shadow_box.c:5-27]:
- No strip in the window: the stencil's bits 0-5 are those the reset left (0), so every count
  texel is (0,0,0,0): the boxed one-draw path already writes exactly that as its clear
  (rd_shadow_one.c:253-259, :283-285: empty box -> the clear alone).
- Each level is one sprite over its whole target, no blend, FBA 0, every channel, MODULATE or
  DECAL with TCC 1 (levelForm, rd_shadow_box.c:392-412): every tap 0 gives (0,0,0,0) on every
  texel. So each level target ends (0,0,0,0) whole.
- Each composite fragment reads alpha 0, fails ATST GREATER 0 and keeps the destination (AFAIL
  KEEP, Z write off): SCENE is not written; its DATE setup over an empty area writes nothing.
- So the chain's whole effect is: s_shadowRed (or the count target at scale 1) := 0 over its
  size, SHADOW0-2 := 0 over theirs, SCENE untouched. A1 records those four results as clears
  ("owed zeros") outside SCENE's pass and does not end the pass. A clear and the draws it stands
  for leave the same bytes; the order changes only relative to commands that do not read or
  write those four targets (the scan proves it, A1.3).

**A1.1 The predicate** (pre-walk, in the store plan's scan, rd_store_plan.c:409-608, which already
calls rd__shadow_box_scan_cmd at :504 with the same ordinals as the walk):
- a RESET ... RESOLVE window on one count target with **no RDC_SHADOW_STRIP command** between
  (rd_shadow_box.c:440-443 sees both); the window's resolve takes the one-draw path at a scale >= 1
  (`g_rd.profile.shadowOne`, rd_replay.c:4580; the seven draws and the MSAA epoch refused);
- the chain's roles as the shadow box scan assigns them: the resolve, then levels (ROLE_LEVEL)
  each reading the previous source, then composites (ROLE_COMPOSITE) whose sources are those
  levels; no ROLE_WHOLE (rd_shadow_box.c:459-471);
- between the resolve and the owed zeros' flush point, no command samples, clears, copies or
  draws on s_shadowRed's count target, SHADOW0-2 or their RGBA views except the chain's own roles
  (a texture record `kind == RD_TEXKIND_TARGET && target == x`, rd_shadow_box.c:367-379, or
  `st->color == x`); a command the scan does not know refuses (the shadow box's own default, :455-457);
- no pass window, no exact blend, not under MSAA (as rd_shadow_merge.c's arm).
Strips present but all off-screen (an extent clipped empty) are left to the replay-time check in
A1.2; I would not take them in the first version (the box needs replay-time vertices, and the
pass's end is decided before them).

**A1.2 At replay** (hooks; rd_replay.c has ~3.3 KB left, COMMON.md):
- doShadowReset (rd_replay.c:4332-4371): unchanged (the merge keeps the volumes' window in the
  open pass). But the merge's stencil store arm (rd_shadow_merge.c:47-54: "its stencil is stored
  (2.6 MB at the phone's size)") is not needed for an empty window: the arm reads the scan, so an
  empty window arms nothing (`rd__shadow_merge_scan_reset` gains the scan's verdict).
- doShadowResolve (rd_replay.c:4570): where the scan marked the window empty and the replay saw no
  strip vertex (`s_rep.ext.any == 0`, rd_shadow_box.c:577-603, a defence for keep frames and a
  scan/walk mismatch), call the new `rd__shadow_empty_resolve(r, tc)`: record "owed zero" for the
  count destination, `rd__shadow_box_count_done` as an empty box, `rd__stencil_close`, set
  `s_shadowCountFor` as today, and return **without** `rd__replay_end_pass`.
- The levels (doScreen's shadow box path, rd__shadow_box_screen rd_shadow_box.c:667-711): a
  ROLE_LEVEL whose source is owed zero is not drawn; its target becomes owed zero (madeAdd with an
  empty box, so the composites see an empty box exactly as today).
- The composites: already empty-rect (rd_shadow_box.c:718-722). They must not end the pass: on the
  stencil DATE path (the phone: `DATE stencil`, stats_boot400.txt:31) the setup is in-pass; on
  the snapshot path (Mali) the composite's DATE snapshot (rd_shadow_box.c:58-61) is a copy that
  ends the pass, so A1 refuses there (and DATECUT's run prediction stays as it is: the
  composites are still walked).
- The flush: the owed clears are recorded at the first endPass that happens anyway after the
  resolve (the crack fill's snapshot/swap, the glow's first pass, the reduction) or before any
  command the scan named as touching them; at the walk's end otherwise. Each is a pass with
  RHI_LOAD_CLEAR (0,0,0,0) and nothing drawn (rd_shadow_one.c:258's own form), or, cheaper, one
  owed clear carried into each target's next pass as its load op (the clear carry, LATEPASS.md:366
  "rd__replay_end_pass_for ... the pending clear stays for its target's next pass"): the levels
  are drawn whole next frame, so the carry finds no next pass this replay and records them at the
  walk's end.
- The open SCENE pass then runs from list 0 through list 3's later draws and lists 4-6, as frames
  without a reset already do. Its depth must be begun readable for the fog's local read: beginPass
  decides that at list 0's begin (`depthWantsReadable`, rd_replay.c:1388) [inference: list 0's
  pass is begun readable already whenever the fog path is local, since list 3's pass is not the
  only one the fog reaches; verify in depthWantsReadable before relying on it].

**A1.3 Files**: new port/render/rd_shadow_empty.c/.h/.cmake (registered from an included .cmake as
COMMON.md asks); hooks: rd_replay.c doShadowResolve (~150 bytes), rd_shadow_box.c (scan: an
"empty window" bit per resolve; screen: the owed-zero level), rd_shadow_merge.c (no arm for an
empty window), rd_store_plan.c (the stencil touch of an empty window is not a reason to store),
rd.h counter fields, the 10 s line. No pipeline keys, no shaders, no config keys.

**A1.4 Tests** (derive every bound from the code, COMMON.md 2026-11-11):
- `rd_shadow_empty_ab` (ICO_RD_SHADOW_EMPTY=0|1, tests only, TESTING.md): corpus boot rd-00400
  and rd-00600 (empty windows: must fire, 1 each), rd-00200 (volumes: must not fire), the cage
  v4651 (rc8, volumes), v3677; phone recipe with ICO_RD_LATE_PASS=1 and Enhanced 2x 4:3; every
  pass-dump target byte-equal; passes = off - 4 + (owed clears recorded as their own passes);
  colour loaded falls by SCENE's size; depth and stencil loaded and stored fall by the depth's
  size; Mali fakes (DATE snapshot path) must refuse; a GL twin (must refuse or be equal).
- `rd_shadow_empty` (CPU): the scan's verdict on made-up command lists (a strip between, a
  foreign reader of SHADOW1, a ROLE_WHOLE, MSAA).
- Existing: rd_shadow*, rd_shadow_box*, rd_shadow_merge_ab, rd_store_plan*, rd_date_cut*,
  rd_pass_cut*, rd_late_pass_ab, rd_crack*, rd_glow_light_ab (pass counts move on title dumps).

**A1.5 How often it applies on the phone** [inference]: unknown from rc13. The 10 s line prints
`shadow box: 1.0 counts and 2.9 composites a replay over the volumes' box (8 % of their picture)`
(rc13:734); the empty count (`shadowBoxEmpty`, rd_shadow_box.c:774) reaches only `--stats`
(:853-859). If title boxes are bimodal like the corpus (0 % or 100 %), 8 % of the area means
about 8 % of title pictures had volumes and ~92 % none; the corpus has 2 of 3 empty. Not
measured on the phone.

**A1.6 Gate**: exact on every backend, but it saves only a load and a store, which an
immediate-mode GPU hardly pays for (LATEPASS.md:396-399's own reasoning). Proposed default: the
tile class under Vulkan with the stencil DATE path and fx local read (the PowerVR phone,
MoltenVK), off on Mali and Adreno (the brief: nothing risky there; A1 changes the pass structure
of the title on them) and on desktop. Logged. No new kind of GPU work, so no start-up self-test
is needed [inference: a LOAD_CLEAR pass with no draw is what the boxed count already records on
every device].

**A1.7 The counter** (ship even without A1): add to the 10 s shadow box clause `E with no volume
(their pass break kept|not made)` from `rec->shadowBoxEmpty` (exists) and A1's `shadowEmptyKept`;
and `window: shadow empty: N windows a replay without a volume kept SCENE's pass (M MB not loaded
or stored), K refused (why)`. That line answers A1.5 on the next phone run.

## B. The title's crack fill pass and list 11

### B.1 What the phone shows [measured, rc13]

- :718 `crack fill 1.23 ms: 1.0 passes, 1 draws, 1 binds, colour 0.0/9.6 MB ... after list 3
  2366x1080`: the fill in a pass of its own straight after list 3's SCENE pass, by the swap (no
  load: rc13 :537 `SCENE's colour swapped with its snapshot ... no copy of the picture, no load`).
- :738 `late pass: 0 crack fills held ...; 0 glow pastes in the aura's paste pass, 172 drawn
  early; 438 list 11 draws joined the open pass without SCENE's depth (156 passes not begun); 505
  fills not held (no paste in the frame takes them)`. 172 = the LAMPS + WHOLE frames (134 + 38).
- :718 `list 11 2.74 ms: 1.7 passes, 4 draws, 2 binds, colour 9.6/9.8 MB, depth 0.2/0.0 MB`;
  :732 `list 11 SCENE 2366x1080 4 draws 2.69 ms after list 11 WORK0 424x128`.

### B.2 What the passes are [measured on the corpus; the phone's mapping is inference]

The corpus DARK title frame rd-00600 (s_rd-00600.txt, ICO_RD_LATE_PASS=1): pass 6 `list 3 SCENE`,
pass 7 `crack fill SCENE` (own pass), pass 8 `glow WORK1 256x256, 1 draw` (the DARK plan's WORK1
fill), pass 9 `motion blur WORK0 256x128, 0 draws` (a clear: the plan's "WORK0's alpha sprite as
its clear", stats line `glow: light plan: ... its buffers left with the chain's colours`), pass 10
`motion blur SCENE, 5 draws` (7:343 the FLARE paste from WORK3, 7:356 the MOTION_BLUR from
DISPLAY, and list 11's 37 draws joined: `37 list 11 draws joined the open pass`), pass 11 the
reduction. The fill pass's own cost: base vs `--no-crack-fill` (s600_nofill.txt): colour stored
122.56 -> 112.79 MB (**-9.77**), loaded unchanged (the swap), passes 33 -> 31 (the fill and its
sampled count pass).

On the phone there is no motion-blur class (rc13 GPU ms per replay: `motion blur 0.00`), so the
phone's title differs from the 2026-10-06 corpus there [measured]. My reading of `list 11 1.7
passes` [inference]:
- the WORK0 424x128 pass is the DARK plan's WORK0 clear (0.66 a picture = 333/505 DARK frames;
  424 = 848/2 at the 848-wide frame), carried as a pending clear and recorded when list 11's first
  draw begins SCENE's pass (beginPass flushes other targets' pending clears first); it samples
  nothing;
- the SCENE pass (1.0 a picture): in DARK frames list 11's own pass (its 4 draws with SCENE's
  depth attached, Z ALWAYS / no write: corpus 11:26, 11:52/11:136 the fades-fold brightness
  sprite `blend 7`, 11:61, 11:70-71 the top and bottom bands `blend 2 fix 105`, plus title text
  sprites in rd-00600 11:38-11:221); in LAMPS/WHOLE frames the deferred glow paste drawn early at
  list 11 (`172 drawn early`) with list 11 joined (`156 passes not begun`), counted in list 11's
  class.
So 0.66 + 1.0 = 1.66 ~ 1.7. The 4 draws: list 11's, joined or not.

### B.3 Does A3's join miss a case? [read]

Not its predicate: the join takes list 11 draws into a pass **open on SCENE without depth**
(LATEPASS.md:98-107, `rd__late_pass_join`). In DARK title frames no SCENE pass is open at list
11: the fill's pass is begun and ended inside fillWork (rd_crack_fill.c:1001-1013), outside the
replay's pass tracking (`r->passOpen`), and the WORK0/WORK1 passes in between would end it anyway.
So list 11 begins its own pass. That is LATEPASS's left-out item 5 (LATEPASS.md:417-423).

### B.4 Options

- **At the end of list 3's pass: impossible.** The fill reads the snapshot's neighbours (reach
  2x2 texels on the phone, rc13:536) and SCENE's depth as a texture with no depth attachment in
  its pass (rd_crack_fill.c:738-744: "the depth is never sampled while it is bound"); in list 3's
  pass both are attachments being written, and a non-local read inside a pass is not ordered
  (A.3, VUID-07891). The RHI also forbids sampling a depth bound read-only (rhi/rhi.h:606:
  "depth test without write and the same texture bound for sampling is NOT allowed; use a copy").
- **In list 11's pass (B1, exact; next release).** Hold the fill (the draw only) from its due
  point to list 11's first SCENE draw in DARK frames, and begin that pass with SCENE's colour (the
  swap's target), **a scratch depth attachment** of SCENE's format and size (load DONT_CARE, store
  DONT_CARE; lazily allocated memory where the RHI offers it) instead of SCENE's depth, the fill
  first, then list 11's draws with **their own pipelines** (depth format D32F_S8, Z ALWAYS, no
  write, no DATE: the scan proves it for every draw until the pass's end; else end and begin as
  today). Exact because list 11's draws keep today's pipelines and their output does not depend
  on the depth's contents under ALWAYS/no write; the fill's pipeline gains a twin with a depth
  format and depth off, whose output is a texel copy (crack_fill_ps's copy-or-fill, the UNORM8
  round trip the swap's self-test proves, rc13:215) [inference: a depth-format twin computes the
  same bytes; the start-up self-test extends the swap's 256-level test to the twin]. The swap is
  kept where the scan proves that nothing writes SCENE's colour or depth between the due point
  and list 11 (DARK frames: the plan skips the chain; the WORK1 fill and the WORK0 clear touch
  other targets); LAMPS and WHOLE frames refuse (the lamps and the sun's fans write SCENE's depth,
  LATEPASS.md:351-355). Saving: the fill's own store (9.77 MB measured) and list 11's load (9.75)
  in DARK pictures: ~19.5 MB, ~12.9 MB a title picture on average at 333/505 DARK. Work: the
  scratch depth (12.2 MB of memory), the pass begun through the replay's tracking with the scratch
  standing for SCENE's depth for draws that neither test nor write it, the fill twin keys in the
  start-up set, the self-test, the late pass's class for the hold. Medium. Next release, after a
  phone title dump confirms B.2's mapping.
- **B2 (not exact): LATEPASS item 5** (LATEPASS.md:417-423): hold the fill to list 11 and let list
  11 join without depth. Same saving, smaller, but VD-31's divergence (up to 3 levels on up to 800
  pixels, LATEPASS.md:401-413) would then reach DARK title frames, where today list 11 draws with
  its depth. The owner's call.
- **One more consequence of B1** [inference]: if the scratch depth reproduces today's bytes, the
  same mechanism could replace VD-31's join (draws in the paste pass with the scratch depth and
  their own pipelines, not the no-depth twins), making the join byte-identical, if VD-31's
  differences come from the no-depth pipelines and not from the pass (LATEPASS.md:331-336 did not
  separate the two). Worth one experiment next release.

### B.5 What the owner should capture

On the phone, at the title (stage 1, the castle behind the menu), with the build of this release:
1. an F12 dump while the title menu is up with no menu change in progress (several, a few seconds
   apart, so that at least one DARK and one LAMPS frame are among them: the light plan's line
   names the plan per frame);
2. one with the New Game / difficulty screen open (menu screens 20/19/21 in rc13);
3. the ico-pc.log of the run (the 10 s block of the title with A1.7's counter if it ships).
The F12 zip already carries the -prev and -blended dumps and the log. These answer: the phone's
list 11 WORK0 pass (clear or draw, B.2), whether the title frames carry shadow volumes (A1.5),
and the 848x448 frame's pass structure.

## C. The render thread's CPU in the heavy cage view

### C.1 What the log says [measured]

rc13:1133 / :1207: `CPU 18.97 / 19.96 ms: interp 4.41 / 4.39, upload 1.52 / 1.68, walk 5.31 /
5.93, bind 0.16 / 0.20, submit 6.16 / 6.59 (the submit thread)`; :1146 `per replay 511 draws, 20
passes, 370 pipeline and 667 bind group binds (repeats skipped: 141 pipeline, 836 bind group, 374
state), 69 bind groups`; :1145 `CPU walk ms per replay by list 0-12: 2.10 0.05 0.35 0.55 0.10 0.00
0.07 0.20 0.42 ...` (lists 3.9 ms of the 5.3); `uploaded KB per replay: ... uniform blocks 1722,
VU streams 290, other 346`; `VU merge: 566 draws a replay in 75 GPU draws`; `cull: ... 0.65 ms`.
:1137 `CPU clocks: cores 2-6 400-3052 MHz (average 804)` (the render thread is kept to core 6,
:1126), and the render thread is idle 44 % (:1124). The title block :726 has cores 2-6 at 680 MHz
on average.

Where each timer starts and stops [read]:
- `upload` (rd_replay.c:5733-5757 and :5776-5782): rd__vis_frame (the culler, 0.65 ms in the
  cage), the overlay, the ring, rd__join_parts, rd__upload_meshes, **rd__store_plan_scan** (every
  pre-walk scan: layer, fades fold, pass area, pass cut, glow fold, glow light, DATE cut, shadow
  box, late pass, shadow merge; rd_store_plan.c:409-608: one walk over all commands with
  rd__apply_state for each, plus the layer and fades-fold scans' own walks), the present-scene
  plan and the new targets' clears.
- `walk` (rd_submit.c:151, from rd_replay.c:5786): the VU pre-pass's recording, rd__upload_late
  (texture uploads), the lists (per list above), less `bind`.
- `interp` (rd_perf.c:1148 `g_rdPerf.interpMs = s_interpMs`): rd__interp_frame
  (rd_interp.c:5850-6093).

A desktop proxy [measured, cage_time.txt]: the cage dump rc8 v4651 with `--interp 0.5 <prev>
--time 40` on this machine (x86, lavapipe): interp 2.05 ms mean (0.91 min), walk 1.34 (0.98),
upload 3.15 (0.97). The phone's walk is ~4-5x this machine's, about the clock ratio, so cycles
saved scale [inference].

The dump's sizes [measured, scratchpad dumphdr.py on v4651]: 2960 commands (list 0: 1828), 40 B a
command (115 KB), payload 419 KB.

### C.2 C1: the per-draw hashes word-wise (exact; this release)

- uniformOffset (rd_replay.c:817-844) hashes every uniform block of up to 256 bytes with
  hashBytes (rd_replay.c:741-748): FNV-1a **one byte at a time**, each step a multiply on the
  previous one. DrawCB is 144 bytes (shader_consts.h:63-95: nine 16-byte rows) and is hashed for
  every draw that binds one (rd__draw_group, rd_replay.c:1090-1093); FrameCB (376 bytes) is above
  the cache's limit and is refreshed only on a key change (frameRefresh, rd_replay.c:2788-2808).
- rd__get_pipeline (rd_pipeline.c:1860-1866) hashes the RdPipeKeyInt the same way (keyHash,
  rd_pipeline.c:1014-1021) on every draw.
- Cost [estimate]: a dependent 32-bit multiply-xor step is 3-5 cycles on the phone's cores, so
  144 bytes take ~450-700 cycles and the key ~100-200; at ~600-1000 lookups a picture (511 draws,
  each a DrawCB and a pipeline lookup, plus the passes' own) that is ~0.4-0.9 M cycles, 0.5-1.1 ms
  at 800 MHz. A hash over 4- or 8-byte words (or the tree's xxh3, already used by rd_interp.c:5786)
  cuts the hashing ~4-8x: **~0.3-0.7 ms a picture** at the cage's clocks. Unverified until C3's
  counters run.
- Exact: the hash only picks the slot; a hit still needs `memcmp` (rd_replay.c:824-825) or
  keyEqual (rd_pipeline.c probeKey). A different hash changes which entries collide, so which
  repeats are written once more, so the ring offsets and the uniform bytes uploaded; the values
  every draw reads are the same. No GPU change, every device.
- Tests: the existing A/Bs byte-equal (rd_replay_tool_pass_dump and any `--pass-dump` A/B);
  rd_pipeline's own tests; a unit test that the new hash's cache returns the same offsets for
  equal blocks within a replay.

### C.3 C3: the counters the rest needs (log only; this release)

To choose among C.4-C.5 the phone must show where the 4.4 ms of interp and the 5.3 ms of walk go.
Proposed (one 10 s line each, from the existing rd__now_ms clock):
- `window: interp phases ms a picture: copy C (K KB), pairing P (the index of prev, the index of
  cur, matchOf), blend B (VU V, screen S, shadow H, text T), morph M, unmatched U, hash X (N of
  the presents hashed), feedback and velocity F; presents per tick R` (rd_interp.c:5855 copyFrame,
  :5883-5886 buildIndex/indexCur, :5931-6034 the blend loop, :6038-6051 morph, :6052-6054
  unmatchedPass, :6079-6080 outHash, :6081-6088).
- `window: upload phases ms a picture: cull, ring, join, meshes, scans (store plan, layer, fades),
  present plan, clears` (rd_replay.c:5739-5781).
- `window: walk phases ms a picture: pre-pass record, late uploads, lists (state, prepareDraw,
  pipeline look-ups L (hits H), uniform blocks W (cache hits Z, bytes), bind groups, draw
  recording)`.
- The submit thread's 6.2-6.6 ms (rc13:1133) is the driver's vkQueueSubmit cost and is outside
  the render thread; noted only.

### C.4 Interpolation candidates (next release, after C3)

- **C2: the pairing per tick** [read]: buildIndex(prev) (rd_interp.c:5883), indexCur (:5885),
  matchOf (:5941) and placeSlot (:2583) depend on prev and cur alone, yet run on every present.
  Memoized for the tick's later presents: exact. Gain is the pairing's share times (1 - ticks /
  presents): in the cage 33-38 presents a second for 30 ticks (rc13:1128, :1202) leaves ~10-20 %
  of it; the title at 51 presents (:717) ~40 %. Only worth it if C3 shows the pairing is large.
- **The t-independent parts of blendVu**: the matrices' decompositions (turnPose rd_interp.c:541,
  invert4 :350, pairLights :1011) are functions of prev and cur, not t; the same per-tick memo.
- **Whole-frame copy** (copyFrame rd_interp.c:186-232): 534 KB a present in the cage dump
  (115 KB commands + 419 KB payload) [measured sizes]; ~0.1-0.25 ms at the phone's memory speed
  [estimate]. A copy-on-write payload is possible but every blend writes through outPayload
  (:4117) and some through offsets of their own; low value, not proposed.
- **outHash** (rd_interp.c:5794-5840) hashes the whole output when the camera does not move
  (:6079): xxh3 over ~534 KB, ~0.1-0.2 ms [estimate], only on still pictures.

### C.5 Walk candidates (next release, after C3)

- The scans: rd_store_plan.c:479-577 walks every command once per present with up to seven
  consumers, plus rd__layer_scan and rd__fades_fold_scan's own walks (:411-412); they run inside
  `upload`. Most consumers read only states and targets, which do not change between the presents
  of a tick, but some read vertex positions (pass area, shadow box): a per-tick cache would have
  to split them. Measure first (C3's `scans`).
- Draw recording: 511 draws with 370 pipeline and 667 bind-group binds and the dynamic state sets
  go into the PowerVR driver's command recording; the bind cache already skips repeats
  (rc13:1146). The VU merge already folds 566 VU draws into 75 GPU draws. Nothing exact and cheap
  is visible here without C3's split.

## Unverified, in one place

- Every A1/B1/C1 behaviour: nothing was built or run with code of mine (there is none).
- A1.5: the share of the phone's title pictures without volumes.
- A1.2: that list 0's pass is begun with its depth readable for the fog when the break is not
  made (depthWantsReadable).
- B.2: the phone's list 11 WORK0 pass is the DARK plan's WORK0 clear (a corpus analogue only;
  the phone's frame is 848 wide and has no motion blur).
- B1: that a depth-format twin of the fill shader writes the same bytes on the PowerVR driver;
  that a DONT_CARE/DONT_CARE scratch depth costs no traffic there.
- A.3: input attachments read the fragment's own location (spec prose, not in validusage.json).
- C.2's cycle counts and lookup counts (no profiler on this machine: no perf or valgrind; C3 is
  the measurement).

## Evidence files (scratch/v0115/evidence/opening/)

list_boot_rd-00200/00400/00600.txt, list_e2e_rd-00300/00550.txt (`--list --no-device`);
stats_boot400.txt (phone recipe, late pass as the tool decides); s400_base.txt + pd400_base/ and
s400_nop3.txt + pd400_nop3/ (ICO_RD_LATE_PASS=1, the chain NOPed: the A1 measurement);
s_rd-00200.txt, s_rd-00600.txt, s600_nofill.txt (B's pass sequences and the fill's own store);
cage_time.txt (the desktop CPU proxy on rc8 v4651).
